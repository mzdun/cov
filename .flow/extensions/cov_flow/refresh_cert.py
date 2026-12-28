# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""
The ``refresh-cert`` command, which creates a new self-signed certificate for
the ``"Sign"`` and ``"SignPackages"`` steps.
"""

import base64
import json
import os
import secrets
import shutil
import string
import subprocess
from pathlib import Path
from typing import Annotated, List, Optional, cast

from proj_flow.api import arg, env

SIGNATURE = Path("signature.key")
PASSWORD_ENV = "COV_CERT_PASSWORD"
PASSWORD_LENGTH = 50
DAYS = 365


def _find_openssl() -> Optional[str]:
    openssl = shutil.which("openssl")
    if openssl:
        return openssl

    # Git for Windows has its own copy, but only Git Bash has it on the PATH
    git = shutil.which("git")
    if git:
        for root in Path(git).resolve().parents:
            for dirname in ["usr/bin", "mingw64/bin"]:
                candidate = root / dirname / "openssl.exe"
                if candidate.is_file():
                    return str(candidate)
    return None


def _openssl(
    rt: env.Runtime, *args: str, stdin: bytes = b"", password: str = ""
) -> bytes:
    """
    Runs OpenSSL without any temporary files. The private key goes only through
    the pipes and the password through the environment, as other users could
    see it on the command line.
    """

    openssl = _find_openssl()
    if not openssl:
        rt.fatal("refresh-cert: openssl not found, neither on PATH nor next to git")

    rt.print("openssl", *args)
    proc = subprocess.run(
        [openssl, *args],
        input=stdin,
        capture_output=True,
        env={**os.environ, PASSWORD_ENV: password},
    )
    if proc.returncode:
        rt.fatal(
            "refresh-cert: openssl failed:",
            proc.stderr.decode("UTF-8", errors="replace").strip(),
        )
    return proc.stdout


def _write_signature(password: str, pfx: bytes):
    """Replaces the file only after the new one is complete."""

    contents = {
        "token": base64.b64encode(password.encode("UTF-8")).decode("UTF-8"),
        "secret": base64.b64encode(pfx).decode("UTF-8"),
    }
    temp = SIGNATURE.with_name(f"{SIGNATURE.name}.new")
    temp.unlink(missing_ok=True)
    descriptor = os.open(temp, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    try:
        with open(descriptor, "w", encoding="UTF-8") as output:
            json.dump(contents, output)
        os.replace(temp, SIGNATURE)
    finally:
        temp.unlink(missing_ok=True)


@arg.command("refresh-cert")
def refresh_cert(
    force: Annotated[
        bool, arg.FlagArgument(help="Replace the signature.key, if there is one")
    ],
    rt: env.Runtime,
) -> int:
    """Create signature.key with a new self-signed certificate"""

    config = cast(dict, rt.items.get("certificate", {}))
    name, email = config.get("name"), config.get("email")
    if not name or not email:
        rt.fatal("refresh-cert: `certificate` in config needs both `name` and `email`")

    if SIGNATURE.exists() and not force:
        rt.fatal(f"refresh-cert: {SIGNATURE} already exists, use --force to replace it")

    create: List[str] = [
        *("req", "-x509", "-newkey", "rsa:2048", "-nodes", "-sha256"),
        *("-days", str(DAYS), "-subj", f"/CN={name}", "-utf8"),
        *("-addext", "basicConstraints=critical,CA:FALSE"),
        *("-addext", "keyUsage=critical,digitalSignature"),
        *("-addext", "extendedKeyUsage=codeSigning"),
        *("-addext", f"subjectAltName=email:{email}"),
        *("-keyout", "-", "-out", "-"),
    ]
    export = ["pkcs12", "-export", "-passout", f"env:{PASSWORD_ENV}"]

    if rt.dry_run:
        rt.print("openssl", *create)
        rt.print("openssl", *export)
        return 0

    alphabet = string.ascii_letters + string.digits
    password = "".join(secrets.choice(alphabet) for _ in range(PASSWORD_LENGTH))

    pem = _openssl(rt, *create)
    pfx = _openssl(rt, *export, stdin=pem, password=password)
    info = _openssl(
        rt, "x509", "-noout", "-subject", "-enddate", "-fingerprint", stdin=pem
    )
    _write_signature(password, pfx)

    print(info.decode("UTF-8", errors="replace").strip())
    print(f"Written to {SIGNATURE}; the SIGN_TOKEN secret on GitHub needs it, too.")
    return 0
