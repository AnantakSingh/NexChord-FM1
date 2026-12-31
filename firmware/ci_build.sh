#!/bin/bash
# The release build on GitHub (.github/workflows/release.yml): fm1-base at the pinned commit, then make_release.sh.
# The version is the one the Settings page shows; a tag must match it. The files go to release/.
set -euo pipefail
cd "$(dirname "$0")/.."
BASE=7bc43d485ee4bc3e2735f05beab88d5e897e4940
v=$(sed -n 's/.*"NexChord FM1 \([0-9][0-9.]*\)").*/\1/p' firmware/ui_screen.c)
[[ $v =~ ^[0-9]+\.[0-9]+(\.[0-9]+)?$ ]] || { echo "no single version in ui_screen.c: '$v'"; exit 1; }
if [ "${GITHUB_REF_TYPE:-}" = tag ] && [ "$GITHUB_REF_NAME" != "v$v" ]; then echo "tag $GITHUB_REF_NAME, but the source says $v"; exit 1; fi
export FM1_BASE="${RUNNER_TEMP:-/tmp}/fm1-base"
git clone -q https://github.com/tidelands/fm1-base "$FM1_BASE"
git -C "$FM1_BASE" checkout -q "$BASE"
git -C "$FM1_BASE" submodule update -q --init --recursive
bash firmware/make_release.sh "$v"
mkdir -p release
cp "dist/NexChord-FM1-$v.fwsc" dist/NexChord-FM1-installer.html release/
