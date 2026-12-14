#!/usr/bin/env bash
# Fetch the large optional font used to build the zh-Hans UI subset.
# The generated C fonts are committed, so this is only needed when changing
# Chinese strings or font sizes.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEST="$ROOT/firmware/fonts/src/NotoSansSC-Regular.ttf"
LIC="$ROOT/firmware/fonts/src/OFL-NotoSansSC.txt"

if [ -f "$DEST" ]; then
  echo "already present: $DEST"
  exit 0
fi

echo "downloading Noto Sans SC (OFL) ..."
curl -sSL -o "$DEST" \
  "https://fonts.gstatic.com/s/notosanssc/v41/k3kCo84MPvpLmixcA63oeAL7Iqp5IZJF9bmaG9_FnYw.ttf"
[ -f "$LIC" ] || curl -sSL -o "$LIC" \
  "https://raw.githubusercontent.com/google/fonts/main/ofl/notosanssc/OFL.txt"

echo "done: $DEST"
