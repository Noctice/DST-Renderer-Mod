"""Generate name-only Win64 dbghelp exports. No third-party DLL is packaged."""
from pathlib import Path
import re
import sys

MANIFEST = Path(__file__).with_name("dbghelp_names.txt")


def refresh(system_dll):
    import pefile
    image = pefile.PE(str(system_dll), fast_load=True)
    if image.FILE_HEADER.Machine != 0x8664:
        raise ValueError("Expected x64 dbghelp.dll")
    image.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"]])
    names = {entry.name.decode("ascii") for entry in image.DIRECTORY_ENTRY_EXPORT.symbols
             if entry.name}
    if "MiniDumpWriteDump" not in names:
        raise ValueError("Missing DST's MiniDumpWriteDump import")
    # Additional compatibility names from older systems and Wine.
    names.update(("SymSetSymWithAddr64", "SymGetLineFromAddrW", "wine_get_module_information"))
    MANIFEST.write_text("\n".join(sorted(names)) + "\n", encoding="ascii")


def generate(output):
    names = MANIFEST.read_text(encoding="ascii").splitlines()
    if len(set(names)) != len(names) or any(not re.fullmatch(r"\w+", n) for n in names):
        raise ValueError("Invalid dbghelp name list")
    exports = ["LIBRARY dbghelp.dll", "EXPORTS"]
    asm = ['.section .rdata,"dr"']
    for i, name in enumerate(names):
        exports.append(f"  {name}=dr_export_{i}")
        asm.append(f'.Lname_{i}: .asciz "{name}"')
    asm.append(".text")
    for i in range(len(names)):
        asm.extend([f".globl dr_export_{i}", f"dr_export_{i}:",
                    f"    leaq .Lname_{i}(%rip), %r10", "    jmp dr_forward"])
    (output / "exports.def").write_text("\n".join(exports) + "\n", encoding="ascii")
    (output / "exports.S").write_text("\n".join(asm) + "\n", encoding="ascii")


if __name__ == "__main__":
    refresh(Path(sys.argv[1]))
