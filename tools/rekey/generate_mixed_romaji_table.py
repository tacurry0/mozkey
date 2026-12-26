"""Generate the bounded hiragana-only lookup from Mozc's existing Roman table."""
from pathlib import Path
import hashlib
import re
import sys

src = Path(sys.argv[1])
out = Path(sys.argv[2])
rows = []
for line in src.read_text(encoding="utf8").splitlines():
    words = line.split("\t")
    if len(words) != 2:
        continue
    raw, kana = words
    if re.fullmatch(r"[a-z]{1,4}", raw) and re.fullmatch(r"[ぁ-ゖ]{1,3}", kana):
        rows.append((raw, kana))
rows = sorted(set(rows))
lines = [
    "// Generated from src/data/preedit/romanji-hiragana.tsv; same license as Mozc.",
    "// SHA-256: " + hashlib.sha256(src.read_bytes()).hexdigest(),
    "#ifndef MOZC_ENGINE_REKEY_MIXED_ROMAJI_TABLE_H_",
    "#define MOZC_ENGINE_REKEY_MIXED_ROMAJI_TABLE_H_",
    "#include <string_view>",
    "namespace mozc::engine::rekey_mixed {",
    "struct RomanUnit { std::string_view roman; std::string_view kana; };",
    "inline constexpr RomanUnit kRomanUnits[] = {",
]
lines += [f'    {{"{raw}", "{kana}"}},' for raw, kana in sorted(rows)]
lines += ["};", "}  // namespace mozc::engine::rekey_mixed", "#endif"]
out.write_text("\n".join(lines) + "\n", encoding="utf8")
print(f"{len(rows)} actual Roman-to-hiragana entries")
