# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""The ``"Store"`` and ``"StoreTests"`` steps, which also store the coverage."""

from proj_flow.api import env, step
from proj_flow.ext import store

# The Coveralls step writes its report directly to build/artifacts/coverage
COVERAGE_FILES = ["collected.json", "report_answers.txt"]


@step.register(replace=True)
class StoreTests(store.StoreTests):
    """Stores test results and coverage for ``preset`` config value."""

    def run(self, config: env.Config, rt: env.Runtime) -> None:
        super().run(config, rt)

        cfg = config.items
        if not cfg.get("coverage"):
            return

        sanitizer = "-sanitizer" if cfg.get("sanitizer") else ""
        name = f"{cfg['report_os']}-{cfg['report_compiler']}-{config.build_type}"
        for filename in COVERAGE_FILES:
            path = config.build_dir / filename
            if path.exists():
                rt.cp(
                    path.as_posix(),
                    f"build/artifacts/coverage/{name}{sanitizer}/{filename}",
                )


@step.register(replace=True)
class Store(step.SerialStep):
    """Stores all artifacts created for ``preset`` config value."""

    @property
    def name(self) -> str:
        return "Store"

    def __init__(self):
        super().__init__()
        self.children = [store.StorePackages(), StoreTests()]
