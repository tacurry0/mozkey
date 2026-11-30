#ifndef MOZC_REWRITER_REKEY_TEMPLATE_REWRITER_H_
#define MOZC_REWRITER_REKEY_TEMPLATE_REWRITER_H_

#include <optional>

#include "converter/segments.h"
#include "rewriter/rewriter_interface.h"

namespace mozc {

// Explicit, local-only phrase shortcuts. Never changes the top candidate.
class RekeyTemplateRewriter final : public RewriterInterface {
 public:
  std::optional<ResizeSegmentsRequest> CheckResizeSegmentsRequest(
      const ConversionRequest& request,
      const Segments& segments) const override;
  bool Rewrite(const ConversionRequest& request, Segments* segments) const override;
};

}  // namespace mozc

#endif  // MOZC_REWRITER_REKEY_TEMPLATE_REWRITER_H_
