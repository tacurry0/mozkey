#ifndef MOZC_REWRITER_REKEY_TEMPLATE_REWRITER_H_
#define MOZC_REWRITER_REKEY_TEMPLATE_REWRITER_H_

#include <mutex>
#include <optional>

#include "converter/segments.h"
#include "dictionary/dictionary_interface.h"
#include "dictionary/pos_matcher.h"
#include "rewriter/rekey_stats.h"
#include "rewriter/rewriter_interface.h"

namespace mozc {

// Explicit, local-only phrase shortcuts. Never changes the top candidate.
class RekeyTemplateRewriter final : public RewriterInterface {
 public:
  RekeyTemplateRewriter() = default;
  explicit RekeyTemplateRewriter(dictionary::PosMatcher pos) : pos_(pos) {}
  RekeyTemplateRewriter(dictionary::PosMatcher pos,
                        const dictionary::DictionaryInterface& dictionary)
      : pos_(pos), dictionary_(&dictionary) {}
  int capability(const ConversionRequest& request) const override;
  std::optional<ResizeSegmentsRequest> CheckResizeSegmentsRequest(
      const ConversionRequest& request,
      const Segments& segments) const override;
  bool Rewrite(const ConversionRequest& request, Segments* segments) const override;
  void Finish(const ConversionRequest& request, const Segments& segments) override;
  bool Sync() override;

 private:
  friend class RekeyTemplateRewriterTestPeer;
  std::optional<dictionary::PosMatcher> pos_;
  const dictionary::DictionaryInterface* dictionary_ = nullptr;
  std::mutex stats_mutex_;
  std::mutex sync_mutex_;
  rekey_tools::Pending pending_;
};

}  // namespace mozc

#endif  // MOZC_REWRITER_REKEY_TEMPLATE_REWRITER_H_
