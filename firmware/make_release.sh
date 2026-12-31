#!/bin/bash
# The release package and a one-file installer page, into ../dist.
#   FM1_BASE=<fm1-base checkout> JIELI_TOOLCHAIN=<toolchain> AC79_SDK=<sdk> ./make_release.sh 1.0
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); v=${1:?version}; out=$(mktemp -d)
cd "$FM1_BASE"
python3 tools/build.py "$here" --no-ble --release "$v"
pkg=$(ls "$here"/build/*"$v"*.fwsc | head -1)
mkdir -p "$here/build/emu" && : > "$here/build/emu/app.wasm"      # (make_site.py wants its own emulator; only its installer page is kept)
python3 tools/make_site.py "$here" "$pkg" "$v" "$out"
mkdir -p "$here/../dist"; cp "$pkg" "$here/../dist/NexChord-FM1-$v.fwsc"
python3 - "$out" "$here/../dist/NexChord-FM1-installer.html" <<'PY'
import base64, re, sys
from pathlib import Path
out, dst = Path(sys.argv[1]), sys.argv[2]
s = (out / 'install' / 'index.html').read_text()
n = 0
for f in sorted((out / 'firmware').glob('*.fwsc')):                # the page carries its packages, so it works as a file
    s, k = re.subn(r'"\.\./firmware/' + re.escape(f.name) + '"', '"data:application/octet-stream;base64,' + base64.b64encode(f.read_bytes()).decode() + '"', s); n += k
assert n == 2, n
s = s.replace('<a href="../" data-t="manual">', '<a href="https://github.com/AnantakSingh/NexChord-FM1" data-t="manual">')
was = 'Installing can lose what NEXCHORD has saved.'; assert was in s
s = s.replace(was, 'Coming from Clipper or any other firmware: save a backup with its own editor first. NexChord replaces it and can overwrite what it kept.')
Path(dst).write_text(s); print('installer', dst, len(s))
PY
rm -r "$out"
