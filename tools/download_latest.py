#!/usr/bin/env python
# Copyright (c) 2023 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""Downloads the latest cov release for this platform into build/latest."""

import argparse
import os
import subprocess
import sys

from archives import locate_unpack
from github.api import API
from github.runner import Environment, print_args

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GITHUB_ORG = "mzdun"
GITHUB_REPO = "cov"


parser = argparse.ArgumentParser(usage="Download the latest release from GitHub")
parser.add_argument(
    "--dry-run",
    action="store_true",
    required=False,
    help="print commands, change nothing",
)

args = parser.parse_args()
Environment.DRY_RUN = args.dry_run

api = API(GITHUB_ORG, GITHUB_REPO)

proc = subprocess.run(
    [sys.executable, os.path.join(ROOT, "packages", "system.py"), "platform"],
    shell=False,
    check=False,
    capture_output=True,
    encoding="UTF-8",
)
platform = None if proc.returncode != 0 else proc.stdout.strip()

release = api.get_release(platform=platform)

if release is None:
    sys.exit(0)

unpack, msg = locate_unpack(release)
print_args((*msg, release.replace(os.path.sep, "/"), "build/latest"))
if not Environment.DRY_RUN:
    unpack(release, "build/latest")
