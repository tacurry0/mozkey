// Copyright 2026 Rekey contributors. See LICENSE.
// Synthetic local strings, no dialog, system clipboard or user profile.
#include "gui/config_dialog/rekey_tools_panel.h"
#include <QByteArray>
#include "testing/gunit.h"
namespace mozc::gui::tools_panel {
TEST(RekeyTypoBackupTest, RoundTripPreservesNativeScopesAndSurface) {
  const auto initial=QStringLiteral("かくんに\tかくにん\t確認\t末尾\n"
                                   "くたさい\tください\n"
                                   "こにちは\tこんにちは\t今日は\t変換単位");
  QString error,merged;
  QStringList conflicts;
  int added=-1,duplicates=-1;
  const auto bytes=ExportTypoRules(initial,&error);
  ASSERT_FALSE(bytes.isEmpty());
  EXPECT_EQ(bytes,initial.toUtf8());
  ASSERT_TRUE(MergeTypoRuleFile(bytes,QString(),&merged,&added,&duplicates,
                               &conflicts,&error));
  EXPECT_EQ(merged,initial);
  EXPECT_EQ(added,3);
  EXPECT_EQ(duplicates,0);
  EXPECT_TRUE(conflicts.isEmpty());
  ASSERT_TRUE(MergeTypoRuleFile(bytes,initial,&merged,&added,&duplicates,
                               &conflicts,&error));
  EXPECT_EQ(merged,initial);
  EXPECT_EQ(added,0);
  EXPECT_EQ(duplicates,3);
}
TEST(RekeyTypoBackupTest, ConflictsDoNotReplaceOriginalAndBOMCRLFAccepted) {
  const auto initial=QStringLiteral("かくんに\tかくにん\t確認\t末尾\n"
                                   "くたさい\tください");
  const auto addition=QStringLiteral("かくんに\tかくにん\t確認\t変換単位\r\n"
                                    "くたさい\tください\r\n"
                                    "こにちは\tこんにちは\t今日は\t変換単位");
  QString error,merged;
  QStringList conflicts;
  int added=-1,duplicates=-1;
  ASSERT_TRUE(MergeTypoRuleFile(QByteArray("\xef\xbb\xbf")+addition.toUtf8(),
                               initial,&merged,&added,&duplicates,&conflicts,&error));
  EXPECT_EQ(added,1);
  EXPECT_EQ(duplicates,1);
  EXPECT_EQ(conflicts,QStringList{QStringLiteral("かくんに")});
  QJsonArray parsed;
  ASSERT_TRUE(ParseTypoRules(merged,&parsed,&error));
  ASSERT_EQ(parsed.size(),3);
  EXPECT_TRUE(parsed.at(0).toObject().value("allow_suffix").toBool());
  EXPECT_FALSE(parsed.at(0).toObject().value("allow_segments").toBool());
  EXPECT_TRUE(parsed.at(2).toObject().value("allow_segments").toBool());
}
TEST(RekeyTypoBackupTest, BadInputCannotPartiallyMutateOutput) {
  const auto initial=QStringLiteral("くたさい\tください");
  QString error,merged=QStringLiteral("unchanged");
  QStringList conflicts{QStringLiteral("sentinel")};
  int added=42,duplicates=43;
  const QByteArray bad[]={QByteArray(),QByteArray("\xff\xfe",2),
      QByteArray(512*1024+1,'x'),
      QStringLiteral("こにちは\tこんにちは\nこにちは\tこんばんわ").toUtf8(),
      QStringLiteral("こにちは\tこんにちは\tURL").toUtf8()};
  for(const auto& bytes:bad) {
    EXPECT_FALSE(MergeTypoRuleFile(bytes,initial,&merged,&added,&duplicates,
                                  &conflicts,&error));
    EXPECT_EQ(merged,QStringLiteral("unchanged"));
    EXPECT_EQ(added,42);
    EXPECT_EQ(duplicates,43);
    EXPECT_EQ(conflicts,QStringList{QStringLiteral("sentinel")});
  }
}
TEST(RekeyTypoBackupTest, FillInPhraseImportAndMalformedFormAreAtomic) {
  QJsonArray draft;
  const auto body=QStringLiteral("対象：{{rekey-input:対象}}\n日付：{{rekey:日付}}\n{{rekey-input:対象}}");
  QJsonArray original{QJsonObject{{"reading",QStringLiteral("れんらく")},{"phrase",body}}};
  ASSERT_TRUE(ImportPhrases(ExportPhrases(original),&draft));
  ASSERT_EQ(draft.size(),1);
  EXPECT_EQ(draft.at(0).toObject().value("phrase").toString(),body);
  QJsonArray invalid=original;
  invalid.append(QJsonObject{{"reading",QStringLiteral("しっぱい")},{"phrase",QStringLiteral("{{rekey-input:}}")}});
  const auto before=draft;
  EXPECT_FALSE(ImportPhrases(ExportPhrases(invalid),&draft));
  EXPECT_EQ(draft,before);
}
TEST(RekeyPhraseOrganizeTest, OnlySelectedMetadataChangesWithoutReordering) {
  const QJsonArray original{
      QJsonObject{{"reading", QStringLiteral("れんらく")},
                  {"phrase", QStringLiteral("対象：{{rekey-input:対象}}\n日付：{{rekey:日付}}")},
                  {"category", QStringLiteral("旧")}, {"favorite", false}},
      QJsonObject{{"reading", QStringLiteral("めも")}, {"phrase", QStringLiteral("原文")},
                  {"category", QStringLiteral("旧")}, {"favorite", true}},
      QJsonObject{{"reading", QStringLiteral("ほうこく")}, {"phrase", QStringLiteral("原文2")},
                  {"category", QStringLiteral("他")}, {"favorite", false}}};
  const auto plan = OrganizePhrases(original, {2, 0}, QStringLiteral("業務"), 1);
  ASSERT_TRUE(plan.error.isEmpty());
  EXPECT_EQ(plan.changed, 2);
  EXPECT_EQ(plan.merged.size(), original.size());
  EXPECT_EQ(plan.merged.at(1), original.at(1));
  for (int i : {0, 2}) {
    auto expected = original.at(i).toObject();
    expected.insert("category", QStringLiteral("業務"));
    expected.insert("favorite", true);
    EXPECT_EQ(plan.merged.at(i).toObject(), expected);
  }
  EXPECT_EQ(OrganizePhrases(plan.merged, {0, 2}, QStringLiteral("業務"), 1).changed, 0);
  const auto clear = OrganizePhrases(plan.merged, {2}, QString(), -1);
  ASSERT_TRUE(clear.error.isEmpty());
  EXPECT_EQ(clear.changed, 1);
  EXPECT_EQ(clear.merged.at(2).toObject().value("category").toString(), QString());
  EXPECT_TRUE(clear.merged.at(2).toObject().value("favorite").toBool());
}
TEST(RekeyPhraseOrganizeTest, InvalidSelectionsAndCategoryAreAtomic) {
  const QJsonArray original{QJsonObject{{"reading", "test"}, {"phrase", "text"}}};
  for (const QVector<int>& bad : {QVector<int>{}, QVector<int>{-1}, QVector<int>{1},
                                 QVector<int>{0, 0}}) {
    const auto plan = OrganizePhrases(original, bad, QStringLiteral("業務"), 1);
    EXPECT_FALSE(plan.error.isEmpty());
    EXPECT_TRUE(plan.merged.isEmpty());
    EXPECT_EQ(plan.changed, 0);
  }
  for (const QString& bad : {QString(49, 'a'), QStringLiteral("改\n行"),
                             QStringLiteral("タ\tブ")}) {
    const auto plan = OrganizePhrases(original, {0}, bad, 1);
    EXPECT_FALSE(plan.error.isEmpty());
    EXPECT_TRUE(plan.merged.isEmpty());
    EXPECT_EQ(plan.changed, 0);
  }
  EXPECT_FALSE(OrganizePhrases(original, {0}, std::nullopt, -1).error.isEmpty());
  EXPECT_FALSE(OrganizePhrases(original, {0}, QString(), 2).error.isEmpty());
}
TEST(RekeyTypoBackupTest, OrganizerEditsOnlyExactIndexAndRejectsDuplicate) {
  const auto original=QStringLiteral("くたさい\tください\nこにちは\tこんにちは\t今日は\t変換単位");
  QJsonArray parsed;QString error;
  ASSERT_TRUE(ParseTypoRules(original,&parsed,&error));
  auto row=parsed.at(1).toObject();
  row.insert("surface",QStringLiteral("こんにちは"));
  row.remove("allow_segments");row.insert("allow_suffix",true);
  const auto edited=EditTypoRuleDraft(original,1,row);
  ASSERT_TRUE(edited.error.isEmpty()&&edited.changed);
  EXPECT_EQ(edited.rows.at(0),parsed.at(0));
  EXPECT_EQ(edited.rows.at(1),QJsonValue(row));
  auto conflict=row;conflict.insert("typed",QStringLiteral("くたさい"));
  const auto blocked=EditTypoRuleDraft(original,1,conflict);
  EXPECT_FALSE(blocked.error.isEmpty());EXPECT_FALSE(blocked.changed);
  EXPECT_EQ(blocked.text,original);EXPECT_EQ(blocked.rows,parsed);
  const auto removed=EditTypoRuleDraft(edited.text,0,std::nullopt);
  ASSERT_TRUE(removed.error.isEmpty()&&removed.changed);
  ASSERT_EQ(removed.rows.size(),1);EXPECT_EQ(removed.rows.at(0),QJsonValue(row));
  auto malicious=row;malicious.insert("surface",QStringLiteral("追加\n別の行"));
  EXPECT_FALSE(EditTypoRuleDraft(original,1,malicious).error.isEmpty());
  EXPECT_FALSE(EditTypoRuleDraft(original,-1,row).error.isEmpty());
  EXPECT_FALSE(EditTypoRuleDraft(original,1,parsed.at(1).toObject()).changed);
}
}  // namespace mozc::gui::tools_panel
