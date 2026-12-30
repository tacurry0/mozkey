// Copyright 2010-2021, Google Inc.
// All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#ifndef MOZC_WIN32_TIP_TIP_THREAD_CONTEXT_H_
#define MOZC_WIN32_TIP_TIP_THREAD_CONTEXT_H_

#include <msctf.h>
#include <wil/com.h>

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "win32/tip/tip_input_mode_manager.h"

namespace mozc {
namespace win32 {
namespace tsf {

class TipThreadContext {
 public:
  TipThreadContext();

  TipInputModeManager* GetInputModeManager() { return &input_mode_manager_; }

  int32_t GetFocusRevision() const { return focus_revision_; }
  void IncrementFocusRevision();

  // This epoch only applies to the new reading preview, not to the existing
  // focus revision for history/Zenz. No document text participates.
  void InvalidateRekeyLiveTextOwner();
  std::optional<uint64_t> GetRekeyLiveTextOwnerGeneration(
      ITfThreadMgr* thread_manager, ITfContext* context) const;

  // Transient attestation of one successful, ordinary-scope IME commit.
  // Never persists text or records anything outside the owned result.
  struct RecentCommit {
    wil::com_ptr_nothrow<ITfRange> range;
    std::wstring original;
    uint64_t owner_generation = 0;
    uint64_t committed_at_ms = 0;
    uint64_t document_revision = 0;
    bool first_end_edit = true;
    std::wstring undo_value;
  };
  struct RecentCorrectionProposal {
    RecentCommit recent;
    std::vector<std::wstring> replacements;
    HWND owner = nullptr;
    POINT menu_position{};
  };

  const std::optional<RecentCommit>& recent_commit() const {
    return recent_commit_;
  }
  void RememberRecentCommit(RecentCommit commit) {
    recent_commit_ = std::move(commit);
  }
  void ClearRecentCommit() { recent_commit_.reset(); }
  std::optional<RecentCommit> TakeRecentCommit() {
    return std::exchange(recent_commit_, std::nullopt);
  }
  bool recent_proposal_open() const { return recent_proposal_open_; }
  void SetRecentProposalOpen(bool open) { recent_proposal_open_ = open; }
  uint64_t recent_document_revision() const { return recent_document_revision_; }
  void BumpRecentDocumentRevision() { ++recent_document_revision_; }
  void MarkRecentCommitEditObserved() {
    if (recent_commit_) {
      recent_commit_->first_end_edit = false;
      recent_commit_->document_revision = recent_document_revision_;
    }
  }

  void set_use_async_lock_in_key_handler(bool value) {
    use_async_lock_in_key_handler_ = value;
  }
  bool use_async_lock_in_key_handler() const {
    return use_async_lock_in_key_handler_;
  }

 private:
  TipInputModeManager input_mode_manager_;
  int32_t focus_revision_ = 0;
  uint64_t rekey_live_text_owner_generation_ = 1;
  std::optional<RecentCommit> recent_commit_;
  uint64_t recent_document_revision_ = 1;
  bool recent_proposal_open_ = false;

  // A workaround for MS Word's failure mode.
  // See https://github.com/google/mozc/issues/819 for details.
  // TODO(https://github.com/google/mozc/issues/821): Remove this workaround.
  bool use_async_lock_in_key_handler_ = false;
};

}  // namespace tsf
}  // namespace win32
}  // namespace mozc

#endif  // MOZC_WIN32_TIP_TIP_THREAD_CONTEXT_H_
