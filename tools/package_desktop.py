# SPDX-License-Identifier: GPL-3.0-only
"""Package the native Linux install tree or macOS app and write its local release receipt."""
import argparse
import json
from pathlib import Path
import platform
import subprocess
import tarfile
import tempfile

from prepare_release import sha256


def package(build, output):
    meta = json.loads((build / "lem-release.json").read_text(encoding="utf-8"))
    target = meta["target"]
    system = platform.system()
    linux = system == "Linux" and target.startswith("linux-") and target.endswith(".tar.gz")
    mac = system == "Darwin" and target.startswith("macos-") and target.endswith(".dmg")
    if not (linux or mac):
        raise ValueError(f"{target} needs its native packaging host")
    if output.exists():
        raise ValueError("Choose a new package directory")
    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        root = Path(temp)
        stage = root / "install"
        subprocess.run(["cmake", "--install", str(build), "--config", "Release", "--prefix", str(stage)], check=True)
        result = root / "package"
        result.mkdir()
        if linux:
            if not (stage / "bin/Lem").is_file():
                raise ValueError("Installed Lem executable missing")
            artifact = result / "Lem.tar.gz"
            with tarfile.open(artifact, "w:gz") as archive:
                archive.add(stage, arcname="Lem")
        else:
            if not (stage / "Lem.app/Contents/MacOS/Lem").is_file():
                raise ValueError("Installed Lem.app missing")
            artifact = result / "Lem.dmg"
            subprocess.run(["hdiutil", "create", "-volname", "Lem", "-srcfolder", str(stage),
                            "-format", "UDZO", str(artifact)], check=True)
        receipt = {**meta, "package": str(output.resolve() / artifact.name), "sha256": sha256(artifact)}
        (result / "desktop-package.json").write_text(json.dumps(receipt, indent=2), encoding="utf-8")
        result.rename(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    package(args.build, args.output)
