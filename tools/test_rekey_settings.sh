#!/usr/bin/env bash
# Qt6 component fixture. The real .ui file, translations, navigation and theme
# implementation run, with stubbed actions and a plain table for the unrelated
# CharacterFormEditor; this is NOT a full IME or Windows integration test.
set -eu
cd "$(dirname "$0")/.."
build="$(mktemp -d)"
trap 'rm -rf -- "$build"' EXIT
out="${1:-$build}"
mkdir -p "$out" "$build/gui/config_dialog"
printf '%s\n' '#include <QTableWidget>' 'using CharacterFormEditor = QTableWidget;' >"$build/gui/config_dialog/character_form_editor.h"
ui=src/gui/config_dialog
"${UIC:-uic}" "$ui/config_dialog.ui" -o "$build/ui_config_dialog.h"
"${CXX:-c++}" -std=c++20 -Wall -Wextra -Werror -I"$build" -Isrc \
  "$ui/rekey_settings.cc" "$ui/rekey_theme.cc" tools/tests/rekey_settings_smoke.cc \
  $(pkg-config --cflags --libs Qt6Widgets Qt6Test) -o "$build/smoke"
for mode in light dark; do
  for scale in 1 1.25 1.5 2; do
    QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR="$scale" "$build/smoke" \
       "$ui/config_dialog_ja.qm" "$out" "$mode"
  done
done
