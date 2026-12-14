#include "rewriter/rekey_template_rewriter.h"

#include <string>

#include "converter/candidate.h"
#include "converter/segments.h"
#include "protocol/commands.pb.h"
#include "request/conversion_request.h"
#include "testing/gunit.h"

namespace mozc {
namespace {

void AddSegment(Segments* segments, const std::string& key) {
  Segment* segment = segments->push_back_segment();
  segment->set_key(key);
  auto* candidate = segment->add_candidate();
  candidate->key = key;
  candidate->content_key = key;
  candidate->value = key;
  candidate->content_value = key;
}

TEST(RekeyTemplateRewriterTest, ExplicitShortcutPreservesNormalCandidate) {
  RekeyTemplateRewriter rewriter;
  const ConversionRequest request;
  Segments segments;
  AddSegment(&segments, "ていけい");
  ASSERT_TRUE(rewriter.Rewrite(request, &segments));
  const auto& segment = segments.conversion_segment(0);
  ASSERT_EQ(segment.candidates_size(), 4);
  EXPECT_EQ(segment.candidate(0).value, "ていけい");
  EXPECT_EQ(segment.candidate(1).value, "お世話になっております。");
  EXPECT_EQ(segment.candidate(1).description, "Rekey 定型文");
  EXPECT_FALSE(rewriter.Rewrite(request, &segments));
}

TEST(RekeyTemplateRewriterTest, CustomPhraseHonorsPrivacyAndOrdering) {
  config::Config config;
  auto* phrase = config.add_rekey_phrases();
  phrase->set_reading("れんらく");
  phrase->set_phrase("折り返しご連絡します。");
  RekeyTemplateRewriter rewriter;
  Segments segments;
  AddSegment(&segments, "れんらく");
  config.set_incognito_mode(true);
  EXPECT_FALSE(rewriter.Rewrite(
      ConversionRequestBuilder().SetConfig(config).Build(), &segments));
  config.set_incognito_mode(false);
  ASSERT_TRUE(rewriter.Rewrite(
      ConversionRequestBuilder().SetConfig(config).Build(), &segments));
  EXPECT_EQ(segments.conversion_segment(0).candidate(1).value, phrase->phrase());
}

TEST(RekeyTemplateRewriterTest, OrdinaryInputUnchanged) {
  RekeyTemplateRewriter rewriter;
  const ConversionRequest request;
  Segments segments;
  AddSegment(&segments, "おせわ");
  EXPECT_FALSE(rewriter.Rewrite(request, &segments));
  EXPECT_EQ(segments.conversion_segment(0).candidates_size(), 1);
}

TEST(RekeyTemplateRewriterTest, PrivateInputDoesNotExpand) {
  RekeyTemplateRewriter rewriter;
  commands::Context context;
  context.set_is_private_input(true);
  const auto request = ConversionRequestBuilder().SetContext(context).Build();
  Segments segments;
  AddSegment(&segments, "ていけい");
  EXPECT_FALSE(rewriter.Rewrite(request, &segments));
  AddSegment(&segments, "かくにん");
  EXPECT_FALSE(rewriter.CheckResizeSegmentsRequest(request, segments).has_value());
}

TEST(RekeyTemplateRewriterTest, ExplicitShortcutCanMergeSegments) {
  RekeyTemplateRewriter rewriter;
  const ConversionRequest request;
  Segments segments;
  AddSegment(&segments, "ていけい");
  AddSegment(&segments, "かくにん");
  const auto result = rewriter.CheckResizeSegmentsRequest(request, segments);
  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(result->segment_sizes[0], 8);
}

}  // namespace
}  // namespace mozc
