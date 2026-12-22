#!/usr/bin/env python3
# Created by ktiays on 2026/12/21.
# Copyright (c) 2026 ktiays. All rights reserved.
"""Fetches the IPR rendering engine dependency into UiUi's ignored External/IPR directory.

Usage:
    python3 script/fetch_ipr.py [--dest External/IPR] [--repo URL] [--ref main] [--update]

When `--dest` already contains `CMakeLists.txt`, the script exits immediately unless `--update` is
passed. Environment variables `UIUI_IPR_GIT_REPOSITORY` and `UIUI_IPR_GIT_TAG` override the default
repository URL and ref.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_REPO = "https://github.com/ktiays/IPR.git"
DEFAULT_REF = "main"
DEFAULT_DEST = ROOT / "External/IPR"


def run_git(arguments, cwd=None):
    return subprocess.run(
        ["git", *[str(argument) for argument in arguments]],
        cwd=str(cwd) if cwd is not None else None,
        check=False,
    ).returncode


def is_full_sha(ref):
    return bool(re.fullmatch(r"[0-9a-fA-F]{40}", ref))


def fetch_into(dest, repo, ref):
    dest.parent.mkdir(parents=True, exist_ok=True)
    staging = dest.parent / f".{dest.name}.tmp.{os.getpid()}"
    if staging.exists():
        shutil.rmtree(staging)
    try:
        cloned = False
        if not is_full_sha(ref):
            code = run_git(["clone", "--depth", "1", "--branch", ref, repo, staging])
            cloned = code == 0
            if not cloned and staging.exists():
                shutil.rmtree(staging)
        if not cloned:
            staging.mkdir(parents=True, exist_ok=True)
            if run_git(["init"], cwd=staging) != 0:
                return 1
            if run_git(["remote", "add", "origin", repo], cwd=staging) != 0:
                return 1
            if run_git(["fetch", "--depth", "1", "origin", ref], cwd=staging) != 0:
                return 1
            if run_git(["checkout", "--detach", "FETCH_HEAD"], cwd=staging) != 0:
                return 1
        if not (staging / "CMakeLists.txt").is_file():
            print(f"fetched repository at {repo} ({ref}) does not contain CMakeLists.txt", file=sys.stderr)
            return 1
        if dest.exists():
            # Another concurrent process may have completed the fetch first.
            if (dest / "CMakeLists.txt").is_file():
                shutil.rmtree(staging)
                return 0
            shutil.rmtree(dest)
        staging.rename(dest)
        return 0
    finally:
        if staging.exists():
            shutil.rmtree(staging, ignore_errors=True)


def update_existing(dest, repo, ref):
    if not (dest / ".git").exists():
        print(f"{dest} is not a git checkout; remove it or pass a git directory to --update", file=sys.stderr)
        return 1
    if run_git(["remote", "set-url", "origin", repo], cwd=dest) != 0:
        return 1
    if run_git(["fetch", "--depth", "1", "origin", ref], cwd=dest) != 0:
        return 1
    if run_git(["checkout", "--detach", "FETCH_HEAD"], cwd=dest) != 0:
        return 1
    return 0


def parse_arguments(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--dest",
        type=Path,
        default=DEFAULT_DEST,
        help="destination directory for IPR (default: External/IPR)",
    )
    parser.add_argument(
        "--repo",
        default=os.environ.get("UIUI_IPR_GIT_REPOSITORY") or DEFAULT_REPO,
        help=f"git repository URL (default: {DEFAULT_REPO})",
    )
    parser.add_argument(
        "--ref",
        default=os.environ.get("UIUI_IPR_GIT_TAG") or DEFAULT_REF,
        help=f"git branch, tag, or commit to fetch (default: {DEFAULT_REF})",
    )
    parser.add_argument(
        "--update",
        action="store_true",
        help="update an existing External/IPR checkout to the requested ref",
    )
    return parser.parse_args(argv)


def main(argv=None):
    arguments = parse_arguments(argv)
    dest = arguments.dest if arguments.dest.is_absolute() else (ROOT / arguments.dest)
    dest = dest.resolve()
    if (dest / "CMakeLists.txt").is_file():
        if not arguments.update:
            return 0
        print(f"Updating IPR in {dest} to {arguments.ref}...", flush=True)
        return update_existing(dest, arguments.repo, arguments.ref)
    print(f"Fetching IPR ({arguments.ref}) from {arguments.repo} into {dest}...", flush=True)
    return fetch_into(dest, arguments.repo, arguments.ref)


if __name__ == "__main__":
    sys.exit(main())
    parser.add_argument(
        "--update",
        action="store_true",
        help="update an existing External/IPR checkout to the requested ref",
    )
    return parser.parse_args(argv)


def main(argv=None):
    arguments = parse_arguments(argv)
    dest = arguments.dest if arguments.dest.is_absolute() else (ROOT / arguments.dest)
    dest = dest.resolve()
    if (dest / "CMakeLists.txt").is_file():
        if not arguments.update:
            return 0
        print(f"Updating IPR in {dest} to {arguments.ref}...", flush=True)
        return update_existing(dest, arguments.repo, arguments.ref)
    print(f"Fetching IPR ({arguments.ref}) from {arguments.repo} into {dest}...", flush=True)
    return fetch_into(dest, arguments.repo, arguments.ref)


if __name__ == "__main__":
    sys.exit(main())
