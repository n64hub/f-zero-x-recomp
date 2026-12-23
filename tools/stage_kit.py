"""Stages in build/ek/ what tools/recompile.sh's one N64Recomp run reads when the 64DD Expansion Kit is recompiled
beside the USA game (its disk at roms/fzerox-expansion.us.ndd):

- fzerox-expansion.us.z64dd: the flat image of the disk's code and data, made by the decomp's own
  tools/extract_baserom.py (it reads the code and data blocks off the disk by LBA, one after the other; the English
  disk's are laid out as the Japanese one's it is written for) and checked by its hash. No cartridge's code is
  recompiled for the Kit: once the cartridge has read the Kit's code off the disk, the Kit runs only its own (its
  entry, main and overlays), though it reads the cartridge's data.
- image.z64: the image the run reads, the USA ROM with the flat image's code at KIT_ROM_BASE (tools/gen_syms.py, which
  writes the Kit's symbols there). N64Recomp reads a function's words at its section's ROM offset, and one image holds
  both; past the Kit's last code section nothing is copied.
- syms.toml: the two games' symbols, the USA game's first, so the patches' references to its sections
  (patches.toml's func_reference_syms_file) keep their indices.
- us+ek.toml: us.toml with its paths here and ek.toml's stubs, ignored, renamed, instruction patches and hooks added
  to its own. ek.toml's [[patches.data]], which N64Recomp doesn't have, become instruction patches: the words from
  `first` to `last` are data in the middle of a function, which the code never runs but N64Recomp would refuse, so
  each is made a nop.
- patches.toml: the root's patches.toml for a build with the Kit (CMakeLists.txt), whose patches/ek/ name the Kit's
  functions and data: its paths from here, syms.toml and us+ek.toml for the USA game's own, and the Kit's data symbols
  beside the USA game's.

A file whose contents come out the same is left as it is. Prints the config's path.

Usage: py -3 tools/stage_kit.py [--flat-image]   (with it, only the flat image: tools/gen_syms.sh's)
"""
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build/ek"
USA_ROM = ROOT / "roms/fzerox.us.z64"
DISK = ROOT / "roms/fzerox-expansion.us.ndd"
KIT_ROM_BASE = 0x10000000
# Of the flat image of the English disk (disk ID EFZE).
FLAT_IMAGE_SHA1 = "22a3f1b7ac354921631fab4328e3301d7ee49d53"
# The name extract_baserom.py gives its output for the one disk it knows.
EXTRACTED_NAME = "baserom.jp.ek.z64dd"
PATCH_TABLES = ("stubs", "ignored", "renamed", "instruction", "hook")


def write(path, data):
    """Writes data to path unless it holds it already, so its time says when it last changed."""
    if path.exists() and path.stat().st_size == len(data) and path.read_bytes() == data:
        return
    path.write_bytes(data)


def flat_image():
    """The flat image, made again when the disk is newer."""
    image = OUT / "fzerox-expansion.us.z64dd"
    if not image.exists() or image.stat().st_mtime < DISK.stat().st_mtime:
        # Not isolated: the script imports leo64dd_python from beside it (the decomp's submodule).
        run = subprocess.run([sys.executable, str(ROOT / "lib/fzerox/tools/extract_baserom.py"), "--file", str(DISK),
                              "--version", "jp", "--revision", "ek"], cwd=OUT, capture_output=True, text=True)
        if run.returncode != 0:
            sys.exit(f"extract_baserom.py: {(run.stdout + run.stderr)[-2000:]}\n"
                     "(it needs NumPy, and lib/fzerox/tools/leo64dd_python, from `git submodule update --init --recursive`)")
        (OUT / EXTRACTED_NAME).replace(image)
    data = image.read_bytes()
    if hashlib.sha1(data).hexdigest() != FLAT_IMAGE_SHA1:
        image.unlink()
        sys.exit(f"{DISK.relative_to(ROOT)} isn't the F-Zero X Expansion Kit disk in English as an .ndd")
    return data


def code_end(syms):
    """The end of the Kit's last section, as an offset in the flat image."""
    ends = [int(rom, 16) + int(size, 16) for rom, size in
            re.findall(r"^rom = (0x[0-9A-F]+)\nvram = 0x[0-9A-F]+\nsize = (0x[0-9A-F]+)", syms, re.M)]
    if not ends or min(ends) < KIT_ROM_BASE:
        sys.exit("syms/fzerox.ek.syms.toml has no sections at the Kit's place (tools/gen_syms.py)")
    return max(ends) - KIT_ROM_BASE


DATA = re.compile(r'^\[\[patches\.data\]\]\nfunc = "(.*)"\nfirst = (0x[0-9A-F]+)\nlast = (0x[0-9A-F]+)\n', re.M)


def nops(m):
    """A [[patches.data]] as the instruction patches it stands for."""
    func, first, last = m.group(1), int(m.group(2), 16), int(m.group(3), 16)
    return "\n".join(f'[[patches.instruction]]\nfunc = "{func}"\nvram = 0x{vram:08X}\nvalue = 0\n'
                     for vram in range(first, last + 4, 4))


def splice(config, kit):
    """us.toml's text with ek.toml's [patches] stubs, ignored and renamed added to its lists and ek.toml's instruction
    patches and hooks after its own, as text: the comments stay where they were, and no TOML library is needed (tomllib
    is Python 3.11's, and the Linux release builds in Ubuntu 22.04's 3.10)."""
    body = re.sub(r"^#.*\n", "", kit, flags=re.M)
    lists = re.compile(r"^(stubs|ignored|renamed) = \[\n(.*?)^\]\n", re.M | re.S)
    hooks = body.find("[[patches.")
    rest = lists.sub("", body[:hooks] if hooks >= 0 else body).replace("[patches]\n", "")
    if rest.strip():
        sys.exit(f"ek.toml: only [patches] stubs, ignored, renamed and [[patches.…]] are read, not\n{rest.strip()}")
    for m in lists.finditer(kit):
        key, items = m.group(1), m.group(2)
        config, found = re.subn(rf"^{key} = \[\n.*?^\]", lambda u: u.group(0)[:-1] + items + "]", config, count=1,
                                flags=re.M | re.S)
        if not found:
            config = re.sub(r"^\[patches\]\n", lambda u: f"{u.group(0)}{key} = [\n{items}]\n", config, count=1,
                            flags=re.M)
    if hooks >= 0:
        config = config.rstrip("\n") + "\n\n" + DATA.sub(nops, kit[kit.find("[[patches."):])
    return config


def check(config):
    """With Python 3.11's tomllib, that the combined config is us.toml's lists and hooks then ek.toml's."""
    try:
        import tomllib
    except ImportError:
        return
    combined = tomllib.loads(config)["patches"]
    usa, ek = (tomllib.loads((ROOT / name).read_text()).get("patches", {}) for name in ("us.toml", "ek.toml"))
    for d in ek.pop("data", []):
        ek.setdefault("instruction", []).extend(
            {"func": d["func"], "vram": vram, "value": 0} for vram in range(d["first"], d["last"] + 4, 4))
    if set(combined) - set(PATCH_TABLES) - set(usa):
        sys.exit(f"ek.toml: a [[patches.…]] table that isn't one of {', '.join(PATCH_TABLES)} or data, or a data whose "
                 "lines aren't func, first, last")
    for key in PATCH_TABLES:
        order = (lambda ps: sorted(ps, key=lambda p: p["vram"])) if key == "instruction" else list
        if order(combined.get(key, [])) != order(usa.get(key, []) + ek.get(key, [])):
            sys.exit(f"the combined config's {key} isn't us.toml's and ek.toml's")


def patches_config():
    """patches.toml's text with its paths made to work from build/ek/, and the two games' symbols and hooks."""
    config = (ROOT / "patches.toml").read_text()
    root = ROOT.as_posix()
    values = {"elf_path": f"{root}/patches/patches.elf", "output_func_path": f"{root}/RecompiledPatches",
              "output_binary_path": f"{root}/patches/patches.bin", "func_reference_syms_file": "syms.toml",
              "data_reference_syms_files": [f"{root}/syms/fzerox.us.datasyms.toml",
                                            f"{root}/syms/fzerox.ek.datasyms.toml"],
              "hook_configs": ["us+ek.toml"]}
    for key, value in values.items():
        config, found = re.subn(rf"^{key} = .*$", lambda m: f"{key} = {json.dumps(value)}", config, count=1, flags=re.M)
        if not found:
            sys.exit(f"patches.toml: no {key}")
    return ("# Written by tools/stage_kit.py from patches.toml: the patches of the USA game and the Expansion Kit.\n"
            + config)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    if sys.argv[1:] == ["--flat-image"]:
        flat_image()
        return
    kit_syms = (ROOT / "syms/fzerox.ek.syms.toml").read_text()
    flat = flat_image()

    usa = USA_ROM.read_bytes()
    if len(usa) > KIT_ROM_BASE:
        sys.exit(f"{USA_ROM.relative_to(ROOT)} is larger than any cartridge")
    end = code_end(kit_syms)
    write(OUT / "image.z64", usa + bytes(KIT_ROM_BASE - len(usa)) + flat[:end])

    usa_syms = (ROOT / "syms/fzerox.us.syms.toml").read_text()
    write(OUT / "syms.toml", (usa_syms.rstrip("\n") + "\n\n" + kit_syms.split("\n", 1)[1]).encode())

    config = (ROOT / "us.toml").read_text()
    paths = {"symbols_file_path": "syms.toml", "rom_file_path": "image.z64",
             "output_func_path": (ROOT / "RecompiledFuncs").as_posix()}
    for key, value in paths.items():
        config, found = re.subn(rf'^{key} = ".*"$', f"{key} = {json.dumps(value)}", config, count=1, flags=re.M)
        if not found:
            sys.exit(f"us.toml: no {key}")
    kit = (ROOT / "ek.toml").read_text()
    config = splice(config, kit)
    check(config)
    config = ("# Written by tools/stage_kit.py from us.toml and ek.toml: the USA game and the Expansion Kit in one run.\n"
              + config)
    write(OUT / "us+ek.toml", config.encode())
    write(OUT / "patches.toml", patches_config().encode())
    print((OUT / "us+ek.toml").relative_to(ROOT).as_posix())


if __name__ == "__main__":
    main()
