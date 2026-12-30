// Licensed under the same terms as Mozc.
#include "engine/rekey_mixed_romaji.h"
#include "gtest/gtest.h"
namespace mozc::engine::rekey_mixed {
TEST(RekeyMixedRomajiTest, PhysicalReadingAndGrammar) {
  for(const auto& [reading,raw,expected]:std::array<std::array<View,3>,5>{{
    {"yろしく","yroshiku","よろしく"},
    {"あrがとうございます","argatougozaimasu","ありがとうございます"},
    {"かくにんしてくdさい","kakuninshitekudsai","確認してください"},
    {"ほうこkしました","houkoksimasita","報告しました"},
    {"かくにんしないでくdさい","kakuninshinaidekudsai","確認しないでください"},
  }}){
    auto found=Find(reading,raw);
    ASSERT_TRUE(found);
    EXPECT_EQ(found->surface,expected);
  }
}
TEST(RekeyMixedRomajiTest, TwoConsonantPhysicalOnsets) {
  for(const auto& [reading,raw,surface,onset]:std::array<std::array<View,4>,3>{{
    {"かくにんshてください","kakuninnshtekudasai","確認してください","sh"},
    {"かくにんshないでください","kakuninnshnaidekudasai","確認しないでください","sh"},
    {"syつりょくします","sytsuryokushimasu","出力します","sy"},
  }}) {
    const auto repair=Find(reading,raw);
    ASSERT_TRUE(repair);
    EXPECT_EQ(repair->surface,surface);
    EXPECT_EQ(repair->literal,onset);
  }
  EXPECT_FALSE(Find("かくにんsてkください","kakuninste kkudasai"));
  EXPECT_FALSE(Find("かくにんshてください","kakuninnshitekudasai"));
  EXPECT_FALSE(Find("かくにんshて","kakuninnshte"));
  EXPECT_FALSE(Find("かくにんshてくださいx","kakuninnshtekudasaix"));
}
TEST(RekeyMixedRomajiTest, TwoSeparatedOmissionsRequireExactNativeRuns) {
  const auto r=Find("かくにんshてくdさい","kakuninnshtekudsai");
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"確認してください");
  ASSERT_EQ(r->onset_count,2);
  EXPECT_EQ(r->onsets[0],"sh");EXPECT_EQ(r->onsets[1],"d");
  EXPECT_TRUE(NativeOnsetsMatch("確認shてくdさい",*r));
  EXPECT_FALSE(NativeOnsetsMatch("確認shdてください",*r));
  EXPECT_FALSE(NativeOnsetsMatch("確認sてhくdさい",*r));
  EXPECT_FALSE(NativeOnsetsMatch("確認dてくshさい",*r));
  EXPECT_FALSE(NativeOnsetsMatch("確認shてくdさいx",*r));
  EXPECT_TRUE(NativeAsciiRunsEqual("かくにんshて","確認shて"));
  EXPECT_FALSE(NativeAsciiRunsEqual("かくにん","確認sh"));
  EXPECT_FALSE(NativeAsciiRunsEqual("shて","て"));
  EXPECT_FALSE(Find("かくにんshてくdさい","kakuninnshitekudsai"));
  EXPECT_FALSE(Find("かくにんshてくdさい","kakuninnshtekudasai"));
  EXPECT_FALSE(Find("yろsく","yrosku"));
}

TEST(RekeyMixedRomajiTest, SessionRawShapeAdmitsSettledDigraphAndTwoOnsets) {
  EXPECT_TRUE(EligibleRawReadingShape("yろしく"));
  EXPECT_TRUE(EligibleRawReadingShape("かくにんshてください"));
  EXPECT_TRUE(EligibleRawReadingShape("かくにんshてくdさい"));
  EXPECT_TRUE(EligibleRawReadingShape("せっていないようをかくにんshてくdさい"));
  EXPECT_FALSE(EligibleRawReadingShape("確認shてください"));
  EXPECT_FALSE(EligibleRawReadingShape("かくにんshてk"));
  EXPECT_FALSE(EligibleRawReadingShape("かくにんsh0てください"));
  EXPECT_FALSE(EligibleRawReadingShape("かくにんshてくdさiい"));
  EXPECT_FALSE(EligibleRawReadingShape("かくにんshdてください"));
  EXPECT_FALSE(EligibleRawReadingShape("かくにんしてくだい"));
}
TEST(RekeyMixedRomajiTest, MixedSuffixRequiresCleanParticleAndExactRawSplit) {
  const std::string prefix="せっていないようを";
  const std::string reading=prefix+"かくにんshてくdさい";
  const std::string raw="setteinaiyouwokakuninnshtekudsai";
  const auto result=FindSuffixAtBoundary(reading,raw,prefix.size());
  ASSERT_TRUE(result);
  EXPECT_EQ(result->surface,"確認してください");
  EXPECT_EQ(result->onset_count,2);
  EXPECT_FALSE(Find(reading,raw));
  EXPECT_FALSE(FindSuffixAtBoundary(reading,raw,prefix.size()-3));
  EXPECT_FALSE(FindSuffixAtBoundary(reading,raw,prefix.size()+1));
  EXPECT_FALSE(FindSuffixAtBoundary(reading,"setteinaiyougakakuninnshtekudsai",prefix.size()));
  EXPECT_FALSE(FindSuffixAtBoundary("せっていないようがかくにんshてくdさい","setteinaiyougakakuninnshtekudsai",prefix.size()));
  EXPECT_FALSE(FindSuffixAtBoundary(reading,raw+"0",prefix.size()));
}
TEST(RekeyMixedRomajiTest, HonorificSuffixRequiresUnchangedNativeHead) {
  for(const auto& [reading,raw,expected,head]:std::array<std::array<View,4>,4>{{
      {"ごかくにんくdさい","gokakuninnkudsai","ご確認ください","ご確認"},
      {"ごれんらくいただけまsか","gorenrakuitadakemaska","ご連絡いただけますか","ご連絡"},
      {"おしらせくdさい","oshirasekudsai","お知らせください","お知らせ"},
      {"おおくりいただけまsか","ookuriitadakemaska","お送りいただけますか","お送り"},
  }}){
    auto got=Find(reading,raw);
    ASSERT_TRUE(got)<<reading;
    EXPECT_EQ(got->surface,expected);
    EXPECT_EQ(got->preserved_head,head);
    const auto tail=reading.substr(reading.find("くdさい")!=View::npos?
        reading.find("くdさい"):reading.find("いただけまsか"));
    EXPECT_TRUE(NativeOnsetsMatch(std::string(head)+std::string(tail),*got));
    EXPECT_FALSE(NativeOnsetsMatch(std::string("別の語")+std::string(tail),*got));
    EXPECT_FALSE(Find(reading,std::string(raw)+"0"));
  }
  EXPECT_FALSE(Find("ごかkにんください","gokaknin-kudasai"));
  EXPECT_FALSE(Find("ごかkにんください","gokakninnkudasai"));
  EXPECT_FALSE(Find("ごかくにんくdさ","gokakuninnkudsa"));
  EXPECT_FALSE(Find("ごかくにんくdさい","gokakuninnkudasai"));
  EXPECT_FALSE(Find("ごかくにんくdさい","gokakuninnkudsai0"));
  const auto suffix=FindSuffixAtBoundary("しりょうをごかくにんくdさい",
      "shiryouwogokakuninnkudsai",View("しりょうを").size());
  ASSERT_TRUE(suffix);
  EXPECT_EQ(suffix->surface,"ご確認ください");
  EXPECT_EQ(suffix->preserved_head,"ご確認");
}
TEST(RekeyMixedRomajiTest, ProductiveTailRequiresCleanSplit) {
  const View prefix="しりょうをけんさく";
  const std::string reading=std::string(prefix)+"shてくdさい";
  const std::string raw="shiryouwokensakushtekudsai";
  ASSERT_FALSE(Find(reading,raw));
  auto result=FindGrammarTailAtBoundary(reading,raw,prefix.size());
  ASSERT_TRUE(result);EXPECT_EQ(result->surface,"してください");
  EXPECT_EQ(result->onset_count,2);
  EXPECT_FALSE(FindGrammarTailAtBoundary(reading,raw,prefix.size()-1));
  EXPECT_FALSE(FindGrammarTailAtBoundary(reading,raw+"0",prefix.size()));
  EXPECT_FALSE(FindGrammarTailAtBoundary(reading,
      "shiryouwokensakushitekudasai",prefix.size()));
  EXPECT_FALSE(FindGrammarTailAtBoundary("しりょうwけんさくshてくdさい",
      "shiryouwkensakushtekudsai",View("しりょうwけんさく").size()));
  auto negative=FindGrammarTailAtBoundary("けんさくしていまsんでした",
      "kensakushiteimasndeshita",View("けんさく").size());
  ASSERT_TRUE(negative);EXPECT_EQ(negative->surface,"していませんでした");
}

TEST(RekeyMixedRomajiTest, ProductivePlansAndPermissionPreservePolarity) {
  const View prefix="しりょうをけんさく";
  for(const auto& [tail,raw,expected]:std::array<std::array<View,3>,11>{{
    {"するよていdす","suruyoteidsu","する予定です"},
    {"するひつようがありmす","suruhitsuyougaarimsu","する必要があります"},
    {"するひつようはありmせん","suruhitsuyouhaarimsen","する必要はありません"},
    {"することができまsんでした","surukotogadekimasndeshita","することができませんでした"},
    {"してもよろしいdしょうか","shitemoyoroshiidshouka","してもよろしいでしょうか"},
    {"しておりまsた","shiteorimasta","しておりました"},
    {"しなければなりmせん","shinakerebanarimsen","しなければなりません"},
    {"してはいけmせん","shitehaikemsen","してはいけません"},
    {"しなくてもだいじょうぶdす","shinakutemodaijoubudsu","しなくても大丈夫です"},
    {"するようにしてくdさい","suruyounishitekudsai","するようにしてください"},
    {"してしまいもうしわけありmせん","shiteshimaimoushiwakearimsen","してしまい申し訳ありません"}
  }}){
    const auto reading=std::string(prefix)+std::string(tail),physical="shiryouwokensaku"+std::string(raw);
    auto got=FindGrammarTailAtBoundary(reading,physical,prefix.size());
    ASSERT_TRUE(got)<<tail;EXPECT_EQ(got->surface,expected);
    EXPECT_FALSE(FindGrammarTailAtBoundary(reading,physical,prefix.size()-1));
    EXPECT_FALSE(FindGrammarTailAtBoundary(reading,physical+"0",prefix.size()));
    EXPECT_FALSE(FindGrammarTailAtBoundary(reading,physical,prefix.size(),true));
  }
}
TEST(RekeyMixedRomajiTest, ProductiveHumbleDecisionsAndOngoingWork) {
  const View prefix="しりょうをけんさく";
  for(const auto& [tail,raw,expected]:std::array<std::array<View,3>,12>{{
    {"させていただきmす","saseteitadakimsu","させていただきます"},
    {"させていただきまsた","saseteitadakimasta","させていただきました"},
    {"させていただいておりmす","saseteitadaiteorimsu","させていただいております"},
    {"させていただければさいわいdす","saseteitadakerebasaiwaidsu","させていただければ幸いです"},
    {"させていただいてもよろしいdしょうか","saseteitadaitemoyoroshiidshouka","させていただいてもよろしいでしょうか"},
    {"することになりまsた","surukotoninarimasta","することになりました"},
    {"することにしまsた","surukotonishimasta","することにしました"},
    {"することはできmせん","surukotohadekimsen","することはできません"},
    {"してまいりmす","shitemairimsu","してまいります"},
    {"していくよていdす","shiteikuyoteidsu","していく予定です"},
    {"していきたいとおもいmす","shiteikitaitoomoimsu","していきたいと思います"},
    {"していただいておりmす","shiteitadaiteorimsu","していただいております"},
  }}){
    const auto reading=std::string(prefix)+std::string(tail),physical="shiryouwokensaku"+std::string(raw);
    auto got=FindGrammarTailAtBoundary(reading,physical,prefix.size());
    ASSERT_TRUE(got)<<tail;EXPECT_EQ(got->surface,expected);
    EXPECT_FALSE(FindGrammarTailAtBoundary(reading,physical,prefix.size()-1));
    EXPECT_FALSE(FindGrammarTailAtBoundary(reading,physical+"0",prefix.size()));
    EXPECT_FALSE(FindGrammarTailAtBoundary(reading,physical,prefix.size(),true));
  }
}
TEST(RekeyMixedRomajiTest, ProductiveHonorificAndObjectRequestTail) {
  const auto fused=ProductiveActionStem("ごそうだん","ご相談");
  ASSERT_TRUE(fused);EXPECT_TRUE(fused->honorific);EXPECT_EQ(fused->reading,"そうだん");EXPECT_EQ(fused->value,"相談");
  const auto split=ProductiveActionStem("そうだん","相談","ご","御");
  ASSERT_TRUE(split);EXPECT_TRUE(split->honorific);EXPECT_EQ(split->value,"相談");
  const auto unmarked=ProductiveActionStem("ごそうだん","相談");ASSERT_TRUE(unmarked);EXPECT_FALSE(unmarked->honorific);
  EXPECT_FALSE(ProductiveActionStem("そうだん","相談","を","を"));
  const View prefix="しりょうをごそうだん";
  auto got=FindGrammarTailAtBoundary(std::string(prefix)+"くdさい","shiryouwogosoudannkudsai",prefix.size(),true);
  ASSERT_TRUE(got);EXPECT_EQ(got->surface,"ください");
  EXPECT_FALSE(FindGrammarTailAtBoundary(std::string(prefix)+"くdさい","shiryouwogosoudannkudsai",prefix.size()));
  EXPECT_FALSE(FindGrammarTailAtBoundary(std::string(prefix)+"くdさい","shiryouwogosoudannkudasai",prefix.size(),true));
  const auto req=FindGrammarTailAtBoundary("けんさくをおねがいしmす","kensakuwoonegaishimsu",View("けんさく").size());
  ASSERT_TRUE(req);EXPECT_EQ(req->surface,"をお願いします");
}
TEST(RekeyMixedRomajiTest, NativeTeTailPreservesExactSettledPrefix) {
  for(const auto& [reading,raw,head,out]:std::array<std::array<View,4>,4>{{
      {"しりょうをおくってくdさい","shiryouwookuttekudsai","しりょうをおくって","ください"},
      {"よんでおくひつようがありmす","yonndeokuhitsuyougaarimsu","よんで","おく必要があります"},
      {"みていただけまsか","miteitadakemaska","みて","いただけますか"},
      {"かいていただkますdしょうか","kaiteitadakmasudshouka","かいて","いただけますでしょうか"}}}){
    const auto found=FindGrammarTailAtBoundary(reading,raw,head.size(),false,true);
    ASSERT_TRUE(found);EXPECT_EQ(found->surface,out);
    EXPECT_FALSE(FindGrammarTailAtBoundary(reading,raw,head.size()-3,false,true));
    EXPECT_FALSE(FindGrammarTailAtBoundary(reading,std::string(raw)+"0",head.size(),false,true));
    EXPECT_TRUE(NativeOnsetsMatch(reading.substr(head.size()),*found));
  }
  EXPECT_FALSE(FindGrammarTailAtBoundary("しりょうをくdさい","shiryouwokudsai",View("しりょうを").size(),false,true));
}
TEST(RekeyMixedRomajiTest, NativeTeAspectShortTailNeedsPhysicalAndConnectorWitness) {
  auto r=FindGrammarTailAtBoundary("みていmす","miteimsu",View("みて").size(),false,true);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"います");
  auto n=FindGrammarTailAtBoundary("よんでおりmせん","yonndeorimsen",View("よんで").size(),false,true);
  ASSERT_TRUE(n);EXPECT_EQ(n->surface,"おりません");
  EXPECT_FALSE(Find("いmす","imsu"));
  EXPECT_FALSE(Find("いmす","imsu",false,false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("みていmす","miteimasu",View("みて").size(),false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("みるいmす","miruimsu",View("みる").size(),false,true));
}
TEST(RekeyMixedRomajiTest, NativeTeCompositionalReportRequiresPhysicalTailAndKeepsAspect) {
  auto p=FindGrammarTailAtBoundary("しりょうをよんでいなかったことをかくにんしまsた","shiryouwoyonndeinakattakotowokakuninnshimasta",View("しりょうをよんで").size(),false,true);
  ASSERT_TRUE(p);EXPECT_EQ(p->surface,"いなかったことを確認しました");
  auto q=FindGrammarTailAtBoundary("おくっておいたかどうかおしえてくdさい","okutteoitakadoukaoshietekudsai",View("おくって").size(),false,true);
  ASSERT_TRUE(q);EXPECT_EQ(q->surface,"おいたかどうか教えてください");
  EXPECT_FALSE(FindGrammarTailAtBoundary("おくるおいたかどうかおしえてくdさい","okuruoitakadoukaoshietekudsai",View("おくる").size(),false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("おくっておいたかどうかおしえてくdさい","okutteoitakadoukaoshietekudasai",View("おくって").size(),false,true));
  EXPECT_FALSE(Find("おいたかどうかおしえてくdさい","oitakadoukaoshietekudsai",false,false,true));
}
TEST(RekeyMixedRomajiTest, ContextualKnownActionReusesExplicitLexemeAndRegister) {
  const auto p=FindGrammarTailAtBoundary("しりょうをよんでからきょうゆうしてくdさい","shiryouwoyonndekarakyousyuushitekudsai",View("しりょうをよんで").size(),false,true);
  // Exact physical kyouyuu is required; kyousyu is not an omitted vowel.
  EXPECT_FALSE(p);
  const auto q=FindGrammarTailAtBoundary("しりょうをよんでからきょうゆうしてくdさい","shiryouwoyonndekarakyouyuushitekudsai",View("しりょうをよんで").size(),false,true);
  ASSERT_TRUE(q);EXPECT_EQ(q->surface,"から共有してください");
  EXPECT_EQ(NativeContinuationAction("さいきどうしないでください"),"再起動しないでください");
  EXPECT_TRUE(NativeContinuationAction("しらないどうさしてください").empty());
  EXPECT_TRUE(NativeContinuationAction("さいきどう").empty());
}
TEST(RekeyMixedRomajiTest, ProductiveWorkFormsKeepModalityAndPolarity) {
  EXPECT_EQ(Surface("きょうゆうしてもよろしいでしょうか"),"共有してもよろしいでしょうか");
  EXPECT_EQ(Surface("さいきどうしていませんでした"),"再起動していませんでした");
  EXPECT_EQ(Surface("せっていするひつようはありません"),"設定する必要はありません");
  auto p=Find("ほぞんしておきmす","hozonnshiteokimsu");
  ASSERT_TRUE(p);EXPECT_EQ(p->surface,"保存しておきます");
  auto q=FindGrammarTailAtBoundary("よんでからほうこくさせていただきmす","yonndekarahoukokusaseteitadakimsu",View("よんで").size(),false,true);
  ASSERT_TRUE(q);EXPECT_EQ(q->surface,"から報告させていただきます");
  EXPECT_FALSE(Find("ほぞんしておきmす","hozonnshiteokimasu"));
  EXPECT_TRUE(Surface("ほぞんしておき").empty());
}
TEST(RekeyMixedRomajiTest, DictionaryUniqueWorkActionsUseCompletePhysicalGrammar) {
  EXPECT_EQ(Surface("ちゅうしゅつしておきます"),"抽出しておきます");
  EXPECT_EQ(Surface("にんしょうしていませんでした"),"認証していませんでした");
  auto p=Find("けいさつしてくdさい","keisatsushitekudsai");
  EXPECT_FALSE(p);
  auto q=Find("ちゅうしゅつしてくdさい","chuushutsushitekudsai");
  ASSERT_TRUE(q);EXPECT_EQ(q->surface,"抽出してください");
  auto r=FindGrammarTailAtBoundary("よんでからしゅうけいしておきmす","yonndekarashuukeishiteokimsu",View("よんで").size(),false,true);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"から集計しておきます");
  EXPECT_TRUE(Surface("へんこうしておきます").empty());
  EXPECT_TRUE(Surface("ふくげんしてください").empty());
}
TEST(RekeyMixedRomajiTest, WorkActionsPreserveAdviceAndProhibition) {
  EXPECT_EQ(Surface("さいきどうしてはいけません"),"再起動してはいけません");
  EXPECT_EQ(Surface("ほぞんしなくてももんだいありません"),"保存しなくても問題ありません");
  EXPECT_EQ(Surface("かくにんしてからほうこくします"),"確認してから報告します");
  auto p=Find("しゅうけいしたほうがよいdす","shuukeishitahougayoidsu");
  ASSERT_TRUE(p);EXPECT_EQ(p->surface,"集計したほうがよいです");
  EXPECT_FALSE(Find("しゅうけいしたほうがよいdす","shuukeishitahougayoidesu"));
  EXPECT_TRUE(Surface("さいきどうしてはいけ").empty());
}
TEST(RekeyMixedRomajiTest, WorkActionsPreserveExplicitAbilityAndPlan) {
  EXPECT_EQ(Surface("にんしょうできませんでした"),"認証できませんでした");
  EXPECT_EQ(Surface("とうろくされていません"),"登録されていません");
  EXPECT_EQ(Surface("こうしんするよていはありません"),"更新する予定はありません");
  auto p=Find("しゅうけいできmす","shuukeidekimsu");
  ASSERT_TRUE(p);EXPECT_EQ(p->surface,"集計できます");
  auto r=FindGrammarTailAtBoundary("よんでからほぞんするよていdす","yonndekarahozonnsuruyoteidsu",View("よんで").size(),false,true);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"から保存する予定です");
  EXPECT_FALSE(Find("しゅうけいできmす","shuukeidekimasu"));
  EXPECT_TRUE(Surface("しゅうけいでき").empty());
}
TEST(RekeyMixedRomajiTest, NativeTeTemporalSequenceRequiresBothActions) {
  const auto p=FindGrammarTailAtBoundary("しりょうをよんでからごかくにんくdさい","shiryouwoyonndekaragokakuninnkudsai",View("しりょうをよんで").size(),false,true);
  ASSERT_TRUE(p);EXPECT_EQ(p->surface,"からご確認ください");
  const auto q=FindGrammarTailAtBoundary("かくにんしてからごれんらくいたしmす","kakuninnshitekaragorennrakuitashimsu",View("かくにん").size());
  ASSERT_TRUE(q);EXPECT_EQ(q->surface,"してからご連絡いたします");
  EXPECT_FALSE(FindGrammarTailAtBoundary("しりょうをよんでからごかくにんくdさい","shiryouwoyonndekaragokakuninnkudasai",View("しりょうをよんで").size(),false,true));
  EXPECT_FALSE(Find("からごかくにんくdさい","karagokakuninnkudsai",false,false,true));
}
TEST(RekeyMixedRomajiTest, NativeTeAspectContinuationRequiresExactTypedAction) {
  auto a=FindGrammarTailAtBoundary("しりょうをおくっていましたのでごかくにんくdさい","shiryouwookutteimashitanodegokakuninnkudsai",View("しりょうをおくって").size(),false,true);
  ASSERT_TRUE(a);EXPECT_EQ(a->surface,"いましたのでご確認ください");
  auto b=FindGrammarTailAtBoundary("よんでいなかったばあいはごれんらくいたしmす","yonndeinakattanobaaiha",View("よんで").size(),false,true);
  EXPECT_FALSE(b);
  b=FindGrammarTailAtBoundary("よんでいなかったばあいはごれんらくいたしmす","yonndeinakattabaaihagorennrakuitashimsu",View("よんで").size(),false,true);
  ASSERT_TRUE(b);EXPECT_EQ(b->surface,"いなかった場合はご連絡いたします");
  EXPECT_FALSE(FindGrammarTailAtBoundary("よんでいなかったばあいはごれんらくいたしmす","yonndeinakattabaaihagorennrakuitashimasu",View("よんで").size(),false,true));
  EXPECT_FALSE(Find("いなかったばあいはごれんらくいたしmす","inakattabaaihagorennrakuitashimsu",false,false,true));
}
TEST(RekeyMixedRomajiTest, NativePoliteOnlyAfterExactShortStem) {
  const auto r=FindGrammarTailAtBoundary("しりょうをおくりmす","shiryouwookurimsu",View("しりょうをおくり").size(),false,false,true);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"ます");
  EXPECT_FALSE(Find("mす","msu"));EXPECT_FALSE(Find("mす","msu",false,false,false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("おくりmす","okurimasu",View("おくり").size(),false,false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("おくりmす","okurimsu",View("おくり").size()));
  const auto neg=FindGrammarTailAtBoundary("よみまsんでしtか","yomimasnndeshitka",View("よみ").size(),false,false,true);
  ASSERT_TRUE(neg);EXPECT_EQ(neg->surface,"ませんでしたか");
}
TEST(RekeyMixedRomajiTest, NativePoliteContinuationKeepsTenseAndAction) {
  auto r=FindGrammarTailAtBoundary("しりょうをおくりましたのでごかくにんくdさい","shiryouwookurimashitanodegokakuninnkudsai",View("しりょうをおくり").size(),false,false,true);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"ましたのでご確認ください");
  auto n=FindGrammarTailAtBoundary("よみませんでしたがあとでかくにんしmす","yomimasenndeshitagaatodekakuninnshimsu",View("よみ").size(),false,false,true);
  ASSERT_TRUE(n);EXPECT_EQ(n->surface,"ませんでしたが後で確認します");
  EXPECT_FALSE(FindGrammarTailAtBoundary("しりょうをおくりましたのでごかくにんくdさい","shiryouwookurimashitanodegokakuninnkudasai",View("しりょうをおくり").size(),false,false,true));
  EXPECT_FALSE(Find("ましたのでごかくにんくdさい","mashitanodegokakuninnkudsai",false,false,false,true));
}
TEST(RekeyMixedRomajiTest, NativeNegativeOnlyAfterExactMizenStem) {
  const auto r=FindGrammarTailAtBoundary("しりょうをおくらないでくdさい","shiryouwookuranaidekudsai",View("しりょうをおくら").size(),false,false,false,true);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"ないでください");
  const auto shorter=FindGrammarTailAtBoundary("よまなkった","yomanaktta",View("よま").size(),false,false,false,true);
  ASSERT_TRUE(shorter);EXPECT_EQ(shorter->surface,"なかった");
  EXPECT_FALSE(FindGrammarTailAtBoundary("よまなkった","yomanakatta",View("よま").size(),false,false,false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("よまなkった","yomanaktta",View("よま").size()));
  EXPECT_FALSE(Find("なkった","naktta",false,false,false,false,true));
}
TEST(RekeyMixedRomajiTest, NativeNegativeReportAndContinuationKeepTypedPolarity) {
  auto r=FindGrammarTailAtBoundary("しりょうをおくらなかったためごかくにんくdさい","shiryouwookuranakattatamegokakuninnkudsai",View("しりょうをおくら").size(),false,false,false,true);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"なかったためご確認ください");
  auto changed=FindGrammarTailAtBoundary("つかわなくなったとにんしきしておりmす","tsukawanakunattatoninnshikishiteorimsu",View("つかわ").size(),false,false,false,true);
  ASSERT_TRUE(changed);EXPECT_EQ(changed->surface,"なくなったと認識しております");
  EXPECT_FALSE(FindGrammarTailAtBoundary("しりょうをおくらなかったためごかくにんくdさい","shiryouwookuranakattatamegokakuninnkudasai",View("しりょうをおくら").size(),false,false,false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("しりょうをおくらなかったためごかくにんくdさい","shiryouwookuranakattatamegokakuninnkudsai",View("しりょうをおくら").size()));
  EXPECT_FALSE(Find("なかったためごかくにんくdさい","nakattatamegokakuninnkudsai",false,false,false,false,true));
  EXPECT_TRUE(NativeNegativeTail("なかったためごかくにんくださいませんか").empty());
}
TEST(RekeyMixedRomajiTest, NativeTerminalOnlyWithIndependentCompleteVerb) {
  auto r=FindGrammarTailAtBoundary("しりょうをおくるひつようがありmす","shiryouwookuruhitsuyougaarimsu",View("しりょうをおくる").size(),false,false,false,false,true);
  ASSERT_TRUE(r); EXPECT_EQ(r->surface,"必要があります");
  auto n=FindGrammarTailAtBoundary("よむことができmせん","yomukotogadekimsen",View("よむ").size(),false,false,false,false,true);
  ASSERT_TRUE(n); EXPECT_EQ(n->surface,"ことができません");
  EXPECT_FALSE(FindGrammarTailAtBoundary("よむことができmせん","yomukotogadekimasen",View("よむ").size(),false,false,false,false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("よむことができmせん","yomukotogadekimsen",View("よむ").size()));
  EXPECT_FALSE(Find("ことができmせん","kotogadekimsen",false,false,false,false,false,true));
}
TEST(RekeyMixedRomajiTest, VerbJudgementPreservesIndependentlyWitnessedTense) {
  auto r=FindGrammarTailAtBoundary("よむとおもいmす","yomutoomoimsu",View("よむ").size(),false,false,false,false,true);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"と思います");
  auto past=FindGrammarTailAtBoundary("よんだとにんしきしておりmす","yonndatoninnshikishiteorimsu",View("よんだ").size(),false,false,false,false,false,true);
  ASSERT_TRUE(past);EXPECT_EQ(past->surface,"と認識しております");
  EXPECT_FALSE(FindGrammarTailAtBoundary("よむとおもいmす","yomutoomoimsu",View("よむ").size(),false,false,false,false,false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("よむとおもいmす","yomutoomoimasu",View("よむ").size(),false,false,false,false,true));
  EXPECT_FALSE(Find("とおもいmす","toomoimsu",false,false,false,false,false,true));
}
TEST(RekeyMixedRomajiTest, NativeVerbContinuationKeepsExactTemporalForm) {
  auto r=FindGrammarTailAtBoundary("しりょうをおくるまえにごかくにんくdさい","shiryouwookurumaenigokakuninnkudsai",View("しりょうをおくる").size(),false,false,false,false,true);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"前にご確認ください");
  auto p=FindGrammarTailAtBoundary("よんだあとでごれんらくいたしmす","yonndaatodegorennrakuitashimsu",View("よんだ").size(),false,false,false,false,false,true);
  ASSERT_TRUE(p);EXPECT_EQ(p->surface,"後でご連絡いたします");
  EXPECT_FALSE(FindGrammarTailAtBoundary("よむあとでごれんらくいたしmす","yomuatodegorennrakuitashimsu",View("よむ").size(),false,false,false,false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("よんだまえにごかくにんくdさい","yonndamaenigokakuninnkudsai",View("よんだ").size(),false,false,false,false,false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("よんだあとでごれんらくいたしmす","yonndaatodegorennrakuitashimasu",View("よんだ").size(),false,false,false,false,false,true));
  EXPECT_FALSE(Find("あとでごれんらくいたしmす","atodegorennrakuitashimsu",false,false,false,false,false,false,true));
}
TEST(RekeyMixedRomajiTest, NativePastRequiresCompleteTaDaBoundary) {
  auto r=FindGrammarTailAtBoundary("しりょうをおくったのでかくにんしてくdさい","shiryouwookuttanodekakuninshitekudsai",View("しりょうをおくった").size(),false,false,false,false,false,true);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"ので確認してください");
  auto n=FindGrammarTailAtBoundary("よんだあtで","yonndaatde",View("よんだ").size(),false,false,false,false,false,true);
  ASSERT_TRUE(n);EXPECT_EQ(n->surface,"後で");
  EXPECT_FALSE(FindGrammarTailAtBoundary("よむあtで","yomuatde",View("よむ").size(),false,false,false,false,false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("よんだあtで","yonndaatode",View("よんだ").size(),false,false,false,false,false,true));
}
TEST(RekeyMixedRomajiTest, NativeConditionalRequiresExplicitBaWitness) {
  auto r=FindGrammarTailAtBoundary("しりょうをおくればよろしいdしょうか","shiryouwookurebayoroshiidshouka",View("しりょうをおくれば").size(),false,false,false,false,false,false,true);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"よろしいでしょうか");
  EXPECT_FALSE(FindGrammarTailAtBoundary("おくるよろしいdしょうか","okuruyoroshiidshouka",View("おくる").size(),false,false,false,false,false,false,true));
  EXPECT_FALSE(FindGrammarTailAtBoundary("おくればよろしいdしょうか","okurebayoroshiideshouka",View("おくれば").size(),false,false,false,false,false,false,true));
}
TEST(RekeyMixedRomajiTest, NativePredicateTailOnlyWithIndependentWholePredicate) {
  auto r=FindGrammarTailAtBoundary("ひつようdす","hitsuyoudsu",View("ひつよう").size(),false,false,false,false,false,false,false,NativePredicateTail::kNominal);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"です");
  auto a=FindGrammarTailAtBoundary("むずかしいとおもいmす","muzukashiitoomoimsu",View("むずかしい").size(),false,false,false,false,false,false,false,NativePredicateTail::kAdjective);
  ASSERT_TRUE(a);EXPECT_EQ(a->surface,"と思います");
  EXPECT_FALSE(Find("dす","dsu"));
  EXPECT_FALSE(Find("dす","dsu",false,false,false,false,false,false,false,false,NativePredicateTail::kNominal));
  EXPECT_FALSE(FindGrammarTailAtBoundary("むずかしいdした","muzukashiidshita",View("むずかしい").size(),false,false,false,false,false,false,false,NativePredicateTail::kAdjective));
}
TEST(RekeyMixedRomajiTest, NativeAdjectiveKuIsSeparateFromTerminalAndVerb) {
  auto r=FindGrammarTailAtBoundary("むずかしくありまsんでした","muzukashikuarimasnndeshita",View("むずかしく").size(),false,false,false,false,false,false,false,NativePredicateTail::kAdjectiveKu);
  ASSERT_TRUE(r); EXPECT_EQ(r->surface,"ありませんでした");
  auto n=FindGrammarTailAtBoundary("おそくなりまsた","osokunarimasta",View("おそく").size(),false,false,false,false,false,false,false,NativePredicateTail::kAdjectiveKu);
  ASSERT_TRUE(n); EXPECT_EQ(n->surface,"なりました");
  EXPECT_FALSE(FindGrammarTailAtBoundary("むずかしいありまsんでした","muzukashiiarimasnndeshita",View("むずかしい").size(),false,false,false,false,false,false,false,NativePredicateTail::kAdjectiveKu));
  EXPECT_FALSE(FindGrammarTailAtBoundary("おそくなりまsた","osokunarimashita",View("おそく").size(),false,false,false,false,false,false,false,NativePredicateTail::kAdjectiveKu));
}
TEST(RekeyMixedRomajiTest, NativePredicateContinuationRequiresExactInflection) {
  auto n=FindGrammarTailAtBoundary("ひつようですのでごかくにんくdさい","hitsuyoudesunodegokakuninnkudsai",View("ひつよう").size(),false,false,false,false,false,false,false,NativePredicateTail::kNominal);
  ASSERT_TRUE(n);EXPECT_EQ(n->surface,"ですのでご確認ください");
  auto a=FindGrammarTailAtBoundary("おそいのでしょうしょうおまちくdさい","osoinodeshoushouomachikudsai",View("おそい").size(),false,false,false,false,false,false,false,NativePredicateTail::kAdjective);
  ASSERT_TRUE(a);EXPECT_EQ(a->surface,"ので少々お待ちください");
  auto k=FindGrammarTailAtBoundary("おそくなったのでごれんらくいたしmす","osokunattanodegorennrakuitashimsu",View("おそく").size(),false,false,false,false,false,false,false,NativePredicateTail::kAdjectiveKu);
  ASSERT_TRUE(k);EXPECT_EQ(k->surface,"なったのでご連絡いたします");
  EXPECT_FALSE(FindGrammarTailAtBoundary("おそいなったのでごれんらくいたしmす","osoinattanodegorennrakuitashimsu",View("おそい").size(),false,false,false,false,false,false,false,NativePredicateTail::kAdjective));
  EXPECT_FALSE(FindGrammarTailAtBoundary("ひつようですのでごかくにんくdさい","hitsuyoudesunodegokakuninnkudasai",View("ひつよう").size(),false,false,false,false,false,false,false,NativePredicateTail::kNominal));
  EXPECT_FALSE(Find("ですのでごかくにんくdさい","desunodegokakuninnkudsai",false,false,false,false,false,false,false,false,NativePredicateTail::kNominal));
}
TEST(RekeyMixedRomajiTest, ConditionActionRequiresTheExactNativeForm) {
  auto p=FindGrammarTailAtBoundary("しりょうをおくったらごかくにんくdさい","shiryouwookuttraragokakuninnkudsai",View("しりょうをおくった").size(),false,false,false,false,false,true);
  EXPECT_FALSE(p);
  p=FindGrammarTailAtBoundary("しりょうをおくったらごかくにんくdさい","shiryouwookuttaragokakuninnkudsai",View("しりょうをおくった").size(),false,false,false,false,false,true);
  ASSERT_TRUE(p);EXPECT_EQ(p->surface,"らご確認ください");
  auto n=FindGrammarTailAtBoundary("よまなければごれんらくいたしmす","yomanakerebagorennrakuitashimsu",View("よま").size(),false,false,false,true);
  ASSERT_TRUE(n);EXPECT_EQ(n->surface,"なければご連絡いたします");
  auto c=FindGrammarTailAtBoundary("ひつようであればごかくにんくdさい","hitsuyoudearebagokakuninnkudsai",View("ひつよう").size(),false,false,false,false,false,false,false,NativePredicateTail::kNominal);
  ASSERT_TRUE(c);EXPECT_EQ(c->surface,"であればご確認ください");
  EXPECT_FALSE(FindGrammarTailAtBoundary("よまなければごれんらくいたしmす","yomanakerebagorennrakuitashimasu",View("よま").size(),false,false,false,true));
  EXPECT_FALSE(Find("なければごれんらくいたしmす","nakerebagorennrakuitashimsu",false,false,false,false,true));
}
TEST(RekeyMixedRomajiTest, VerifiedNominalTopicRequiresLiteralRelationAndAction) {
  const auto r=FindGrammarTailAtBoundary("しりょうにかんしてごかくにんくdさい","shiryounikanshitegokakuninnkudsai",View("しりょう").size(),false,false,false,false,false,false,false,NativePredicateTail::kNominal);
  ASSERT_TRUE(r);EXPECT_EQ(r->surface,"に関してご確認ください");
  EXPECT_FALSE(FindGrammarTailAtBoundary("しりょうにかんしてごかくにんくdさい","shiryounikanshitegokakuninnkudsai",View("しりょう").size()));
  EXPECT_FALSE(FindGrammarTailAtBoundary("しりょうにかんしてごかくにんくdさい","shiryounikanshitegokakuninnkudasai",View("しりょう").size(),false,false,false,false,false,false,false,NativePredicateTail::kNominal));
  EXPECT_FALSE(FindGrammarTailAtBoundary("しりょうにかんしてごかくにんくdさい","shiryounikanshitegokakuninnkudsai",View("しりょう").size(),false,false,false,false,false,false,false,NativePredicateTail::kAdjective));
}
TEST(RekeyMixedRomajiTest, ProductiveActionReusesExplicitNativeGrammar) {
  auto a=FindGrammarTailAtBoundary("そうだんさせていただきましたのでごれんらくいたしmす","soudannsaseteitadakimashitanodegorennrakuitashimsu",View("そうだん").size());
  ASSERT_TRUE(a);EXPECT_EQ(a->surface,"させていただきましたのでご連絡いたします");
  EXPECT_FALSE(FindGrammarTailAtBoundary("ごそうだんさせていただきましたのでごれんらくいたしmす","gosoudannsaseteitadakimashitanodegorennrakuitashimsu",View("ごそうだん").size(),true));
  EXPECT_FALSE(Find("させていただきましたのでごれんらくいたしmす","saseteitadakimashitanodegorennrakuitashimsu"));
}
TEST(RekeyMixedRomajiTest, PoliteRecipientConditionKeepsActualRegisterAndNegation) {
  auto a=FindGrammarTailAtBoundary("しりょうをおくっていただけませんでしたらごれんらくいたしmす","shiryouwookutteitadakemasenndeshitaragorennrakuitashimsu",View("しりょうをおくって").size(),false,true);
  ASSERT_TRUE(a);EXPECT_EQ(a->surface,"いただけませんでしたらご連絡いたします");
  auto b=FindGrammarTailAtBoundary("よんでもらっていませんでしたのでごかくにんくdさい","yonndemoratteimasenndeshitanodegokakuninnkudsai",View("よんで").size(),false,true);
  ASSERT_TRUE(b);EXPECT_EQ(b->surface,"もらっていませんでしたのでご確認ください");
  EXPECT_FALSE(FindGrammarTailAtBoundary("よんでもらっていませんでしたのでごかくにんくdさい","yonndemoratteimasenndeshitanodegokakuninnkudasai",View("よんで").size(),false,true));
}
TEST(RekeyMixedRomajiTest, RecipientClausePreservesExplicitPolarityAndWitness) {
  auto p=FindGrammarTailAtBoundary("しりょうをおくっていただけなかったばあいはごかくにんくdさい","shiryouwookutteitadakenakattabaaihagokakuninnkudsai",View("しりょうをおくって").size(),false,true);
  ASSERT_TRUE(p);EXPECT_EQ(p->surface,"いただけなかった場合はご確認ください");
  auto report=FindGrammarTailAtBoundary("よんでもらっていなかったことをかくにんしまsた","yonndemoratteinakattakotowokakuninnshimasta",View("よんで").size(),false,true);
  ASSERT_TRUE(report);EXPECT_EQ(report->surface,"もらっていなかったことを確認しました");
  EXPECT_FALSE(FindGrammarTailAtBoundary("しりょうをおくっていただけなかったばあいはごかくにんくdさい","shiryouwookutteitadakenakattabaaihagokakuninnkudasai",View("しりょうをおくって").size(),false,true));
  EXPECT_FALSE(Find("いただけなかったばあいはごかくにんくdさい","itadakenakattabaaihagokakuninnkudsai"));
}

TEST(RekeyMixedRomajiTest, EvidenceActionRequiresExplicitPropositionAndAction) {
  auto p=FindGrammarTailAtBoundary("しりょうをおくったことがわかったためごかくにんくdさい","shiryouwookuttakotogawakattatamegokakuninnkudsai",View("しりょうをおくった").size(),false,false,false,false,false,true);
  ASSERT_TRUE(p);EXPECT_EQ(p->surface,"ことが分かったためご確認ください");
  auto n=FindGrammarTailAtBoundary("せいじょうであることをかくにんしたのでごれんらくいたしmす","seijoudearukotowokakuninnshitanodegorennrakuitashimsu",View("せいじょう").size(),false,false,false,false,false,false,false,NativePredicateTail::kNominal);
  ASSERT_TRUE(n);EXPECT_EQ(n->surface,"であることを確認したのでご連絡いたします");
  auto t=FindGrammarTailAtBoundary("よんでいないかどうかわからないのでごかくにんくdさい","yonndeinaikadoukawakaranainodegokakuninnkudsai",View("よんで").size(),false,true);
  ASSERT_TRUE(t);EXPECT_EQ(t->surface,"いないかどうか分からないのでご確認ください");
  auto c=FindGrammarTailAtBoundary("よめばごたいおうをおねがいいたしmす","yomebagotaiouwoonegaiitashimsu",View("よめば").size(),false,false,false,false,false,false,true);
  ASSERT_TRUE(c);EXPECT_EQ(c->surface,"ご対応をお願いいたします");
  EXPECT_FALSE(FindGrammarTailAtBoundary("せいじょうことをかくにんしたのでごれんらくいたしmす","seijoukotowokakuninnshitanodegorennrakuitashimsu",View("せいじょう").size(),false,false,false,false,false,false,false,NativePredicateTail::kNominal));
  EXPECT_FALSE(Find("ことをかくにんしたのでごかくにんくdさい","kotowokakuninnshitanodegokakuninnkudsai"));
}
TEST(RekeyMixedRomajiTest, NoGuessOnPartialOrProtectedReading) {
  EXPECT_FALSE(Find("yろしく","yoroshiku"));
  EXPECT_FALSE(Find("よろしk","yoroshik"));
  EXPECT_FALSE(Find("yろしく","yroshiku1"));
  EXPECT_FALSE(Find("yろしく","yroshikufunction"));
  EXPECT_FALSE(Find("かくにんしてくdさい","kakuninshitekudasai"));
  EXPECT_FALSE(Find("yろsく","yrosku"));
  EXPECT_FALSE(Find("かくにんしてくdさい","kakuninshitekutsai"));
  EXPECT_FALSE(Find("nろしく","nroshiku"));
}
}  // namespace mozc::engine::rekey_mixed
