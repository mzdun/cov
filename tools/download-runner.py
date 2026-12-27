#!/usr/bin/env python
# Copyright (c) 2023 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

# pylint: disable=invalid-name ; this is a script, not a module to import
"""Downloads json-runner from GitHub and unpacks it to build/downloads."""

import hashlib
import io
import os
import shutil
import sys
from typing import Dict, Optional

import requests

TOOL_DIR = "build/downloads"
TOOL_NAME = "json-runner"
if os.name == "nt":
    ARCHIVE_EXT = "zip"
    ARCHIVE_ARCH = "windows-x86_64"
    EXEC_EXT = ".exe"
else:
    from flow.lib.uname import uname

    ARCHIVE_EXT = "tar.gz"
    ARCHIVE_ARCH = "-".join(uname())
    EXEC_EXT = ""


def _hash(filename: str) -> str:
    sha = hashlib.sha256()
    with open(filename, "rb") as data:
        for block in iter(lambda: data.read(io.DEFAULT_BUFFER_SIZE), b""):
            sha.update(block)
    return sha.hexdigest()


def _download(url: str, filename: str, store: bool = True):
    response = requests.get(url, allow_redirects=True, timeout=60)
    if response.status_code // 100 != 2:
        print(
            f"{url}: download failed: {response.status_code}, {response.reason}",
            file=sys.stderr,
        )
        return None
    if not store:
        return response.content

    with open(filename, "wb") as file:
        file.write(response.content)
    return True


if os.name == "nt":
    import zipfile

    def _extract(path: str, entry: str, target_path: str):
        with zipfile.ZipFile(path) as archive:
            try:
                info = archive.getinfo(entry)
            except KeyError:
                print(
                    f"{path}: extract failed: {entry} not found",
                    file=sys.stderr,
                )
                return False

            with archive.open(info) as source, open(target_path, "wb") as binary_dest:
                shutil.copyfileobj(source, binary_dest)
        return True

else:
    import tarfile

    def _extract(path: str, entry: str, target_path: str):
        with tarfile.open(path) as tar:
            try:
                info = tar.getmember(entry)
            except KeyError:
                print(
                    f"{path}: extract failed: {entry} not found",
                    file=sys.stderr,
                )
                return False
            entry_data = tar.extractfile(info)
            if entry_data is None:
                print(
                    f"{path}: extract failed: {entry} is not a file",
                    file=sys.stderr,
                )
                return False
            with entry_data, open(target_path, "wb") as binary_dest:
                shutil.copyfileobj(entry_data, binary_dest)

        if not info.issym():
            try:
                os.chmod(target_path, info.mode)
            except OSError as e:
                print(
                    f"{target_path}: could not change mode: {e}",
                    file=sys.stderr,
                )
                return False
            try:
                os.utime(target_path, (info.mtime, info.mtime))
            except OSError as e:
                print(
                    f"{target_path}: could not change modification time: {e}",
                    file=sys.stderr,
                )
                return False

        return True


def lts_for(arch: str):
    """Names the latest Ubuntu LTS not newer than the one in `arch`."""
    triplet = arch.split("-")
    if triplet[0] == "ubuntu":
        ver = triplet[1].split(".")
        if ver[1] == "10":
            ver[1] = "04"
        maj = int(ver[0])
        if maj % 2 == 1:
            maj -= 1
        triplet[1] = f"{maj}.{'.'.join(ver[1:])}"
        arch = "-".join(triplet)

    return arch


def _download_sha256sum(url: str) -> Optional[Dict[str, str]]:
    print(f"[DL] {url}", file=sys.stderr)
    sha256sum_text = _download(url, f"{TOOL_DIR}/sha256sum.txt", False)
    if not sha256sum_text:
        return None

    sha256sum: Dict[str, str] = {}
    for line in sha256sum_text.decode("UTF-8").split("\n"):
        if line == "":
            continue
        digest, filename = line.split(" ", 1)
        if filename[:1] != "*":
            continue
        sha256sum[filename[1:]] = digest
    return sha256sum


def _download_archive(url: str, path: str, expected_hash: str):
    if os.path.isfile(path) and _hash(path) == expected_hash:
        print(f"[USE] {path}", file=sys.stderr)
        return True

    print(f"[DL] {url}", file=sys.stderr)
    if not _download(url, path):
        return False

    actual_hash = _hash(path)
    if actual_hash != expected_hash:
        os.remove(path)
        print(
            f"{url}: download failed: unexpected sha256sum:\n"
            f" expecting {expected_hash}\n"
            f" received {actual_hash}",
            file=sys.stderr,
        )
        return False
    return True


def download_tools(version: str):
    """Downloads the given version, unless it is there, and unpacks it."""
    release_url = f"https://github.com/mzdun/{TOOL_NAME}/releases/download/v{version}"
    sha_url = f"{release_url}/sha256sum.txt"

    os.makedirs(TOOL_DIR, exist_ok=True)

    sha256sum = _download_sha256sum(sha_url)
    if sha256sum is None:
        return False

    package_name = f"{TOOL_NAME}-{version}-{ARCHIVE_ARCH}"
    orig_package_name = package_name
    expected_hash = sha256sum.get(f"{package_name}.{ARCHIVE_EXT}")
    if expected_hash is None:
        package_name = f"{TOOL_NAME}-{version}-{lts_for(ARCHIVE_ARCH)}"
        expected_hash = sha256sum.get(f"{package_name}.{ARCHIVE_EXT}")
    if expected_hash is None:
        print(
            f"{sha_url}: error: cannot locate sha256sum "
            f"for {orig_package_name}.{ARCHIVE_EXT}",
            file=sys.stderr,
        )
        return False

    archive = f"{package_name}.{ARCHIVE_EXT}"
    path = f"{TOOL_DIR}/{archive}"
    if not _download_archive(f"{release_url}/{archive}", path, expected_hash):
        return False

    short_version = ".".join(version.split(".")[:2])
    for entry, target in (
        (f"share/{TOOL_NAME}-{short_version}/schema.json", f"{TOOL_NAME}-schema.json"),
        (f"bin/{TOOL_NAME}{EXEC_EXT}", f"{TOOL_NAME}{EXEC_EXT}"),
    ):
        print(f"[EXTRACT] {package_name}/{entry}", file=sys.stderr)
        if not _extract(path, f"{package_name}/{entry}", f"{TOOL_DIR}/{target}"):
            return False

    return True


if __name__ == "__main__" and not download_tools(
    "0.5.0" if len(sys.argv) < 2 else sys.argv[1]
):
    sys.exit(1)
