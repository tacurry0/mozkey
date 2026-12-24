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
}  // namespace mozc::gui::tools_panel
