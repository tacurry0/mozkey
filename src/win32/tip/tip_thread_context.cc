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

#include "win32/tip/tip_thread_context.h"

#include <cstdint>
#include <limits>
#include <optional>

#include <wil/com.h>

#include "base/win32/win_util.h"
#include "win32/tip/tip_input_mode_manager.h"

namespace mozc {
namespace win32 {
namespace tsf {

namespace {

TipInputModeManager::Config GetConfig() {
  TipInputModeManager::Config config;
  config.use_global_mode = WinUtil::IsPerUserInputSettingsEnabled();
  return config;
}

}  // namespace

TipThreadContext::TipThreadContext() : input_mode_manager_(GetConfig()) {}

void TipThreadContext::IncrementFocusRevision() {
  if (focus_revision_ < std::numeric_limits<int32_t>::max()) {
    focus_revision_++;
  } else {
    focus_revision_ = 0;
  }
}

void TipThreadContext::InvalidateRekeyLiveTextOwner() {
  ClearRecentCommit();
  if (rekey_live_text_owner_generation_ != 0 &&
      rekey_live_text_owner_generation_ != std::numeric_limits<uint64_t>::max()) {
    ++rekey_live_text_owner_generation_;
  } else {
    // Never attest with a repeated epoch, even after theoretical overflow.
    rekey_live_text_owner_generation_ = 0;
  }
}

std::optional<uint64_t> TipThreadContext::GetRekeyLiveTextOwnerGeneration(
    ITfThreadMgr* thread_manager, ITfContext* context) const {
  if (!thread_manager || !context || rekey_live_text_owner_generation_ == 0 ||
      use_async_lock_in_key_handler_) {
    return std::nullopt;
  }
  BOOL foreground = FALSE;
  wil::com_ptr_nothrow<ITfDocumentMgr> active_document;
  wil::com_ptr_nothrow<ITfContext> active_context;
  if (FAILED(thread_manager->IsThreadFocus(&foreground)) || !foreground ||
      FAILED(thread_manager->GetFocus(&active_document)) || !active_document ||
      FAILED(active_document->GetTop(&active_context)) || !active_context) {
    return std::nullopt;
  }
  // Use QueryInterface, not a base cast; context interfaces may be proxies.
  wil::com_ptr_nothrow<IUnknown> live_owner;
  wil::com_ptr_nothrow<IUnknown> supplied_owner;
  if (FAILED(active_context->QueryInterface(IID_PPV_ARGS(live_owner.put()))) ||
      FAILED(context->QueryInterface(IID_PPV_ARGS(supplied_owner.put()))) ||
      !live_owner || live_owner.get() != supplied_owner.get()) {
    return std::nullopt;
  }
  return rekey_live_text_owner_generation_;
}

}  // namespace tsf
}  // namespace win32
}  // namespace mozc
