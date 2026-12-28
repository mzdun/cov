#!/usr/bin/env python3

# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
from contextlib import contextmanager
from dataclasses import dataclass
from pathlib import Path
from typing import cast


def exe(ver: str):
    return (ver, True)


def mod(ver: str):
    return (ver, False)


PROJ_FLOW_VERSION = "0.41.5"
REQUIREMENTS: dict[str, tuple[str, bool]] = {
    "proj-flow": exe(PROJ_FLOW_VERSION),
    # the packages needed by the build itself are in requirements.txt
}
REQUIREMENTS_TXT = Path(__file__).parent / "requirements.txt"
PROJECT_ROOT = Path(__file__).parent.parent
VER_REGEX = re.compile(r"((?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*))")


@dataclass
class Version:
    major: int
    minor: int
    patch: int

    def __str__(self):
        return f"{self.major}.{self.minor}.{self.patch}"

    def compatible_with(self, runtime: Version):
        # self <= runtime and self.major == runtime.major
        if self.major != runtime.major:
            return False
        if self.minor != runtime.minor:
            return self.minor < runtime.minor
        return self.patch <= runtime.patch

    @staticmethod
    def parse(value: str):
        chunks = value.split("-")[0].split("+")[0].split(".")

        int_chunks = list(map(int, chunks))[0:3]
        while len(int_chunks) < 3:
            int_chunks.append(0)
        return Version(*int_chunks)

    @staticmethod
    def proc_parse(process: subprocess.CompletedProcess):
        value = cast(str, process.stdout).strip() if process.returncode == 0 else ""
        m = VER_REGEX.search(value)
        try:
            return Version.parse(m.group(0)) if m is not None else None
        except ValueError:
            return None


@dataclass
class Package:
    name: str
    version: Version

    @staticmethod
    def build_from(requirements: dict[str, tuple[str, bool]]) -> list[Package]:
        return [
            (ExecPackage if value[1] else Package)(key, Version.parse(value[0]))
            for key, value in requirements.items()
        ]

    def runtime_version(self, print_output=False) -> Version | None:
        version = get_version(self.name)
        if not version:
            return None
        return Version.parse(version)

    @staticmethod
    def missing_requirements(requirements: list[Package], print_output=False):
        missing: list[tuple[Package, Version | None]] = []
        for req in requirements:
            runtime = req.runtime_version(print_output=print_output)
            if runtime is None or not req.version.compatible_with(runtime):
                missing.append((req, runtime))
        return missing


class ExecPackage(Package):
    def runtime_version(self, print_output=False) -> Version | None:
        executable = shutil.which("proj-flow")
        if not executable:
            return None
        try:
            proc = subprocess.run(
                [executable, "--version"], encoding="utf-8", capture_output=True
            )
        except OSError:
            # e.g. a script whose interpreter, from a stale .venv, is gone
            return None
        result = Version.proc_parse(proc)
        if result is None and print_output:
            if proc.stdout:
                print(proc.stdout, file=sys.stderr)
            if proc.stderr:
                print(proc.stderr, file=sys.stderr)
        return result


PYTHON_EXECUTABLE = sys.executable
PACKAGE_VERSION: dict[str, str] | None = None


def clean_version_cache():
    global PACKAGE_VERSION
    PACKAGE_VERSION = None


def python(
    *args: str,
    module: str | None = None,
    capture_output: bool = True,
) -> subprocess.CompletedProcess:
    if module is not None:
        return subprocess.run(
            [PYTHON_EXECUTABLE, "-m", module, *args],
            shell=False,
            capture_output=capture_output,
        )
    return subprocess.run(
        [PYTHON_EXECUTABLE, *args], shell=False, capture_output=capture_output
    )


def pip(*args: str, capture_output: bool = False):
    return python(*args, module="pip", capture_output=capture_output)


def venv(*args: str, capture_output: bool = False):
    return python(*args, module="venv", capture_output=capture_output)


def get_version(name: str):
    global PACKAGE_VERSION

    if PACKAGE_VERSION is None:
        pip_run = cast(
            subprocess.CompletedProcess[bytes], pip("freeze", capture_output=True)
        )
        if pip_run.returncode != 0:
            return None

        output = pip_run.stdout.decode("utf-8").replace("\r\n", "\n").rstrip()
        versioned = [line.split("==", 1) for line in output.split("\n") if "==" in line]
        try:
            PACKAGE_VERSION = {key.strip(): value.strip() for key, value in versioned}
        except ValueError:
            PACKAGE_VERSION = {}

    return PACKAGE_VERSION.get(name)


@contextmanager
def cd(path: Path):
    prev = Path().absolute()
    os.chdir(path)
    try:
        yield
    finally:
        os.chdir(prev)


def get_venv_path():
    bindir = Path(".venv", "bin")
    scripts = Path(".venv", "Scripts")

    if bindir.is_dir():
        return bindir

    if scripts.is_dir():
        return scripts

    return None


def export_venv(venv_root: Path | str):
    """Make child processes (proj-flow -> cmake -> ctest) see the venv.

    Besides what `activate` does, repoint FindPython's root hints:
    actions/setup-python exports them to the base interpreter and
    FindPython searches those HINTS before VIRTUAL_ENV, so otherwise
    CMake's Python3_EXECUTABLE (and ctest's `python -m pytest`) would
    escape the venv.
    """
    venv_root = str(venv_root)
    os.environ["VIRTUAL_ENV"] = venv_root
    os.environ.pop("PYTHONHOME", None)
    export_python_root(venv_root)


def export_python_root(root: Path | str):
    """Point FindPython (and so CMake's Python3_EXECUTABLE) at `root`.

    Without a hint, FindPython on Windows searches the registry before
    PATH, so it picks a python.org install over the interpreter running
    this script, e.g. one selected by pyenv-win, whose versions are not
    registered, and whose shims (.bat) FindPython cannot use anyway.
    """
    for prefix in ("Python", "Python3"):
        os.environ[f"{prefix}_ROOT_DIR"] = str(root)


def venv_works(bindir: Path):
    """Tell, if the interpreter of the virtual environment starts.

    A .venv restored from a cache may come from an interpreter that is
    not installed anymore, such as an older Python of the hosted tool
    cache: on Linux, its python is a dangling symlink; on Windows, the
    python.exe is there, but the home in pyvenv.cfg is not.
    """
    exec_ext = ".exe" if sys.platform == "win32" else ""
    for name in ("python", "python3"):
        interpreter = bindir / f"{name}{exec_ext}"
        if not interpreter.is_file():
            continue
        try:
            proc = subprocess.run(
                [str(interpreter), "-c", ""], shell=False, capture_output=True
            )
        except OSError:
            continue
        if proc.returncode == 0:
            return True
    return False


def activate_virtual_env():
    global PYTHON_EXECUTABLE

    with cd(PROJECT_ROOT):
        bindir = get_venv_path()

        if bindir is None:
            venv(".venv")
            bindir = get_venv_path()
        elif not venv_works(bindir):
            print(
                "The interpreter of .venv does not run, recreating it.",
                file=sys.stderr,
            )
            venv("--clear", ".venv")
            bindir = get_venv_path()

        if bindir is not None:
            export_venv(bindir.parent.absolute())
            os.environ["PATH"] = f"{bindir.absolute()}{os.pathsep}{os.environ['PATH']}"
            PYTHON_EXECUTABLE = (
                shutil.which("python") or shutil.which("python3") or sys.executable
            )
            clean_version_cache()


def requirements_txt_satisfied():
    """Tell, if everything in requirements.txt is already installed.

    With --no-index, pip never leaves the machine and can only succeed, if
    the installed packages are enough; --isolated ignores the user's own
    settings, such as a --find-links directory it could install from.
    """
    return (
        pip(
            "install",
            "--isolated",
            "--dry-run",
            "--no-index",
            "--disable-pip-version-check",
            "-r",
            str(REQUIREMENTS_TXT),
            capture_output=True,
        ).returncode
        == 0
    )


def bootstrap_proj_flow(requirements: list[Package], with_venv: bool):
    if sys.prefix != sys.base_prefix:
        # already running from a venv (e.g. .venv/bin on PATH, or CMake
        # calling .venv/bin/python directly); find its proj-flow first,
        # not one from pyenv or pipx later on PATH
        export_venv(sys.prefix)
        bindir = Path(sys.executable).parent
        os.environ["PATH"] = f"{bindir}{os.pathsep}{os.environ['PATH']}"
    else:
        # e.g. a pyenv shim; activate_virtual_env() repoints it, if needed
        export_python_root(sys.prefix)

    missing = Package.missing_requirements(requirements)
    if not missing and requirements_txt_satisfied():
        return True

    if sys.prefix == sys.base_prefix and with_venv:
        activate_virtual_env()

        missing = Package.missing_requirements(requirements)
        if not missing and requirements_txt_satisfied():
            return True

    if pip("--version", capture_output=True).returncode != 0:
        print("Cannot call pip as a module. Exiting.\n", file=sys.stderr)
        sys.exit(1)

    versions: list[str] = []
    for pkg, runtime in missing:
        versions.append(f"{pkg.name}>={pkg.version},<{pkg.version.major + 1}")

        if runtime is None:
            print(
                f"Found no version of {pkg.name} package, installing from pypi.",
                file=sys.stderr,
            )
        elif runtime.major > pkg.version.major:
            print(
                f"Found {pkg.name}=={runtime}, need >={pkg.version} and "
                f"<{pkg.version.major + 1}, installing from pypi.",
                file=sys.stderr,
            )
        else:
            print(
                f"Found {pkg.name}=={runtime}, need >={pkg.version}, "
                "installing from pypi.",
                file=sys.stderr,
            )

    # Both lists in one call, so that pip resolves them together. pip reports
    # to stdout, which belongs to the proj-flow command (e.g. `system
    # --format os`, captured by CMake).
    install = subprocess.run(
        [
            *(PYTHON_EXECUTABLE, "-m", "pip", "install"),
            *versions,
            *("-r", str(REQUIREMENTS_TXT), "--disable-pip-version-check"),
        ],
        shell=False,
        stdout=sys.stderr,
        check=False,
    )
    if install.returncode != 0:
        print(
            f"Cannot install {' '.join([*versions, REQUIREMENTS_TXT.name])} "
            "with current pip. Exiting.\n",
            file=sys.stderr,
        )
        sys.exit(1)

    clean_version_cache()

    return (
        not Package.missing_requirements(requirements, print_output=True)
        and requirements_txt_satisfied()
    )


def check_no_venv():
    args = sys.argv[1:]

    while args and args[0].startswith("-"):
        args = args[1:]

    if not args or args[0] != "bootstrap":
        return False

    return "--no-venv" in args[1:]


def main():
    with_venv = not check_no_venv()
    requirements = Package.build_from(REQUIREMENTS)
    if not bootstrap_proj_flow(requirements, with_venv):
        print("Cannot find all the packages needed by the flow:", file=sys.stderr)
        for pkg, ver in Package.missing_requirements(requirements):
            if ver:
                continue
            print(f"-- missing: {pkg.name}>={pkg.version}", file=sys.stderr)
        if not requirements_txt_satisfied():
            print(f"-- missing: packages from {REQUIREMENTS_TXT}", file=sys.stderr)
        return 1

    with cd(PROJECT_ROOT):
        executable = shutil.which("proj-flow")
        if executable is None:
            print("Cannot find a working copy of proj-flow executable", file=sys.stderr)
            return 1
        return subprocess.run([executable, *sys.argv[1:]]).returncode


if __name__ == "__main__":
    sys.exit(main())
