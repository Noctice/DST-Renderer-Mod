"""Build and test the standalone Windows DLL with Zig or MinGW-w64."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
DLL = BUILD / "dbghelp.dll"


def compiler(path):
    if not path:
        path = shutil.which("zig") or shutil.which("x86_64-w64-mingw32-gcc")
    if not path:
        raise SystemExit("Specify --cc with the path to zig.exe or x86_64-w64-mingw32-gcc.")
    if Path(path).stem.lower() == "zig":
        return [path, "cc", "-target", "x86_64-windows-gnu"]
    return [path, "-static-libgcc"]


def package():
    out = ROOT / "dist"
    out.mkdir(exist_ok=True)
    archive = out / "DST-Renderer-Mod-768513-win64.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
        for path in (DLL, ROOT / "setup.ps1", ROOT / "install.bat", ROOT / "uninstall.bat",
                     ROOT / "README.md", ROOT / "LICENSE"):
            z.write(path, path.name)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    archive.with_suffix(".zip.sha256").write_text(f"{digest}  {archive.name}\n", encoding="ascii")
    print(archive, digest)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", help="Zig or MinGW-w64 compiler path")
    parser.add_argument("--test", action="store_true", help="run native Win64 unit tests")
    parser.add_argument("--client", type=Path, help="verify against this Win64 game executable (requires pefile)")
    parser.add_argument("--package", action="store_true", help="produce zip and SHA-256 after verification")
    args = parser.parse_args()
    if args.package and not args.client:
        parser.error("--package requires --client")
    os.environ["STARVEJIT_REPORTS"] = "0"
    BUILD.mkdir(exist_ok=True)
    cc = compiler(args.cc) + ["-O2", "-Wall", "-Wextra", "-static", "-s"]
    subprocess.run(cc + ["-shared", "src/dst_renderer.c", "src/dbghelp_proxy.S",
                         "src/dbghelp.def", "-o", DLL], cwd=ROOT, check=True)
    print(DLL, flush=True)
    if args.test or args.package:
        test = BUILD / "test_renderer.exe"
        subprocess.run(cc + ["tests/test_renderer.c", "-o", test], cwd=ROOT, check=True)
        subprocess.run([test], check=True)
    if args.client:
        subprocess.run([sys.executable, ROOT / "tools/verify.py", args.client, DLL], check=True)
    if args.package:
        package()


if __name__ == "__main__":
    main()
