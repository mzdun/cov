# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""The ``"BinInst"`` and ``"DevInst"`` steps."""

import shutil
import sys
from typing import List

from proj_flow.api import env, release, step
from proj_flow.base.uname import uname

EXTENSIONS = {"ZIP": ".zip", "TGZ": ".tar.gz"}


def _archive_ext(config: env.Config):
    generators = config.items.get("cpack_generator") or [""]
    return EXTENSIONS.get(generators[0])


def _package_name(config: env.Config, rt: env.Runtime, group: str) -> str:
    system, version, arch = uname()
    parts = [release.get_project(rt).archive_name, system, version, arch]
    if config.build_type.lower() == "debug":
        parts.append("dbg")
    parts.append(group)
    return "-".join(part for part in parts if part)


class Install(step.Step):
    """Base of the steps unpacking a stored archive."""

    group = ""
    directory = ""

    @property
    def runs_after(self) -> List[str]:
        return ["Store", "StorePackages"]

    def is_active(self, config: env.Config, rt: env.Runtime) -> bool:
        return _archive_ext(config) is not None

    def run(self, config: env.Config, rt: env.Runtime) -> None:
        name = f"{_package_name(config, rt, self.group)}{_archive_ext(config)}"
        archive = f"build/artifacts/packages/{name}"
        rt.print("unpack", archive, self.directory)
        if rt.dry_run:
            return

        rt.mkdirs(self.directory, silent=True)
        try:
            shutil.unpack_archive(
                archive,
                self.directory,
                **({} if archive.endswith(".zip") else {"filter": "data"}),
            )
        except (OSError, shutil.ReadError) as error:
            print(f"cannot unpack {archive}: {error}", file=sys.stderr)
            raise env.StepFailed() from None


@step.register
class BinInst(Install):
    """Unpacks the main package to ``build/.local``."""

    directory = "build/.local"

    @property
    def name(self) -> str:
        return "BinInst"


@step.register
class DevInst(Install):
    """Unpacks the development package to ``build/.user``."""

    group = "devel"
    directory = "build/.user"

    @property
    def name(self) -> str:
        return "DevInst"
