"""Stages in build/ek/ what tools/recompile.sh's one N64Recomp run reads when the 64DD Expansion Kit is recompiled
beside the USA game (roms/fzerox.jp.z64 and roms/fzerox-expansion.jp.ndd both there):

- baserom.jp.ek.z64dd: the flat image of the disk's code and data, the decomp's own tools/extract_baserom.py's (it
  reads the code and data blocks off the disk by LBA, one after the other), checked against the decomp's
  yamls/jp/ek/header.yaml. The Japanese cartridge's code isn't recompiled: once the cartridge has read the Kit's code
  off the disk, the Kit runs only its own (its entry, main and overlays), though it reads the cartridge's data.
- image.z64: the image the run reads, the USA ROM with the flat image's code at KIT_ROM_BASE (tools/gen_syms.py, which
  writes the Kit's symbols there). N64Recomp reads a function's words at its section's ROM offset, and one image holds
  both; past the Kit's last code section nothing is copied.
- syms.toml: the two games' symbols, the USA game's first, so the patches' references to its sections
  (patches.toml's func_reference_syms_file) keep their indices.
- us+ek.toml: us.toml with its paths here and ek.toml's stubs, ignored, renamed and hooks added to its own.

A file whose contents come out the same is left as it is. Prints the config's path.

Usage: py -3 tools/stage_kit.py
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
DISK = ROOT / "roms/fzerox-expansion.jp.ndd"
KIT_ROM_BASE = 0x10000000
# yamls/jp/ek/header.yaml's.
FLAT_IMAGE_SHA1 = "03209263d2ee7d621353431f3f8512ab8c1c0150"


def write(path, data):
    """Writes data to path unless it holds it already, so its time says when it last changed."""
    if path.exists() and path.stat().st_size == len(data) and path.read_bytes() == data:
        return
    path.write_bytes(data)


def flat_image():
    """The flat image, made again when the disk is newer."""
    image = OUT / "baserom.jp.ek.z64dd"
    if not image.exists() or image.stat().st_mtime < DISK.stat().st_mtime:
        # Not isolated: the script imports leo64dd_python from beside it (the decomp's submodule).
        run = subprocess.run([sys.executable, str(ROOT / "lib/fzerox/tools/extract_baserom.py"), "--file", str(DISK),
                              "--version", "jp", "--revision", "ek"], cwd=OUT, capture_output=True, text=True)
        if run.returncode != 0:
            sys.exit(f"extract_baserom.py: {(run.stdout + run.stderr)[-2000:]}\n"
                     "(lib/fzerox/tools/leo64dd_python comes with `git submodule update --init --recursive`)")
    data = image.read_bytes()
    if hashlib.sha1(data).hexdigest() != FLAT_IMAGE_SHA1:
        image.unlink()
        sys.exit(f"{DISK.relative_to(ROOT)} isn't the F-Zero X Expansion Kit (Japan) disk as an .ndd")
    return data


def code_end(syms):
    """The end of the Kit's last section, as an offset in the flat image."""
    ends = [int(rom, 16) + int(size, 16) for rom, size in
            re.findall(r"^rom = (0x[0-9A-F]+)\nvram = 0x[0-9A-F]+\nsize = (0x[0-9A-F]+)", syms, re.M)]
    if not ends or min(ends) < KIT_ROM_BASE:
        sys.exit("syms/fzerox.ek.syms.toml has no sections at the Kit's place (tools/gen_syms.py)")
    return max(ends) - KIT_ROM_BASE


def splice(config, kit):
    """us.toml's text with ek.toml's [patches] stubs, ignored and renamed added to its lists and ek.toml's hooks after
    its own, as text: the comments stay where they were, and no TOML library is needed (tomllib is Python 3.11's, and
    the Linux release builds in Ubuntu 22.04's 3.10)."""
    body = re.sub(r"^#.*\n", "", kit, flags=re.M)
    lists = re.compile(r"^(stubs|ignored|renamed) = \[\n(.*?)^\]\n", re.M | re.S)
    hooks = body.find("[[patches.hook]]")
    rest = lists.sub("", body[:hooks] if hooks >= 0 else body).replace("[patches]\n", "")
    if rest.strip():
        sys.exit(f"ek.toml: only [patches] stubs, ignored, renamed and [[patches.hook]] are read, not\n{rest.strip()}")
    for m in lists.finditer(kit):
        key, items = m.group(1), m.group(2)
        config, found = re.subn(rf"^{key} = \[\n.*?^\]", lambda u: u.group(0)[:-1] + items + "]", config, count=1,
                                flags=re.M | re.S)
        if not found:
            config = re.sub(r"^\[patches\]\n", lambda u: f"{u.group(0)}{key} = [\n{items}]\n", config, count=1,
                            flags=re.M)
    if hooks >= 0:
        config = config.rstrip("\n") + "\n\n" + kit[kit.find("[[patches.hook]]"):]
    return config


def check(config):
    """With Python 3.11's tomllib, that the combined config is us.toml's lists and hooks then ek.toml's."""
    try:
        import tomllib
    except ImportError:
        return
    combined = tomllib.loads(config)["patches"]
    usa, ek = (tomllib.loads((ROOT / name).read_text()).get("patches", {}) for name in ("us.toml", "ek.toml"))
    for key in ("stubs", "ignored", "renamed", "hook"):
        if combined.get(key, []) != usa.get(key, []) + ek.get(key, []):
            sys.exit(f"the combined config's {key} isn't us.toml's and ek.toml's")


def main():
    OUT.mkdir(parents=True, exist_ok=True)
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
    print((OUT / "us+ek.toml").relative_to(ROOT).as_posix())


if __name__ == "__main__":
    main()
