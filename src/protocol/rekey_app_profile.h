// Copyright 2026 Rekey contributors. See LICENSE.
#ifndef MOZC_PROTOCOL_REKEY_APP_PROFILE_H_
#define MOZC_PROTOCOL_REKEY_APP_PROFILE_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace mozc::rekey {

inline constexpr size_t kMaxSnapshotBytes = 8192;
inline constexpr int kMaxAppProfiles = 32;
inline constexpr int kMaxAppName = 96;
inline constexpr uint32_t kLastAppStyle = 5;

// No executable paths, globs, arguments, or environment expansions. Match a
// deliberately narrow, case-insensitive Windows basename (including ".exe").
inline std::string AppBasename(std::string_view name) {
  if (name.size() <= 4 || name.size() > kMaxAppName ||
      name.front() == ' ' || name.front() == '.') return {};
  std::string result;
  result.reserve(name.size());
  for (char c : name) {
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
          c == '-' || c == '_' || c == ' ' || c == '.')) return {};
    result.push_back(c);
  }
  if (!result.ends_with(".exe") || result.find("..") != std::string::npos)
    return {};
  return result;
}

// Local routing token only. Not a secret or proof of process identity; never
// use for access control, keyboard capture or to relax any privacy policy.
inline uint64_t AppScope(std::string_view name) {
  const std::string canonical = AppBasename(name);
  if (canonical.empty()) return 0;
  uint64_t hash = 14695981039346656037ull;
  for (const unsigned char c : canonical) {
    hash = (hash ^ c) * 1099511628211ull;
  }
  return hash;
}

}  // namespace mozc::rekey
#endif  // MOZC_PROTOCOL_REKEY_APP_PROFILE_H_
