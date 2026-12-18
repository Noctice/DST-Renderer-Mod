"""Exercise the release launchers on an isolated Windows copy of the client."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile


def main(archive, game):
    os.environ["STARVEJIT_REPORTS"] = "0"
    expected = archive.with_suffix(".zip.sha256").read_text().split()[0]
    assert hashlib.sha256(archive.read_bytes()).hexdigest() == expected
    with tempfile.TemporaryDirectory(prefix="DST [测试] ! ") as temp:
        root = Path(temp).resolve() / "Don't Starve Together"
        package = root / "mods" / "Renderer (test)"
        target = root / "bin64" / "dbghelp.dll"
        client = target.with_name("dontstarve_steam_x64.exe")
        client.parent.mkdir(parents=True)
        with zipfile.ZipFile(archive) as z:
            z.extractall(package)
        dll = (package / "dbghelp.dll").read_bytes()
        client.write_bytes(b"unsupported client")
        # Check which copy would be modified before running the launchers.
        status = subprocess.check_output(
            ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command",
             "[Console]::OutputEncoding=[Text.Encoding]::UTF8; & $env:DST_TEST_SETUP Status -AutoDetect"],
            env=dict(os.environ, DST_TEST_SETUP=str(package / "setup.ps1")),
        ).decode("utf-8-sig")
        assert str(target).casefold() in status.casefold(), status

        def launch(action, success=True):
            batch = package / (action + ".bat")
            data = batch.read_bytes()
            assert data.isascii() and data.splitlines(keepends=True)
            assert all(line.endswith(b"\r\n") for line in data.splitlines(keepends=True))
            result = subprocess.run(["cmd.exe", "/d", "/c", batch.name], cwd=package,
                                    input=b"\r\n", capture_output=True, timeout=30)
            assert (result.returncode == 0) == success, (result.stdout, result.stderr)

        launch("install", False)
        assert not target.exists()
        shutil.copyfile(game / "bin64" / client.name, client)
        target.write_bytes(b"foreign DLL")
        launch("install", False)
        launch("uninstall", False)
        assert target.read_bytes() == b"foreign DLL"
        target.unlink()
        launch("install")
        launch("install")
        assert target.read_bytes() == dll
        launch("uninstall")
        launch("uninstall")
        assert not target.exists()
    print("ZIP launchers passed")


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]))
