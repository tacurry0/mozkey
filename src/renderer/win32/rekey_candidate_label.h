// Copyright 2026. Distributed under the project's BSD-3-Clause license.
#ifndef MOZC_RENDERER_WIN32_REKEY_CANDIDATE_LABEL_H_
#define MOZC_RENDERER_WIN32_REKEY_CANDIDATE_LABEL_H_

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace mozc::renderer::win32 {
// Compute once per layout, never per row. Round at the monitor DPI.
constexpr int RekeyExtraPadding(uint32_t extra, uint32_t dpi) {
  return static_cast<int>((std::min<uint32_t>(extra, 6) *
                           static_cast<uint64_t>(dpi) + 48) / 96);
}

// Use the existing description column for both measurement and drawing.
// Do not rewrite the underlying candidate, annotation, pin or shortcut.
// The view borrows its input unless a known label matches.
constexpr std::string_view RekeyCandidateLabel(std::string_view description) {
  if (description == "Zenz 学習") return "AI 学習";
  if (!description.starts_with("Rekey ")) return description;
  if (description == "Rekey 読み補正") return "読み補正";
  if (description == "Rekey 表現") return "表現提案";
  if (description == "Rekey 予測") return "文の予測";
  if (description == "Rekey 定型文") return "定型文";
  if (description == "Rekey 絵文字") return "絵文字";
  if (description == "Rekey 顔文字") return "顔文字";
  if (description == "Rekey 日付") return "日付";
  if (description == "Rekey 計算・単位") return "計算・単位";
  return description;
}
}  // namespace mozc::renderer::win32
#endif  // MOZC_RENDERER_WIN32_REKEY_CANDIDATE_LABEL_H_
