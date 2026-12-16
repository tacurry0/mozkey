// Licensed under the same terms as Mozc.
// Fixed synthetic cases only. This binary never opens a live IME session.
#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#ifdef __linux__
#include <time.h>
#endif

#include "absl/flags/flag.h"
#include "base/file/temp_dir.h"
#include "base/init_mozc.h"
#include "base/system_util.h"
#include "config/config_handler.h"
#include "data_manager/data_manager.h"
#include "data_manager/oss/oss_data_manager.h"
#include "engine/engine.h"
#include "protocol/candidate_window.pb.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"
#include "session/session_handler.h"
#include "protocol/rekey_app_profile.h"

ABSL_FLAG(std::string, probe_mode, "", "off|strong|max|private|incognito");
ABSL_FLAG(bool, probe_audit, false, "Use the extended synthetic audit corpus");
ABSL_FLAG(std::string, probe_dataset, "", "Known local Mozc dataset for synthetic QA only");
ABSL_FLAG(bool, probe_normal_details, false,
          "Add balanced ordinary-conversion contrasts and native candidate traces");

ABSL_FLAG(bool, probe_auxiliary_repeat, false,
          "Use the separate duplicate-kana auxiliary QA controls");

ABSL_FLAG(bool, probe_greeting, false, "Run explicit greeting ordering fixtures");
ABSL_FLAG(bool, probe_greeting_live, false, "Run live conversion before explicit Space");
ABSL_FLAG(bool, probe_greeting_history, false, "Exercise history-enabled synthetic profile");

namespace mozc {
namespace {
using commands::Input;
using commands::KeyEvent;
using commands::SessionCommand;
using Clock = std::chrono::steady_clock;
using Ns = std::chrono::nanoseconds;

int64_t ThreadCpuNs() {
#ifdef __linux__
  timespec time{};
  if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time) == 0) {
    return 1'000'000'000LL * time.tv_sec + time.tv_nsec;
  }
#endif
  return -1;
}

struct Case {
  const char* id;
  std::string_view keys;
  std::string_view kana;
  // Empty = no reading repair. Initial を = preserve the native object and
  // check ONLY the supplied action as the selectable alternative.
  std::string_view wanted;
};

constexpr Case kCases[] = {
    {"c_word", "nihongo", "にほんご", ""},
    {"c_mail", "osewaninatteorimasu", "おせわになっております", ""},
    {"c_thanks", "arigatougozaimasu", "ありがとうございます", ""},
    {"c_neg", "kakuninnsimasenn", "かくにんしません", ""},
    {"c_chat", "arigatone", "ありがとね", ""},
    {"c_name", "satousannnionegaisimasu", "さとうさんにおねがいします", ""},
    {"c_it", "setuzokudekimasenndesita", "せつぞくできませんでした", ""},
    {"c_long", "itumoosewaninatteorimasu", "いつもおせわになっております", ""},
    {"c_settings", "kinounosetteiwokakuninnsitekudasai",
     "きのうのせっていをかくにんしてください", ""},
    {"c_distribution", "konngetunosiryouwohaifusimasita",
     "こんげつのしりょうをはいふしました", ""},
    {"t_settings", "kinounosetteiwokakuninnsitekutasai",
     "きのうのせっていをかくにんしてくたさい", "を確認してください"},
    {"t_distribution", "konngetunosiryouwohaifusimamasita",
     "こんげつのしりょうをはいふしまました", "を配布しました"},
    {"t_mail", "osewaninateorimasu", "おせわになております", "お世話になっております"},
    {"t_thanks", "arigatougozamasu", "ありがとうござます", "ありがとうございます"},
    {"t_repeat", "arigatougozamamasu", "ありがとうござまます", "ありがとうございます"},
    {"t_report", "houkokusimasiita", "ほうこくしましいた", "報告しました"},
    {"t_it", "setuzokudekikimasita", "せつぞくでききました", "接続できました"},
    {"t_long", "gotaiouarigatougozamamasu", "ごたいおうありがとうござまます",
     "ご対応ありがとうございます"},
};

struct AuditCase {
  Case input;
  std::string_view family;
  // Human target for normal conversion. Observed spelling differences are
  // reviewed, not a promise that every reading has one valid surface.
  std::string_view target;
};

constexpr AuditCase kAuditCases[] = {
    {{"mail_notes", "sennzitunoutiawasedeohanasitanaiyouwobunnsyonimatomemasita",
      "せんじつのうちあわせでおはなしたないようをぶんしょにまとめました", ""}, "mail",
     "先日の打ち合わせでお話した内容を文書にまとめました"},
    {{"mail_schedule", "konnsyuunoteireikaigideraigetunosinnkouyoteiwogosetumeiitasimasu",
      "こんしゅうのていれいかいぎでらいげつのしんこうよていをごせつめいいたします", ""}, "mail",
     "今週の定例会議で来月の進行予定をご説明いたします"},
    {{"mail_decline", "asitanogogohahokanoyouzigahaitteirunodesannkadekimasenn",
      "あしたのごごはほかのようじがはいっているのでさんかできません", ""}, "mail",
     "明日の午後は他の用事が入っているので参加できません"},
    {{"mail_attach", "siryouwotennpusimasitanodegokakuninnwoonegaiitasimasu",
      "しりょうをてんぷしましたのでごかくにんをおねがいいたします", ""}, "mail",
     "資料を添付しましたのでご確認をお願いいたします"},
    {{"mail_scope", "konnkaisakuseisitasiryouhanaiyouwokakuninnsitauedesennpounikinnyoubimadeniokutteitadakemasuka",
      "こんかいさくせいしたしりょうはないようをかくにんしたうえでせんぽうにきんようびまでにおくっていただけますか", ""}, "mail",
     "今回作成した資料は内容を確認したうえで先方に金曜日までに送っていただけますか"},
    {{"mail_set", "raishuunoyoteiwokakuninnsitekutasai",
      "らいしゅうのよていをかくにんしてくたさい", "を確認してください"}, "mail", ""},
    {{"mail_share", "sennsyuunosiryouwohaifusimamasita",
      "せんしゅうのしりょうをはいふしまました", "を配布しました"}, "mail", ""},
    {{"mail_greeting", "itumoosewaninateorimasu",
      "いつもおせわになております", "いつもお世話になっております"}, "mail", ""},

    {{"name_konno", "konnnosannnininnzuuwotutaemasu", "こんのさんににんずうをつたえます", ""},
     "name", "紺野さんに人数を伝えます"},
    {{"name_asagi", "asagisannkararenrakuhaarimasenn", "あさぎさんかられんらくはありません", ""},
     "name", "浅木さんから連絡はありません"},
    {{"name_mikumo", "mikumosannwokaiginiyobimasu", "みくもさんをかいぎによびます", ""},
     "name", "三雲さんを会議に呼びます"},
    {{"name_mori", "morisannnokannjiwoosietekudasai", "もりさんのかんじをおしえてください", ""},
     "name", "森さんの漢字を教えてください"},
    {{"name_hara", "harasannwookurimasita", "はらさんをおくりました", ""},
     "name", "原さんを送りました"},

    {{"casual_sleep", "mounerune", "もうねるね", ""}, "casual", "もう寝るね"},
    {{"casual_decline", "kyouhaikanainnda", "きょうはいかないんだ", ""}, "casual", "今日は行かないんだ"},
    {{"casual_tea", "otyadeiittekotoda", "おちゃでいいってことだ", ""}, "casual", "お茶でいいってことだ"},
    {{"casual_time", "mattyattegomennne", "まっちゃってごめんね", ""}, "casual", "待っちゃってごめんね"},
    {{"casual_ok", "yabaiyabasugiru", "やばいやばすぎる", ""}, "casual", "やばいやばすぎる"},
    {{"casual_fun", "sorewakaruwa", "それわかるわ", ""}, "casual", "それわかるわ"},

    {{"sports_pitcher", "sennpatutousyuwokoutaisimasu", "せんぱつとうしゅをこうたいします", ""},
     "sports", "先発投手を交代します"},
    {{"sports_gap", "satyuukannniyowainiruidawoutimasita", "さちゅうかんによわいにるいだをうちました", ""},
     "sports", "左中間に弱い二塁打を打ちました"},
    {{"sports_extra", "entyousennnosaigohasayonaradeowarimasita", "えんちょうせんのさいごはさよならでおわりました", ""},
     "sports", "延長戦の最後はサヨナラで終わりました"},
    {{"extra_sports_win", "entyousenndekatimasita", "えんちょうせんでかちました", ""},
      "sports", "延長戦で勝ちました"},
    {{"extra_sports_tie", "entyousenndedoutennnioitukimasita", "えんちょうせんでどうてんにおいつきました", ""},
      "sports", "延長戦で同点に追いつきました"},
    {{"extra_sports_advance", "tuginosiaidehaentyousennnisusumimasita", "つぎのしあいではえんちょうせんにすすみました", ""},
      "sports", "次の試合では延長戦に進みました"},
    {{"extra_sports_goal", "entyousenndesennseigo-ruwokimemasita", "えんちょうせんでせんせいごーるをきめました", ""},
      "sports", "延長戦で先制ゴールを決めました"},
    {{"extra_sports_score", "entyousennnosukoa-wokakuninnsimasita", "えんちょうせんのすこあーをかくにんしました", ""},
      "sports", "延長戦のスコアーを確認しました"},
    {{"extra_geometry_intersection", "tyokusennnoentyousennnikoutennwotorimasu", "ちょくせんのえんちょうせんにこうてんをとります", ""},
      "geometry", "直線の延長線に交点を取ります"},
    {{"extra_geometry_dot", "entyousennzyounitenwookimasu", "えんちょうせんじょうにてんをおきます", ""},
      "geometry", "延長線上に点を置きます"},
    {{"extra_geometry_landmark", "entyousennnosaigonimezirusiwotukemasu", "えんちょうせんのさいごにめじるしをつけます", ""},
      "geometry", "延長線の最後に目印を付けます"},
    {{"extra_geometry_board", "entyousennnosaigoniitawoharimasita", "えんちょうせんのさいごにいたをはりました", ""},
      "geometry", "延長線の最後に板を貼りました"},
    {{"extra_metaphor", "koremadenohousinnnoentyousennzyouniarimasu", "これまでのほうしんのえんちょうせんじょうにあります", ""},
      "geometry", "これまでの方針の延長線上にあります"},
    {{"extra_geometry_goal_line", "kamerahago-rurainnnoentyousennniokimasita", "かめらはごーるらいんのえんちょうせんにおきました", ""},
      "geometry", "カメラはゴールラインの延長線に置きました"},
    {{"extra_metaphor_win", "koremadenohousinnnoentyousenndekatimasita", "これまでのほうしんのえんちょうせんでかちました", ""},
      "geometry", "これまでの方針の延長線で勝ちました"},
    {{"extra_metaphor_match", "koremadenonagarenoentyousenndesiaiwoerabimasita", "これまでのながれのえんちょうせんでしあいをえらびました", ""},
      "geometry", "これまでの流れの延長線で試合を選びました"},
    {{"extra_ambiguous", "entyousennwokakuninnsimasu", "えんちょうせんをかくにんします", ""},
      "ambiguous", ""},
    {{"extra_ambiguous_ending", "entyousennnosaigowokakuninnsimasu", "えんちょうせんのさいごをかくにんします", ""},
      "ambiguous", ""},
    {{"sports_soccer", "saisyuubannnidoutenngo-ruwokimemasita", "さいしゅうばんにどうてんごーるをきめました", ""},
     "sports", "最終盤に同点ゴールを決めました"},
    {{"sports_relay", "tyuukeiwokakuninnsitekutasai", "ちゅうけいをかくにんしてくたさい", "を確認してください"},
     "sports", ""},

    {{"it_timeout", "setuzokugataimuautositanodegamennwokakuninnsiteimasu",
      "せつぞくがたいむあうとしたのでがめんをかくにんしています", ""}, "it", "接続がタイムアウトしたので画面を確認しています"},
    {{"it_backup", "kannrisaba-nobakkuappuwoyoyakusimasita", "かんりさばーのばっくあっぷをよやくしました", ""},
     "it", "管理サーバーのバックアップを予約しました"},
    {{"it_powershell", "pawa-syerudesukuriputowosakuseisimasita",
      "ぱわーしぇるですくりぷとをさくせいしました", ""}, "it", "PowerShellでスクリプトを作成しました"},
    {{"it_network", "nettowa-kubunnriwoyorunikakuninnsimasita", "ねっとわーくぶんりをよるにかくにんしました", ""},
     "it", "ネットワーク分離を夜に確認しました"},
    {{"it_dns", "dhi-enuesunokyassyuwosakuzyosimasita", "でぃーえぬえすのきゃっしゅをさくじょしました", ""},
     "it", "DNSのキャッシュを削除しました"},
    {{"it_retry", "saisetuzokugadekikimasita", "さいせつぞくができきました", "再接続ができました"},
     "it", ""},
    {{"it_repair", "kaisenwokakuninnsitekutasai", "かいせんをかくにんしてくたさい", "を確認してください"},
     "it", ""},
};

constexpr Case kAuxiliaryCases[] = {
    {"greet_si", "yoosikuonegaisimasu", "よおしくおねがいします", "よろしくお願いします"},
    {"greet_shi", "yooshikuonegaishimasu", "よおしくおねがいします", "よろしくお願いします"},
    {"greet_correct", "yoroshikuonegaishimasu", "よろしくおねがいします", ""},
    {"greet_partial", "yooshiku", "よおしく", ""},
    {"greet_literal", "qzxyooshikuonegaishimasu", "ｑｚょおしくおねがいします", ""},
    {"greet_prefix", "kotosimoyooshikuonegaisimasu", "ことしもよおしくおねがいします", ""},
    {"aux_reconnect", "saisetuzokugadekikimasita", "さいせつぞくができきました", "再接続ができました"},
    {"aux_convert", "hennkanngadedekimasita", "へんかんがでできました", "変換ができました"},
    {"aux_register", "tourokugadekimamasita", "とうろくができまました", "登録ができました"},
    {"aux_recover", "fukkyuugadekimasisita", "ふっきゅうができましした", "復旧ができました"},
    {"aux_search", "kennsakugadekikimasu", "けんさくができきます", "検索ができます"},
    {"aux_restore", "fukugenngadekikimasenn", "ふくげんができきません", "復元ができません"},
    {"aux_prepare", "jyunnbigadedekimasenndesita", "じゅんびがでできませんでした", "準備ができませんでした"},
    {"aux_stream", "haisinngadekimasisita", "はいしんができましした", "配信ができました"},
    {"aux_restart", "saikidougadekikimasita", "さいきどうができきました", "再起動ができました"},
    {"aux_reregister", "saitourokugadekimamasita", "さいとうろくができまました", "再登録ができました"},

    {"valid_heard_meeting", "kaigidekikimasita", "かいぎでききました", ""},
    {"valid_heard_shop", "misedekikimasita", "みせでききました", ""},
    {"valid_heard_counter", "madogutidekikimasenndesita", "まどぐちでききませんでした", ""},
    {"valid_heard_classroom", "kyousitudekikimasu", "きょうしつでききます", ""},
    {"valid_heard_radio", "raziodekikimasita", "らじおでききました", ""},
    {"valid_heard_home", "zaitakudekikimasenn", "ざいたくでききません", ""},
    {"valid_heard_local", "sonobadekikimasita", "そのばでききました", ""},
    {"valid_heard_name", "tanakasanngakikimasita", "たなかさんがききました", ""},
    {"valid_heard_noun", "tantousyagakikimasita", "たんとうしゃがききました", ""},
    {"valid_intended_triple", "hanasiwokikikiremasenn", "はなしをきききれません", ""},
    {"valid_available", "saisetuzokugadekimasita", "さいせつぞくができました", ""},
    {"valid_unavailable", "fukugenngadekimasenndesita", "ふくげんができませんでした", ""},
    {"negative_name_like", "tanakasanngadekikimasita", "たなかさんができきました", ""},
    {"negative_loanword", "tesutogadekikimasita", "てすとができきました", ""},
    {"negative_no_particle", "saisetuzokudekikimasita", "さいせつぞくでききました", ""},
    {"negative_repeated_end", "yoyakugadekimasennnn", "よやくができませんん", ""},
    {"negative_not_auxiliary", "yoyakugaderererumasita", "よやくがでれれるました", ""},
};

// One process per mode. Time only EvalCommand, excluding fixture construction,
// checking, candidate traversal, logging and all startup/teardown operations.
class Probe {
 public:
  Probe(SessionHandler& handler, bool is_private, bool audit)
      : handler_(handler), is_private_(is_private), audit_(audit) {}

  bool Run(const std::string& mode, uint32_t level) {
    restricted_ = mode == "off" || mode == "weak" || mode == "private" ||
                  mode == "incognito" || mode == "spelling_off";
    Begin(Input::GET_CONFIG);
    if (!Eval() || !out().has_config() ||
        out().config().rekey_correction_level() != level ||
        out().config().incognito_mode() != (mode == "incognito") ||
        out().config().use_live_conversion() != absl::GetFlag(FLAGS_probe_greeting_live) ||
        out().config().use_zenz_live_correction()) {
      return false;
    }
    auto* create = Begin(Input::CREATE_SESSION);
    if (mode == "code") {
      create->mutable_application_info()->set_rekey_client_scope(
          rekey::AppScope("Rekey-QA-editor.exe"));
    }
    if (!Eval() || !out().id()) return false;
    id_ = out().id();
    if (!Special(KeyEvent::ON)) return false;
    std::cout << (audit_ ? "rekey-session-audit-v1\t" : "rekey-session-v1\t")
              << mode << "\n";
    if (absl::GetFlag(FLAGS_probe_greeting)) return GreetingReplay(mode);
    if (absl::GetFlag(FLAGS_probe_auxiliary_repeat)) {
      bool ok = true;
      for (const auto& item : kAuxiliaryCases) {
        if (audit_) AuditMeta(item, "auxiliary", "");
        if (!Measure(item)) {
          std::cerr << "Auxiliary QA failed: " << mode << " / " << item.id << "\n";
          ok = false;
        }
      }
      Begin(Input::DELETE_SESSION);
      return Eval() && ok;
    }
    for (const auto& item : kCases) {
      if (audit_) AuditMeta(item, "control", "");
      if (!Measure(item)) {
        std::cerr << "Probe failed: " << mode << " / " << item.id << "\n";
        return false;
      }
    }
    bool audit_ok = true;
    if (audit_) {
      const bool normal_details = absl::GetFlag(FLAGS_probe_normal_details);
      for (const auto& item : kAuditCases) {
        if (!normal_details &&
            std::string_view(item.input.id).starts_with("extra_")) {
          continue;
        }
        AuditMeta(item.input, item.family, item.target);
        if (!Measure(item.input)) {
          std::cerr << "Audit failed: " << mode << " / " << item.input.id << "\n";
          audit_ok = false;
        }
      }
    }
    Begin(Input::DELETE_SESSION);
    return Eval() && audit_ok;
  }

 private:
  Input* Begin(Input::CommandType type) {
    command_.Clear();
    auto* in = command_.mutable_input();
    in->set_type(type);
    if (id_) in->set_id(id_);
    if (greeting_context_.has_preceding_text() ||
        greeting_context_.has_following_text() ||
        greeting_context_.has_input_field_type()) {
      *in->mutable_context() = greeting_context_;
    }
    if (is_private_ && (type == Input::SEND_COMMAND || type == Input::SEND_KEY)) {
      in->mutable_context()->set_is_private_input(true);
    }
    return in;
  }

  const commands::Output& out() const { return command_.output(); }

  bool Eval(bool measure_cpu = false) {
    const auto cpu_start = measure_cpu ? ThreadCpuNs() : -1;
    const auto start = Clock::now();
    const bool ok = handler_.EvalCommand(&command_);
    elapsed_ = std::chrono::duration_cast<Ns>(Clock::now() - start).count();
    if (measure_cpu) {
      const auto cpu_end = ThreadCpuNs();
      cpu_elapsed_ = cpu_start >= 0 && cpu_end >= cpu_start
                         ? cpu_end - cpu_start
                         : -1;
    }
    if (!ok || !command_.has_output() ||
        out().error_code() != commands::Output::SESSION_SUCCESS) {
      return false;
    }
    // Also check suggestions on each partial reading, outside the timer.
    if (restricted_) {
      for (const auto& word : out().all_candidate_words().candidates()) {
        const auto& label = word.annotation().description();
        if (label == "Rekey 読み補正" || label == "Rekey 表現" ||
            label == "Rekey 予測") {
          std::cerr << "Unexpected Rekey candidate in restricted mode\n";
          return false;
        }
      }
    }
    return true;
  }

  bool Special(KeyEvent::SpecialKey key) {
    Begin(Input::SEND_KEY)->mutable_key()->set_special_key(key);
    return Eval(audit_ && key == KeyEvent::SPACE);
  }

  std::string Preedit() const {
    std::string text;
    for (const auto& part : out().preedit().segment()) text += part.value();
    return text;
  }

  bool Convert(const Case& item) {
    Begin(Input::SEND_COMMAND)->mutable_command()->set_type(
        SessionCommand::RESET_CONTEXT);
    if (!Eval() || out().has_preedit()) return false;
    keys_.clear();
    for (const char key : item.keys) {
      Begin(Input::SEND_KEY)->mutable_key()->set_key_code(key);
      if (!Eval() || !out().consumed() || out().has_result()) return false;
      keys_.push_back(elapsed_);
    }
    const auto typed = Preedit();
    if (typed != item.kana) {
      if (audit_) std::cerr << "Unexpected composition: " << typed << '\n';
      return false;
    }
    return Special(KeyEvent::SPACE) &&
           out().consumed() && !out().has_result() && !Preedit().empty() &&
           out().has_all_candidate_words() &&
           out().all_candidate_words().category() == commands::CONVERSION;
  }

  bool Commit() {
    return Special(KeyEvent::ENTER) && out().consumed() && !out().has_preedit() &&
           out().has_result() && !out().result().value().empty();
  }

  bool GreetingReplay(std::string_view /*mode*/) {
    constexpr std::string_view correct = "よろしくお願いします";
    const bool live = absl::GetFlag(FLAGS_probe_greeting_live);
    auto reset = [&]() {
      greeting_context_.Clear();
      Begin(Input::SEND_COMMAND)->mutable_command()->set_type(
          SessionCommand::RESET_CONTEXT);
      return Eval() && !out().has_preedit();
    };
    auto type = [&](std::string_view keys) {
      for (const char c : keys) {
        Begin(Input::SEND_KEY)->mutable_key()->set_key_code(c);
        if (!Eval() || !out().consumed() || out().has_result()) return false;
      }
      if (live && out().has_callback() &&
          out().callback().session_command().type() ==
              SessionCommand::APPLY_LIVE_CONVERSION) {
        const SessionCommand cb = out().callback().session_command();
        *Begin(Input::SEND_COMMAND)->mutable_command() = cb;
        if (!Eval() || out().has_result()) return false;
      }
      return true;
    };
    auto trace = [&](std::string_view name, std::string_view stage) {
      std::cout << "greeting\t" << name << '\t' << stage << '\t'
                << out().live_conversion() << '\t' << out().has_result()
                << '\t' << Preedit() << '\t';
      if (out().has_result()) std::cout << out().result().value();
      std::cout << '\n';
      if (out().has_candidate_window() &&
          out().candidate_window().category() == commands::CONVERSION) {
        const auto& window = out().candidate_window();
        std::cout << "window\t" << name << '\t' << stage << '\t'
                  << window.focused_index() << '\t'
                  << (window.candidate_size() ? window.candidate(0).value() : "")
                  << '\t' << out().preedit().segment_size() << '\n';
      }
      int rank = 0;
      for (const auto& word : out().all_candidate_words().candidates()) {
        if (++rank > 4) break;
        std::cout << "row\t" << name << '\t' << stage << '\t' << rank << '\t'
                  << word.value() << '\t' << word.annotation().description() << '\n';
      }
    };
    constexpr std::string_view roman[] = {
        "yoosikuonegaisimasu", "yooshikuonegaishimasu",
        "yoroshikuonegaishimasu", "yoosiku", "kotosimoyooshikuonegaisimasu",
        "qzxyooshikuonegaishimasu"};
    if (absl::GetFlag(FLAGS_probe_greeting_history)) {
      // Test the correction alone in a fresh learning-enabled profile.
      // Other deliberately accepted alternatives can legitimately alter rank.
      if (!reset() || !type(roman[0]) || !Special(KeyEvent::SPACE) ||
          out().has_result()) return false;
      trace("history-accept", "space");
      int repair_id = -1;
      for (const auto& candidate : out().all_candidate_words().candidates()) {
        if (candidate.has_id() && candidate.value() == correct &&
            candidate.annotation().description() == "Rekey 読み補正") {
          repair_id = candidate.id();
          break;
        }
      }
      if (repair_id < 0) return false;
      auto* action = Begin(Input::SEND_COMMAND)->mutable_command();
      action->set_type(SessionCommand::SELECT_CANDIDATE);
      action->set_id(repair_id);
      if (!Eval() || out().has_result() || !Commit() ||
          out().result().value() != correct) return false;
      trace("history-accept", "enter");
      if (!reset()) return false;
      auto cfg = config::ConfigHandler::GetCopiedConfig();
      cfg.set_rekey_correction_level(3);
      *Begin(Input::SET_CONFIG)->mutable_config() = cfg;
      if (!Eval() || !type(roman[0]) || !Special(KeyEvent::SPACE) ||
          out().has_result()) return false;
      trace("history-after-opt-down", "space");
      const auto& choices = out().all_candidate_words().candidates();
      if (choices.empty() || choices.Get(0).value() != "夜") return false;
      Begin(Input::DELETE_SESSION);
      return Eval();
    }
    for (size_t i = 0; i < std::size(roman); ++i) {
      const std::string id = "f" + std::to_string(i);
      if (!reset() || !type(roman[i])) return false;
      trace(id, "before-space");
      if (i < 2) {
        if (!Commit()) return false;
        trace(id, "enter-without-space");
        if (out().result().value() == correct) return false;
        if (!reset() || !type(roman[i])) return false;
      }
      if (!Special(KeyEvent::SPACE) || out().has_result()) return false;
      trace(id, "space");
      if (!Commit()) return false;
      trace(id, "enter");
    }
    if (!reset()) return false;
    greeting_context_.set_preceding_text("引用「");
    greeting_context_.set_following_text("」");
    if (!type(roman[0])) return false;
    trace("quoted", "before-space");
    if (!Special(KeyEvent::SPACE) || out().has_result()) return false;
    trace("quoted", "space");
    if (!Commit()) return false;
    trace("quoted", "enter");
    // Direct scope test: a following already-committed 応答 suffix is not
    // included in the new composing reading, and Space returns no result.
    if (!reset()) return false;
    greeting_context_.set_following_text("お願いします");
    if (!type(roman[3]) || !Special(KeyEvent::SPACE) || out().has_result())
      return false;
    trace("committed-suffix", "space");
    if (!Commit()) return false;
    trace("committed-suffix", "enter");
    if (!reset() || !type(roman[0])) return false;
    if (!Special(KeyEvent::SPACE) || out().has_result()) return false;
    trace("cycle", "space1");
    if (!Special(KeyEvent::SPACE) || out().has_result()) return false;
    trace("cycle", "space2");
    if (!Commit()) return false;
    trace("cycle", "enter");
    if (!reset() || !type(roman[0])) return false;
    greeting_context_.set_input_field_type(commands::Context::PASSWORD);
    if (!Special(KeyEvent::SPACE) || out().has_result()) return false;
    trace("space-context-password", "space");
    Begin(Input::DELETE_SESSION);
    return Eval();
  }

  void AuditMeta(const Case& item, std::string_view family,
                 std::string_view target) const {
    std::cout << "meta\t" << item.id << '\t' << family << '\t'
              << (item.wanted.empty() ? "clean" : "typo") << '\t'
              << item.keys.size() << '\t' << item.kana.size() << '\t'
              << target << '\n';
  }

  bool Measure(const Case& item) {
    std::string original;
    // First pass is warmup. Allowing a changed first candidate on replay
    // would make the accept/reject comparison unreliable.
    for (int i = 0; i <= 8; ++i) {
      if (!Convert(item)) return false;
      const auto space_ns = elapsed_;
      const auto space_cpu_ns = cpu_elapsed_;
      if (i == 0) original = Preedit();
      if (Preedit() != original || !Commit() || out().result().value() != original) {
        return false;
      }
      if (i != 0) {
        std::cout << "time\t" << item.id << '\t' << space_ns << '\t' << elapsed_;
        if (audit_) std::cout << '\t' << space_cpu_ns;
        for (auto ns : keys_) std::cout << '\t' << ns;
        std::cout << '\n';
      }
    }

    // Untimed, separate replay. A repair may target the last segment or
    // consume several segments from the first; commit and check the WHOLE text.
    if (!Convert(item) || Preedit() != original) return false;
    const int count = out().preedit().segment_size();
    std::string preceding;
    for (int part = 0; part < count; ++part) {
      if (part && (!Special(KeyEvent::RIGHT) || !out().consumed())) return false;
      if (out().has_result() || out().preedit().segment_size() != count ||
          out().preedit().segment(part).annotation() !=
              commands::Preedit::Segment::HIGHLIGHT ||
          !out().all_candidate_words().candidates_size()) {
        return false;
      }
      int rank = 0;
      for (const auto& word : out().all_candidate_words().candidates()) {
        ++rank;
        const std::string_view case_id(item.id);
        if (rank <= 7 && (absl::GetFlag(FLAGS_probe_auxiliary_repeat) ||
                         (absl::GetFlag(FLAGS_probe_normal_details) &&
            (case_id == "mail_scope" || case_id == "sports_extra" || case_id == "it_backup" ||
             case_id.starts_with("extra_"))))) {
          std::cout << "choice\t" << case_id << '\t' << part << '\t' << rank
                    << '\t' << word.value() << '\t' << word.annotation().description() << '\n';
        }
        if (word.annotation().description() != "Rekey 読み補正") continue;
        if (!word.has_id() || rank == 1) return false;
        std::string expected(item.wanted);
        if (item.wanted.starts_with("を")) {
          const auto tail = item.wanted.substr(std::string_view("を").size());
          if (!preceding.ends_with("を") || !original.starts_with(preceding) ||
              word.value() != tail) {
            std::cerr << "Action alternative did not retain the object boundary\n";
            return false;
          }
          expected = preceding;
          expected.append(tail);
        }
        const int id = word.id();  // Begin invalidates word.
        auto* action = Begin(Input::SEND_COMMAND)->mutable_command();
        action->set_type(SessionCommand::SELECT_CANDIDATE);
        action->set_id(id);
        if (!Eval() || !out().consumed() || out().has_result() || !Commit()) {
          return false;
        }
        const bool exact = out().result().value() == expected;
        std::cout << "case\t" << item.id << '\t' << original << '\t'
                  << (exact ? "exact" : "wrong") << '\t' << rank;
        if (audit_) std::cout << '\t' << out().result().value();
        std::cout << '\n';
        return true;
      }
      preceding += out().preedit().segment(part).value();
    }
    std::cout << "case\t" << item.id << '\t' << original << "\tnone\t0"
              << (audit_ ? "\t" : "") << '\n';
    if (absl::GetFlag(FLAGS_probe_normal_details) &&
        std::string_view(item.id) == "sports_extra") {
      if (!Convert(item) || Preedit() != original) return false;
      for (const auto& word : out().all_candidate_words().candidates()) {
        if (!word.has_id() || word.value() != "延長戦の") continue;
        const int candidate_id = word.id();
        auto* action = Begin(Input::SEND_COMMAND)->mutable_command();
        action->set_type(SessionCommand::SELECT_CANDIDATE);
        action->set_id(candidate_id);
        if (!Eval() || !out().consumed() || out().has_result() || !Commit()) {
          return false;
        }
        const std::string& confirmed = out().result().value();
        std::cout << "manual\t" << item.id << '\t' << confirmed << '\n';
        return confirmed == "延長戦の最後はサヨナラで終わりました";
      }
      std::cerr << "Expected natural candidate is absent from this dataset\n";
      return false;
    }
    return true;
  }

  commands::Context greeting_context_;
  SessionHandler& handler_;
  const bool is_private_;
  const bool audit_;
  bool restricted_ = true;
  commands::Command command_;
  uint64_t id_ = 0;
  int64_t elapsed_ = 0;
  int64_t cpu_elapsed_ = -1;
  std::vector<int64_t> keys_;
};

bool Run() {
  const std::string mode = absl::GetFlag(FLAGS_probe_mode);
  if (mode != "off" && mode != "strong" && mode != "max" &&
      mode != "private" && mode != "incognito" &&
      !((absl::GetFlag(FLAGS_probe_auxiliary_repeat) || absl::GetFlag(FLAGS_probe_greeting)) &&
        (mode == "weak" || mode == "standard" || mode == "spelling_off" || mode == "code"))) {
    return false;
  }
  const uint32_t level = mode == "off" ? 0 : mode == "weak" ? 1 :
      mode == "standard" ? 2 : mode == "strong" ? 3 : 4;
  config::Config cfg;
  config::ConfigHandler::GetDefaultConfig(&cfg);
  cfg.set_preedit_method(config::Config::ROMAN);
  cfg.set_session_keymap(config::Config::MSIME);
  cfg.set_use_live_conversion(absl::GetFlag(FLAGS_probe_greeting_live));
  cfg.set_live_conversion_delay_msec(0);
  if (mode == "code") {
    auto* profile = cfg.add_rekey_app_profiles();
    profile->set_executable("Rekey-QA-editor.exe");
    profile->set_style(4);
  }
  cfg.set_use_auto_conversion(false);
  cfg.set_use_zenz_live_correction(false);
  const bool history = absl::GetFlag(FLAGS_probe_greeting_history);
  cfg.set_history_learning_level(history ? config::Config::DEFAULT_HISTORY
                                        : config::Config::NO_HISTORY);
  cfg.set_use_history_suggest(history);
  cfg.set_use_zenz_feedback_learning(false);
  cfg.set_use_zenz_feedback_recording(false);
  cfg.set_use_zenz_feedback_reuse(false);
  cfg.set_use_zenz_mozc_history_learning(false);
  cfg.set_enable_external_dictionary(false);
  cfg.set_incognito_mode(mode == "incognito");
  cfg.set_use_spelling_correction(mode != "spelling_off");
  cfg.set_show_candidate_window_on_initial_conversion(!absl::GetFlag(FLAGS_probe_greeting));
  cfg.set_rekey_correction_level(level);
  if (!config::ConfigHandler::SetConfig(cfg)) return false;
  std::unique_ptr<const DataManager> data;
  const std::string dataset = absl::GetFlag(FLAGS_probe_dataset);
  if (dataset.empty()) {
    data = std::make_unique<oss::OssDataManager>();
  } else {
    auto external = DataManager::CreateFromFile(dataset, "\xefMOZC\r\n");
    if (!external.ok()) {
      std::cerr << "Cannot load the explicitly requested QA dataset\n";
      return false;
    }
    data = *std::move(external);
  }
  std::cerr << "Dataset version: " << data->GetDataVersion() << '\n';
  auto engine = Engine::CreateEngine(std::move(data));
  if (!engine.ok()) return false;
  SessionHandler handler(*std::move(engine));
  return Probe(handler, mode == "private", absl::GetFlag(FLAGS_probe_audit))
      .Run(mode, level);
}
}  // namespace
}  // namespace mozc

int main(int argc, char** argv) {
  auto profile = mozc::TempDirectory::Default().CreateTempDirectory();
  if (!profile.ok()) return 2;
  mozc::SystemUtil::SetUserProfileDirectory(profile->path());
  mozc::InitMozc(argv[0], &argc, &argv);
  return mozc::Run() ? 0 : 1;
}
