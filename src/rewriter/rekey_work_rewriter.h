// Copyright 2026 Rekey contributors. BSD-3-Clause (see LICENSE).
#ifndef MOZC_REWRITER_REKEY_WORK_REWRITER_H_
#define MOZC_REWRITER_REKEY_WORK_REWRITER_H_

#include "rewriter/rewriter_interface.h"

namespace mozc {

// Adds deterministic, non-top candidates to a complete current composition.
// No global date anchor, text history or mutable per-session state.
class RekeyWorkRewriter final : public RewriterInterface {
 public:
  int capability(const ConversionRequest& request) const override;
  bool Rewrite(const ConversionRequest& request, Segments* segments) const override;
};

}  // namespace mozc
#endif  // MOZC_REWRITER_REKEY_WORK_REWRITER_H_
