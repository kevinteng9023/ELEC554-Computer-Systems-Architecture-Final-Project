"""Verify the local dependency distribution and select the pinned Bazel tool."""

import csv
import hashlib
import os
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
VERSION = "7.1.2"
FILENAME = f"bazel-{VERSION}-linux-x86_64"
SHA256 = "0a96c4f0a121417e0aad666a3a3a1ef1d72de388463f9f4ddbb496b52e1a0232"
RELEASE = f"https://releases.bazel.build/{VERSION}/release/{FILENAME}"
CACHE = Path(os.environ.get("ELEC554_CACHE") or Path.home() / ".cache/elec554").expanduser().resolve()
DIST = ROOT / "third_party/dist"


def sha256(src):
    h = hashlib.sha256()
    with src.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def check_archives():
    with (ROOT / "third_party/archives.tsv").open() as f:
        rows = list(csv.DictReader(f, delimiter="\t"))
    if len(rows) != 16 or len({row["archive"] for row in rows}) != 16:
        raise RuntimeError("Dependency manifest is incomplete. Extract a fresh release.")
    for row in rows:
        archive = DIST / row["archive"]
        if not archive.is_file() or sha256(archive) != row["sha256"]:
            raise RuntimeError(f"Missing or damaged dependency {archive.name}. Extract a fresh release.")
    print(f"PASS: SHA-256 verified for all {len(rows)} build archives")


def tool(offline):
    if platform.system() != "Linux":
        raise RuntimeError("Use Ubuntu or WSL 2 for the MPACT-Sim build.")
    override = os.environ.get("BAZEL_BIN")
    if override:
        path = Path(override).expanduser().resolve()
        if not path.is_file() or not os.access(path, os.X_OK):
            raise RuntimeError("BAZEL_BIN must point to an executable Bazel 7.1.2 binary.")
        version = subprocess.check_output([str(path), "--version"], text=True).strip()
        if version != "bazel " + VERSION:
            raise RuntimeError(f"BAZEL_BIN reports {version}. Expected bazel {VERSION}.")
        return path
    if platform.machine() != "x86_64":
        raise RuntimeError("Supply a native Linux Bazel 7.1.2 executable with BAZEL_BIN.")
    cached = CACHE / "tools" / FILENAME
    bundled = ROOT / "tools" / FILENAME
    if bundled.is_file():
        if sha256(bundled) != SHA256:
            raise RuntimeError("Bundled Bazel checksum mismatch. Extract a fresh release.")
        if os.access(bundled, os.X_OK):
            return bundled
    system = shutil.which("bazel")
    if system and sha256(Path(system)) == SHA256:
        return Path(system)
    if cached.is_file() and os.access(cached, os.X_OK) and sha256(cached) == SHA256:
        return cached
    if not bundled.is_file() and offline:
        raise RuntimeError("Offline mode needs local Bazel 7.1.2. Set BAZEL_BIN or run once with internet access.")
    cached.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cached.parent) as tmp:
        downloaded = Path(tmp) / FILENAME
        if bundled.is_file():
            shutil.copyfile(bundled, downloaded)
        else:
            if not shutil.which("curl"):
                raise RuntimeError("Install curl to download Bazel or set BAZEL_BIN.")
            print(f"Downloading the pinned Bazel {VERSION} executable from releases.bazel.build")
            subprocess.run(["curl", "-fLsS", "--retry", "2", "--connect-timeout", "20",
                            "--proto", "=https", "--proto-redir", "=https", "-o", str(downloaded),
                            RELEASE], check=True)
        if sha256(downloaded) != SHA256:
            raise RuntimeError("Downloaded Bazel failed SHA-256 validation. No tool was installed.")
        downloaded.chmod(0o755)
        os.replace(downloaded, cached)
    return cached


def launch(binary):
    return [str(binary), "--batch", f"--output_user_root={CACHE / 'bazelroot'}",
            "--nosystem_rc", "--nohome_rc"]


def command(binary, mode, jobs):
    """Resolve pinned dependencies using the local distribution archives."""
    cc = shutil.which("gcc")
    cmd = launch(binary) + [mode, "--repository_disable_download",
           f"--distdir={DIST}", f"--jobs={jobs}", f"--repo_env=CC={cc}",
           f"--action_env=CC={cc}", f"--host_action_env=CC={cc}", "--color=no"]
    if os.environ.get("ELEC554_DISK_CACHE"):
        cmd.append("--disk_cache=" + str(Path(os.environ["ELEC554_DISK_CACHE"]).expanduser().resolve()))
    return cmd
