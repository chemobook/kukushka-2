#!/bin/sh
# Build the host screen simulator and render every device screen to PNG.
#   tools/sim/build.sh [out_dir] [theme 0..5] [lang]
# Needs a C compiler, Python 3 with Pillow and LVGL 8.3.11 at $LVGL_DIR
# (default: tools/sim/lvgl, cloned on first run).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
FW="$ROOT/firmware/components"
LVGL_DIR=${LVGL_DIR:-$HERE/lvgl}
OUT=${1:-$ROOT/build/sim}
THEME=${2:-0}
LANG_CODE=${3:-ru}
if [ ! -d "$LVGL_DIR/src" ]; then
    git clone -q --depth 1 -b v8.3.11 https://github.com/lvgl/lvgl.git "$LVGL_DIR"
fi
BIN="$ROOT/build/sim-bin"
mkdir -p "$BIN" "$OUT"
if [ ! -f "$BIN/liblvgl.a" ]; then
    (cd "$BIN" && rm -f *.o && for f in $(find "$LVGL_DIR/src" -name '*.c'); do
        cc -c -O1 -w -DLV_CONF_INCLUDE_SIMPLE -I"$HERE" -I"$LVGL_DIR" "$f" -o "$(echo "$f" | md5sum | cut -c1-12).o"
    done && ar rcs liblvgl.a *.o && rm -f *.o)
fi
INC="-I$HERE -I$HERE/stubs -I$LVGL_DIR"
for c in kk_ui kk_board kk_display kk_fonts kk_i18n kk_clock kk_content kk_alarm kk_settings kk_net kk_version; do
    INC="$INC -I$FW/$c/include"
done
cc -O1 -w -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE $INC -I"$FW/kk_ui/src" \
    "$HERE/sim.c" "$FW/kk_ui/src/kk_ui.c" "$FW/kk_fonts/src/kk_fonts.c" "$FW"/kk_fonts/generated/*.c \
    "$FW/kk_i18n/src/kk_i18n.c" "$FW/kk_i18n/src/kk_i18n_catalog.c" "$FW/kk_content/src/kk_weather_code.c" \
    "$FW/kk_alarm/src/kk_alarm_logic.c" \
    "$BIN/liblvgl.a" -lm -o "$BIN/kk_sim"
"$BIN/kk_sim" "$OUT" "$THEME" "$LANG_CODE"
python3 - "$OUT" <<'PY'
import pathlib, sys
from PIL import Image
out = pathlib.Path(sys.argv[1])
for p in sorted(out.glob("*.ppm")):
    Image.open(p).resize((720, 405), Image.NEAREST).save(p.with_suffix(".png"))
    p.unlink()
names = ["boot", "clock", "clock_ticker", "alarms", "weather", "rates", "rates_btc", "setup", "telegram"]
ims = [Image.open(out / f"{n}.png") for n in names if (out / f"{n}.png").exists()]
w, h = ims[0].size
sheet = Image.new("RGB", (w * 2 + 30, (h + 20) * ((len(ims) + 1) // 2) + 10), (60, 60, 60))
for i, im in enumerate(ims):
    sheet.paste(im, (10 + (i % 2) * (w + 10), 10 + (i // 2) * (h + 20)))
sheet.save(out / "sheet.png")
PY
echo "rendered to $OUT"
