"""Read-only checks for the Win64 game, ANGLE imports and release DLL."""
import hashlib
from pathlib import Path
import re
import sys

import pefile

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"


def require(ok, message):
    if not ok:
        raise SystemExit(f"FAIL: {message}")


def check_game(path):
    profile = (SRC / "sj_render_768513.h").read_text(encoding="utf8")
    render = (SRC / "render.inc").read_text(encoding="utf8")
    rvas = {k: int(v, 16) for k, v in re.findall(r"(SJ_\w+)\s*=\s*(0x\w+)", profile)}
    pe = pefile.PE(str(path))
    base = pe.OPTIONAL_HEADER.ImageBase
    require(path.name.lower() == "dontstarve_steam_x64.exe", "wrong process")
    require(pe.FILE_HEADER.Machine == 0x8664 and pe.OPTIONAL_HEADER.Magic == 0x20B, "not PE64")
    for key, actual in [("TIMESTAMP", pe.FILE_HEADER.TimeDateStamp),
                        ("IMAGE_SIZE", pe.OPTIONAL_HEADER.SizeOfImage),
                        ("ENTRY_POINT", pe.OPTIONAL_HEADER.AddressOfEntryPoint)]:
        value = re.search(rf"#define SJ_RENDER_{key} (0x[0-9a-f]+)", profile)[1]
        require(actual == int(value, 16), f"wrong {key} ({actual:#x})")

    def compare(name, rva, text):
        data = bytes(int(b.strip(), 0) for b in text.strip().rstrip(",").split(","))
        require(len(data) >= 16 and pe.get_data(rva, len(data)) == data, f"{name} at {rva:#x}")

    checks = re.findall(r'\{ "([^"]+)", (\w+), \{ ([^}]+) \} \}', profile)
    require(len(checks) == profile.count('{ "') and len(checks) >= 70, "incomplete signatures")
    for name, addr, text in checks:
        compare(name, int(addr, 16) if addr.startswith("0x") else rvas[addr], text)
    extra = re.findall(r"sj_opt_verify_bytes\((SJ_\w+), (\w+),", render)
    require(len(extra) == 8, "incomplete hook coverage")
    for key, sig in extra:
        data = re.search(rf"static const uint8_t {sig}\[\d*\] = \{{([^}}]+)\}}", profile + render)
        compare(sig, rvas[key], data[1])

    slots = re.findall(r"sj_opt_verify_vtable_slot\((SJ_\w+), (\d+), (SJ_\w+),", render)
    require(len(slots) == 6, "incomplete vtable coverage")
    for vt, slot, fn in slots:
        require(pe.get_qword_at_rva(rvas[vt] + int(slot) * 8) == base + rvas[fn], vt)
    # The two shader handles, animation tick and draw counter are RIP-relative.
    for name, at, size in [("SHADER", 0x1706D0, 6), ("BLOOM_SHADER", 0x1706D8, 6),
                           ("TICK", 0x170C7A, 6), ("DRAWS", 0xDD4C1, 6)]:
        target = at + size + int.from_bytes(pe.get_data(at + size - 4, 4), "little", signed=True)
        require(target == rvas["SJ_MESH_RVA_" + name], name)

    gles = pefile.PE(str(path.with_name("libGLESv2.dll")))
    names = {e.ordinal: e.name for e in gles.DIRECTORY_ENTRY_EXPORT.symbols}
    imported = {i.address - base: i.name or names.get(i.ordinal)
                for lib in pe.DIRECTORY_ENTRY_IMPORT if lib.dll.lower() == b"libglesv2.dll"
                for i in lib.imports}
    iat = [key for key in rvas if key.startswith("SJ_IAT_")]
    require(len(iat) == 9, "incomplete GL imports")
    for key in iat:
        require(imported.get(rvas[key]) == key[7:].encode(), key)
    setup = (ROOT / "setup.ps1").read_text(encoding="utf8")
    require(hashlib.sha256(path.read_bytes()).hexdigest() in setup.lower(), "installer hash")
    print(f"768513: {len(checks)+len(extra)} signatures, {len(slots)} vtable slots, 4 globals, 9 GL imports OK")


def check_dll(path):
    pe = pefile.PE(str(path))
    require(pe.FILE_HEADER.Machine == 0x8664, "wrong DLL architecture")
    exports = {s.name for s in pe.DIRECTORY_ENTRY_EXPORT.symbols}
    expected = set(re.findall(rb"^\s+(\w+) =", (SRC / "dbghelp.def").read_bytes(), re.M))
    require(exports == expected and len(exports) == 200, "dbghelp exports")
    for lib in pe.DIRECTORY_ENTRY_IMPORT:
        name = lib.dll.lower()
        require(name.startswith(b"api-ms-win-crt-") or name in (b"kernel32.dll", b"msvcrt.dll", b"ucrtbase.dll"),
                f"unexpected runtime import {name!r}")
    print("DLL: 200 dbghelp exports, system dependencies only")


if __name__ == "__main__":
    check_game(Path(sys.argv[1]))
    check_dll(Path(sys.argv[2]))
