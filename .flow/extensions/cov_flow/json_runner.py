# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""The ``"JsonRunner"`` step."""

import sys
from typing import List

from proj_flow.api import env, step

RUNNER_VERSION = "0.3.0"


@step.register
class JsonRunner(step.Step):
    """Downloads json-runner, which CMake needs to configure the tests."""

    @property
    def name(self) -> str:
        return "JsonRunner"

    @property
    def runs_before(self) -> List[str]:
        return ["CMake"]

    def run(self, config: env.Config, rt: env.Runtime) -> None:
        rt.cmd(sys.executable, "tools/download-runner.py", RUNNER_VERSION)
