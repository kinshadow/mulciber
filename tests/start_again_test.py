"""Starts the app again while it runs, as Windows and Linux do for each double click on a file."""

import os
import pathlib
import subprocess
import sys
import tempfile
import time

APP = sys.argv[1]
DATA = pathlib.Path(__file__).resolve().parent / "data"
WAIT = 60


def main():
    with tempfile.TemporaryDirectory() as folder:
        # Its own profile makes it another app than one that the developer has open.
        command = [APP, "--profile", str(pathlib.Path(folder) / "profile.xml")]
        environment = dict(os.environ, QT_FORCE_STDERR_LOGGING="1")
        log = pathlib.Path(folder) / "log.txt"
        with open(log, "wb") as output:
            first = subprocess.Popen([*command, str(DATA / "box.stl")], stderr=output,
                                     env=environment)

            def wait_for_files(count):
                end = time.monotonic() + WAIT
                while log.read_text(encoding="utf-8", errors="replace").count("read a") < count:
                    if first.poll() is not None or time.monotonic() > end:
                        sys.exit(f"file {count} wasn't read:\n{log.read_text(errors='replace')}")
                    time.sleep(0.05)

            def start_again(file):
                again = subprocess.run([*command, str(DATA / file)], stderr=subprocess.PIPE,
                                       env=environment, timeout=WAIT, check=False)
                if again.returncode != 0 or b"read a" in again.stderr:
                    sys.exit(f"{file} was opened by a second app: {again.stderr}")

            try:
                wait_for_files(1)
                start_again("box.stl")
                start_again("two_plates.3mf")
                start_again("two_plates.3mf")
                wait_for_files(2)
                time.sleep(1)
                count = log.read_text(encoding="utf-8", errors="replace").count("read a")
                if count != 2:
                    sys.exit(f"{count} files were read, not 2")
            finally:
                first.kill()
                first.wait()


main()
