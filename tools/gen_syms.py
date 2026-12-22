"""Writes syms/fzerox.<build>.syms.toml and syms/fzerox.<build>.datasyms.toml from one of the decomp's ELFs with
N64Recomp's own context dump (--dump-context), the way the MarioKart64RecompSyms and Starfox64RecompSyms repos were
made. The builds are the cartridge's, `us` (F-Zero X, USA), and `ek`, the 64DD Expansion Kit's disk program.

The ELF is tools/build_decomp.sh's <target>.<build>.mdebug.elf: the decomp's own link again, with each object's
.mdebug kept (the linker script discards it), so N64Recomp finds the C files' static functions there (use_mdebug): IDO
puts no symbol for a static function in an object's symbol table, and libultra has 11 (__osLeoResume, _Putfld, ...).
The decomp's assembly is splat's, which sizes every function, and IDO at -O2 ends each static function's .mdebug
record right after it, so every function comes out with its size.

N64Recomp reads each section's VRAM from the ELF's section headers and its ROM offset from the load address the
linker script gives it.
- us: that is the decomp's uncompressed ROM, whose ROM the decomp's tools/compress.py then makes by MIO0-compressing
  the course textures and models and moving everything after them up. The code before them is where the ROM has it;
  a code section after them (ovl_i11, the 64DD's boot) is found in the ROM by its bytes, and its ROM offset written
  from there.
- ek: the image is the disk's flat image (baserom.jp.ek.z64dd, the decomp's tools/extract_baserom.py: the code and
  data blocks read off the disk by LBA, one after the other), and each section's load address its offset there. Its
  tools/patch.py rewrites the words that hold a block's place, so those sections are found by their bytes too.
  The Kit is recompiled beside the cartridge in one N64Recomp run (tools/recompile.sh), which reads one image: the
  cartridge's ROM with the flat image at KIT_ROM_BASE. So the Kit's sections are written at KIT_ROM_BASE plus their
  offset, and its sections and names get `ek_`, since both programs have a `main`, a `Dma_LoadOverlay` and so on. A
  function N64Recomp leaves to the runtime (its reimplemented_funcs and ignored_funcs, src/symbol_lists.cpp: most of
  libultra) keeps its name, so the runtime's version still replaces the Kit's as it does the cartridge's; one it
  recompiles under a new name (renamed_funcs: sinf, memcpy, ...) is prefixed too, or both copies would be emitted
  under one name. The dump names the function at the entrypoint recomp_entrypoint; the Kit's becomes ek_entrypoint.

Usage: py -3 -I tools/gen_syms.py <N64Recomp> us|ek <elf> <image>
"""
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# Where the Kit's flat image starts in the image the combined N64Recomp run reads: past any cartridge's 64 MB.
KIT_ROM_BASE = 0x10000000
BUILDS = {
    "us": {
        # The decomp's entrypoint (asm/us/rev0/entrypoint.s), where the boot code jumps after it copies 1 MB from ROM
        # 0x1000.
        "entrypoint": 0x80067000,
        # libleo's font lookups for the 64DD's error screens (lib/getkadr and lib/getaadr in the decomp's
        # yamls/us/rev0/overlays.yaml), which the decomp keeps as raw bytes, each function followed by its table: the
        # ELF has them as unsized labels. Without a function of that name N64Recomp makes one of each jal's target and
        # runs on into the table. Sized here to where the yaml's commented-out split puts the data.
        "extra_functions": {".leo": [("LeoGetKAdr", 0x80411760, 0xF0), ("LeoGetAAdr", 0x804122A0, 0x7C)]},
        "prefix": "",
        "rom_base": 0,
    },
    "ek": {
        # The Kit's entry (asm/jp/ek/entrypoint.s), where ovl_i11 sends the cartridge once it has read the code off the
        # disk; its main runs in the Expansion Pak's 8 MB.
        "entrypoint": 0x806F2800,
        # The same two, in the Kit's own libleo (leo/lib/getkadr and leo/lib/getaadr in yamls/jp/ek/main.yaml), in
        # its main.
        "extra_functions": {".main": [("LeoGetKAdr", 0x8075BB20, 0xB8), ("LeoGetAAdr", 0x8075C620, 0x70)]},
        "prefix": "ek_",
        "rom_base": KIT_ROM_BASE,
    },
}


def elf_sections(path):
    """Each section's bytes in the ELF, by name."""
    data = Path(path).read_bytes()
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 2:
        sys.exit(f"{path}: not a 32-bit big-endian ELF")
    e_shoff, = struct.unpack_from(">I", data, 0x20)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from(">HHH", data, 0x2E)
    headers = [struct.unpack_from(">IIIIIIIIII", data, e_shoff + i * e_shentsize) for i in range(e_shnum)]
    names = headers[e_shstrndx][4]
    return {data[names + h[0]:data.index(b"\0", names + h[0])].decode(): data[h[4]:h[4] + h[5]] for h in headers}


def fix_rom_offsets(dump, sections, rom):
    """Each [[section]]'s rom where the image holds its bytes: the dump's own offset when they are there, else the one
    place in the image that holds its first 0x100 bytes. compress.py (us) and patch.py (ek) also rewrite the ROM
    addresses the code loads of what they moved, so those sections differ from the ELF's in a few words, and are found
    where the ELF has them."""
    def fixed(m):
        name, offset = m.group(1), int(m.group(2), 16)
        code = sections[name]
        if rom[offset:offset + len(code)] == code:
            return m.group(0)
        head = code[:0x100]
        found = rom.find(head)
        if found < 0 or rom.find(head, found + 1) >= 0:
            sys.exit(f"{name}: its first 0x100 bytes are in the image {'more than once' if found >= 0 else 'nowhere'}")
        if found != offset:
            print(f"{name}: image 0x{found:X}, not the ELF's 0x{offset:X}")
        return m.group(0).replace(m.group(2), f"0x{found:08X}")

    return re.sub(r'name = "([^"]+)"\nrom = (0x[0-9A-F]+)', fixed, dump)


def add_functions(dump, extra_functions):
    """The build's extra functions, at the start of their sections' function lists."""
    for section, funcs in extra_functions.items():
        entries = "".join(f'    {{ name = "{n}", vram = 0x{v:08X}, size = 0x{s:X} }},\n' for n, v, s in funcs)
        dump, count = re.subn(rf'(name = "{re.escape(section)}"\n(?:.*\n)*?functions = \[\n)', rf"\g<1>{entries}", dump,
                              count=1)
        if not count:
            sys.exit(f"no section {section} in the dump")
    return dump


def runtime_functions():
    """The names N64Recomp doesn't recompile, leaving them to the runtime: its reimplemented_funcs and ignored_funcs."""
    source = (ROOT / "lib/N64ModernRuntime/N64Recomp/src/symbol_lists.cpp").read_text()
    names = set()
    for table in ("reimplemented_funcs", "ignored_funcs"):
        body = re.search(rf"N64Recomp::{table} \{{(.*?)\n\}};", source, re.S)
        if not body:
            sys.exit(f"no {table} in N64Recomp's symbol_lists.cpp")
        names.update(re.findall(r'"([^"]+)"', re.sub(r"//.*", "", body.group(1))))
    return names


def relocate(text, prefix, rom_base, keep=frozenset()):
    """The dump moved to rom_base and its sections and names prefixed, but for the names in keep."""
    if not prefix and not rom_base:
        return text
    # The data dump's first section, named "", holds the absolute symbols.
    text = re.sub(r'^name = "\.', lambda m: f'{m.group(0)}{prefix}', text, flags=re.M)
    text = re.sub(r'^rom = 0x([0-9A-F]+)', lambda m: f"rom = 0x{int(m.group(1), 16) + rom_base:08X}", text, flags=re.M)
    text = text.replace('{ name = "recomp_entrypoint",', '{ name = "entrypoint",')
    return re.sub(r'\{ name = "([^"]+)"', lambda m: m.group(0) if m.group(1) in keep else f'{{ name = "{prefix}{m.group(1)}"',
                  text)


def main():
    if len(sys.argv) != 5 or sys.argv[2] not in BUILDS:
        sys.exit(__doc__.strip().splitlines()[-1])
    build = BUILDS[sys.argv[2]]
    n64recomp, elf, rom = (Path(a).resolve() for a in (sys.argv[1], sys.argv[3], sys.argv[4]))
    with tempfile.TemporaryDirectory() as tmp:
        config = Path(tmp) / "context.toml"
        config.write_text(
            "[input]\n"
            f"entrypoint = 0x{build['entrypoint']:08X}\n"
            f'elf_path = "{elf.as_posix()}"\n'
            'output_func_path = "out"\n'
            # The decomp's bss sections are named <segment>_bss (splat's linker scripts).
            'bss_section_suffix = "_bss"\n'
            "use_mdebug = true\n")
        run = subprocess.run([str(n64recomp), config.name, "--dump-context"], cwd=tmp, capture_output=True, text=True)
        if run.returncode != 0:
            sys.exit((run.stdout + run.stderr)[-3000:])
        dump = fix_rom_offsets((Path(tmp) / "dump.toml").read_text(), elf_sections(elf), rom.read_bytes())
        dump = add_functions(dump, build["extra_functions"])
        data = (Path(tmp) / "data_dump.toml").read_text()
    keep = runtime_functions() if build["prefix"] else frozenset()
    dump = relocate(dump, build["prefix"], build["rom_base"], keep)
    data = relocate(data, build["prefix"], build["rom_base"])
    out = ROOT / "syms"
    out.mkdir(exist_ok=True)
    name = f"fzerox.{sys.argv[2]}"
    (out / f"{name}.syms.toml").write_text(dump, newline="\n")
    (out / f"{name}.datasyms.toml").write_text(data, newline="\n")
    print(f"{dump.count('[[section]]')} sections, {dump.count('{ name = ')} functions; "
          f"wrote syms/{name}.syms.toml and syms/{name}.datasyms.toml")


if __name__ == "__main__":
    main()
