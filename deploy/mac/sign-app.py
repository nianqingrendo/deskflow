#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Sign the deployed Qt bundle from the inside out, after all install names are final."""

import argparse
import plistlib
import re
import subprocess
import tempfile
from pathlib import Path

CODESIGN = "/usr/bin/codesign"


def library_hashes(binary):
    arches = subprocess.check_output(["/usr/bin/lipo", "-archs", binary], text=True).split()
    for arch in arches:
        report = subprocess.check_output(
            [CODESIGN, "-d", "--arch", arch, "-vvv", binary], stderr=subprocess.STDOUT
        )
        match = re.search(rb"^CDHash=([0-9a-f]{40})$", report, re.MULTILINE)
        if not match:
            raise ValueError(f"Missing code directory hash for {binary} ({arch})")
        yield bytes.fromhex(match[1].decode("ascii"))


def local_constraints(libraries, directory):
    # Ad hoc signatures have no Team ID. Accept only the shipped code hashes and OS libraries.
    hashes = sorted({digest for binary in libraries for digest in library_hashes(binary)})
    if not hashes:
        raise ValueError("No signed libraries in the deployed application")
    rules = directory / "libraries.plist"
    rules.write_bytes(plistlib.dumps({"cdhash": {"$in": hashes}}))
    subprocess.run([CODESIGN, "--validate-constraint", rules], check=True)
    entitlements = directory / "local.plist"
    entitlements.write_bytes(plistlib.dumps({"com.apple.security.cs.disable-library-validation": True}))
    return ["--entitlements", entitlements, "--library-constraint", rules, "--enforce-constraint-validity"]


def sign_bundle(app, identity):
    contents = app / "Contents"
    frameworks = sorted((contents / "Frameworks").glob("*.framework"))
    dylibs = sorted(path for path in contents.rglob("*.dylib") if not path.is_symlink())
    if not frameworks or not (contents / "PlugIns/platforms/libqcocoa.dylib").is_file():
        raise ValueError(f"Qt deployment is incomplete in {contents}")
    is_local = identity == "-"
    timestamp = "--timestamp=none" if is_local else "--timestamp"
    sign = [CODESIGN, "--force", "--options", "runtime", timestamp, "--sign", identity]
    for component in [*dylibs, *frameworks]:
        subprocess.run([*sign, component], check=True)
    libraries = dylibs + [framework / framework.stem for framework in frameworks]
    core = contents / "MacOS/deskflow-core"
    with tempfile.TemporaryDirectory() as directory:
        options = local_constraints(libraries, Path(directory)) if is_local else []
        for target in (core, app):
            subprocess.run([*sign, *options, target], check=True)
    subprocess.run([CODESIGN, "--verify", "--all-architectures", "--strict", "--deep", app], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("--identity", default="-")
    args = parser.parse_args()
    sign_bundle(args.app, args.identity)
