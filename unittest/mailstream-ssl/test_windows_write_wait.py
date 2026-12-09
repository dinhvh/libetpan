#!/usr/bin/env python3
"""Compile the actual Windows TLS write functions against deterministic API mocks.

Extracting these private functions avoids needing Windows or either TLS library;
all TLS writes, event, timeout, and cancellation results are controlled by
windows_write_wait_mocks.c. No production logic is copied into the test.
"""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BACKENDS = ("gnutls", "openssl")


def main():
    mocks = Path(__file__).with_name("windows_write_wait_mocks.c").read_text()
    declarations, cases = mocks.split("/* INSERT_WRITE_FUNCTIONS */")
    with tempfile.TemporaryDirectory(prefix="libetpan-windows-wait-") as temporary:
        for backend in BACKENDS:
            source = (ROOT / "src/data-types" / f"mailstream_{backend}.c").read_text()
            start = source.index("static int wait_write(mailstream_low * s)\n{")
            end = source.index("/* mailstream */", start)
            test_source = Path(temporary) / f"{backend}.c"
            executable = Path(temporary) / backend
            test_source.write_text(declarations + source[start:end] + cases)
            subprocess.run(shlex.split(os.environ.get("CC", "cc")) + [
                "-DTEST_" + backend.upper(), "-std=c99", "-Wall", "-Wextra", "-Werror", str(test_source),
                "-o", str(executable),
            ], check=True)
            subprocess.run([str(executable)], check=True)
            print(f"{backend}: Windows write readiness tests passed", flush=True)


if __name__ == "__main__":
    main()
