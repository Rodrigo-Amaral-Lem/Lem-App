# SPDX-License-Identifier: GPL-3.0-only
"""Validate a local release plan, optionally materialising its files. No GitHub writes."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def release_plan(receipts, previous_code):
    version = None
    android_code = None
    files = {}
    for path in receipts:
        meta = json.loads(path.read_text(encoding="utf-8"))
        # Older receipts can still have matching hashes while packaging an unpatched Qt.
        network = meta.get("qt_network_version")
        if (not isinstance(network, str) or not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", network)
                or tuple(map(int, network.split("."))) < (6, 12, 1)):
            raise ValueError(f"Rebuild with Qt Network 6.12.1 or later (CVE-2026-116337): {path}")
        label = meta["version"]
        # The builders supply this value from the actual CMake configuration.
        if not re.fullmatch(r"(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}(?:-[a-zA-Z0-9-]+(?:\.[a-zA-Z0-9-]+)*)?", label):
            raise ValueError(f"Invalid release version in {path}")
        suffix = label.partition("-")[2]
        if any(s.isdigit() and len(s) > 1 and s.startswith("0") for s in suffix.split(".")):
            raise ValueError(f"Invalid prerelease identifier in {path}")
        if version and version != label:
            raise ValueError("Builds in a release must have the same version")
        version = label
        auth = meta["auth"]
        if auth not in ("legacy", "entra"):
            raise ValueError(f"Unknown authentication variant in {path}")
        if "apk" in meta:
            abi = meta["abi"]
            if abi not in ("arm64-v8a", "armeabi-v7a", "x86_64", "x86") or meta["config"]["type"] != "Release":
                raise ValueError(f"Expected a release APK for a supported ABI in {path}")
            code = meta["android_code"]
            if previous_code is None or code <= previous_code:
                raise ValueError("Supply the previous highest Android code; the new code must exceed it")
            if android_code is not None and code != android_code:
                raise ValueError("Android variants need the same version code")
            android_code = code
            source = Path(meta["apk"])
            name = f"LEM-{version}-android-{abi}-{auth}.apk"
        elif "package" in meta:
            target = meta["target"]
            if not re.fullmatch(r"(linux-[a-zA-Z0-9_]+\.tar\.gz|macos-(arm64|x86_64|universal)\.dmg)", target):
                raise ValueError(f"Unknown native desktop package in {path}")
            platform, extension = target.split(".", 1)
            name = f"LEM-{version}-{platform}-{auth}.{extension}"
            source = Path(meta["package"])
        else:
            if meta.get("verified") is not True or meta["platform"] != "windows-x86_64":
                raise ValueError(f"Expected a verified portable Windows build in {path}")
            source = Path(meta["executable"])
            name = f"LEM-{version}-windows-x86_64-{auth}.exe"
        if name in files or sha256(source) != meta["sha256"]:
            raise ValueError(f"Duplicate target or changed input: {name}")
        files[name] = (source, meta["sha256"])
    return version, files


def prepare(files, output, signer):
    if output.exists():
        raise ValueError(f"Choose a new output directory: {output}")
    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        stage = Path(temp) / "assets"
        stage.mkdir()
        hashes = []
        for name, (source, digest) in files.items():
            dest = stage / name
            # Copy once. Only the exact bytes matching the successful build may be signed.
            private = Path(temp) / name
            shutil.copyfile(source, private)
            if sha256(private) != digest:
                raise ValueError(f"Input changed during preparation: {source}")
            if dest.suffix == ".apk":
                if not signer:
                    raise ValueError("An APK requires the TEC001 LEM signing tool (--signer)")
                command = ["pwsh", "-NoProfile", "-File", str(signer)]
                subprocess.run([*command, "-InputApk", str(private), "-OutputApk", str(dest)], check=True)
                subprocess.run([*command, "-VerifyApk", str(dest)], check=True)
            else:
                private.rename(dest)
            hashes.append(f"{sha256(dest)}  {name}\n")
        (stage / "SHA256SUMS.txt").write_text("".join(sorted(hashes)), encoding="utf-8")
        stage.rename(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("receipts", nargs="+", type=Path, help="lem-apk.json, build-result.json or desktop-package.json")
    parser.add_argument("--previous-android-code", type=int, help="Highest previously distributed Android code, including previews")
    parser.add_argument("--output", type=Path, help="Materialise a new local directory (default: plan only)")
    parser.add_argument("--signer", type=Path, help="Path to lem-apk-signing.ps1 on TEC001")
    args = parser.parse_args()
    version, files = release_plan(args.receipts, args.previous_android_code)
    print(f"v{version} ({'prerelease' if '-' in version else 'stable'})")
    print("\n".join(sorted(files)))
    if args.output:
        prepare(files, args.output, args.signer)


if __name__ == "__main__":
    main()
