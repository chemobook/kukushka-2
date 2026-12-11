#!/usr/bin/env bash
# Source the local ESP-IDF toolchain for this machine.
# Usage:  source tools/idf-env.sh   (must be sourced, not executed)
#
# ESP-IDF's export script picks the Python virtualenv that matches the python3
# on PATH. On this machine the IDF env was created with Python 3.14 while the
# system python3 is newer, so we pin 3.14 when available.

if [ -n "${IDF_PATH:-}" ] && command -v idf.py >/dev/null 2>&1; then
    return 0 2>/dev/null || exit 0
fi

if [ -d /opt/homebrew/opt/python@3.14/bin ]; then
    export PATH="/opt/homebrew/opt/python@3.14/bin:$PATH"
fi

for candidate in "$HOME/esp/esp-idf-5.5" "$HOME/esp/esp-idf" /opt/esp/idf; do
    if [ -f "$candidate/export.sh" ]; then
        # shellcheck disable=SC1091
        . "$candidate/export.sh" >/dev/null 2>&1
        return 0 2>/dev/null || exit 0
    fi
done

echo "ESP-IDF not found. Set IDF_PATH or install ESP-IDF 5.x." >&2
return 1 2>/dev/null || exit 1
