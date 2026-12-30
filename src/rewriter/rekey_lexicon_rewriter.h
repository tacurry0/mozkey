// Copyright 2026 Rekey contributors. See LICENSE.
#ifndef MOZC_REWRITER_REKEY_LEXICON_REWRITER_H_
#define MOZC_REWRITER_REKEY_LEXICON_REWRITER_H_

#include "rewriter/rekey_lexicon_store.h"
#include "rewriter/rewriter_interface.h"

namespace mozc {

class RekeyLexiconRewriter final : public RewriterInterface {
 public:
  explicit RekeyLexiconRewriter(
      rekey::LexiconStore& store = rekey::SharedLexiconStore())
      : store_(store) {}

  int capability(const ConversionRequest& request) const override;
  bool Rewrite(const ConversionRequest& request,
               Segments* segments) const override;
  void Finish(const ConversionRequest& request,
              const Segments& segments) override;
  void Revert(const Segments& segments) override {
    store_.FinishUndo(segments.revert_id(), true);
  }
  void DiscardRevert(const Segments& segments) override {
    store_.FinishUndo(segments.revert_id(), false);
  }
  bool Sync() override { return store_.Sync(); }
  void Clear() override { store_.Clear(); }

 private:
  rekey::LexiconStore& store_;
};

}  // namespace mozc
#endif  // MOZC_REWRITER_REKEY_LEXICON_REWRITER_H_
