"""Baut die Installations- und Updateabbilder für den Vitoligno-Adapter."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
env = os.environ.copy()
core = Path(env.get("PLATFORMIO_CORE_DIR", Path.home() / ".cache/vitoligno/pio-core")).expanduser().absolute()
env["PLATFORMIO_CORE_DIR"] = str(core)


def main():
    # ESP-IDF und die Werkzeuge verwenden Pfade ohne Leerzeichen.
    with tempfile.TemporaryDirectory(prefix="vitoligno-build-", dir="/tmp") as name:
        work = Path(name)
        for f in ("platformio.ini", "partitions.csv", "sdkconfig.defaults", "CMakeLists.txt"):
            shutil.copy2(ROOT / f, work / f)
        shutil.copytree(ROOT / "src", work / "src")
        subprocess.run([sys.executable, "-m", "platformio", "run", "-d", str(work)], env=env, check=True)
        binaries = work / ".pio/build/vitoligno"
        subprocess.run([sys.executable, str(core / "packages/tool-esptoolpy/esptool.py"),
                        "--chip", "esp32", "merge_bin", "-o", str(work / "full.bin"),
                        "--flash_size", "4MB", "--flash_mode", "dio", "--flash_freq", "40m",
                        "0x1000", "bootloader.bin", "0x8000", "partitions.bin",
                        "0x10000", "firmware.bin"], cwd=binaries, env=env, check=True)
        if (work / "full.bin").stat().st_size > 0x190000:
            raise ValueError("Firmware überlappt die separate Netzkonfiguration.")
        dest = ROOT / "firmware"
        dest.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix=".release-", dir=dest) as stage_name:
            stage = Path(stage_name)
            images = {"vitoligno150s.bin": work / "full.bin",
                      "vitoligno150s-app.bin": binaries / "firmware.bin"}
            sums = []
            for filename, image in images.items():
                target = stage / filename
                shutil.copyfile(image, target)
                sums.append(f"{hashlib.sha256(target.read_bytes()).hexdigest()}  {filename}\n")
            (stage / "SHA256SUMS").write_text("".join(sums), encoding="ascii")
            for filename in [*images, "SHA256SUMS"]:
                os.replace(stage / filename, dest / filename)
                print(dest / filename)


if __name__ == "__main__":
    main()
