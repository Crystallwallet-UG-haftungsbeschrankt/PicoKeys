# SPDX-License-Identifier: AGPL-3.0-only
"""PicoKeys 2 development branch. Build only. No programmer or USB device access."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile
import urllib.request

HERE = Path(__file__).resolve().parent
SRC = HERE / "v2"
ROOT = HERE.parent
OUT = ROOT / "out" / "v2-dev.1"
CACHE = ROOT / ".deps"
SDK_TOOLS = "https://github.com/raspberrypi/pico-sdk-tools/releases/download/v2.3.1-0/"
PICO = ("pico-sdk", "raspberrypi/pico-sdk", "079c6f39023649b154152db30f1d781e884879bc", "2.3.1")
USB = ("pico-sdk/lib/tinyusb", "hathach/tinyusb", "86ad6e56c1700e85f1c5678607a762cfe3aa2f47", None)
MBED = ("mbedtls-shallow", "Mbed-TLS/mbedtls", "82e69999f91126589a28b70dd75b69fbcabe2711", "v3.6.8")


def run(*args, cwd=ROOT, capture=False, env=None):
    return subprocess.run(args, cwd=cwd, check=True, stdout=subprocess.PIPE if capture else None,
                          env=env).stdout


def git(*args, **kwargs):
    return run("git", "-c", "core.autocrlf=false", *args, **kwargs)


def sources(spec, dest):
    directory, repo, commit, tag = spec
    bundle = HERE / "sources" / (commit + ".zip")
    if bundle.is_file():
        manifest = (HERE / "sources.sha256").read_text(encoding="ascii")
        expected = {name: digest for digest, name in (line.split() for line in manifest.splitlines())}
        if hashlib.sha256(bundle.read_bytes()).hexdigest() != expected[bundle.name]:
            raise ValueError(f"Checksum mismatch: {bundle.name}")
        print(f"Verified bundled source {repo} at {commit}")
        with zipfile.ZipFile(bundle) as z:
            z.extractall(dest)
        return
    cache = CACHE / directory
    if not (cache / ".git").exists():
        cache.mkdir(parents=True, exist_ok=True)
        git("init", "--quiet", cwd=cache)
    if subprocess.run(["git", "cat-file", "-e", commit + "^{commit}"], cwd=cache,
                      stderr=subprocess.DEVNULL).returncode:
        git("fetch", "--depth=1", "--no-tags", f"https://github.com/{repo}.git", tag or commit, cwd=cache)
    dest.mkdir(parents=True, exist_ok=True)
    archive = dest.with_suffix(".zip")
    git("archive", "--format=zip", "-o", archive, commit, cwd=cache)
    with zipfile.ZipFile(archive) as z:
        z.extractall(dest)
    archive.unlink()


def tools(folder, name, sha, dest):
    archive = CACHE / (folder + ".zip")
    if not archive.exists():
        urllib.request.urlretrieve(SDK_TOOLS + name + "-2.3.1-x64-win.zip", archive)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != sha:
        raise ValueError(f"Checksum mismatch: {archive.name}")
    with zipfile.ZipFile(archive) as z:
        z.extractall(dest)


def cross(work):
    for tool in ("git", "ninja", "cmake", "arm-none-eabi-gcc", "arm-none-eabi-g++", "arm-none-eabi-nm"):
        if not shutil.which(tool):
            raise SystemExit(f"Missing tool on PATH: {tool}")
    sdk, build = work / "p", work / "b"
    sources(PICO, sdk)
    sources(USB, sdk / "lib/tinyusb")
    tools("picotool", "picotool", "68730be0813f8f35be2cca147cf7f1572662d5dcf0f5ba468e02a6dd9e85db2b", work)
    tools("sdk-tools", "pico-sdk-tools", "c5d18dae371eb088da61a038ccf56a23fbd19171a319461efebeae1646c06ade", work)
    os.environ["CMAKE_POLICY_VERSION_MINIMUM"] = "3.5"
    os.environ.setdefault("SOURCE_DATE_EPOCH", "1798502400")
    run("cmake", "-S", SRC, "-B", build, "-G", "Ninja", f"-DPICO_SDK_PATH={sdk.as_posix()}",
        f"-DPICO_TINYUSB_PATH={sdk.as_posix()}/lib/tinyusb", f"-DPK_PREFIX={work.as_posix()}",
        f"-DPK_MBEDTLS_PATH={work.as_posix()}/m", "-DPICO_BOARD=pico2", "-DCMAKE_BUILD_TYPE=Release",
        f"-Dpioasm_DIR={work.as_posix()}/pioasm", f"-Dpicotool_DIR={work.as_posix()}/picotool")
    run("cmake", "--build", build, "--parallel", "8")
    commands = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
    compiled = [Path(c["file"]).resolve() for c in commands]
    for f in compiled:
        if not any(f.is_relative_to(p) for p in (SRC, sdk, work / "m", build, work / "pioasm")):
            raise RuntimeError(f"Unexpected source outside the pinned tree: {f}")
        if f.is_relative_to(SRC / "tests"):
            raise RuntimeError("Host test code in board build")
    names = {line.split()[-1]: int(line.split()[0],16) for line in
             run("arm-none-eabi-nm", "--defined-only", build / "picokeys2.elf", capture=True).decode().splitlines()
             if len(line.split()) >= 3}
    for fn in ("pk_ctap", "pk_hid_receive", "pk_presence", "pk_pin_auth", "vault_unlock", "pk_random"):
        if fn not in names:
            raise RuntimeError(f"Missing required symbol: {fn}")
    if not 0x20000000 <= names["sample_bootsel"] < 0x20082000:
        raise RuntimeError("BOOTSEL code is not in SRAM")
    if not names["__StackLimit"] <= names["__StackBottom"] < names["__StackTop"] <= 0x20082000:
        raise RuntimeError("Invalid memory layout")
    if names["__StackTop"] - names["__StackBottom"] < 32768:
        raise RuntimeError("Stack reserve too small")
    data = (build / "picokeys2.bin").read_bytes()
    if any(s.encode() in data for s in (str(ROOT), ROOT.as_posix(), work.name)):
        raise RuntimeError("A local filesystem path leaked into the image")
    if len(data) >= 4 * 1024**2 - 65536:
        raise RuntimeError("Code overlaps storage")
    for marker in (bytes.fromhex("06 d0 f1 09 01 a1 01"), bytes.fromhex("06 42 ff 09 01 a1 01")):
        if marker not in data:
            raise RuntimeError("Missing HID descriptor")
    image = build / "picokeys2.uf2"
    run(work / "picotool/picotool.exe", "info", "-a", image)
    run("arm-none-eabi-size", build / "picokeys2.elf")
    OUT.mkdir(exist_ok=True, parents=True)
    shutil.copyfile(image, OUT / "PicoKeys-2-dev.uf2")
    print("PicoKeys-2-dev.uf2 SHA256", hashlib.sha256(image.read_bytes()).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", action="store_true", help="Run the native simulator and protocol checks")
    args = parser.parse_args()
    CACHE.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT, prefix=".build-") as directory:
        work = Path(directory)
        sources(MBED, work / "m")
        if args.host:
            import sys
            run(sys.executable, SRC / "tests" / "run.py", work)
        else:
            cross(work)


if __name__ == "__main__":
    main()
