#!/bin/sh
# Linux Qt6 offscreen; does not emulate the Windows clipboard or TSF.
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -f "$out/panel" "$out/screen.json"; rmdir "$out"' EXIT
${CXX:-c++} -std=c++20 -Wall -Wextra -fPIC -Isrc \
  tools/rekey/test_tools_panel.cc src/gui/config_dialog/rekey_tools_panel.cc \
  $(pkg-config --cflags --libs Qt6Widgets) -o "$out/panel"
if [ "${REKEY_DPI_MATRIX:-0}" = 1 ]; then
  : "${1:?specify the evidence directory for DPI matrix}"
  cat > "$out/screen.json" <<'EOF'
{"screens":[{"name":"display","x":0,"y":0,"width":1920,"height":1080,"logicalDpi":96,"logicalBaseDpi":96,"devicePixelRatio":1}]}
EOF
  for scale in 1 1.25 1.5 2; do
    dest="$1/scale-$scale"
    mkdir -p "$dest"
    printf '1920x1080, Qt scale %s\n' "$scale"
    QT_QPA_PLATFORM="offscreen:configfile=$out/screen.json" QT_SCALE_FACTOR="$scale" \
      "$out/panel" "$dest"
  done
else
  QT_QPA_PLATFORM=offscreen "$out/panel" "$@"
fi
