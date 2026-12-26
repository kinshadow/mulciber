#!/usr/bin/env python3
"""Installs, updates and uninstalls Mulciber without questions, and checks what each step leaves.

    python check_installer.py <installer.exe> <folder of the unpacked .zip>

Only for a computer that may be changed, such as in the workflow: it ends with Mulciber's settings of
this user deleted. With --wine, the programs run in Wine, whose C: drive is the folder given.
"""

import argparse
import pathlib
import subprocess
import sys
import time

APP_ID = "io.github.kinshadow.mulciber"
MODEL = APP_ID + ".model"
EXTENSIONS = (".3mf", ".stl", ".obj", ".ply", ".gltf", ".glb", ".dae", ".fbx", ".3ds", ".off")
UNINSTALL_KEY = rf"HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\{APP_ID}_is1"
TARGET = r"C:\mulciber installer é"


class Computer:
    def __init__(self, launcher: str | None, drive: str | None):
        self.launcher = [launcher] if launcher else []
        self.drive = pathlib.Path(drive) if drive else None

    def run(self, *command: str) -> subprocess.CompletedProcess:
        return subprocess.run([*self.launcher, *command], capture_output=True, check=False)

    def run_setup(self, *command: str) -> int:
        # Its output isn't captured: a process that it leaves behind would keep the pipe open.
        return subprocess.run([*self.launcher, *command], stdout=subprocess.DEVNULL,
                              stderr=subprocess.DEVNULL, check=False).returncode

    def start(self, *command: str) -> subprocess.Popen:
        return subprocess.Popen([*self.launcher, *command])

    def app_runs(self) -> bool:
        return b"mulciber.exe" in self.run("tasklist", "/fo", "csv", "/nh").stdout

    def end_app(self, process: subprocess.Popen | None = None) -> None:
        self.run("taskkill", "/f", "/im", "mulciber.exe")
        if process:
            process.wait(30)
        time.sleep(1)

    def path(self, windows_path: str) -> pathlib.Path:
        if self.drive is None:
            return pathlib.Path(windows_path)
        return self.drive.joinpath(*windows_path.split("\\")[1:])

    def variable(self, name: str) -> str:
        return self.run("cmd", "/c", f"echo %{name}%").stdout.decode().strip()

    def registry(self, key: str) -> str:
        """Everything below a key, or nothing if it doesn't exist."""
        result = self.run("reg", "query", key, "/s")
        return result.stdout.decode(errors="replace") if result.returncode == 0 else ""


def files_in(folder: pathlib.Path) -> set[str]:
    return {str(p.relative_to(folder)) for p in folder.rglob("*") if p.is_file()}


def wait_until(condition, what: str) -> None:
    # The uninstaller goes on in a copy of itself after it has returned.
    for _ in range(60):
        if condition():
            return
        time.sleep(0.5)
    sys.exit(f"FAILED: {what}")


def check(condition: bool, what: str) -> None:
    if not condition:
        sys.exit(f"FAILED: {what}")
    print("ok:", what)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("installer")
    parser.add_argument("package", type=pathlib.Path)
    parser.add_argument("--wine", nargs=2, metavar=("LAUNCHER", "DRIVE"), default=(None, None))
    options = parser.parse_args()
    computer = Computer(*options.wine)
    folder = computer.path(TARGET)
    data = computer.path(computer.variable("LOCALAPPDATA")) / "io.github.kinshadow" / "mulciber"
    shortcut = computer.path(computer.variable("APPDATA")).joinpath(
        "Microsoft", "Windows", "Start Menu", "Programs", "Mulciber.lnk")
    program = TARGET + r"\bin\mulciber.exe"

    def install(*more: str) -> int:
        return computer.run_setup(str(pathlib.Path(options.installer).resolve()), "/VERYSILENT",
                                  "/SUPPRESSMSGBOXES", "/CURRENTUSER", f"/DIR={TARGET}", *more)

    def uninstall(*more: str) -> None:
        computer.run_setup(TARGET + r"\unins000.exe", "/VERYSILENT", "/SUPPRESSMSGBOXES", *more)
        wait_until(lambda: not folder.exists(), "the folder is gone after uninstalling")

    def classes() -> dict[str, str]:
        return {key: computer.registry(rf"HKCU\Software\Classes\{key}") for key in (MODEL, *EXTENSIONS)}

    data.mkdir(parents=True, exist_ok=True)
    (data / "profile.xml").write_text("<mulciberProfile version=\"1\"/>")
    before = classes()
    check(not folder.exists() and not computer.registry(UNINSTALL_KEY), "nothing is installed")

    check(install() == 0, "installs without questions or administrator rights")
    package_files = files_in(options.package)
    check(package_files <= files_in(folder), "everything in the .zip is installed")
    extra = {name for name in files_in(folder) - package_files if not name.startswith("unins")}
    check(not extra, f"nothing else is installed {extra or ''}")
    check(shortcut.exists(), "it is in the Start menu")
    installed = classes()
    check('mulciber.exe" "%1"' in installed[MODEL], "Windows knows how to open a file with it")
    for extension in EXTENSIONS:
        check(MODEL in installed[extension], f"it is offered for {extension}")
        default = [line for line in installed[extension].splitlines() if "(Default)" in line]
        old = [line for line in before[extension].splitlines() if "(Default)" in line]
        check(not any(MODEL in line for line in default) and len(default) <= len(old) + 1,
              f"it doesn't take over {extension}")

    # Over an earlier version, with something that the new one no longer has.
    (folder / "bin" / "mulciber_plugins" / "gone").mkdir(parents=True)
    (folder / "bin" / "mulciber_plugins" / "gone" / "plugin.json").write_text("{}")
    (folder / "mine.txt").write_text("mine")
    check(install("/TASKS=") == 0, "installs over itself")
    check(not (folder / "bin" / "mulciber_plugins" / "gone").exists(), "old plugins are gone")
    check((folder / "mine.txt").exists(), "a file of the user stays")
    check(package_files <= files_in(folder), "everything is there after the update")
    check(not shortcut.exists(), "a choice that is no longer wanted is undone")
    check(classes() == before or not any(MODEL in text for text in classes().values()),
          "it is no longer offered for files")
    (folder / "mine.txt").unlink()
    check(install("/MERGETASKS=startmenu,openwith") == 0, "installs with other choices")
    check(MODEL in classes()[".3mf"], "it is offered again")

    # As the app updates itself: it starts the installer and then ends.
    running = computer.start(program)
    time.sleep(4)
    (folder / "bin" / "mulciber_plugins" / "gone").mkdir(parents=True)
    update = computer.start(str(pathlib.Path(options.installer).resolve()), "/SILENT",
                            "/SUPPRESSMSGBOXES", "/NORESTART", "/UPDATE=1", "/STARTAPP=1",
                            r"/OPENFILE=C:\not there é.3mf")
    time.sleep(3)
    check(update.poll() is None, "an update waits for the app to end")
    computer.end_app(running)
    check(update.wait(120) == 0, "then it installs without questions")
    check(not (folder / "bin" / "mulciber_plugins" / "gone").exists(), "in the same folder")
    check(package_files <= files_in(folder), "everything is there after updating itself")
    check(shortcut.exists() and MODEL in classes()[".3mf"], "with the same choices as before")
    wait_until(computer.app_runs, "the new version is started")
    print("ok: the new version is started")
    computer.end_app()

    running = computer.start(program)
    time.sleep(4)
    check(running.poll() is None, "the installed app runs")
    check(install() != 0, "doesn't replace the app while it runs")
    check(running.poll() is None, "and doesn't end it")
    computer.end_app(running)

    uninstall()
    check(not computer.registry(UNINSTALL_KEY), "it isn't in the list of programs any more")
    check(not shortcut.exists(), "it isn't in the Start menu any more")
    check(classes() == before, "the kinds of files are as they were before")
    check(not computer.registry(rf"HKCU\Software\{APP_ID}"), "nothing else is left in the registry")
    check((data / "profile.xml").exists(), "the settings are kept")

    check(install() == 0, "installs again")
    uninstall("/REMOVEDATA=1")
    wait_until(lambda: not data.exists(), "the settings are deleted if that is asked for")
    print("ok: the settings are deleted if that is asked for")


if __name__ == "__main__":
    main()
