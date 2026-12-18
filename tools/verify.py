"""Read-only checks for the client, animation ABI and Windows release DLL."""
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
    profile = (SRC / "profile_768513.h").read_text(encoding="utf8")
    rvas = {k: int(v, 16) for k, v in re.findall(r"(DR_\w+)\s*=\s*(0x\w+)", profile)}
    pe = pefile.PE(str(path))
    base = pe.OPTIONAL_HEADER.ImageBase
    require(path.name.lower() == "dontstarve_steam_x64.exe", "wrong process")
    require(pe.FILE_HEADER.Machine == 0x8664 and pe.OPTIONAL_HEADER.Magic == 0x20B, "not PE64")
    for key, actual in [("TIMESTAMP", pe.FILE_HEADER.TimeDateStamp),
                        ("IMAGE_SIZE", pe.OPTIONAL_HEADER.SizeOfImage),
                        ("ENTRY_POINT", pe.OPTIONAL_HEADER.AddressOfEntryPoint)]:
        value = re.search(rf"#define DR_RENDER_{key} (0x[0-9a-f]+)", profile)[1]
        require(actual == int(value, 16), f"wrong {key} ({actual:#x})")

    def compare(name, rva, text):
        data = bytes(int(b.strip(), 0) for b in text.strip().rstrip(",").split(","))
        require(len(data) >= 16 and pe.get_data(rva, len(data)) == data, f"{name} at {rva:#x}")

    checks = re.findall(r'\{ "([^"]+)", (\w+), \{ ([^}]+) \} \}', profile)
    require(len(checks) == profile.count('{ "') and len(checks) >= 70, "incomplete signatures")
    for name, addr, text in checks:
        compare(name, int(addr, 16) if addr.startswith("0x") else rvas[addr], text)
    for key, sig in [("DR_CHILD_LOOP_RVA", "dr_child_loop"),
                     ("DR_PRIMARY_RELEASE_RVA", "dr_primary_release")]:
        data = re.search(rf"static const uint8_t {sig}\[\] = \{{([^}}]+)\}}", profile)
        compare(sig, rvas[key], data[1])
    vtable = rvas["DR_RB_VTABLE"] + 16
    require(pe.get_qword_at_rva(vtable) == base + rvas["DR_RB_RETIRE"], "renderbuffer vtable")
    entries = re.search(r"dr_animation_entries\[\] = \{(.*?)\n\};", profile, re.S)[1]
    starts = {e.struct.BeginAddress for e in pe.DIRECTORY_ENTRY_EXCEPTION}
    hooks = re.findall(r'\{ "([^"]+)", (\w+),', entries)
    require(len(hooks) == 5, "incomplete animation profile")
    for name, address in hooks:
        rva = int(address, 16) if address.startswith("0x") else rvas[address]
        require(rva in starts, f"{name} is not an x64 function entry")
    # The two shader handles, animation tick and draw counter are RIP-relative.
    for name, at, size in [("SHADER", 0x1706D0, 6), ("BLOOM_SHADER", 0x1706D8, 6),
                           ("TICK", 0x170C7A, 6), ("DRAWS", 0xDD4C1, 6)]:
        target = at + size + int.from_bytes(pe.get_data(at + size - 4, 4), "little", signed=True)
        require(target == rvas["DR_MESH_RVA_" + name], name)

    imports = {item.name for lib in pe.DIRECTORY_ENTRY_IMPORT if lib.dll.lower() == b"dbghelp.dll"
               for item in lib.imports}
    require(b"MiniDumpWriteDump" in imports and imports <= proxy_names(), "unhandled dbghelp import")
    # Private shaders resolve GLES entry points by name through the existing ANGLE module.
    gles = pefile.PE(str(path.with_name("libGLESv2.dll")))
    available = {entry.name for entry in gles.DIRECTORY_ENTRY_EXPORT.symbols}
    gl_names = set()
    for header in ("atlas.h", "fade.h"):
        text = (SRC / header).read_text(encoding="utf8")
        gl_names.update(("gl" + name).encode() for name in
                        re.findall(r"DR_(?:MESH_PROC|STENCIL_GL)\((\w+)\);", text))
    require(len(gl_names) == 62, f"unexpected number of GLES bindings: {len(gl_names)}")
    require(gl_names <= available, f"missing GLES exports: {gl_names - available}")
    setup = (ROOT / "setup.ps1").read_text(encoding="utf8")
    require(hashlib.sha256(path.read_bytes()).hexdigest() in setup.lower(), "installer hash")
    print(f"768513: {len(checks)+2} signatures, 5 entries, 1 vtable slot, 4 globals, {len(gl_names)} GLES exports OK")


def proxy_names():
    return set((ROOT / "tools/dbghelp_names.txt").read_bytes().splitlines())


def check_dll(path):
    pe = pefile.PE(str(path))
    require(pe.FILE_HEADER.Machine == 0x8664, "wrong DLL architecture")
    exports = {s.name for s in pe.DIRECTORY_ENTRY_EXPORT.symbols}
    require(exports == proxy_names(), "dbghelp exports")
    for lib in pe.DIRECTORY_ENTRY_IMPORT:
        name = lib.dll.lower()
        require(name.startswith(b"api-ms-win-crt-") or name in (b"kernel32.dll", b"msvcrt.dll", b"ucrtbase.dll"),
                f"unexpected runtime import {name!r}")
    print(f"DLL: {len(exports)} dbghelp exports, system dependencies only")


if __name__ == "__main__":
    check_game(Path(sys.argv[1]))
    if len(sys.argv) > 2:
        check_dll(Path(sys.argv[2]))
