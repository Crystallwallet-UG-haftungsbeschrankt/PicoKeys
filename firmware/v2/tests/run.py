# SPDX-License-Identifier: AGPL-3.0-only
"""Build native test binaries from the same C sources as the RP2350 firmware."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shutil
import subprocess
import sys

TEST = Path(__file__).resolve().parent
SRC = TEST.parent
ROOT = SRC.parents[1]
WORK = Path(sys.argv[1]).resolve()
MBED = WORK / "m"
ZIG = os.getenv("PK_ZIG") or shutil.which("zig")
if not ZIG:
    local = ROOT / ".tools/pk2/ziglang/zig.exe"
    if local.is_file():
        ZIG = str(local)
    else:
        import ziglang
        ZIG = str(Path(ziglang.__file__).parent / ("zig.exe" if os.name == "nt" else "zig"))
FLAGS = ["cc", "-O2", "-std=c11", "-I"+str(SRC), "-I"+str(MBED/"include"),
         '-DMBEDTLS_CONFIG_FILE="pk_mbedtls.h"']
WARN = ["-Wall", "-Wextra", "-Werror", "-UNDEBUG"]


def run(*cmd):
    subprocess.run(cmd, check=True, cwd=WORK)


def compile_crypto(name):
    obj = WORK / (name + ".o")
    run(ZIG, *FLAGS, "-c", MBED / "library" / name, "-o", obj)
    return obj


def binary(name, *modules, crypto=False, simulator=False):
    exe = WORK / (name + (".exe" if os.name == "nt" else ""))
    args = [TEST / (name + ".c"), *(SRC / (m+".c") for m in modules)]
    if crypto:
        args.append(WORK / "crypto.a")
    if simulator and os.name == "nt":
        args.append("-lbcrypt")
    run(ZIG, *FLAGS, *WARN, *args, "-o", exe)
    if simulator:
        run(sys.executable, TEST / "interop.py", exe)
    else:
        run(exe)
    print("PASS", name, flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Tests require Python assertions")
    with ThreadPoolExecutor(5) as pool:
        objects = list(pool.map(compile_crypto, (SRC/"crypto_sources.txt").read_text().split()))
    run(ZIG, "ar", "rcs", WORK/"crypto.a", *objects)
    binary("cbor_test", "cbor")
    binary("hid_test", "hid")
    binary("ctap_test", "ctap", "cbor")
    binary("vault_test", "vault", "crypto", crypto=True)
    binary("simulator", "cbor", "crypto", "vault", "pin", "ctap", "hid", crypto=True, simulator=True)
