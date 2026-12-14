// Copyright 2026 Rekey contributors. See LICENSE.
#include "rewriter/rekey_lexicon_store.h"

#include <ios>
#include <utility>

#include "absl/base/no_destructor.h"
#include "absl/random/random.h"
#include "absl/status/status.h"
#include "base/file_stream.h"
#include "base/file_util.h"
#include "base/system_util.h"

namespace mozc::rekey {

LexiconStore& SharedLexiconStore() {
  static absl::NoDestructor<LexiconStore> store(
      SystemUtil::GetUserProfileDirectory());
  return *store;
}

LexiconStore::LexiconStore(std::string dir)
    : path_(dir.empty() ? std::string() :
            FileUtil::JoinPath(dir, "rekey_lexicon_v1.dat")) {
  if (path_.empty()) return;
  const auto exists = FileUtil::FileExists(path_);
  if (!exists.ok()) {
    healthy_ = absl::IsNotFound(exists);
    return;
  }
  // Bounded read; do not overwrite a corrupt or newer file on failure.
  InputFileStream input(path_, std::ios::binary);
  if (!input) return;
  std::string bytes(kMaxSnapshotBytes + 1, '\0');
  input.read(bytes.data(), bytes.size());
  if (input.bad() || !input.eof()) return;
  bytes.resize(input.gcount());
  if (auto counts = DecodeCounts(bytes)) {
    history_.Reset(std::move(*counts));
    healthy_ = true;
  }
}

int LexiconStore::Count(Selection key) const {
  std::lock_guard lock(mu_);
  return history_.Count(key);
}

void LexiconStore::Learn(Selection key, uint64_t undo_id) {
  std::lock_guard lock(mu_);
  if (healthy_ && history_.Learn(key, undo_id)) dirty_ = true;
}

void LexiconStore::FinishUndo(uint64_t undo_id, bool undo) {
  std::lock_guard lock(mu_);
  if (history_.FinishUndo(undo_id, undo)) dirty_ = true;
}

std::optional<std::string> LexiconStore::Snapshot() const {
  std::lock_guard lock(mu_);
  if (!healthy_) return std::nullopt;
  return EncodeCounts(history_.counts());
}

bool LexiconStore::Save(const Counts& counts) const {
  if (path_.empty()) return false;
  if (counts.empty()) return FileUtil::UnlinkIfExists(path_).ok();
  // Use a fresh sibling and atomic rename. Never truncate an existing
  // profile file or follow a predictable .tmp path.
  absl::BitGen random;
  const std::string temp = path_ + "." + std::to_string(random()) + ".tmp";
  if (!absl::IsNotFound(FileUtil::FileExists(temp))) return false;
  if (!FileUtil::SetContents(temp, EncodeCounts(counts)).ok() ||
      !FileUtil::AtomicRename(temp, path_).ok()) {
    FileUtil::UnlinkIfExists(temp).IgnoreError();
    return false;
  }
  return true;
}

bool LexiconStore::Replace(std::string_view expected,
                           std::string_view replacement) {
  auto counts = DecodeCounts(replacement);
  if (!counts) return false;
  std::lock_guard persist(persist_mu_);
  std::lock_guard lock(mu_);
  if (!healthy_ || expected != EncodeCounts(history_.counts()) ||
      !Save(*counts)) return false;
  history_.Reset(std::move(*counts));
  dirty_ = false;
  return true;
}

bool LexiconStore::Sync() {
  // An ordinary focus-change sync need not block the next conversion
  // behind disk IO. New in-memory changes set dirty_ again while saving.
  std::lock_guard persist(persist_mu_);
  Counts snapshot;
  {
    std::lock_guard lock(mu_);
    if (!dirty_ || !healthy_) return healthy_;
    snapshot = history_.counts();
    dirty_ = false;
  }
  if (Save(snapshot)) return true;
  std::lock_guard lock(mu_);
  dirty_ = true;
  return false;
}

bool LexiconStore::Clear() {
  std::lock_guard persist(persist_mu_);
  std::lock_guard lock(mu_);
  history_.Reset({});
  // Explicit clear is the only supported way to remove a damaged snapshot.
  healthy_ = Save({});
  dirty_ = !healthy_;
  return healthy_;
}

}  // namespace mozc::rekey
