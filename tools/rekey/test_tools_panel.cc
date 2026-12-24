// Synthetic-only Qt6 regression harness. No real system clipboard, host
// profile, network, key hooks, or Windows installation is needed.
#include <QApplication>
#include <QCheckBox>
#include <QLabel>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTimer>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "gui/config_dialog/rekey_tools_panel.h"
#include "rewriter/rekey_stats.h"
#include "rewriter/rekey_tools.h"

#define REQUIRE(test) do { if (!(test)) { \
  fprintf(stderr, "check failed at %s:%d\n", __FILE__, __LINE__); \
  std::abort(); } } while (false)

using namespace mozc::gui;
using namespace mozc::gui::tools_panel;

QPushButton* Button(QWidget* p, const QString& text) {
  for (auto* b : p->findChildren<QPushButton*>()) {
    if (b->text() == text && b->isVisible()) return b;
  }
  std::abort();
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  REQUIRE(QApplication::platformName() == "offscreen");
  QTemporaryDir temp;
  REQUIRE(temp.isValid());

  // Existing v0.1 rows contain no optional metadata.
  QWidget settings;
  auto* edit = new QPlainTextEdit(&settings);
  auto* private_box = new QCheckBox(&settings);
  private_box->setObjectName("incognitoModeCheckBox");
  auto* level = new QComboBox(&settings);
  level->setObjectName("historyLearningLevelComboBox");
  level->addItem("default");
  edit->setProperty("rekeyLearning", true);
  edit->setProperty("rekeyPrivacyProbe", QVariant::fromValue(RekeyPrivacyProbe([] { return true; })));
  edit->setProperty("rekeyStatsPath", temp.filePath("stats"));
  edit->setProperty("rekeyClipPath", temp.filePath("synthetic.dpapi"));
  RekeyToolsDraft draft;
  draft.phrases.append(QJsonObject{{"reading", "ていけい"}, {"phrase", "お世話になっております。"}});
  draft.phrases.append(QJsonObject{{"reading", "にってい"}, {"category", "日程調整"},
      {"phrase", "候補日時をお知らせください。\nよろしくお願いいたします。"}, {"favorite", true}});
  draft.Set(edit);
  REQUIRE(RekeyToolsDraft::Get(edit).phrases == draft.phrases);
  QJsonArray typo;
  QString typo_error;
  REQUIRE(ParseTypoRules(QStringLiteral("くたさい\tください\nこにちは\tこんにちは"), &typo, &typo_error));
  REQUIRE(typo.size() == 2);
  QJsonArray scoped;
  REQUIRE(ParseTypoRules(QStringLiteral("かくんに\tかくにん\t確認\t末尾"), &scoped, &typo_error));
  REQUIRE(scoped.first().toObject().value("allow_suffix").toBool());
  REQUIRE(ParseTypoRules(QStringLiteral("かくんに\tかくにん\t\t末尾"), &scoped, &typo_error));
  REQUIRE(scoped.first().toObject().value("allow_suffix").toBool());
  REQUIRE(!ParseTypoRules(QStringLiteral("かくんに\tかくにん\t確認\tどこでも"), &scoped, &typo_error));
  REQUIRE(scoped.first().toObject().value("allow_suffix").toBool());
  REQUIRE(ParseTypoRules(QStringLiteral("かくんに\tかくにん\t確認\t変換単位"), &scoped, &typo_error));
  REQUIRE(scoped.first().toObject().value("allow_segments").toBool());
  REQUIRE(!scoped.first().toObject().value("allow_suffix").toBool());
  QJsonArray with_surface;
  REQUIRE(ParseTypoRules(QStringLiteral("かくんに\tかくにん\t確認"), &with_surface, &typo_error));
  REQUIRE(with_surface.first().toObject().value("surface").toString() == "確認");
  REQUIRE(!ParseTypoRules(QStringLiteral("かくんに\tかくにん\tURL"), &with_surface, &typo_error));
  REQUIRE(with_surface.first().toObject().value("surface").toString() == "確認");
  REQUIRE(!ParseTypoRules(QStringLiteral("こにちは\tこんにちは\nこにちは\tこんばんわ"), &typo, &typo_error));
  REQUIRE(typo.size() == 2);
  REQUIRE(!ParseTypoRules(QStringLiteral("こんにち\tこんにちは"), &typo, &typo_error));
  REQUIRE(!ParseTypoRules(QStringLiteral("abc\tあいう"), &typo, &typo_error));
  // Backup and import of actual user-rule data: retain both existing
  // scopes and spelling on conflicts; no partial mutation on a bad file.
  const auto original_rules = QStringLiteral("かくんに\tかくにん\t確認\t末尾\n"
                                          "くたさい\tください");
  const auto file_rules = QStringLiteral("かくんに\tかくにん\t確認\t変換単位\r\n"
                                       "くたさい\tください\r\n"
                                       "こにちは\tこんにちは\t今日は\t変換単位");
  const auto exported=ExportTypoRules(original_rules,&typo_error);
  REQUIRE(exported==original_rules.toUtf8());
  QString merged;
  QStringList collisions;
  int added=-1,duplicates=-1;
  REQUIRE(MergeTypoRuleFile(QByteArray("\xef\xbb\xbf")+file_rules.toUtf8(),original_rules,
                            &merged,&added,&duplicates,&collisions,&typo_error));
  REQUIRE(added==1 && duplicates==1 && collisions==QStringList{QStringLiteral("かくんに")});
  REQUIRE(merged.startsWith(original_rules+QChar('\n')));
  QJsonArray combined;
  REQUIRE(ParseTypoRules(merged,&combined,&typo_error));
  REQUIRE(combined.size()==3);
  REQUIRE(combined.at(0).toObject().value("allow_suffix").toBool());
  REQUIRE(combined.at(2).toObject().value("allow_segments").toBool());
  const auto merged_before=merged;
  REQUIRE(MergeTypoRuleFile(ExportTypoRules(merged,&typo_error),merged,
                            &merged,&added,&duplicates,&collisions,&typo_error));
  REQUIRE(added==0 && duplicates==3 && collisions.isEmpty() && merged==merged_before);
  const auto bad=QByteArray("\xff\xfe",2);
  for (const auto& data : {bad,QByteArray(),QByteArray(512*1024+1,'x'),
       QStringLiteral("こにちは\tこんにちは\nこにちは\tこんばんわ").toUtf8(),
       QStringLiteral("こにちは\tこんにちは\tURL").toUtf8()}) {
    REQUIRE(!MergeTypoRuleFile(data,merged_before,&merged,&added,&duplicates,&collisions,&typo_error));
    REQUIRE(merged==merged_before && added==0 && duplicates==3 && collisions.isEmpty());
  }
  REQUIRE(!MergeTypoRuleFile(exported,QStringLiteral("invalid"),&merged,&added,&duplicates,&collisions,&typo_error));
  REQUIRE(merged==merged_before && added==0 && duplicates==3);
  REQUIRE(ExportTypoRules(QStringLiteral("こにちは"),&typo_error).isEmpty());
  draft.typo_rules = typo;
  draft.Set(edit);
  REQUIRE(RekeyToolsDraft::Get(edit).typo_rules == typo);
  QJsonArray imported;
  REQUIRE(ImportPhrases(ExportPhrases(draft.phrases), &imported));
  REQUIRE(ImportPhrases(ExportPhrases(draft.phrases), &imported));
  REQUIRE(imported.size() == 2);
  auto invalid = imported;
  invalid.prepend(QJsonObject{{"reading", "ありがとう"}, {"phrase", "新しい行"}});
  invalid.append(QJsonObject{{"reading", ""}, {"phrase", "空欄のよみ"}});
  REQUIRE(!ImportPhrases(ExportPhrases(invalid), &imported));
  REQUIRE(imported.size() == 2);
  REQUIRE(!ImportPhrases(QByteArray(512 * 1024 + 1, 'a'), &imported));
  REQUIRE(!ImportPhrases("{broken", &imported));

  Clips c;
  constexpr qint64 now = 1800000000000LL;
  REQUIRE(!c.Add("offline fixture", now));
  c.enabled = true;
  REQUIRE(c.Allowed("Notepad.EXE", false));
  REQUIRE(!c.Allowed("notepad.exe", true));
  REQUIRE(!c.Allowed("browser.exe", false));
  REQUIRE(!c.Allowed("keepass.exe", false));
  REQUIRE(!c.Allowed("", false));
  c.excluded << "WINWORD.EXE";
  REQUIRE(!c.Allowed("winword.exe", false));
  for (const auto* unsafe : {"password=", "a@b.test", "123456", "10.1.2.3", "https://example.test"}) {
    REQUIRE(!c.Add(unsafe, now));
  }
  c.limit = 2;
  c.days = 1;
  REQUIRE(c.Add("一", now));
  c.entries[0].pinned = true;
  c.entries[0].favorite = true;
  REQUIRE(c.Add("二", now + 1));
  REQUIRE(c.Add("三", now + 2));
  REQUIRE(c.entries[0].text == "三" && c.entries[1].text == "一");
  c.entries[0].pinned = true;
  REQUIRE(!c.Add("四", now + 3));
  REQUIRE(c.Add("一", now + 4));
  REQUIRE(c.entries.size() == 2 && c.entries[0].favorite && c.entries[0].pinned);
  Clips restored;
  REQUIRE(restored.Decode(c.Encode()));
  REQUIRE(restored.Encode() == c.Encode());
  REQUIRE(!restored.Decode("not valid data"));
  REQUIRE(restored.Prune(now + 86400004));
  REQUIRE(restored.entries.isEmpty());

  using namespace mozc::rekey_tools;
  REQUIRE(Compute("1200*8%") == "96");
  REQUIRE(Compute("1200+8%") == "1296");
  REQUIRE(Compute("1200-8%") == "1104");
  REQUIRE(Compute("-40℃") == "-40℉");
  REQUIRE(Compute("1GiB") == "1024MiB");
  REQUIRE(Compute("1.5km") == "1500m");
  REQUIRE(Compute("1e2km").empty() && Compute("1....kg").empty());
  REQUIRE(Normalize("１２３４５６７８９０＋＊％＝") == "1234567890+*%=");
  const auto today = std::chrono::year{2024} / 2 / 28;
  REQUIRE(Calendar("らいしゅう", today) == "2024年3月6日（水）");
  REQUIRE(Calendar("きょう+1=", today) == "2024年2月29日（木）");
  REQUIRE(Calendar("2024/01/01-1=", today) == "2023年12月31日（日）");
  REQUIRE(Calendar("2025/02/29=", today).empty());
  REQUIRE(Calendar("きょう+3661=", today).empty());
  Pending stats;
  stats.Add(20261214, 1000, 11, false, true, true);
  stats.Add(20261214, 3000, 12, true, false, false);
  stats.BreakInterval();
  stats.Add(20261214, 5000, 4, false, true, false);
  Ledger saved;
  REQUIRE(stats.Apply(&saved));
  REQUIRE(saved.Encode() == "1 0\n20261214 27 3 1 2 1 12 2000\n");
  std::istringstream source(saved.Encode());
  Ledger reread;
  REQUIRE(Ledger::Decode(source, &reread) && reread.Encode() == saved.Encode());
  reread.days.clear();
  reread.cleared_ms = 9999;
  REQUIRE(!stats.Apply(&reread) && reread.days.empty());
  QFile fixture(temp.filePath("stats"));
  REQUIRE(fixture.open(QIODevice::WriteOnly));
  REQUIRE(fixture.write(QByteArray::fromStdString(saved.Encode())) > 0);
  fixture.close();

  auto screenshot = [&](QDialog* w, const QString& name) {
    QApplication::processEvents();
    if (argc > 1) REQUIRE(w->grab().save(QDir(argv[1]).filePath(name + ".png")));
  };
  QTimer::singleShot(30, [&] {
    auto* w = qobject_cast<QDialog*>(QApplication::activeModalWidget());
    REQUIRE(w);
    auto* tabs = w->findChild<QTabWidget*>();
    REQUIRE(tabs && tabs->count() == 19);
    auto* category=w->findChild<QComboBox*>("rekeyToolCategory");
    auto* nav_search=w->findChild<QLineEdit*>("rekeyToolSearch");
    auto* nav_choose=w->findChild<QComboBox*>("rekeyToolSelect");
    REQUIRE(category&&nav_search&&nav_choose&&nav_choose->count()==20);
    category->setCurrentIndex(category->findData(4));
    REQUIRE(nav_choose->count()==6&&tabs->currentIndex()==0);
    nav_search->setText("CIDR SPLIT");
    REQUIRE(nav_choose->count()==2&&nav_choose->itemData(1).toInt()==17&&tabs->currentIndex()==0);
    nav_search->returnPressed();
    REQUIRE(tabs->currentIndex()==17);
    nav_search->setText("notfound");
    REQUIRE(!nav_choose->isEnabled()&&tabs->currentIndex()==17);
    nav_search->clear();category->setCurrentIndex(0);
    REQUIRE(nav_choose->count()==20&&nav_choose->currentData().toInt()==17);
    tabs->setCurrentIndex(0);
    REQUIRE(nav_choose->currentData().toInt()==0);
    auto* rows = w->findChild<QListWidget*>("rekeyPhraseList");
    auto* search = w->findChild<QLineEdit*>("rekeyPhraseSearch");
    REQUIRE(rows && rows->count() == 2 && search);
    search->setText("日程");
    REQUIRE(rows->count() == 1);
    auto* preview = w->findChild<QPlainTextEdit*>("rekeyPhrasePreview");
    REQUIRE(preview && preview->toPlainText().contains('\n'));
    search->clear();
    rows->setCurrentRow(1);
    Button(w, "上へ")->click();
    REQUIRE(rows->currentRow() == 0);
    screenshot(w, "rekey-templates");
    if (w->screen()->availableGeometry().width() >= 950) {
      auto* area = qobject_cast<QScrollArea*>(tabs->currentWidget());
      REQUIRE(area && !area->horizontalScrollBar()->isVisible());
      REQUIRE(!area->verticalScrollBar()->isVisible());
      auto* export_button = Button(w, "全件を書き出す");
      REQUIRE(area->viewport()->rect().contains(QRect(
          export_button->mapTo(area->viewport(), QPoint()), export_button->size())));
    }
    QTimer::singleShot(20, [&] {
      auto* d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
      REQUIRE(d && d != w);
      auto* key = d->findChild<QLineEdit*>("rekeyShortcut");
      auto* body = d->findChild<QPlainTextEdit*>("rekeyBody");
      REQUIRE(key && body);
      key->setText("てすと");
      body->setPlainText("合成例文\n試験用");
      d->accept();
    });
    Button(w, "新規")->click();
    REQUIRE(rows->count() == 3);
    tabs->setCurrentIndex(1);
    auto* symbols = w->findChild<QListWidget*>("rekeySymbolList");
    auto* query = w->findChild<QLineEdit*>("rekeySymbolSearch");
    REQUIRE(symbols && query && symbols->count() >= 30);
    query->setText("野球");
    REQUIRE(symbols->count() == 1);
    Button(w, "☆ お気に入り")->click();
    query->clear();
    screenshot(w, "rekey-emoji");
    tabs->setCurrentIndex(3);
    auto* report = w->findChild<QPlainTextEdit*>("rekeyStatsReport");
    REQUIRE(report && report->toPlainText().contains("27文字"));
    auto* opt = w->findChild<QCheckBox*>("rekeyStatsEnabled");
    REQUIRE(opt && !opt->isChecked());
    opt->click();
    screenshot(w, "rekey-stats-synthetic");
    tabs->setCurrentIndex(4);
    auto* expr = w->findChild<QLineEdit*>("rekeyCalculationExpression");
    auto* result = w->findChild<QLineEdit*>("rekeyCalculationResult");
    REQUIRE(expr && result);
    expr->setText("mask:192.168.1.17/26");
    Button(w, "計算する")->click();
    REQUIRE(result->text() == "255.255.255.192");
    REQUIRE(Button(w, "結果をコピー")->isEnabled());
    expr->setText("9:57~10:59");
    REQUIRE(result->text().isEmpty() && !Button(w, "結果をコピー")->isEnabled());
    Button(w, "計算する")->click();
    REQUIRE(result->text() == "1時間2分");
    expr->setText("work:9:00~18:00-1:00");
    Button(w, "計算する")->click();
    REQUIRE(result->text() == "8時間0分");
    expr->setText("weekdays:2026/12/17~2026/12/23");
    Button(w, "計算する")->click();
    REQUIRE(result->text() == "4平日（祝日考慮なし）");
    expr->setText("ts:2026-12-24T23:30:15.123Z");
    Button(w, "計算する")->click();
    REQUIRE(result->text() == "UTC 2026-12-24 23:30:15.123Z / JST 2026-12-25 08:30:15.123+09:00 / UNIX(ms) 1798155015123");
    expr->setText("ts:2026-12-24T23:30:15");
    Button(w, "計算する")->click();
    REQUIRE(result->text().isEmpty() && !Button(w, "結果をコピー")->isEnabled());
    expr->setText("rate:1GB,0:00:08");
    Button(w, "計算する")->click();
    REQUIRE(result->text().contains(QStringLiteral("平均：約125MB/s"))&&result->text().contains("1000Mbps"));
    expr->setText("files:3600,1:00");
    Button(w, "計算する")->click();
    REQUIRE(result->text()==QStringLiteral("平均：約1件/秒 / 60件/分 / 3600件/時間"));
    expr->setText("cycle:31TB,1.6TB,7d,1:00");
    Button(w, "計算する")->click();
    REQUIRE(result->text().contains(QStringLiteral("必要回数：20回"))&&result->text().contains(QStringLiteral("133日0時間22分30秒")));
    expr->setText("eta:31TB,1.6TB,2:00");
    Button(w, "計算する")->click();
    REQUIRE(result->text().contains(QStringLiteral("1日12時間45分0秒")));
    expr->setText("compression:30TB,11.01TB");
    Button(w, "計算する")->click();
    REQUIRE(result->text().contains(QStringLiteral("36.7%"))&&result->text().contains(QStringLiteral("63.3%")));
    expr->setText("sizechange:1GiB,1GB");
    Button(w, "計算する")->click();
    REQUIRE(result->text().contains(QStringLiteral("削減率")));
    expr->setText("rate:1GB,0:00:00");
    Button(w, "計算する")->click();
    REQUIRE(result->text().isEmpty()&&!Button(w,"結果をコピー")->isEnabled());
    expr->setText("hex:255");
    Button(w, "計算する")->click();
    REQUIRE(result->text() == "0xFF");
    expr->setText("perm:755");
    Button(w, "計算する")->click();
    REQUIRE(result->text() == "rwxr-xr-x");
    expr->setText("shl:1,64");
    Button(w, "計算する")->click();
    REQUIRE(result->text().isEmpty());
    screenshot(w, "rekey-calculations");
    expr->setText("1.2.3.256/24");
    Button(w, "計算する")->click();
    REQUIRE(result->text().isEmpty());
    tabs->setCurrentIndex(5);
    auto* table_mode = w->findChild<QComboBox*>("rekeyTableMode");
    auto* table_source = w->findChild<QPlainTextEdit*>("rekeyTableSource");
    auto* table_output = w->findChild<QPlainTextEdit*>("rekeyTableOutput");
    REQUIRE(table_mode && table_source && table_output && table_mode->count() == 6);
    REQUIRE(!Button(w, "結果をコピー")->isEnabled());
    table_source->setPlainText(QStringLiteral("001,\"a,b\"\n002,"));
    Button(w, "表を整形する")->click();
    REQUIRE(table_output->toPlainText() == QStringLiteral("001\ta,b\n002\t"));
    REQUIRE(Button(w, "結果をコピー")->isEnabled());
    table_mode->setCurrentIndex(4);
    REQUIRE(table_output->toPlainText().isEmpty() && !Button(w, "結果をコピー")->isEnabled());
    Button(w, "表を整形する")->click();
    REQUIRE(table_output->toPlainText() == QStringLiteral("001,002\n\"a,b\","));
    screenshot(w, "rekey-table");
    table_source->setPlainText("1,2\n3");
    Button(w, "表を整形する")->click();
    REQUIRE(table_output->toPlainText().isEmpty() && !Button(w, "結果をコピー")->isEnabled());
    tabs->setCurrentIndex(6);
    auto* a = w->findChild<QPlainTextEdit*>("rekeyCompareA");
    auto* b = w->findChild<QPlainTextEdit*>("rekeyCompareB");
    auto* category = w->findChild<QComboBox*>("rekeyCompareCategory");
    auto* output = w->findChild<QPlainTextEdit*>("rekeyCompareOutput");
    auto* ignore_case = w->findChild<QCheckBox*>("rekeyCompareCase");
    auto* trim = w->findChild<QCheckBox*>("rekeyCompareTrim");
    auto* header_a = w->findChild<QCheckBox*>("rekeyCompareHeaderA");
    auto* header_b = w->findChild<QCheckBox*>("rekeyCompareHeaderB");
    auto* status = w->findChild<QLabel*>("rekeyCompareStatus");
    REQUIRE(a && b && category && output && ignore_case && trim && header_a && header_b && status);
    REQUIRE(!header_a->isChecked() && !header_b->isChecked());
    auto* copy = Button(w, "表示中の照合結果をコピー");
    REQUIRE(copy && !copy->isEnabled() && !ignore_case->isChecked() && !trim->isChecked());
    a->setPlainText("PC001\nPC002\nPC001\n0007");
    b->setPlainText("pc001\nPC003\n0007");
    Button(w, "リストを照合する")->click();
    REQUIRE(output->toPlainText() == "PC001\nPC002" && copy->isEnabled());
    category->setCurrentIndex(2);
    REQUIRE(output->toPlainText() == "0007");
    ignore_case->click();
    REQUIRE(output->toPlainText().isEmpty() && !copy->isEnabled());
    Button(w, "リストを照合する")->click();
    REQUIRE(output->toPlainText() == "PC001\n0007");
    category->setCurrentIndex(3);
    REQUIRE(output->toPlainText() == "PC001");
    a->setPlainText(QStringLiteral("台帳端末ID\nPC001\nPC002\n0007\nPC002"));
    b->setPlainText(QStringLiteral("MDM端末ID\npc001\nPC003\n7"));
    header_a->click(); header_b->click();
    Button(w, "リストを照合する")->click();
    category->setCurrentIndex(0);
    REQUIRE(output->toPlainText() == "PC002\n0007");
    category->setCurrentIndex(1);
    REQUIRE(output->toPlainText() == "PC003\n7");
    category->setCurrentIndex(2);
    REQUIRE(output->toPlainText() == "PC001");
    category->setCurrentIndex(3);
    REQUIRE(output->toPlainText() == "PC002");
    screenshot(w, "rekey-list-compare");
    b->setPlainText(QStringLiteral("MDM端末ID"));
    Button(w, "リストを照合する")->click();
    REQUIRE(status->text().contains(QStringLiteral("Bにデータがありません")));
    b->setPlainText("bad\trow");
    Button(w, "リストを照合する")->click();
    REQUIRE(output->toPlainText().isEmpty() && !copy->isEnabled());
    tabs->setCurrentIndex(7);
    auto* ka=w->findChild<QPlainTextEdit*>("rekeyKeyedAText");
    auto* kb=w->findChild<QPlainTextEdit*>("rekeyKeyedBText");
    auto* kj=w->findChild<QSpinBox*>("rekeyKeyedBKey");
    auto* kh=w->findChild<QCheckBox*>("rekeyKeyedHeaders");
    auto* kc=w->findChild<QCheckBox*>("rekeyKeyedCase");
    auto* kcat=w->findChild<QComboBox*>("rekeyKeyedCategory");
    auto* kout=w->findChild<QPlainTextEdit*>("rekeyKeyedOutput");
    auto* kstatus=w->findChild<QLabel*>("rekeyKeyedStatus");
    auto* kcopy=w->findChild<QPushButton*>("rekeyKeyedCopy");
    auto* krun=w->findChild<QPushButton*>("rekeyKeyedRun");
    REQUIRE(ka&&kb&&kj&&kh&&kc&&kcat&&kout&&kstatus&&kcopy&&krun);
    REQUIRE(!kh->isChecked()&&!kc->isChecked()&&!kcopy->isEnabled());
    ka->setPlainText(QStringLiteral("端末ID\t状態\tIP\nPC001\t未適用\t192.168.1.1\nPC002\t適用\t192.168.1.2\nPC002\t未適用\t192.168.1.3\n0007\t適用\t192.168.1.4"));
    kb->setPlainText(QStringLiteral("IP\tPC名\t状態\n192.168.1.1\tpc001\t適用\n192.168.1.999\tPC002\t適用\n192.168.1.4\t7\t適用"));
    kh->click();kc->click();kj->setValue(2);
    krun->click();
    REQUIRE(kout->toPlainText()==QStringLiteral("Aキー\tBキー\t列名\tA（基準）\tB（比較先）\nPC001\tpc001\t状態\t未適用\t適用"));
    REQUIRE(kstatus->text().contains(QStringLiteral("変更 1件（1セル）"))&&kcopy->isEnabled());
    kcat->setCurrentIndex(1);
    REQUIRE(kout->toPlainText().contains("0007"));
    kcat->setCurrentIndex(3);
    REQUIRE(kout->toPlainText()==QStringLiteral("キー\tA件数\tB件数\nPC002\t2\t1"));
    screenshot(w,"rekey-keyed-diff");
    kj->setValue(1);
    REQUIRE(kout->toPlainText().isEmpty()&&!kcopy->isEnabled());
    krun->click();
    REQUIRE(kout->toPlainText().isEmpty()&&!kcopy->isEnabled()&&kstatus->text().contains(QStringLiteral("列名が一致しません")));
    auto* ki=w->findChild<QSpinBox*>("rekeyKeyedAKey");
    REQUIRE(ki);
    ka->setPlainText(QStringLiteral("端末ID\tOSビルド\nPC001\t10001\n0007\t10002"));
    kb->setPlainText(QStringLiteral("OSビルド\t端末ID\n10003\tPC001\n10004\t0007"));
    ki->setValue(1);kj->setValue(2);kcat->setCurrentIndex(0);krun->click();
    REQUIRE(kstatus->text().contains("キー列 A: 端末ID / B: 端末ID"));
    REQUIRE(kstatus->text().contains("照合済み 2件")&&kstatus->text().contains("変更 2件（2セル）"));
    REQUIRE(kout->toPlainText().contains("0007")&&kcopy->isEnabled());
    ki->setValue(2);kj->setValue(1);krun->click();
    REQUIRE(kstatus->text().contains("キー列 A: OSビルド / B: OSビルド")&&kstatus->text().contains("一致したIDが0件"));
    kcat->setCurrentIndex(1);
    REQUIRE(kout->toPlainText().contains("0007")&&kcopy->isEnabled());
    ka->setPlainText(QStringLiteral("端末ID\tOSビルド\n\t10001"));
    ki->setValue(1);kj->setValue(2);krun->click();
    REQUIRE(kstatus->text().contains("有効な一意キーがありません"));
    tabs->setCurrentIndex(9);
    auto* address_source=w->findChild<QPlainTextEdit*>("rekeyAddressSource");
    auto* address_output=w->findChild<QPlainTextEdit*>("rekeyAddressOutput");
    auto* address_kind=w->findChild<QComboBox*>("rekeyAddressKind");
    auto* address_detail=w->findChild<QCheckBox*>("rekeyAddressDetail");
    auto* address_status=w->findChild<QLabel*>("rekeyAddressStatus");
    auto* address_run=w->findChild<QPushButton*>("rekeyAddressRun");
    auto* address_copy=w->findChild<QPushButton*>("rekeyAddressCopy");
    REQUIRE(address_source&&address_output&&address_kind&&address_detail&&address_status&&address_run&&address_copy);
    address_source->setPlainText(QStringLiteral("src=192.0.2.5 dst=192.0.2.5:443\n[2001:DB8::1]:443 2001:db8:0:0:0:0:0:1\naa-bb-cc-dd-ee-ff invalid=256.1.2.3"));
    address_run->click();
    REQUIRE(address_output->toPlainText()==QStringLiteral("192.0.2.5\n2001:db8::1\nAA:BB:CC:DD:EE:FF"));
    REQUIRE(address_status->text().contains(QStringLiteral("一意 3件"))&&address_copy->isEnabled());
    address_kind->setCurrentIndex(2);address_detail->setChecked(true);
    REQUIRE(address_output->toPlainText().contains(QStringLiteral("IPv6\t2001:db8::1\t2\t2")));
    REQUIRE(!address_output->toPlainText().contains("192.0.2.5"));
    auto* afirst=w->findChild<QPushButton*>("rekeyAddressFirst");
    auto* anext=w->findChild<QPushButton*>("rekeyAddressNext");
    auto* aprev=w->findChild<QPushButton*>("rekeyAddressPrevious");
    auto* alast=w->findChild<QPushButton*>("rekeyAddressLast");
    REQUIRE(afirst&&anext&&aprev&&alast);
    address_kind->setCurrentIndex(0);address_detail->setChecked(false);
    address_source->setPlainText(QStringLiteral("Default Gateway: 192.0.2.10\nVersion: 1.2.3.4\n\n2026-12-17 target=files-a.example address=192.0.2.10 192.0.2.10\nnext=192.0.2.11"));
    address_run->click();
    REQUIRE(afirst->isEnabled()&&anext->isEnabled()&&!aprev->isEnabled());
    afirst->click();
    REQUIRE(address_source->textCursor().blockNumber()==0);
    anext->click();
    REQUIRE(address_source->textCursor().blockNumber()==3&&aprev->isEnabled()&&!anext->isEnabled());
    REQUIRE(address_source->textCursor().selectedText().contains("target=files-a.example"));
    aprev->click();REQUIRE(address_source->textCursor().blockNumber()==0);
    alast->click();REQUIRE(address_source->textCursor().blockNumber()==3);
    address_detail->setChecked(true);
    REQUIRE(address_output->toPlainText().contains(QStringLiteral("IPv4\t192.0.2.10\t3\t1\t4")));
    screenshot(w,"rekey-address-extract");

    address_source->setPlainText(QStringLiteral("なし"));
    REQUIRE(address_output->toPlainText().isEmpty()&&!address_copy->isEnabled()&&!afirst->isEnabled()&&!anext->isEnabled());
    address_run->click();
    REQUIRE(address_status->text().contains(QStringLiteral("有効な形式")));
    tabs->setCurrentIndex(10);
    auto* cidrs=w->findChild<QPlainTextEdit*>("rekeyNetworkCIDRs");
    auto* netips=w->findChild<QPlainTextEdit*>("rekeyNetworkIPs");
    auto* netoutput=w->findChild<QPlainTextEdit*>("rekeyNetworkOutput");
    auto* netstatus=w->findChild<QLabel*>("rekeyNetworkStatus");
    auto* netrun=w->findChild<QPushButton*>("rekeyNetworkRun");
    auto* netcopy=w->findChild<QPushButton*>("rekeyNetworkCopy");
    auto* netcategory=w->findChild<QComboBox*>("rekeyNetworkCategory");
    REQUIRE(cidrs&&netips&&netoutput&&netstatus&&netrun&&netcopy&&netcategory);
    cidrs->setPlainText(QStringLiteral("192.0.2.12/24\t拠点A\n192.0.2.128/25\t予備\n2001:db8::/32"));
    netips->setPlainText(QStringLiteral("192.0.2.140\n192.0.2.10\n2001:db8::1\n203.0.113.1\n不正"));
    netrun->click();
    REQUIRE(netoutput->toPlainText().contains(QStringLiteral("192.0.2.140\t192.0.2.140\t一致\t192.0.2.128/25\t2\t1")));
    REQUIRE(netstatus->text().contains(QStringLiteral("IP一致 3 / 対象外 1 / 不正入力 1"))&&netcopy->isEnabled());
    netcategory->setCurrentIndex(2);
    REQUIRE(netoutput->toPlainText().contains(QStringLiteral("203.0.113.1"))&&!netoutput->toPlainText().contains(QStringLiteral("192.0.2.140")));
    netcategory->setCurrentIndex(4);
    REQUIRE(netoutput->toPlainText().contains(QStringLiteral("192.0.2.12/24\t192.0.2.0/24\t拠点A\tあり")));
    cidrs->appendPlainText("invalid");
    REQUIRE(netoutput->toPlainText().isEmpty()&&!netcopy->isEnabled());
    netrun->click();
    REQUIRE(netstatus->text().contains(QStringLiteral("照合を停止"))&&netoutput->toPlainText().isEmpty());
    tabs->setCurrentIndex(11);
    auto* timesource=w->findChild<QPlainTextEdit*>("rekeyTimestampBatchSource");
    auto* timeout=w->findChild<QPlainTextEdit*>("rekeyTimestampBatchOutput");
    auto* timestatus=w->findChild<QLabel*>("rekeyTimestampBatchStatus");
    auto* timesort=w->findChild<QCheckBox*>("rekeyTimestampBatchSort");
    auto* timerun=w->findChild<QPushButton*>("rekeyTimestampBatchRun");
    auto* timecopy=w->findChild<QPushButton*>("rekeyTimestampBatchCopy");
    REQUIRE(timesource&&timeout&&timestatus&&timesort&&timerun&&timecopy);
    timesource->setPlainText(QStringLiteral("unixms:1000\t開始\n無効\nunixms:2500\t完了\nunixms:2000\t=1+1"));
    timerun->click();
    REQUIRE(timestatus->text().contains(QStringLiteral("有効 3 / 不正 1 / 最古〜最新 1500ms")));
    REQUIRE(timeout->toPlainText().contains(QStringLiteral("2500\t\t完了")));
    REQUIRE(timeout->toPlainText().contains(QStringLiteral("2000\t-500\t'=1+1")));
    REQUIRE(timecopy->isEnabled());
    timesort->setChecked(true);
    REQUIRE(timeout->toPlainText().isEmpty()&&!timecopy->isEnabled());
    timerun->click();
    REQUIRE(timeout->toPlainText().contains(QStringLiteral("2000\t1000\t'=1+1")));
    REQUIRE(timeout->toPlainText().contains(QStringLiteral("2500\t500\t完了")));
    timesort->setChecked(false);
    timesource->setPlainText(QStringLiteral(
        "2026-12-24T15:00:00.123456700Z\tlater\n"
        "2026-12-25T00:00:00.123456100+09:00\tearlier\n"
        "2026-12-24T15:00:00.123456100Z\tequal"));
    timerun->click();
    REQUIRE(timestatus->text().contains(QStringLiteral("最古〜最新 0.0006ms")));
    REQUIRE(timeout->toPlainText().contains(QStringLiteral("1798124400123\t-0.0006\tearlier")));
    REQUIRE(timeout->toPlainText().contains(QStringLiteral("1798124400123\t0\tequal")));
    timesort->setChecked(true);
    timerun->click();
    REQUIRE(timeout->toPlainText().indexOf(QStringLiteral("earlier"))<timeout->toPlainText().indexOf(QStringLiteral("equal")));
    REQUIRE(timeout->toPlainText().indexOf(QStringLiteral("equal"))<timeout->toPlainText().indexOf(QStringLiteral("later")));
    REQUIRE(timeout->toPlainText().contains(QStringLiteral("1798124400123\t0.0006\tlater")));
    tabs->setCurrentIndex(12);
    auto* union_source=w->findChild<QPlainTextEdit*>("rekeyCIDRUnionSource");
    auto* union_output=w->findChild<QPlainTextEdit*>("rekeyCIDRUnionOutput");
    auto* union_status=w->findChild<QLabel*>("rekeyCIDRUnionStatus");
    auto* union_run=w->findChild<QPushButton*>("rekeyCIDRUnionRun");
    auto* union_copy=w->findChild<QPushButton*>("rekeyCIDRUnionCopy");
    REQUIRE(union_source&&union_output&&union_status&&union_run&&union_copy);
    union_source->setPlainText(QStringLiteral(
      "192.0.2.0/25\n192.0.2.128 - 192.0.2.255\n192.0.2.1\n2001:db8:: - 2001:db8::1"));
    union_run->click();
    REQUIRE(union_output->toPlainText()==QStringLiteral("192.0.2.0/24\n2001:db8::/127"));
    REQUIRE(union_status->text().contains(QStringLiteral("入力 4行 → CIDR 2件"))&&union_copy->isEnabled());
    union_source->appendPlainText("192.0.2.1/24");
    REQUIRE(union_output->toPlainText().isEmpty()&&!union_copy->isEnabled());
    union_run->click();
    REQUIRE(union_output->toPlainText().isEmpty()&&union_status->text().contains(QStringLiteral("ホスト部のあるCIDR行: 5")));
    union_source->setPlainText(QStringLiteral("192.0.2.5 - 192.0.2.4"));
    union_run->click();
    REQUIRE(union_output->toPlainText().isEmpty()&&!union_copy->isEnabled()&&union_status->text().contains(QStringLiteral("不正行: 1")));
    tabs->setCurrentIndex(13);
    auto* cb=w->findChild<QPlainTextEdit*>("rekeyCIDRDiffBefore");
    auto* ca=w->findChild<QPlainTextEdit*>("rekeyCIDRDiffAfter");
    auto* co=w->findChild<QPlainTextEdit*>("rekeyCIDRDiffOutput");
    auto* cs=w->findChild<QLabel*>("rekeyCIDRDiffStatus");
    auto* cr=w->findChild<QPushButton*>("rekeyCIDRDiffRun");
    auto* ck=w->findChild<QComboBox*>("rekeyCIDRDiffKind");
    auto* cc=w->findChild<QPushButton*>("rekeyCIDRDiffCopy");
    REQUIRE(cb&&ca&&co&&cs&&cr&&ck&&cc);
    cb->setPlainText(QStringLiteral("192.0.2.0/24\n2001:db8::/32"));
    ca->setPlainText(QStringLiteral("192.0.2.128/25\n203.0.113.1\n2001:db8::/32"));
    cr->click();
    REQUIRE(co->toPlainText()==QStringLiteral("203.0.113.1/32")&&cc->isEnabled());
    ck->setCurrentIndex(1);
    REQUIRE(co->toPlainText()==QStringLiteral("192.0.2.0/25"));
    ck->setCurrentIndex(2);
    REQUIRE(co->toPlainText()==QStringLiteral("192.0.2.128/25\n2001:db8::/32"));
    ca->setPlainText(cb->toPlainText());
    REQUIRE(co->toPlainText().isEmpty()&&!cc->isEnabled());
    cr->click();
    REQUIRE(cs->text().contains(QStringLiteral("アドレス集合に差分はありません")));
    ck->setCurrentIndex(0);
    REQUIRE(co->toPlainText().isEmpty()&&!cc->isEnabled());
    ca->appendPlainText(QStringLiteral("192.0.2.1/24"));
    cr->click();
    REQUIRE(cs->text().contains(QStringLiteral("ホスト部のあるCIDR行: 3")));
    REQUIRE(co->toPlainText().isEmpty()&&!cc->isEnabled());
    tabs->setCurrentIndex(14);
    auto* qs=w->findChild<QPlainTextEdit*>("rekeyQuerySource");
    auto* qf=w->findChild<QComboBox*>("rekeyQueryFormat");
    auto* qcols=w->findChild<QLineEdit*>("rekeyQueryColumns");
    auto* qfilter=w->findChild<QComboBox*>("rekeyQueryFilter");
    auto* qfc=w->findChild<QSpinBox*>("rekeyQueryFilterColumn");
    auto* qterm=w->findChild<QLineEdit*>("rekeyQueryTerm");
    auto* qsort=w->findChild<QComboBox*>("rekeyQuerySort");
    auto* qsc=w->findChild<QSpinBox*>("rekeyQuerySortColumn");
    auto* qo=w->findChild<QPlainTextEdit*>("rekeyQueryOutput");
    auto* qrun=w->findChild<QPushButton*>("rekeyQueryRun");
    auto* qcopy=w->findChild<QPushButton*>("rekeyQueryCopy");
    auto* qstatus=w->findChild<QLabel*>("rekeyQueryStatus");
    REQUIRE(qs&&qf&&qcols&&qfilter&&qfc&&qterm&&qsort&&qsc&&qo&&qrun&&qcopy&&qstatus);
    qf->setCurrentIndex(1);qs->setPlainText(QStringLiteral("ID,N,状態\n0007,10,未適用\n0002,2,未適用\n0001,1,済"));
    qcols->setText("3,1");qfilter->setCurrentIndex(1);qfc->setValue(3);qterm->setText(QStringLiteral("未適用"));qsort->setCurrentIndex(3);qsc->setValue(2);qrun->click();
    REQUIRE(qo->toPlainText()==QStringLiteral("状態\tID\n未適用\t0002\n未適用\t0007")&&qcopy->isEnabled());
    qsort->setCurrentIndex(4);REQUIRE(qo->toPlainText().isEmpty()&&!qcopy->isEnabled());qrun->click();
    REQUIRE(qo->toPlainText()==QStringLiteral("状態\tID\n未適用\t0007\n未適用\t0002"));
    qs->appendPlainText(QStringLiteral("0003,1e3,未適用"));qrun->click();
    REQUIRE(qo->toPlainText().isEmpty()&&!qcopy->isEnabled()&&qstatus->text().contains(QStringLiteral("5行目")));
    tabs->setCurrentIndex(15);
    auto* gs=w->findChild<QPlainTextEdit*>("rekeyGroupSource");
    auto* gf=w->findChild<QComboBox*>("rekeyGroupFormat");
    auto* gk=w->findChild<QLineEdit*>("rekeyGroupKeys");
    auto* gm=w->findChild<QSpinBox*>("rekeyGroupMeasure");
    auto* go=w->findChild<QPlainTextEdit*>("rekeyGroupOutput");
    auto* gr=w->findChild<QPushButton*>("rekeyGroupRun");
    auto* gc=w->findChild<QPushButton*>("rekeyGroupCopy");
    auto* gst=w->findChild<QLabel*>("rekeyGroupStatus");
    REQUIRE(gs&&gf&&gk&&gm&&go&&gr&&gc&&gst);
    gf->setCurrentIndex(1);gk->setText("1,2");gm->setValue(3);
    gs->setPlainText(QStringLiteral("部署,状態,容量\n001,未適用,0.1\n001,未適用,0.2\n002,済,"));
    gr->click();
    REQUIRE(go->toPlainText().contains(QStringLiteral("001\t未適用\t2\t2\t0\t0.3\t0.1\t0.2"))&&gc->isEnabled());
    gm->setValue(0);REQUIRE(go->toPlainText().isEmpty()&&!gc->isEnabled());gr->click();
    REQUIRE(go->toPlainText()==QStringLiteral("部署\t状態\t件数\n001\t未適用\t2\n002\t済\t1"));
    gm->setValue(3);gs->appendPlainText(QStringLiteral("001,済,1e3"));gr->click();
    REQUIRE(go->toPlainText().isEmpty()&&!gc->isEnabled()&&gst->text().contains(QStringLiteral("5行目")));
    tabs->setCurrentIndex(16);
    auto* la=w->findChild<QPlainTextEdit*>("rekeyLookupAText");
    auto* lb=w->findChild<QPlainTextEdit*>("rekeyLookupBText");
    auto* lcols=w->findChild<QLineEdit*>("rekeyLookupColumns");
    auto* lo=w->findChild<QPlainTextEdit*>("rekeyLookupOutput");
    auto* lr=w->findChild<QPushButton*>("rekeyLookupRun");
    auto* lc=w->findChild<QPushButton*>("rekeyLookupCopy");
    auto* ls=w->findChild<QLabel*>("rekeyLookupStatus");
    REQUIRE(la&&lb&&lcols&&lo&&lr&&lc&&ls);
    la->setPlainText(QStringLiteral("ID\t状態\n001\t未適用\n002\t済\n003\t済\n001\t済\n\t不明"));
    lb->setPlainText(QStringLiteral("ID\t部署\n001\t情シス\n002\t経理\n002\t人事"));
    lr->click();
    REQUIRE(lo->toPlainText()==QStringLiteral("ID\t状態\tB:部署\t照合結果\n001\t未適用\t情シス\t一致\n002\t済\t\tB重複\n003\t済\t\t未一致\n001\t済\t情シス\t一致\n\t不明\t\t空白キー")&&lc->isEnabled());
    REQUIRE(ls->text().contains(QStringLiteral("一致 2")));
    lcols->setText("3");REQUIRE(lo->toPlainText().isEmpty()&&!lc->isEnabled());
    lr->click();REQUIRE(lo->toPlainText().isEmpty()&&!lc->isEnabled());
    tabs->setCurrentIndex(17);
    auto* ss=w->findChild<QLineEdit*>("rekeySplitSource");
    auto* sp=w->findChild<QSpinBox*>("rekeySplitPrefix");
    auto* sd=w->findChild<QCheckBox*>("rekeySplitDetails");
    auto* so=w->findChild<QPlainTextEdit*>("rekeySplitOutput");
    auto* sr=w->findChild<QPushButton*>("rekeySplitRun");
    auto* sc=w->findChild<QPushButton*>("rekeySplitCopy");
    auto* st=w->findChild<QLabel*>("rekeySplitStatus");
    REQUIRE(ss&&sp&&sd&&so&&sr&&sc&&st);
    ss->setText("192.0.2.0/24");sp->setValue(26);sr->click();
    REQUIRE(so->toPlainText().contains("192.0.2.0/26\t192.0.2.0\t192.0.2.63\t64\t192.0.2.1\t192.0.2.62\t62\t192.0.2.63")&&sc->isEnabled());
    sd->setChecked(false);REQUIRE(so->toPlainText()=="192.0.2.0/26\n192.0.2.64/26\n192.0.2.128/26\n192.0.2.192/26");
    ss->setText("192.0.2.1/24");REQUIRE(!sc->isEnabled()&&so->toPlainText().isEmpty());
    sr->click();REQUIRE(!sc->isEnabled()&&st->text().contains(QStringLiteral("ホスト部")));
    ss->setText("2001:db8::/126");sp->setValue(127);sr->click();
    REQUIRE(so->toPlainText()=="2001:db8::/127\n2001:db8::2/127"&&sc->isEnabled());
    tabs->setCurrentIndex(18);
    auto* ps=w->findChild<QPlainTextEdit*>("rekeyPivotSource");
    auto* pm=w->findChild<QSpinBox*>("rekeyPivotMeasure");
    auto* po=w->findChild<QPlainTextEdit*>("rekeyPivotOutput");
    auto* pr=w->findChild<QPushButton*>("rekeyPivotRun");
    auto* pc=w->findChild<QPushButton*>("rekeyPivotCopy");
    auto* pt=w->findChild<QLabel*>("rekeyPivotStatus");
    REQUIRE(ps&&pm&&po&&pr&&pc&&pt);
    ps->setPlainText(QStringLiteral("部署\t状態\t量\n001\t未適用\t0.1\n002\t済\t\n001\t未適用\t0.2"));
    pr->click();
    REQUIRE(po->toPlainText()==QStringLiteral("行種別\t部署\t分類:未適用\t分類:済\t合計\nデータ\t001\t2\t0\t2\nデータ\t002\t0\t1\t1\n総計\t\t2\t1\t3")&&pc->isEnabled());
    pm->setValue(3);REQUIRE(po->toPlainText().isEmpty()&&!pc->isEnabled());pr->click();
    REQUIRE(po->toPlainText()==QStringLiteral("行種別\t部署\t分類:未適用\t分類:済\t合計\nデータ\t001\t0.3\t\t0.3\nデータ\t002\t\t\t\n総計\t\t0.3\t\t0.3")&&pc->isEnabled());
    REQUIRE(pt->text().contains(QStringLiteral("空欄 1")));
    ps->appendPlainText("003\t済\t1e3");pr->click();REQUIRE(!pc->isEnabled()&&pt->text().contains(QStringLiteral("5行目")));
    tabs->setCurrentIndex(8);
    auto* typed = w->findChild<QLineEdit*>("PersonalTypoTyped");
    auto* corrected = w->findChild<QLineEdit*>("PersonalTypoCorrected");
    auto* rules = w->findChild<QPlainTextEdit*>("PersonalTypoEditor");
    auto* surface = w->findChild<QLineEdit*>("PersonalTypoSurface");
    auto* scope = w->findChild<QComboBox*>("PersonalTypoScope");
    REQUIRE(scope && scope->currentIndex()==0);
    scope->setCurrentIndex(2);
    REQUIRE(typed && corrected && surface && rules && rules->toPlainText().contains("くたさい"));
    typed->setText(QStringLiteral("かくんに"));
    corrected->setText(QStringLiteral("かくにん"));
    surface->setText(QStringLiteral("確認"));
    Button(w, "補正ルールを追加")->click();
    REQUIRE(rules->toPlainText().contains(QStringLiteral("かくんに\tかくにん\t確認")));
    const auto valid_rules = rules->toPlainText();
    rules->setPlainText(valid_rules + QStringLiteral("\nくたさい\tくれさい"));
    Button(w, "設定に戻る")->click();
    REQUIRE(w->isVisible());
    rules->setPlainText(valid_rules);
    screenshot(w, "rekey-personal-typo");
    Button(w, "設定に戻る")->click();
  });
  OpenRekeyTools(edit);
  const auto changed = RekeyToolsDraft::Get(edit);
  REQUIRE(changed.typing_stats);
  REQUIRE(changed.typo_rules.size() == 3);
  REQUIRE(changed.typo_rules.last().toObject().value("corrected").toString() == "かくにん");
  REQUIRE(changed.typo_rules.last().toObject().value("surface").toString() == "確認");
  REQUIRE(changed.typo_rules.last().toObject().value("allow_segments").toBool());
  REQUIRE(changed.phrases.size() == 3);
  REQUIRE(changed.phrases.first().toObject().value("favorite").toBool());
  REQUIRE(changed.phrases.last().toObject().value("phrase").toString() == "合成例文\n試験用");
  REQUIRE(changed.picker.value("⚾").toObject().value("star").toBool());
  // New fill-in phrase is explicitly registered, uses a single input for
  // repeated names and never writes the entered values to the draft.
  auto form_draft = changed;
  form_draft.phrases.append(QJsonObject{{"reading","さぎょう"},
      {"phrase","対象：{{rekey-input:対象}} / {{rekey-input:対象}} / {{rekey-input:作業}}" }});
  QJsonArray form_import;
  REQUIRE(ImportPhrases(ExportPhrases(form_draft.phrases),&form_import));
  REQUIRE(form_import.size()==form_draft.phrases.size());
  auto bad_form=form_import;
  bad_form.append(QJsonObject{{"reading","さぎょう2"},{"phrase","{{rekey-input:}}" }});
  REQUIRE(!ImportPhrases(ExportPhrases(bad_form),&form_import));
  form_draft.Set(edit);
  QTimer::singleShot(30,[&]{
    auto* w=qobject_cast<QDialog*>(QApplication::activeModalWidget());
    REQUIRE(w);
    auto* rows=w->findChild<QListWidget*>("rekeyPhraseList");
    REQUIRE(rows&&rows->count()==4);
    rows->setCurrentRow(3);
    QTimer::singleShot(20,[&]{
      auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      REQUIRE(d&&d!=w&&d->objectName()=="rekeyFillPhraseDialog");
      auto fields=d->findChildren<QLineEdit*>("rekeyFillField");
      auto* result=d->findChild<QPlainTextEdit*>("rekeyFillResult");
      auto* copy=d->findChild<QPushButton*>("rekeyFillCopy");
      REQUIRE(fields.size()==2&&result&&copy&&!copy->isEnabled());
      fields[0]->setText("PC001");
      REQUIRE(!copy->isEnabled());
      fields[1]->setText("更新");
      REQUIRE(copy->isEnabled()&&result->toPlainText()=="対象：PC001 / PC001 / 更新");
      fields[1]->clear();
      REQUIRE(!copy->isEnabled()&&result->toPlainText().isEmpty());
      d->reject();  // no real system clipboard use
    });
    Button(w,"コピー")->click();
    REQUIRE(RekeyToolsDraft::Get(edit).phrases==form_draft.phrases);
    w->reject(); // no values persist
  });
  OpenRekeyTools(edit,0);
  REQUIRE(RekeyToolsDraft::Get(edit).phrases==form_draft.phrases);
  private_box->setChecked(true);
  QTimer::singleShot(30, [&] {
    auto* w = qobject_cast<QDialog*>(QApplication::activeModalWidget());
    REQUIRE(w);
    REQUIRE(!w->findChild<QPlainTextEdit*>("rekeyStatsReport")->toPlainText().contains("27文字"));
    w->findChild<QCheckBox*>("rekeyStatsEnabled")->click();
    w->reject();
  });
  OpenRekeyTools(edit, 3);
  REQUIRE(RekeyToolsDraft::Get(edit).typing_stats);
  puts("PASS: templates, picker, clipboard policy, quick tools, aggregate statistics and native Qt panel.");
}
