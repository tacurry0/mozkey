// Copyright 2026 Rekey contributors. See LICENSE.
#ifndef MOZC_REWRITER_REKEY_LEXICON_STORE_H_
#define MOZC_REWRITER_REKEY_LEXICON_STORE_H_

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "rewriter/rekey_lexicon.h"

namespace mozc::rekey {

// The IME server is the sole writer. Administrative UI operations use
// compare-and-swap over local IPC, never direct file replacement.
class LexiconStore {
 public:
  explicit LexiconStore(std::string profile_dir);
  // Only these three operations run on the conversion path (memory only).
  int Count(Selection key) const;
  void Learn(Selection key, uint64_t undo_id);
  void FinishUndo(uint64_t undo_id, bool undo);

  std::optional<std::string> Snapshot() const;
  bool Replace(std::string_view expected, std::string_view replacement);
  bool Sync();
  bool Clear();

 private:
  bool Save(const Counts& counts) const;

  const std::string path_;
  std::mutex persist_mu_;  // Acquire before mu_; only for disk operations.
  mutable std::mutex mu_;
  SelectionHistory history_;
  bool healthy_ = false;
  bool dirty_ = false;
};

LexiconStore& SharedLexiconStore();

}  // namespace mozc::rekey
#endif  // MOZC_REWRITER_REKEY_LEXICON_STORE_H_
