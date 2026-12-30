// Licensed under the same terms as Mozc.
#ifndef MOZC_REWRITER_REKEY_CORRECTION_REWRITER_H_
#define MOZC_REWRITER_REKEY_CORRECTION_REWRITER_H_

#include "converter/segments.h"
#include "dictionary/dictionary_interface.h"
#include "dictionary/pos_matcher.h"
#include "request/conversion_request.h"
#include "rewriter/rewriter_interface.h"

namespace mozc {

// Offers one optional alternative below native rank zero. No resegmentation,
// forced commit, new history, or read/write of previously committed text.
class RekeyCorrectionRewriter final : public RewriterInterface {
 public:
  RekeyCorrectionRewriter(const dictionary::DictionaryInterface& dictionary,
                          dictionary::PosMatcher pos)
      : dictionary_(dictionary), pos_(pos) {}

  int capability(const ConversionRequest& request) const override;
  bool Rewrite(const ConversionRequest& request,
               Segments* segments) const override;

 private:
  const dictionary::DictionaryInterface& dictionary_;
  dictionary::PosMatcher pos_;
};

}  // namespace mozc
#endif  // MOZC_REWRITER_REKEY_CORRECTION_REWRITER_H_
