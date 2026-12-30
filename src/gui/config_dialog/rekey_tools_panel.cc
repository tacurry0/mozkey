// Copyright 2026 Rekey contributors. BSD-3-Clause (see LICENSE).
#include "gui/config_dialog/rekey_tools_panel.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLockFile>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QSet>
#include <QScrollArea>
#include <QShortcut>
#include <QSpinBox>
#include <QTabBar>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTimer>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QXmlStreamReader>
#include <QMap>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <initializer_list>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "rewriter/rekey_stats.h"
#include "rewriter/rekey_tools.h"
#include "rewriter/rekey_network_match.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dpapi.h>
#ifdef _MSC_VER
#pragma comment(lib, "Crypt32.lib")
#endif
#else
#include <QClipboard>
#endif

namespace mozc::gui {
namespace {
QByteArray Compact(const QJsonObject& obj) {
  return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}
QJsonArray CanonicalToolPins(const QJsonArray& input) {
  std::vector<int> ids;
  for(const auto& v:input){
    if(!v.isDouble())continue;
    const int n=v.toInt(-1);
    if(n<0||v.toDouble()!=n)continue;
    ids.push_back(n);
  }
  QJsonArray out;
  for(int id:rekey_tools::NormalizeToolPins(ids))out.append(id);
  return out;
}
std::vector<int> ToolPinVector(const QJsonArray& input) {
  std::vector<int> out;
  for(const auto& v:CanonicalToolPins(input))out.push_back(v.toInt());
  return out;
}
}  // namespace

// Explicit saved rule tables only; bounds and parsing match the actual
// terminology tool. Neither the document nor its transformation is serialized.
QJsonArray tools_panel::CanonicalTerminologyPresets(const QJsonArray& input){
  constexpr int kMaxPresets=8,kMaxBytes=256*1024;
  static const QRegularExpression invalid_name(
      QStringLiteral(R"([\x00-\x1f\x7f-\x9f\x{200b}-\x{200f}\x{202a}-\x{202e}\x{2060}-\x{206f}\x{feff}])"));
  QJsonArray out;QSet<QString> names;
  for(const auto& item:input){
    if(out.size()>=kMaxPresets)break;
    if(!item.isObject())continue;
    const auto obj=item.toObject();const auto nv=obj.value("name"),rv=obj.value("rules");
    if(!nv.isString()||!rv.isString())continue;
    const auto name=nv.toString(),rules=rv.toString();
    if(name.isEmpty()||name!=name.trimmed()||name.size()>40||name.contains(invalid_name)||
       name.contains(QChar::ReplacementCharacter)||names.contains(name))continue;
    const auto bytes=rules.toUtf8();
    if(bytes.isEmpty()||bytes.size()>65536||QString::fromUtf8(bytes)!=rules)continue;
    const auto validation=rekey_tools::NormalizeTerminology("確認用",std::string_view(bytes.constData(),bytes.size()));
    if(!validation.error.empty())continue;
    auto trial=out;trial.append(QJsonObject{{"name",name},{"rules",rules}});
    if(QJsonDocument(trial).toJson(QJsonDocument::Compact).size()>kMaxBytes)continue;
    out=std::move(trial);names.insert(name);
  }
  return out;
}
QJsonArray tools_panel::DecodeTerminologyPresets(const QByteArray& data){
  if(data.isEmpty()||data.size()>256*1024)return {};
  QJsonParseError error;const auto doc=QJsonDocument::fromJson(data,&error);
  return error.error==QJsonParseError::NoError&&doc.isArray()?CanonicalTerminologyPresets(doc.array()):QJsonArray{};
}

// Stable per-tool layout. Every field is an explicitly allowed integer
// preference, with never an input widget, result, or arbitrary value string.
namespace {
using PresetBounds=std::vector<std::pair<int,int>>;
PresetBounds ExportPresetBounds(const QString& tool){
  if(tool=="dns")return {{0,1},{0,1},{0,1},{1,256},{1,256},{0,256},{1,256},{1,256},{0,256}};
  if(tool=="inventory")return {{0,1},{0,1},{1,248},{0,248}};
  if(tool=="pool")return {{0,1},{0,1},{1,250}};
  if(tool=="storage")return {{0,1},{0,1},{1,256},{1,256},{1,256},{0,256},{0,2},{1,3650}};
  if(tool=="backup")return {{0,1},{0,1},{0,256},{0,256},{0,256},{0,256},{0,256},{0,256},{0,256}};
  if(tool=="updates")return {{0,1},{0,1},{1,254},{1,254},{1,254}};
  if(tool=="eventpair")return {{0,1},{0,2},{0,1},{1,256},{1,256}};
  if(tool=="schedule")return {{0,1},{0,2},{1,256},{0,1},{0,2},{1,256},{0,1},{0,1440},{0,1440}};
  if(tool=="recovery")return {{0,2},{0,527040},{0,527040},{0,static_cast<int>(rekey_tools::kRecoveryClockRoles.size())-1},{0,static_cast<int>(rekey_tools::kRecoveryClockRoles.size())-1}};
  return {};
}
bool ValidExportValues(const QString& tool,const QJsonArray& values){
  const auto bounds=ExportPresetBounds(tool);
  if(bounds.empty()||values.size()!=static_cast<qsizetype>(bounds.size()))return false;
  std::vector<int> n;
  for(qsizetype i=0;i<values.size();++i){
    const auto v=values.at(i);const int x=v.toInt(-1);
    if(!v.isDouble()||v.toDouble()!=x||x<bounds[i].first||x>bounds[i].second)return false;
    n.push_back(x);
  }
  auto distinct=[&](size_t first,size_t end){
    QSet<int> seen;
    for(size_t j=first;j<end;++j)if(n[j]&&seen.contains(n[j]))return false;else if(n[j])seen.insert(n[j]);
    return true;
  };
  if(tool=="dns")return distinct(3,6)&&distinct(6,9);
  if(tool=="inventory")return distinct(2,4);
  if(tool=="storage")return distinct(2,6);
  if(tool=="updates")return distinct(2,5);
  if(tool=="eventpair")return distinct(3,5);
  if(tool=="backup")return distinct(2,9)&&((n[7]!=0)==(n[8]!=0))&&
      ((n[2]&&n[3])||(n[4]&&n[6])||(n[5]&&n[6])||(n[7]&&n[8]));
  return true;
}
}  // namespace
QJsonArray tools_panel::CanonicalExportPresets(const QJsonArray& input){
  static const QRegularExpression invalid_name(
      QStringLiteral(R"([\x00-\x1f\x7f-\x9f\x{061c}\x{200b}-\x{200f}\x{202a}-\x{202e}\x{2060}-\x{206f}\x{feff}])"));
  QJsonArray out;QMap<QString,QSet<QString>> names;
  for(const auto& item:input){
    if(out.size()>=72)break;
    if(!item.isObject())continue;
    const auto row=item.toObject();
    if(row.size()!=3||!row.value("tool").isString()||!row.value("name").isString()||!row.value("values").isArray())continue;
    const QString tool=row.value("tool").toString(),name=row.value("name").toString();
    const auto values=row.value("values").toArray();
    if(name.isEmpty()||name!=name.trimmed()||name.size()>40||name.contains(invalid_name)||
       name.contains(QChar::ReplacementCharacter)||QString::fromUtf8(name.toUtf8())!=name||
       !ValidExportValues(tool,values)||names[tool].contains(name)||names[tool].size()>=8)continue;
    out.append(QJsonObject{{"tool",tool},{"name",name},{"values",values}});
    names[tool].insert(name);
  }
  return out;
}
QJsonArray tools_panel::DecodeExportPresets(const QByteArray& data){
  if(data.isEmpty()||data.size()>32*1024)return {};
  QJsonParseError error;const auto doc=QJsonDocument::fromJson(data,&error);
  return error.error==QJsonParseError::NoError&&doc.isArray()?CanonicalExportPresets(doc.array()):QJsonArray{};
}

void RekeyToolsDraft::Set(QPlainTextEdit* edit) const {
  const auto data = Compact({{"phrases", phrases}, {"picker", picker},
                             {"symbols", context_symbols}, {"stats", typing_stats},
                             {"typo_rules", typo_rules}, {"pinned_tools", CanonicalToolPins(pinned_tools)},
                             {"terminology_presets", tools_panel::CanonicalTerminologyPresets(terminology_presets)},
                             {"export_presets", tools_panel::CanonicalExportPresets(export_presets)}});
  // Qt plain text can normalize U+2028/U+2029; preserve exact payload bytes.
  edit->setPlainText(QString::fromLatin1(data.toBase64()));
}
RekeyToolsDraft RekeyToolsDraft::Get(const QPlainTextEdit* edit) {
  const auto source = QByteArray::fromBase64(edit->toPlainText().toLatin1());
  const auto obj = QJsonDocument::fromJson(source).object();
  return {obj.value("phrases").toArray(), obj.value("picker").toObject(),
          obj.value("symbols").toBool(), obj.value("stats").toBool(),
          obj.value("typo_rules").toArray(), CanonicalToolPins(obj.value("pinned_tools").toArray()),
          tools_panel::CanonicalTerminologyPresets(obj.value("terminology_presets").toArray()),
          tools_panel::CanonicalExportPresets(obj.value("export_presets").toArray())};
}

namespace tools_panel {
namespace {
constexpr int kMaxFile = 512 * 1024;
bool ValidPhrase(const QJsonObject& obj) {
  const auto reading = obj.value("reading").toString();
  const auto phrase = obj.value("phrase").toString();
  const auto category = obj.value("category").toString();
  static const QRegularExpression invalid(
      QStringLiteral("[\\x00-\\x08\\x0b\\x0c\\x0e-\\x1F\\x7F-\\x9F"
                     "\\x{061C}\\x{200E}\\x{200F}\\x{202A}-\\x{202E}\\x{2066}-\\x{2069}]"));
  const auto bytes = phrase.toUtf8();
  const auto valid_fields = rekey_tools::ExpandLocalTemplate(
      std::string_view(bytes.constData(), bytes.size()),
      {std::chrono::year{2026}/1/1, 12, 0}).has_value();
  const auto manual_fields = rekey_tools::ManualTemplateFields(
      std::string_view(bytes.constData(), bytes.size()));
  return valid_fields && manual_fields.has_value() && !reading.trimmed().isEmpty() && reading == reading.trimmed() &&
         reading.toUtf8().size() <= 96 && !reading.contains(QChar('\n')) &&
         !reading.contains(QChar('\r')) && !reading.contains(QChar('\t')) &&
         !phrase.trimmed().isEmpty() && phrase.size() <= 4096 &&
         category.size() <= 48 && !category.contains(QChar('\n')) &&
         !category.contains(QChar('\r')) && !category.contains(QChar('\t')) &&
         !reading.contains(invalid) && !phrase.contains(invalid) &&
         !category.contains(invalid) &&
         (!obj.contains("category") || obj.value("category").isString()) &&
         (!obj.contains("favorite") || obj.value("favorite").isBool());
}

QJsonObject Phrase(QString reading, QString text, QString category, bool favorite) {
  return {{"reading", reading}, {"phrase", text}, {"category", category},
          {"favorite", favorite}};
}
bool SamePhrase(const QJsonObject& a, const QJsonObject& b) {
  return a.value("reading") == b.value("reading") &&
         a.value("phrase") == b.value("phrase");
}
bool WriteFile(const QString& path, const QByteArray& bytes) {
  if (path.isEmpty() || bytes.isEmpty()) return false;
  QSaveFile file(path);
  file.setDirectWriteFallback(false);
  return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() &&
         file.commit();
}
}  // namespace

// Parse only pasted Windows Event XML, never fetch external resources.
// A summary exposes common System fields; detail rows keep all parsed leaf
// values and attributes, including repeated/unnamed EventData entries.
EventXmlReport ParseEventXml(const QString& input) {
  constexpr int kLimit=256*1024,kOut=1024*1024,kEvents=1000,kFields=8000,kDepth=32;
  const QString windows=QStringLiteral("http://schemas.microsoft.com/win/2004/08/events/event");
  static const QStringList keys={
      "System/Provider/@Name","System/Provider/@Guid","System/EventID","System/EventID/@Qualifiers",
      "System/Version","System/Level","System/Task","System/Opcode","System/Keywords",
      "System/TimeCreated/@SystemTime","System/EventRecordID","System/Correlation/@ActivityID",
      "System/Execution/@ProcessID","System/Execution/@ThreadID","System/Channel","System/Computer",
      "System/Security/@UserID","RenderingInfo/Message","RenderingInfo/Level","System/Correlation/@RelatedActivityID"};
  EventXmlReport r;
  const auto fail=[&](QString error,qint64 line=0){EventXmlReport f;f.error=std::move(error);f.error_line=line;return f;};
  if(input.size()>kLimit||input.toUtf8().size()>kLimit||input.trimmed().isEmpty())return fail("size");
  std::string events,fields,groups,hosts,activities,named;
  const auto row=[&](std::string& out,const QStringList& cells){
    if(!out.empty())out+='\n';
    for(qsizetype i=0;i<cells.size();++i){
      if(i)out+='\t';
      const auto suffix=cells[i].trimmed();
      if(!suffix.isEmpty()&&QStringLiteral("=+-@").contains(suffix.front()))r.formula_like=true;
      const auto utf=cells[i].toUtf8();
      const bool quote=utf.contains('\t')||utf.contains('\n')||utf.contains('\r')||utf.contains('"');
      if(quote)out+='"';
      for(char c:utf){if(c=='"')out+='"';out+=c;}
      if(quote)out+='"';
      if(out.size()>kOut)return false;
    }
    return true;
  };
  if(!row(events,{"入力イベント","XML行","Provider","ProviderGuid","EventID","Qualifiers","Version","Level","Task","Opcode","Keywords",
                  "SystemTime（原文）","RecordID","ActivityID","ProcessID","ThreadID","Channel","Computer","UserID","Message","Level名","RelatedActivityID"})||
     !row(fields,{"入力イベント","項目順","XML行","XMLパス","要素名前空間","種類","属性名","属性名前空間","Data Name","値"})||
     !row(groups,{"Provider","EventID","Level","Channel","出現件数","最初の入力イベント","最後の入力イベント"})||
     !row(hosts,{"Computer","Channel","Provider","EventID","Level","出現件数","最初の入力イベント","最後の入力イベント"})||
     !row(activities,{"照合ID（原文）","記録区分","入力イベント","Computer","Channel","Provider","EventID","RecordID","SystemTime（原文）","ActivityID","RelatedActivityID"})||
     !row(named,{"入力イベント","XML行","記録元Computer","Channel","Provider","EventID","RecordID（原文）","SystemTime（原文）","Data Name","値（原文）"}))return fail("output");
  r.named_header=QString::fromUtf8(named.data(),named.size());
  struct Group {int count=0,first=0,last=0;};
  std::map<QStringList,Group> counts,host_counts;
  // Preserve each occurrence, including identical ActivityID/RelatedActivityID.
  // Exact strings are intentionally not normalized or interpreted as causality.
  std::multimap<QString,QStringList> activity_rows;
  struct Node {QString path,ns,text,data_name; qint64 line=0; bool child=false,standard=false;};
  QVector<Node> stack,named_pending;
  QMap<QString,QString> summary;
  int event_depth=0,event_order=0; qint64 event_line=0;
  bool root_seen=false,wrapper=false;
  QXmlStreamReader xml(input);
  xml.setEntityExpansionLimit(128);
  const auto assign=[&](const QString& key,const QString& value){
    if(!keys.contains(key))return true;
    if(summary.contains(key))return false;
    summary.insert(key,value);return true;
  };
  const auto detail=[&](const Node& node,const QString& kind,const QString& attribute,const QString& attr_ns,const QString& value) {
    if(++r.fields>kFields)return false;
    return row(fields,{QString::number(r.events),QString::number(++event_order),QString::number(node.line),node.path,node.ns,
                       kind,attribute,attr_ns,node.data_name,value});
  };
  while(!xml.atEnd()){
    const auto token=xml.readNext();
    if(token==QXmlStreamReader::DTD||token==QXmlStreamReader::EntityReference)return fail("dtd",xml.lineNumber());
    if(token==QXmlStreamReader::ProcessingInstruction)return fail("instruction",xml.lineNumber());
    if(token==QXmlStreamReader::StartElement){
      const QString name=xml.name().toString(),ns=xml.namespaceUri().toString();
      const bool allowed_ns=ns.isEmpty()||ns==windows;
      if(stack.size()>=kDepth)return fail("depth",xml.lineNumber());
      if(stack.isEmpty()){
        if(root_seen||!allowed_ns||(name!="Events"&&name!="Event"))return fail("root",xml.lineNumber());
        root_seen=true;wrapper=name=="Events";
      }
      if(event_depth==0){
        if(wrapper&&stack.isEmpty()){stack.append(Node{name,ns,{}, {},xml.lineNumber(),false,true});continue;}
        if(name!="Event"||!allowed_ns||(wrapper&&stack.size()!=1)||(!wrapper&&!stack.isEmpty()))return fail("event",xml.lineNumber());
        if(++r.events>kEvents)return fail("count",xml.lineNumber());
        summary.clear();named_pending.clear();event_depth=stack.size()+1;event_line=xml.lineNumber();event_order=0;
      }
      if(!stack.isEmpty())stack.last().child=true;
      const bool root_event=stack.size()+1==event_depth;
      Node n;
      n.path=root_event?QString():stack.last().path.isEmpty()?name:stack.last().path+"/"+name;
      n.ns=ns;n.line=xml.lineNumber();
      n.standard=root_event||(stack.last().standard&&ns==stack[event_depth-1].ns);
      const auto attrs=xml.attributes();
      if(name=="Data"&&attrs.hasAttribute("Name"))n.data_name=attrs.value("Name").toString();
      for(const auto& attr:attrs){
        const QString an=attr.name().toString(),ans=attr.namespaceUri().toString(),val=attr.value().toString();
        if(!detail(n,"attribute",an,ans,val))return fail("output",xml.lineNumber());
        if(n.standard&&ans.isEmpty()&&!assign(n.path+"/@"+an,val))return fail("duplicate",xml.lineNumber());
      }
      stack.append(std::move(n));
    }else if(token==QXmlStreamReader::Characters){
      if(event_depth>0&&!stack.isEmpty()){
        auto& text=stack.last().text;text+=xml.text();
        if(text.size()>kLimit)return fail("size",xml.lineNumber());
      }else if(!xml.isWhitespace())return fail("event",xml.lineNumber());
    }else if(token==QXmlStreamReader::EndElement){
      if(stack.isEmpty())return fail("xml",xml.lineNumber());
      const int depth=stack.size();Node n=stack.takeLast();
      if(event_depth>0){
        if(depth==event_depth){
          if(!n.text.trimmed().isEmpty())return fail("event",xml.lineNumber());
          QStringList cells={QString::number(r.events),QString::number(event_line)};
          for(const auto& key:keys)cells<<summary.value(key);
          if(!row(events,cells))return fail("output",xml.lineNumber());
          if(summary.value("System/EventID").trimmed().isEmpty())++r.missing_id;
          if(summary.value("System/TimeCreated/@SystemTime").trimmed().isEmpty())++r.missing_time;
          const QStringList group={summary.value("System/Provider/@Name"),summary.value("System/EventID"),
                                   summary.value("System/Level"),summary.value("System/Channel")};
          auto& c=counts[group];if(!c.count)c.first=r.events;++c.count;c.last=r.events;
          const auto computer=summary.value("System/Computer");
          if(computer.trimmed().isEmpty())++r.missing_computer;
          const QStringList host_group={computer,group[3],group[0],group[1],group[2]};
          auto& hc=host_counts[host_group];if(!hc.count)hc.first=r.events;++hc.count;hc.last=r.events;
          const auto active=summary.value("System/Correlation/@ActivityID");
          const auto related=summary.value("System/Correlation/@RelatedActivityID");
          const auto collect=[&](const QString& id,const QString& role){
            if(id.trimmed().isEmpty())return;
            activity_rows.emplace(id,QStringList{id,role,QString::number(r.events),computer,group[3],
                group[0],group[1],summary.value("System/EventRecordID"),summary.value("System/TimeCreated/@SystemTime"),
                active,related});
            ++r.activity_links;
          };
          collect(active,QStringLiteral("ActivityID"));collect(related,QStringLiteral("RelatedActivityID"));
          if(active.trimmed().isEmpty()&&related.trimmed().isEmpty())++r.missing_activity;
          // Once System has been completely parsed, attach exact context
          // even if the EventData element preceded System in the input.
          for(const auto& nd:named_pending){
            std::string encoded;
            const QStringList context={QString::number(r.events),QString::number(nd.line),computer,group[3],group[0],group[1],
              summary.value("System/EventRecordID"),summary.value("System/TimeCreated/@SystemTime"),nd.data_name,nd.text};
            ++r.named_data_count;
            if(r.named_output_limited)continue;
            if(!row(encoded,context)||named.size()+1+encoded.size()>kOut){
              // Additional context may be much larger than the detail
              // view. Do not make the original outputs unavailable.
              r.named_output_limited=true;named.clear();r.named_lines.clear();continue;
            }
            named+='\n';named+=encoded;
            r.named_lines[nd.data_name].append(QString::fromUtf8(encoded.data(),encoded.size()));
          }
          event_depth=0;summary.clear();named_pending.clear();
        }else if(!n.child||!n.text.trimmed().isEmpty()){
          if(!detail(n,"text",{}, {},n.text))return fail("output",xml.lineNumber());
          if(n.standard&&!assign(n.path,n.text))return fail("duplicate",xml.lineNumber());
          // Only direct, leaf, explicitly named standard EventData/Data.
          // Nested UserData and unnamed values remain in the detail view.
          if(n.standard&&!n.child&&n.path=="EventData/Data"&&!n.data_name.isEmpty())named_pending.append(n);
        }
      }
    }
  }
  if(xml.hasError()||!stack.isEmpty()||event_depth||!r.events)return fail("xml",xml.lineNumber());
  for(const auto& [key,c]:counts){
    QStringList cells=key;cells<<QString::number(c.count)<<QString::number(c.first)<<QString::number(c.last);
    if(!row(groups,cells))return fail("output");
  }
  for(const auto& [key,c]:host_counts){
    QStringList cells=key;cells<<QString::number(c.count)<<QString::number(c.first)<<QString::number(c.last);
    if(!row(hosts,cells))return fail("output");
  }
  for(const auto& entry:activity_rows)if(!row(activities,entry.second))return fail("output");
  r.group_count=static_cast<int>(counts.size());
  r.host_group_count=static_cast<int>(host_counts.size());
  r.hosts_tsv=QString::fromUtf8(hosts.data(),hosts.size());
  r.activities_tsv=QString::fromUtf8(activities.data(),activities.size());
  r.events_tsv=QString::fromUtf8(events.data(),events.size());
  r.fields_tsv=QString::fromUtf8(fields.data(),fields.size());
  r.groups_tsv=QString::fromUtf8(groups.data(),groups.size());
  r.named_data_tsv=QString::fromUtf8(named.data(),named.size());
  return r;
}
QString NamedEventDataTsv(const EventXmlReport& report,const QString& exact_name){
  if(!report.error.isEmpty()||report.named_header.isEmpty()||report.named_output_limited)return {};
  if(exact_name.isEmpty())return report.named_data_tsv;
  const auto found=report.named_lines.constFind(exact_name);
  if(found==report.named_lines.cend())return {};
  return report.named_header+'\n'+found.value().join('\n');
}

bool ParseTypoRules(const QString& text, QJsonArray* rules, QString* error) {
  if (!rules || !error) return false;
  error->clear();
  if (text.size() > 45000) {
    *error = QStringLiteral("補正ルールの入力が長すぎます。最大300件です。");
    return false;
  }
  QJsonArray parsed;
  QSet<QString> seen;
  const auto lines = text.split(QChar('\n'));
  static const QRegularExpression kana(QStringLiteral("^[ぁ-ゖ]{3,48}$"));
  static const QRegularExpression display(QStringLiteral("^[ぁ-ゖァ-ヺ㐀-䶿一-鿿]{1,48}$"));
  for (int i = 0; i < lines.size(); ++i) {
    QString line = lines.at(i);
    if (line.endsWith(QChar('\r'))) line.chop(1);
    if (line.isEmpty()) continue;
    const auto cells = line.split(QChar('\t'));
    const QString surface = cells.size() >= 3 ? cells.at(2) : QString();
    const bool suffix = cells.size() == 4 && cells.at(3) == QStringLiteral("末尾");
    const bool units = cells.size() == 4 && cells.at(3) == QStringLiteral("変換単位");
    if ((cells.size() != 2 && cells.size() != 3 && !suffix && !units) ||
        !kana.match(cells.at(0)).hasMatch() ||
        !kana.match(cells.at(1)).hasMatch() ||
        (!surface.isEmpty() && !display.match(surface).hasMatch()) ||
        cells.at(1).startsWith(cells.at(0)) ||
        seen.contains(cells.at(0)) || parsed.size() >= 300) {
      *error = QStringLiteral("%1行目：読みはひらがな3〜48文字、表示は任意の日本語1〜48文字。重複なし・最大300件です。")
                   .arg(i + 1);
      return false;
    }
    seen.insert(cells.at(0));
    QJsonObject entry{{"typed", cells.at(0)}, {"corrected", cells.at(1)}};
    if (!surface.isEmpty()) entry.insert("surface", surface);
    if (suffix) entry.insert("allow_suffix", true);
    if (units) entry.insert("allow_segments", true);
    parsed.append(entry);
  }
  *rules = parsed;
  return true;
}

namespace {
QString FormatTypoRules(const QJsonArray& rules) {
  QStringList rows;
  for (const auto& value : rules) {
    const auto rule = value.toObject();
    auto row = rule.value("typed").toString() + QChar('\t') +
               rule.value("corrected").toString();
    const bool suffix = rule.value("allow_suffix").toBool();
    const bool units = rule.value("allow_segments").toBool();
    const auto surface = rule.value("surface").toString();
    if (suffix || units || !surface.isEmpty()) row += QChar('\t') + surface;
    if (suffix) row += QChar('\t') + QStringLiteral("末尾");
    else if (units) row += QChar('\t') + QStringLiteral("変換単位");
    rows.append(row);
  }
  return rows.join(QChar('\n'));
}
std::vector<rekey_tools::PersonalRuleEntry> RuleEntries(
    const QJsonArray& rules) {
  std::vector<rekey_tools::PersonalRuleEntry> result;
  for (const auto& value : rules) {
    const auto rule = value.toObject();
    result.push_back({rule.value("typed").toString().toUtf8().toStdString(),
                      rule.value("corrected").toString().toUtf8().toStdString(),
                      rule.value("surface").toString().toUtf8().toStdString(),
                      rule.value("allow_suffix").toBool() ?
                          rekey_tools::PersonalRuleScope::kSuffix :
                      rule.value("allow_segments").toBool() ?
                          rekey_tools::PersonalRuleScope::kUnits :
                          rekey_tools::PersonalRuleScope::kWhole});
  }
  return result;
}
QString RulesText(const std::vector<rekey_tools::PersonalRuleEntry>& entries) {
  QJsonArray rows;
  for (const auto& e : entries) {
    QJsonObject row{{"typed",QString::fromStdString(e.typed)},
                    {"corrected",QString::fromStdString(e.corrected)}};
    if (!e.surface.empty()) row.insert("surface",QString::fromStdString(e.surface));
    if (e.scope==rekey_tools::PersonalRuleScope::kSuffix) row.insert("allow_suffix",true);
    if (e.scope==rekey_tools::PersonalRuleScope::kUnits) row.insert("allow_segments",true);
    rows.append(row);
  }
  return FormatTypoRules(rows);
}
}  // namespace

TypoRuleEditPlan EditTypoRuleDraft(const QString& current,int index,
                                  const std::optional<QJsonObject>& replacement) {
  TypoRuleEditPlan r;
  if(!ParseTypoRules(current,&r.rows,&r.error))return r;
  r.text=current;
  if(index<0||index>=r.rows.size()) {
    r.error=QStringLiteral("補正ルールを選択してください。");return r;
  }
  auto updated=r.rows;
  if(replacement){
    const auto& row=*replacement;
    if(!row.value("typed").isString()||!row.value("corrected").isString()||
       (row.contains("surface")&&!row.value("surface").isString())||
       (row.contains("allow_suffix")&&!row.value("allow_suffix").isBool())||
       (row.contains("allow_segments")&&!row.value("allow_segments").isBool())||
       (row.value("allow_suffix").toBool()&&row.value("allow_segments").toBool())){
      r.error=QStringLiteral("読み・表示・適用範囲を確認してください。");return r;
    }
    for(auto it=row.constBegin();it!=row.constEnd();++it)
      if(it.key()!="typed"&&it.key()!="corrected"&&it.key()!="surface"&&
         it.key()!="allow_suffix"&&it.key()!="allow_segments"){
        r.error=QStringLiteral("未対応の項目があります。");return r;
      }
    // Parse the serialized candidate with the existing editor's exact rules.
    // Check single fields also: a delimiter in a form value cannot add rows.
    for(auto key:{"typed","corrected","surface"}){
      auto value=row.value(key).toString();
      if(value.contains(QChar('\t'))||value.contains(QChar('\n'))||value.contains(QChar('\r'))){
        r.error=QStringLiteral("入力欄に改行またはタブは使用できません。");return r;
      }
    }
    updated.replace(index,row);
  }else updated.removeAt(index);
  const auto proposed=FormatTypoRules(updated);
  QJsonArray verified;
  if(!ParseTypoRules(proposed,&verified,&r.error))return r;
  if(verified.size()!=updated.size()){
    r.error=QStringLiteral("変更後の件数を確認してください。");return r;
  }
  r.changed=verified!=r.rows;
  if(r.changed){r.rows=verified;r.text=proposed;}
  return r;
}

QByteArray ExportTypoRules(const QString& text, QString* error) {
  if (!error) return {};
  QJsonArray rows;
  if (!ParseTypoRules(text,&rows,error)) return {};
  if (rows.isEmpty()) {
    *error=QStringLiteral("登録済みの補正ルールがありません。");
    return {};
  }
  return FormatTypoRules(rows).toUtf8();
}

bool MergeTypoRuleFile(const QByteArray& data, const QString& current,
                       QString* merged, int* added, int* duplicates,
                       QStringList* conflicts, QString* error) {
  if (!merged || !added || !duplicates || !conflicts || !error) return false;
  error->clear();
  if (data.isEmpty() || data.size()>kMaxFile) {
    *error=QStringLiteral("読み込みファイルのサイズが不正です。");
    return false;
  }
  QByteArray bytes=data;
  if (bytes.startsWith("\xef\xbb\xbf")) bytes.remove(0,3);
  const QString text=QString::fromUtf8(bytes);
  if (text.toUtf8()!=bytes || text.contains(QChar(0))) {
    *error=QStringLiteral("UTF-8のタブ区切りファイルを選んでください。");
    return false;
  }
  QJsonArray old_rows,new_rows;
  if (!ParseTypoRules(current,&old_rows,error)) return false;
  if (!ParseTypoRules(text,&new_rows,error)) return false;
  if (new_rows.isEmpty()) {
    *error=QStringLiteral("追加する補正ルールがありません。");
    return false;
  }
  auto result=rekey_tools::MergePersonalRuleTables(
      RuleEntries(old_rows),RuleEntries(new_rows));
  if (!result.ok) {
    *error=QStringLiteral("登録上限300件を超えるか、不正な行があります。変更していません。");
    return false;
  }
  const auto preview=RulesText(result.rows);
  // Use the same parser for the whole proposed draft, including its combined
  // byte/character budget. No partial import if any row is invalid.
  QJsonArray verified;
  if (!ParseTypoRules(preview,&verified,error)) return false;
  QStringList conflict_keys;
  for (const auto& key : result.conflicts) conflict_keys.append(QString::fromStdString(key));
  *merged=preview;
  *added=static_cast<int>(result.added);
  *duplicates=static_cast<int>(result.duplicates);
  *conflicts=conflict_keys;
  return true;
}

QByteArray ExportPhrases(const QJsonArray& phrases) {
  return Compact({{"format", "Rekey.Phrases.1"}, {"entries", phrases}});
}

PhraseOrganizePlan OrganizePhrases(const QJsonArray& current,
                                  const QVector<int>& selected,
                                  const std::optional<QString>& category,
                                  int favorite) {
  PhraseOrganizePlan result;
  if (selected.isEmpty() || favorite < -1 || favorite > 1 ||
      (!category && favorite == -1) || current.size() > 500) {
    result.error = QStringLiteral("選択内容・変更項目を確認してください。");
    return result;
  }
  QJsonArray next = current;
  QSet<int> seen;
  for (int i : selected) {
    if (i < 0 || i >= current.size() || seen.contains(i) ||
        !current.at(i).isObject()) {
      result.error = QStringLiteral("定型文の選択内容を確認してください。");
      return result;
    }
    seen.insert(i);
    const auto original = current.at(i).toObject();
    if (!ValidPhrase(original)) {
      result.error = QStringLiteral("既存の定型文の形式を確認してください。");
      return result;
    }
    auto row = original;
    if (category && row.value("category").toString() != *category)
      row.insert("category", *category);
    if (favorite != -1 && row.value("favorite").toBool() != (favorite == 1))
      row.insert("favorite", favorite == 1);
    if (!ValidPhrase(row)) {
      result.error = QStringLiteral("カテゴリーの形式・文字数を確認してください。");
      return result;
    }
    next.replace(i, row);
  }
  if (ExportPhrases(next).size() > kMaxFile) {
    result.error = QStringLiteral("登録上限512 KiBを超えます。既存の定型文は変更しません。");
    return result;
  }
  for (int i : selected)
    if (next.at(i) != current.at(i)) ++result.changed;
  result.merged = next;
  return result;
}

namespace {
constexpr qsizetype kMaxAssetPack = 768 * 1024;
bool StrictAssetPhrases(const QJsonArray& rows) {
  if(rows.size()>500||ExportPhrases(rows).size()>kMaxFile)return false;
  QSet<QString> identities;
  for(const auto& item:rows){
    if(!item.isObject())return false;
    const auto row=item.toObject();
    if(!row.value("reading").isString()||!row.value("phrase").isString()||!ValidPhrase(row))return false;
    for(auto it=row.constBegin();it!=row.constEnd();++it)
      if(it.key()!="reading"&&it.key()!="phrase"&&it.key()!="category"&&it.key()!="favorite")return false;
    // Identity is an unambiguous structured pair, not a concatenated key.
    const auto identity=QString::fromUtf8(QJsonDocument(QJsonArray{row.value("reading"),row.value("phrase")}).toJson(QJsonDocument::Compact));
    if(identities.contains(identity))return false;
    identities.insert(identity);
  }
  return true;
}
}
QByteArray ExportInputAssets(const QJsonArray& phrases,const QString& typo_text,
                             QString* error){
  if(!error)return {};
  error->clear();QJsonArray rules;
  if(!StrictAssetPhrases(phrases)||!ParseTypoRules(typo_text,&rules,error)){
    if(error->isEmpty())*error=QStringLiteral("定型文の形式・上限を確認してください。");
    return {};
  }
  auto bytes=Compact({{"format","Rekey.InputAssets.1"},
                       {"phrases",phrases},{"typo_tsv",FormatTypoRules(rules)}});
  // QTextDocument may normalize literal Unicode line/paragraph separators.
  // JSON escapes preserve them without changing any parsed string.
  bytes.replace("\xe2\x80\xa8","\\u2028");bytes.replace("\xe2\x80\xa9","\\u2029");
  if(bytes.size()>kMaxAssetPack){*error=QStringLiteral("移行データの上限768 KiBを超えています。");return {};}
  return bytes;
}
InputAssetPlan PreviewInputAssets(const QByteArray& data,const QJsonArray& current_phrases,
                                  const QString& current_typos){
  InputAssetPlan result;
  auto fail=[](const QString& error){InputAssetPlan r;r.error=error;return r;};
  if(data.isEmpty()||data.size()>kMaxAssetPack||QString::fromUtf8(data).toUtf8()!=data)
    return fail(QStringLiteral("移行用JSONのサイズ・UTF-8形式を確認してください。"));
  QJsonParseError parse;
  const auto doc=QJsonDocument::fromJson(data,&parse);
  const auto root=doc.object();
  if(parse.error!=QJsonParseError::NoError||!doc.isObject()||root.size()!=3||
     root.value("format")!="Rekey.InputAssets.1"||!root.value("phrases").isArray()||
     !root.value("typo_tsv").isString())
    return fail(QStringLiteral("Rekeyの入力資産移行JSONではありません。"));
  const auto incoming=root.value("phrases").toArray();
  const auto incoming_typos=root.value("typo_tsv").toString();
  QJsonArray old_rules,new_rules;QString error;
  if(!StrictAssetPhrases(incoming)||!StrictAssetPhrases(current_phrases))
    return fail(QStringLiteral("定型文の形式・重複・上限を確認してください。"));
  if(!ParseTypoRules(current_typos,&old_rules,&error)||!ParseTypoRules(incoming_typos,&new_rules,&error))
    return fail(error);
  result.phrases=current_phrases;
  for(const auto& item:incoming){
    const auto row=item.toObject();bool duplicate=false;
    for(const auto& prior_item:current_phrases){
      const auto prior=prior_item.toObject();
      if(!SamePhrase(row,prior))continue;
      duplicate=true;
      if(prior.value("category").toString()!=row.value("category").toString()||
         prior.value("favorite").toBool()!=row.value("favorite").toBool())++result.phrase_conflicts;
      else ++result.phrase_duplicates;
      break;
    }
    if(!duplicate){result.phrases.append(row);++result.phrase_added;}
  }
  if(!StrictAssetPhrases(result.phrases))return fail(QStringLiteral("統合後の定型文の上限を超えます。"));
  result.typo_text=current_typos;
  if(!new_rules.isEmpty()){
    QStringList conflicts;
    if(!MergeTypoRuleFile(FormatTypoRules(new_rules).toUtf8(),current_typos,&result.typo_text,
        &result.typo_added,&result.typo_duplicates,&conflicts,&error))return fail(error);
    result.typo_conflicts=conflicts.size();
    // Do not normalize untouched local edits merely because all rules overlap.
    if(result.typo_added==0)result.typo_text=current_typos;
  }
  return result;
}

bool ImportPhrases(const QByteArray& data, QJsonArray* dest) {
  if (data.isEmpty() || data.size() > kMaxFile || !dest) return false;
  const auto doc = QJsonDocument::fromJson(data).object();
  if (doc.value("format") != "Rekey.Phrases.1" || !doc.value("entries").isArray()) {
    return false;
  }
  const auto entries = doc.value("entries").toArray();
  if (entries.isEmpty() || entries.size() > 500) return false;
  QJsonArray merged = *dest;
  for (const auto& item : entries) {
    const auto row = item.toObject();
    if (!ValidPhrase(row)) return false;
    if (std::any_of(merged.cbegin(), merged.cend(), [&](const auto& current) {
          return SamePhrase(row, current.toObject());
        })) continue;
    merged.append(Phrase(row.value("reading").toString(), row.value("phrase").toString(),
                         row.value("category").toString(), row.value("favorite").toBool()));
  }
  if (merged.size() > 500 || ExportPhrases(merged).size() > kMaxFile) return false;
  *dest = merged;
  return true;
}

PhraseTablePreview PreviewPhraseTable(const QString& text,bool csv,bool header,
                                     const QJsonArray& current) {
  PhraseTablePreview result;
  const auto bytes=text.toUtf8();
  auto parsed=rekey_tools::ParsePhraseTable(
      std::string_view(bytes.constData(),bytes.size()),csv,header);
  if(!parsed.error.empty()){
    result.error=parsed.error=="header"?QStringLiteral("見出しは「よみ、本文、カテゴリー、お気に入り」の順です。"):
      parsed.error=="favorite"?QStringLiteral("%1行目：お気に入りは1または0を指定してください。").arg(static_cast<qulonglong>(parsed.error_row)):
      parsed.error_row?QStringLiteral("%1行目：列数・空欄を確認してください。").arg(static_cast<qulonglong>(parsed.error_row)):
      QStringLiteral("入力形式・上限（500行・256 KiB）を確認してください。");
    return result;
  }
  QJsonArray merged=current,additions;
  int duplicates=0,conflicts=0;
  size_t row_number=header?1:0;
  auto utf8=[](const std::string& x){return QString::fromUtf8(x.data(),x.size());};
  for(const auto& e:parsed.entries){
    ++row_number;
    const auto row=Phrase(utf8(e.reading),utf8(e.body),utf8(e.category),e.favorite);
    if(!ValidPhrase(row)){
      result.error=QStringLiteral("%1行目：よみ・本文・差し込み欄・カテゴリーの形式を確認してください。").arg(static_cast<qulonglong>(row_number));
      return result;
    }
    bool duplicate=false;
    for(const auto& item:merged){
      const auto prior=item.toObject();
      if(!SamePhrase(row,prior))continue;
      duplicate=true;
      if(prior.value("category").toString()!=row.value("category").toString()||
         prior.value("favorite").toBool()!=row.value("favorite").toBool())++conflicts;
      else ++duplicates;
      break;
    }
    if(!duplicate){merged.append(row);additions.append(row);}
  }
  if(merged.size()>500||ExportPhrases(merged).size()>kMaxFile){
    result.error=QStringLiteral("登録上限500件・512 KiBを超えます。既存の定型文は変更しません。");
    return result;
  }
  result.merged=merged;result.additions=additions;
  result.added=static_cast<int>(additions.size());result.duplicates=duplicates;
  result.metadata_conflicts=conflicts;
  return result;
}
QString ExportPhraseTable(const QJsonArray& phrases) {
  std::vector<rekey_tools::PhraseTableEntry> rows;
  for(const auto& item:phrases){
    const auto obj=item.toObject();
    if(!ValidPhrase(obj))return {};
    rows.push_back({obj.value("reading").toString().toUtf8().toStdString(),
      obj.value("phrase").toString().toUtf8().toStdString(),
      obj.value("category").toString().toUtf8().toStdString(),
      obj.value("favorite").toBool()});
  }
  const auto table=rekey_tools::PhrasesToTsv(rows);
  return table?QString::fromUtf8(table->data(),table->size()):QString();
}

bool Clips::Allowed(const QString& process, bool private_or_sensitive) const {
  if (!enabled || private_or_sensitive || process.isEmpty() ||
      excluded.contains(process, Qt::CaseInsensitive)) return false;
  // Strict source allowlist, not a blacklist. Browsers, password managers,
  // remote desktops, intermediary clipboard utilities and unknown owners fail closed.
  return process.compare(QStringLiteral("notepad.exe"), Qt::CaseInsensitive) == 0 ||
         process.compare(QStringLiteral("winword.exe"), Qt::CaseInsensitive) == 0 ||
         process.compare(QStringLiteral("excel.exe"), Qt::CaseInsensitive) == 0;
}
bool Clips::Prune(qint64 now) {
  const int old = static_cast<int>(entries.size());
  entries.removeIf([&](const Clip& c) {
    return c.created <= 0 || c.created > now ||
           now - c.created >= qint64(days) * 86400000;
  });
  while (entries.size() > limit) {
    auto it = std::find_if(entries.crbegin(), entries.crend(),
                           [](const Clip& c) { return !c.pinned; });
    if (it == entries.crend()) entries.removeLast();
    else entries.removeAt(std::distance(it, entries.crend()) - 1);
  }
  return entries.size() != old;
}
bool Clips::Add(const QString& text, qint64 now) {
  if (!enabled || text.trimmed().isEmpty() || text.size() > 2048 ||
      text.contains(QChar(0))) return false;
  // Additional guard, never a guarantee. No untrusted pattern execution.
  static const QRegularExpression sensitive(
      QStringLiteral("password|passwd|passphrase|token|secret|api[ _-]?key|"
                     "bearer|パスワード|暗証番号|認証コード|ワンタイム|"
                     "https?://|@|[0-9]{4,}|[A-Za-z0-9_+/=-]{16,}|"
                     "[0-9]{1,3}(?:\\.[0-9]{1,3}){3}|[a-z]:[\\\\/]"),
      QRegularExpression::CaseInsensitiveOption);
  if (text.contains(sensitive)) return false;
  Prune(now);
  const auto same = std::find_if(entries.cbegin(), entries.cend(),
                                 [&](const Clip& c) { return c.text == text; });
  Clip item{text, now};
  if (same != entries.cend()) {
    item.favorite = same->favorite;
    item.pinned = same->pinned;
    entries.removeAt(std::distance(entries.cbegin(), same));
  } else if (entries.size() >= limit &&
             std::all_of(entries.cbegin(), entries.cend(),
                         [](const Clip& c) { return c.pinned; })) {
    return false;
  }
  entries.prepend(item);
  Prune(now);
  return true;
}
QByteArray Clips::Encode() const {
  QJsonArray items;
  for (const auto& c : entries) {
    items.append(QJsonObject{{"text", c.text}, {"created", c.created},
                             {"pin", c.pinned}, {"favorite", c.favorite}});
  }
  return Compact({{"v", 1}, {"limit", limit}, {"days", days}, {"items", items},
                  {"excluded", QJsonArray::fromStringList(excluded)}, {"enabled", enabled}});
}
bool Clips::Decode(const QByteArray& bytes) {
  if (bytes.isEmpty() || bytes.size() > 2 * 1024 * 1024) return false;
  const auto obj = QJsonDocument::fromJson(bytes).object();
  if (obj.value("v") != 1 || !obj.value("enabled").isBool() ||
      !obj.value("items").isArray() || !obj.value("excluded").isArray()) return false;
  Clips result;
  result.enabled = obj.value("enabled").toBool();
  result.limit = obj.value("limit").toInt();
  result.days = obj.value("days").toInt();
  const auto array = obj.value("items").toArray();
  if (result.limit < 1 || result.limit > 100 || result.days < 1 ||
      result.days > 30 || array.size() > 100) return false;
  for (const auto& item : array) {
    const auto t = item.toObject();
    Clip c{t.value("text").toString(), t.value("created").toInteger(),
           t.value("pin").toBool(), t.value("favorite").toBool()};
    if (c.text.isEmpty() || c.text.size() > 2048 || c.created <= 0) return false;
    result.entries.append(c);
  }
  for (const auto& x : obj.value("excluded").toArray()) {
    if (!x.isString() || x.toString().size() > 128 || result.excluded.size() >= 100) {
      return false;
    }
    result.excluded.append(x.toString());
  }
  *this = std::move(result);
  return true;
}

namespace {
#ifdef _WIN32
// DPAPI CurrentUser only. No machine scope, command-line secret, fallback
// file, cloud service, or background subscription.
QByteArray Seal(const QByteArray& bytes, bool encrypt) {
  if (bytes.isEmpty() || bytes.size() > 2 * 1024 * 1024) return {};
  DATA_BLOB in{static_cast<DWORD>(bytes.size()),
               reinterpret_cast<BYTE*>(const_cast<char*>(bytes.constData()))};
  DATA_BLOB out{};
  const BOOL ok = encrypt
      ? CryptProtectData(&in, L"Rekey local clipboard v1", nullptr, nullptr, nullptr,
                         CRYPTPROTECT_UI_FORBIDDEN, &out)
      : CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr,
                           CRYPTPROTECT_UI_FORBIDDEN, &out);
  if (!ok) return {};
  QByteArray result(reinterpret_cast<const char*>(out.pbData), out.cbData);
  SecureZeroMemory(out.pbData, out.cbData);
  LocalFree(out.pbData);
  return result;
}
struct OpenClip {
  explicit OpenClip(QWidget* p) : open(OpenClipboard(reinterpret_cast<HWND>(p->winId()))) {}
  ~OpenClip() { if (open) CloseClipboard(); }
  BOOL open;
};
constexpr const wchar_t* kMarkers[] = {
    L"ExcludeClipboardContentFromMonitorProcessing", L"CanIncludeInClipboardHistory",
    L"CanUploadToCloudClipboard", L"Clipboard Viewer Ignore",
    L"IsSensitive", L"PasswordManager"};
bool InsertData(UINT format, const void* data, size_t size) {
  HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, size);
  if (!h) return false;
  void* dst = GlobalLock(h);
  if (dst) {
    memcpy(dst, data, size);
    GlobalUnlock(h);
    if (SetClipboardData(format, h)) return true;  // ownership transferred
  }
  GlobalFree(h);
  return false;
}
bool Copy(QWidget* parent, const QString& text) {
  if (text.isEmpty() || text.contains(QChar(0))) return false;
  OpenClip clip(parent);
  if (!clip.open || !EmptyClipboard()) return false;
  const DWORD no = 0;
  for (int i = 0; i < 3; ++i) {
    const UINT format = RegisterClipboardFormatW(kMarkers[i]);
    if (!format || !InsertData(format, &no, sizeof(no))) return false;
  }
  return InsertData(CF_UNICODETEXT, text.utf16(), (text.size() + 1) * sizeof(wchar_t));
}
QString ReadClip(QWidget* parent, const Clips& settings, bool secret, DWORD sequence) {
  if (!settings.enabled || secret || !sequence) return {};
  OpenClip clip(parent);
  if (!clip.open || GetClipboardSequenceNumber() != sequence ||
      !IsClipboardFormatAvailable(CF_UNICODETEXT)) return {};
  for (const auto* marker : kMarkers) {
    const UINT id = RegisterClipboardFormatW(marker);
    if (!id || IsClipboardFormatAvailable(id)) return {};
  }
  const HWND owner = GetClipboardOwner();
  DWORD pid = 0;
  if (!owner || !GetWindowThreadProcessId(owner, &pid) || !pid) return {};
  HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!h) return {};
  wchar_t path[32768];
  DWORD len = 32768;
  const BOOL ok = QueryFullProcessImageNameW(h, 0, path, &len);
  CloseHandle(h);
  if (!ok || !settings.Allowed(QFileInfo(QString::fromWCharArray(path, len)).fileName(),
                               secret)) return {};
  const auto handle = GetClipboardData(CF_UNICODETEXT);
  if (!handle || GetClipboardOwner() != owner ||
      GetClipboardSequenceNumber() != sequence) return {};
  const size_t size = GlobalSize(handle);
  if (size < sizeof(wchar_t) || size > 8192 || size % sizeof(wchar_t)) return {};
  const auto* p = static_cast<const wchar_t*>(GlobalLock(handle));
  if (!p) return {};
  const size_t n = wcsnlen(p, size / sizeof(wchar_t));
  const QString result = n < size / sizeof(wchar_t) && n <= 2048
      ? QString::fromWCharArray(p, static_cast<qsizetype>(n)) : QString{};
  GlobalUnlock(handle);
  return result;
}
#else
bool Copy(QWidget*, const QString& text) {
  QApplication::clipboard()->setText(text);
  return true;
}
#endif

QLabel* Hint(const QString& text) {
  auto* label = new QLabel(text);
  label->setWordWrap(true);
  label->setTextFormat(Qt::PlainText);
  return label;
}
template <class F>
QPushButton* Action(QLayout* layout, const QString& label, F action) {
  auto* b = new QPushButton(label);
  b->setAutoDefault(false);
  QObject::connect(b, &QPushButton::clicked, b, action);
  layout->addWidget(b);
  return b;
}
QString Summary(QString s) {
  return s.replace(QChar('\n'), QStringLiteral(" ↵ ")).simplified().left(66);
}
QString Str(const char* s) { return QString::fromUtf8(s); }
class Tools final : public QDialog {
 public:
  Tools(QPlainTextEdit* edit, int initial_tab)
      : QDialog(edit->window()), edit_(edit), draft_(RekeyToolsDraft::Get(edit)) {
    setWindowTitle(QStringLiteral("Rekey  |  入力ツール"));
    auto* layout = new QVBoxLayout(this);
    const bool compact = screen()->availableGeometry().height() < 650;
    const int inset = compact ? 8 : 18;
    layout->setContentsMargins(inset, inset, inset, inset);
    layout->setSpacing(compact ? 6 : 12);
    // Replace the long horizontal tab strip with three compact controls.
    // Preserve all existing page indices and programmatic shortcuts.
    auto* toolbar=new QHBoxLayout;
    auto* category=new QComboBox;category->setObjectName("rekeyToolCategory");
    category->setAccessibleName(QStringLiteral("入力ツールの分類"));
    category->addItem(QStringLiteral("すべて"),-1);
    category->addItem(QStringLiteral("入力・辞書"),0);
    category->addItem(QStringLiteral("履歴・統計"),1);
    category->addItem(QStringLiteral("計算・日時"),2);
    category->addItem(QStringLiteral("表・台帳"),3);
    category->addItem(QStringLiteral("ネットワーク"),4);
    category->addItem(QStringLiteral("お気に入り"),-2);
    const bool track_recent=!Private()&&Learning();
    auto recent=std::make_shared<std::vector<int>>();
    if(track_recent)category->addItem(QStringLiteral("最近使った機能"),-3);
    category->setToolTip(QStringLiteral("最近使った機能はこの画面内だけ。入力内容や検索語は記録しません。"));

    auto* search=new QLineEdit;search->setObjectName("rekeyToolSearch");
    search->setAccessibleName(QStringLiteral("機能名を検索"));
    search->setPlaceholderText(QStringLiteral("機能検索（CIDR、集計など）"));
    search->setClearButtonEnabled(true);search->setMaxLength(100);search->setMinimumWidth(100);
    search->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    search->setToolTip(QStringLiteral("Ctrl+Kで機能検索へ。全角英数字でも検索できます。"));
    auto* focus_search=new QShortcut(QKeySequence(QStringLiteral("Ctrl+K")),this);
    focus_search->setObjectName("rekeyToolSearchShortcut");
    focus_search->setContext(Qt::WindowShortcut);
    connect(focus_search,&QShortcut::activated,this,[search]{search->setFocus();search->selectAll();});
    auto* choose=new QComboBox;choose->setObjectName("rekeyToolSelect");
    choose->setAccessibleName(QStringLiteral("機能を選択"));
    choose->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    choose->setMinimumContentsLength(12);
    toolbar->addWidget(category);toolbar->addWidget(search,1);toolbar->addWidget(choose,1);
    auto* pin=new QPushButton(QStringLiteral("☆"));
    pin->setObjectName("rekeyToolPin");pin->setAutoDefault(false);
    pin->setAccessibleName(QStringLiteral("表示中の機能をお気に入り登録・解除"));
    pin->setMinimumWidth(42);toolbar->addWidget(pin);
    layout->addLayout(toolbar);
    auto* tabs = new QTabWidget;tabs->setObjectName("rekeyToolPages");
    tabs->tabBar()->hide();
    layout->addWidget(tabs, 1);
    auto page = [tabs, compact](const QString& name) {
      auto* wrap = new QScrollArea;
      wrap->setWidgetResizable(true);
      wrap->setFrameShape(QFrame::NoFrame);
      auto* content = new QWidget;
      auto* box = new QVBoxLayout(content);
      box->setSpacing(compact ? 5 : 10);
      const int margin = compact ? 8 : 14;
      box->setContentsMargins(margin, margin, margin, margin);
      wrap->setWidget(content);
      tabs->addTab(wrap, name);
      return box;
    };
    // Add the navigation shells without constructing all 62 tools. Each
    // page builds synchronously on its first explicit visit, retains its
    // widget/state afterward, and is ready before the work tray observes it.
    using Builder = void (Tools::*)(QVBoxLayout*);
    struct DeferredPage { QVBoxLayout* box=nullptr; Builder build=nullptr; };
    auto deferred=std::make_shared<std::vector<DeferredPage>>();
    const auto defer=[&](const QString& name,Builder builder){
      auto* box=page(name);
      deferred->resize(tabs->count());
      deferred->back()={box,builder};
    };
    defer(QStringLiteral("定型文"),&Tools::BuildPhrases);
    defer(QStringLiteral("絵文字・顔文字"),&Tools::BuildSymbols);
    defer(QStringLiteral("クリップボード"),&Tools::BuildClipboard);
    defer(QStringLiteral("入力統計"),&Tools::BuildStats);
    defer(QStringLiteral("計算・変換"),&Tools::BuildCalculations);
    defer(QStringLiteral("表データ"),&Tools::BuildTableTools);
    defer(QStringLiteral("リスト照合"),&Tools::BuildListCompare);
    defer(QStringLiteral("台帳差分"),&Tools::BuildKeyedTableDiff);
    const int typo_tab = tabs->count();
    BuildPersonalTypos(page(QStringLiteral("補正ルール")));
    defer(QStringLiteral("アドレス抽出"),&Tools::BuildAddressExtract);
    defer(QStringLiteral("CIDR照合"),&Tools::BuildNetworkMatch);
    defer(QStringLiteral("ログ時刻"),&Tools::BuildTimestampBatch);
    defer(QStringLiteral("CIDR集約"),&Tools::BuildCIDRUnion);
    defer(QStringLiteral("CIDR差分"),&Tools::BuildCIDRDiff);
    defer(QStringLiteral("表の抽出"),&Tools::BuildTableQuery);
    defer(QStringLiteral("表の集計"),&Tools::BuildTableGroup);
    defer(QStringLiteral("台帳の照合"),&Tools::BuildTableLookup);
    defer(QStringLiteral("CIDR分割"),&Tools::BuildSubnetSplit);
    defer(QStringLiteral("クロス集計"),&Tools::BuildTablePivot);
    defer(QStringLiteral("期間集計"),&Tools::BuildIntervalBatch);
    defer(QStringLiteral("ログ分類"),&Tools::BuildLogClassify);
    defer(QStringLiteral("ログ時系列"),&Tools::BuildLogTimeline);
    defer(QStringLiteral("列加工"),&Tools::BuildColumnTransform);
    defer(QStringLiteral("縦持ち変換"),&Tools::BuildUnpivot);
    defer(QStringLiteral("表の縦結合"),&Tools::BuildTableStack);
    defer(QStringLiteral("ログ伏字"),&Tools::BuildAddressMask);
    defer(QStringLiteral("営業日・期日"),&Tools::BuildBusinessDays);
    defer(QStringLiteral("パス一覧"),&Tools::BuildPathInventory);
    defer(QStringLiteral("JSON表変換"),&Tools::BuildJsonTable);
    defer(QStringLiteral("相対パス照合"),&Tools::BuildRelativePathCompare);
    defer(QStringLiteral("最新行抽出"),&Tools::BuildLatestRows);
    defer(QStringLiteral("日付点検"),&Tools::BuildDateReview);
    defer(QStringLiteral("台帳検査"),&Tools::BuildLedgerAudit);
    defer(QStringLiteral("開始終了照合"),&Tools::BuildEventPair);
    defer(QStringLiteral("時系列件数集計"),&Tools::BuildTimeBuckets);
    defer(QStringLiteral("予定実績照合"),&Tools::BuildScheduleAudit);
    defer(QStringLiteral("バックアップ計測一覧"),&Tools::BuildBackupBatch);
    defer(QStringLiteral("IP台帳分類"),&Tools::BuildIPInventory);
    defer(QStringLiteral("複数値の行展開"),&Tools::BuildRowExplode);
    defer(QStringLiteral("更新プログラム記録点検"),&Tools::BuildUpdateMatrix);
    defer(QStringLiteral("定期記録の欠落点検"),&Tools::BuildCadence);
    defer(QStringLiteral("台帳の列伏字"),&Tools::BuildColumnMask);
    defer(QStringLiteral("文章差分"),&Tools::BuildTextDiff);
    defer(QStringLiteral("数値許容差"),&Tools::BuildNumericAudit);
    defer(QStringLiteral("ポート範囲点検"),&Tools::BuildPortRanges);
    defer(QStringLiteral("所属・権限の差分"),&Tools::BuildRelationDiff);
    defer(QStringLiteral("WindowsイベントXML"),&Tools::BuildEventXml);
    defer(QStringLiteral("表の標準化"),&Tools::BuildSchemaMapping);
    defer(QStringLiteral("差し込み文"),&Tools::BuildBatchPhrases);
    defer(QStringLiteral("復元時刻の照合"),&Tools::BuildRecoveryPoints);
    defer(QStringLiteral("文書の用語統一"),&Tools::BuildTerminology);
    defer(QStringLiteral("表の列プロファイル"),&Tools::BuildColumnProfile);
    defer(QStringLiteral("保存先容量推移"),&Tools::BuildStorageTrend);
    defer(QStringLiteral("DNS正逆引き照合"),&Tools::BuildDnsAudit);
    defer(QStringLiteral("IPv4プール記録点検"),&Tools::BuildIPv4PoolAudit);
    defer(QStringLiteral("検証対象抽出"),&Tools::BuildInspectionSample);
    defer(QStringLiteral("検証結果照合"),&Tools::BuildInspectionAudit);
    defer(QStringLiteral("文章の折り返し整形"),&Tools::BuildDocumentReflow);
    defer(QStringLiteral("項目別ログ抽出"),&Tools::BuildRecordFields);
    defer(QStringLiteral("ソフトウェア版点検"),&Tools::BuildVersionInventory);
    defer(QStringLiteral("容量単位一括換算"),&Tools::BuildCapacityNormalization);
    defer(QStringLiteral("見えない文字点検"),&Tools::BuildUnicodeAudit);
    defer(QStringLiteral("多段見出しの平坦化"),&Tools::BuildMultiHeader);
    const auto ensure_page=[this,deferred](int index){
      if(index<0||index>=static_cast<int>(deferred->size()))return;
      auto& entry=(*deferred)[index];
      if(!entry.build)return;
      const auto builder=entry.build;
      entry.build=nullptr;  // Mark before constructing to prevent re-entry.
      // Construct on a hidden content widget, then expose it synchronously.
      // Qt otherwise queues the initial show of newly added children on a
      // visible page; the work tray must already see the usable controls.
      auto* content=entry.box->parentWidget();
      const bool was_visible=content->isVisible();
      if(was_visible)content->hide();
      (this->*builder)(entry.box);
      if(was_visible)content->show();
    };
    connect(tabs,&QTabWidget::currentChanged,this,ensure_page);
    if(initial_tab>=0&&initial_tab<tabs->count())tabs->setCurrentIndex(initial_tab);
    ensure_page(tabs->currentIndex());
    BuildWorkTray(layout, toolbar, tabs);
    bool const learn = !Private() && Learning();
    const auto refresh_navigation=[=]{
      // Filtering does not open a page. Only an explicit selection does.
      const auto bytes=search->text().toUtf8();
      const auto pins=ToolPinVector(draft_.pinned_tools);
      if(Private()||!Learning())recent->clear();
      const std::string_view query(bytes.constData(),bytes.size());
      const int group=category->currentData().toInt();
      const auto matches=group==-2?rekey_tools::FindPinnedToolNavigation(pins,query):
          group==-3?rekey_tools::FindRecentToolNavigation(*recent,query):
          rekey_tools::FindToolNavigation(group,query);
      const bool starred=std::find(pins.begin(),pins.end(),tabs->currentIndex())!=pins.end();
      pin->setText(starred?QStringLiteral("★"):QStringLiteral("☆"));
      pin->setToolTip(starred?QStringLiteral("表示中の機能をお気に入りから解除"):
          QStringLiteral("表示中の機能をお気に入りに登録（%1 / %2）").arg(static_cast<qulonglong>(pins.size())).arg(static_cast<qulonglong>(rekey_tools::kMaxToolPins)));
      pin->setEnabled(starred||pins.size()<rekey_tools::kMaxToolPins);
      const QSignalBlocker guard(choose);
      choose->clear();
      choose->addItem(matches.empty()?QStringLiteral("該当する機能なし"):QStringLiteral("機能を選択"),-1);
      for(int index:matches)if(index<tabs->count()){
        const bool marked=std::find(pins.begin(),pins.end(),index)!=pins.end();
        choose->addItem(marked?QStringLiteral("★ ")+tabs->tabText(index):tabs->tabText(index),index);
      }
      const int selected=choose->findData(tabs->currentIndex());
      choose->setCurrentIndex(selected<0?0:selected);
      choose->setEnabled(!matches.empty());
      choose->setToolTip(QStringLiteral("表示中：%1").arg(tabs->tabText(tabs->currentIndex())));
    };
    connect(pin,&QPushButton::clicked,this,[=]{
      auto pins=ToolPinVector(draft_.pinned_tools);
      if(!rekey_tools::ToggleToolPin(tabs->currentIndex(),&pins))return;
      draft_.pinned_tools=QJsonArray{};
      for(int id:pins)draft_.pinned_tools.append(id);
      refresh_navigation();
    });
    connect(category,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){refresh_navigation();});
    connect(search,&QLineEdit::textChanged,this,[=](const QString&){refresh_navigation();});
    connect(choose,QOverload<int>::of(&QComboBox::activated),this,[=](int item){
      const int index=choose->itemData(item).toInt();
      if(index>=0&&index<tabs->count())tabs->setCurrentIndex(index);
      refresh_navigation();
    });
    connect(search,&QLineEdit::returnPressed,this,[=]{
      if(choose->count()==2){const int index=choose->itemData(1).toInt();if(index>=0)tabs->setCurrentIndex(index);}
    });
    connect(tabs,&QTabWidget::currentChanged,this,[=](int index){
      if(track_recent&&!Private()&&Learning())rekey_tools::RememberRecentTool(index,recent.get());
      refresh_navigation();
    });
    if(auto* privacy=edit_->window()->findChild<QCheckBox*>("incognitoModeCheckBox"))
      connect(privacy,&QCheckBox::toggled,this,[=](bool){refresh_navigation();});
    if(auto* learning=edit_->window()->findChild<QComboBox*>("historyLearningLevelComboBox"))
      connect(learning,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){refresh_navigation();});
    if(track_recent&&!Private()&&Learning())rekey_tools::RememberRecentTool(tabs->currentIndex(),recent.get());
    refresh_navigation();
    info_ = Hint(learn ? QStringLiteral("設定変更は「設定に戻る」の後、元の画面で適用してください。")
                       : QStringLiteral("シークレットまたは学習停止中：使用履歴・統計は追加しません。"));
    layout->addWidget(info_);
    auto* buttons = new QDialogButtonBox;
    buttons->addButton(QStringLiteral("設定に戻る"), QDialogButtonBox::AcceptRole);
    buttons->addButton(QStringLiteral("設定変更を破棄"), QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::accepted, this, [this, tabs, typo_tab] {
      QJsonArray rules;
      QString error;
      if (!ParseTypoRules(typo_editor_->toPlainText(), &rules, &error)) {
        tabs->setCurrentIndex(typo_tab);
        Notify(error);
        return;
      }
      draft_.typo_rules = rules;
      draft_.Set(edit_);
      accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    resize(QSize(710, 680).boundedTo(screen()->availableGeometry().size() * 0.92));
  }

 private:
  // Explicit in-dialog, in-memory handoff between existing business tools.
  // Never reads/writes the OS clipboard, config draft, files or network.
  void BuildWorkTray(QVBoxLayout* layout,QHBoxLayout* toolbar,QTabWidget* tabs) {
    auto* toggle=new QPushButton(QStringLiteral("作業トレイ"));
    toggle->setObjectName("rekeyWorkTrayToggle");toggle->setCheckable(true);
    toggle->setAutoDefault(false);toggle->setToolTip(QStringLiteral("機能間で表や文章を受け渡す一時領域"));
    toolbar->addWidget(toggle);
    auto* tray=new QWidget;tray->setObjectName("rekeyWorkTray");
    auto* box=new QVBoxLayout(tray);box->setContentsMargins(0,0,0,0);box->setSpacing(4);
    auto* title=Hint(QStringLiteral("作業トレイ：このウィンドウ内だけで使用（保存・履歴・クリップボードへの送信なし）"));
    box->addWidget(title);
    auto* slots_row=new QHBoxLayout;
    auto* slot=new QComboBox;slot->setObjectName("rekeyWorkTraySlot");
    slot->setAccessibleName(QStringLiteral("独立した一時トレイ A・B・C"));
    slot->addItems({QStringLiteral("トレイ A"),QStringLiteral("トレイ B"),QStringLiteral("トレイ C")});
    slots_row->addWidget(slot);
    auto* origin=Hint(QStringLiteral("保持中：なし"));origin->setObjectName("rekeyWorkTrayOrigin");
    origin->setTextFormat(Qt::PlainText);slots_row->addWidget(origin,1);box->addLayout(slots_row);
    auto* from_row=new QHBoxLayout;
    auto* from=new QComboBox;from->setObjectName("rekeyWorkTraySource");
    from->setAccessibleName(QStringLiteral("取り込み元の欄"));from->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);from->setMinimumContentsLength(12);
    from_row->addWidget(from,1);
    auto* capture=new QPushButton(QStringLiteral("取り込む（置換）"));capture->setObjectName("rekeyWorkTrayCapture");capture->setAutoDefault(false);from_row->addWidget(capture);
    auto* update_fields=new QPushButton(QStringLiteral("欄更新"));update_fields->setObjectName("rekeyWorkTrayRefresh");update_fields->setAutoDefault(false);from_row->addWidget(update_fields);box->addLayout(from_row);
    auto* buffer=new QPlainTextEdit;buffer->setObjectName("rekeyWorkTrayBuffer");
    buffer->setAccessibleName(QStringLiteral("機能間の一時作業テキスト"));
    buffer->setPlaceholderText(QStringLiteral("ここで確認・編集してから、別の機能の入力欄へ渡せます。"));
    buffer->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);buffer->setLineWrapMode(QPlainTextEdit::NoWrap);
    buffer->setMinimumHeight(64);buffer->setMaximumHeight(112);box->addWidget(buffer);
    auto* to_row=new QHBoxLayout;
    auto* to=new QComboBox;to->setObjectName("rekeyWorkTrayTarget");
    to->setAccessibleName(QStringLiteral("受け渡し先の入力欄"));to->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);to->setMinimumContentsLength(12);to_row->addWidget(to,1);
    auto* insert=new QPushButton(QStringLiteral("挿入"));insert->setObjectName("rekeyWorkTrayInsert");insert->setAutoDefault(false);to_row->addWidget(insert);
    auto* replace=new QPushButton(QStringLiteral("全置換"));replace->setObjectName("rekeyWorkTrayReplace");replace->setAutoDefault(false);to_row->addWidget(replace);
    auto* clear=new QPushButton(QStringLiteral("このトレイ消去"));clear->setObjectName("rekeyWorkTrayClear");clear->setAutoDefault(false);to_row->addWidget(clear);box->addLayout(to_row);
    auto* status=Hint(QString());status->setObjectName("rekeyWorkTrayStatus");box->addWidget(status);
    layout->insertWidget(layout->indexOf(tabs),tray);tray->hide();
    constexpr qsizetype kMaxBytes=2*1024*1024;
    struct TrayRecord {QString text,source;bool edited=false;};
    struct TrayState {std::array<TrayRecord,3> records{};int current=0;bool restoring=false;};
    auto tray_state=std::make_shared<TrayState>();
    const auto clear_all=[=]{
      tray_state->restoring=true;tray_state->records={};tray_state->current=0;
      {const QSignalBlocker block(slot);slot->setCurrentIndex(0);}
      buffer->clear();tray_state->restoring=false;
    };
    const auto update_origins=[=]{
      const QSignalBlocker block(slot);
      for(int i=0;i<3;++i){
        const auto& r=tray_state->records[i];
        slot->setItemText(i,QStringLiteral("トレイ %1%2").arg(QChar('A'+i)).arg(r.text.isEmpty()?QString():QStringLiteral(" ●")));
      }
      const auto& r=tray_state->records[tray_state->current];
      QString display=r.text.isEmpty()?QStringLiteral("なし"):
        r.source.isEmpty()?QStringLiteral("手入力"):r.source+(r.edited?QStringLiteral("（編集済み）"):QString());
      origin->setText(QStringLiteral("保持中：")+display);
    };
    const auto allowed=[this,tabs]{
      int tab=tabs->currentIndex();
      // Exclude settings/dictionary, clipboard/history/statistics, and saved
      // terminology presets. Accept named text controls from the current
      // ordinary work-tool page only.
      return !Private()&&tab>=4&&tab!=8&&tab!=50&&tab<tabs->count();
    };
    const auto candidates=[=](bool destinations){
      QList<QPlainTextEdit*> fields;
      if(!allowed())return fields;
      auto* page=tabs->currentWidget();if(!page)return fields;
      QMap<QString,int> counts;
      for(auto* field:page->findChildren<QPlainTextEdit*>())
        if(!field->objectName().isEmpty())++counts[field->objectName()];
      for(auto* field:page->findChildren<QPlainTextEdit*>()){
        if(field->objectName().isEmpty()||counts.value(field->objectName())!=1||
           !field->isEnabled()||!field->isVisibleTo(page)||
           (destinations&&field->isReadOnly()))continue;
        fields.append(field);
      }
      return fields;
    };
    const auto resolve=[=](QComboBox* choice,bool destinations)->QPlainTextEdit*{
      if(!allowed()||choice->currentIndex()<=0)return nullptr;
      const QString id=choice->currentData().toString();
      for(auto* f:candidates(destinations))if(f->objectName()==id)return f;
      return nullptr;
    };
    const auto state=[=,this]{
      if(Private()){
        if(!tray_state->restoring)clear_all();
        update_origins();
        capture->setEnabled(false);insert->setEnabled(false);replace->setEnabled(false);clear->setEnabled(false);
        slot->setEnabled(false);update_fields->setEnabled(false);
        buffer->setEnabled(false);status->setText(QStringLiteral("プライベート入力中は使用できません。"));return;
      }
      slot->setEnabled(true);update_fields->setEnabled(allowed());buffer->setEnabled(true);update_origins();
      const auto text=buffer->toPlainText();
      const bool ready=!text.isEmpty()&&text.toUtf8().size()<=kMaxBytes;
      capture->setEnabled(resolve(from,false)!=nullptr);
      insert->setEnabled(ready&&resolve(to,true)!=nullptr);
      replace->setEnabled(ready&&resolve(to,true)!=nullptr);
      clear->setEnabled(!text.isEmpty());
    };
    const auto refresh=[=]{
      const auto populate=[=](QComboBox* dropdown,bool destinations){
        const QSignalBlocker block(dropdown);
        const QString old=dropdown->currentData().toString();dropdown->clear();
        dropdown->addItem(destinations?QStringLiteral("受け渡し先を選択"):QStringLiteral("取り込み元を選択"),QString());
        int ni=0,no=0;
        for(auto* field:candidates(destinations)){
          QString name=field->isReadOnly()?QStringLiteral("結果 %1").arg(++no):QStringLiteral("入力 %1").arg(++ni);
          const auto label=field->accessibleName().simplified();
          const auto example=field->placeholderText().section(QChar('\n'),0,0).simplified();
          if(!label.isEmpty())name+=QStringLiteral("：")+label.left(32);
          else if(!example.isEmpty())name+=QStringLiteral("：")+example.left(32);
          dropdown->addItem(name,field->objectName());
        }
        dropdown->setCurrentIndex(qMax(0,dropdown->findData(old)));dropdown->setEnabled(dropdown->count()>1);
      };
      populate(from,false);populate(to,true);state();
    };
    connect(toggle,&QPushButton::toggled,this,[=,this](bool open){
      if(open&&Private()){toggle->setChecked(false);return;}
      tray->setVisible(open);if(open){refresh();status->setText(QStringLiteral("表示中：%1").arg(tabs->tabText(tabs->currentIndex())));}
    });
    connect(tabs,&QTabWidget::currentChanged,this,[=,this](int){
      // No implicit transfer when changing pages. Drop obsolete choices.
      from->setCurrentIndex(0);to->setCurrentIndex(0);
      if(tray->isVisible()){refresh();status->setText(QStringLiteral("表示中：%1").arg(tabs->tabText(tabs->currentIndex())));}
      else if(Private())state();
    });
    connect(from,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){state();});
    connect(to,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){state();});
    connect(update_fields,&QPushButton::clicked,this,[=]{refresh();});
    connect(slot,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=,this](int index){
      if(tray_state->restoring||index<0||index>=3||index==tray_state->current)return;
      if(Private()){state();return;}
      if(buffer->toPlainText().toUtf8().size()>kMaxBytes){
        const QSignalBlocker block(slot);slot->setCurrentIndex(tray_state->current);
        status->setText(QStringLiteral("2 MiBを超えた入力を短くするか消去してから切り替えてください。"));return;
      }
      tray_state->current=index;tray_state->restoring=true;
      buffer->setPlainText(tray_state->records[index].text);
      tray_state->restoring=false;state();
    });
    connect(buffer,&QPlainTextEdit::textChanged,this,[=,this]{
      if(tray_state->restoring)return;
      if(Private()){state();return;}
      auto& r=tray_state->records[tray_state->current];
      const QString text=buffer->toPlainText();
      if(text.isEmpty())r={};
      else if(text!=r.text){r.text=text;r.edited=!r.source.isEmpty();}
      state();
    });
    connect(capture,&QPushButton::clicked,this,[=]{
      auto* field=resolve(from,false);if(!field)return;
      const QString text=field->toPlainText();
      if(text.isEmpty()){status->setText(QStringLiteral("取り込み元が空欄です。"));return;}
      if(text.toUtf8().size()>kMaxBytes){status->setText(QStringLiteral("2 MiBを超えるため取り込みません。"));return;}
      // Empty or rejected source never erases the buffer or its origin.
      // Record only the chosen control, never infer the source file or date.
      auto& r=tray_state->records[tray_state->current];
      r={text,tabs->tabText(tabs->currentIndex())+QStringLiteral(" › ")+from->currentText(),false};
      tray_state->restoring=true;buffer->setPlainText(text);tray_state->restoring=false;
      state();status->setText(QStringLiteral("取り込みました（%1文字）。").arg(text.size()));
    });
    const auto transfer=[=](bool whole){
      auto* field=resolve(to,true);if(!field)return;
      const QString text=buffer->toPlainText();
      if(text.isEmpty()||text.toUtf8().size()>kMaxBytes)return;
      const QString old=field->toPlainText();
      if(whole&&old==text){status->setText(QStringLiteral("受け渡し先と同じ内容です。"));return;}
      auto cursor=field->textCursor();
      // Preserve the selected input's normal Qt Undo path; insert never
      // overwrites a selection (insert at its end). Explicit whole replace
      // replaces only the named field, never runs or saves a tool.
      if(!whole)cursor.setPosition(cursor.selectionEnd());
      cursor.beginEditBlock();if(whole)cursor.select(QTextCursor::Document);
      cursor.insertText(text);cursor.endEditBlock();field->setTextCursor(cursor);
      status->setText(QStringLiteral("入力欄に反映しました。必要に応じて対象機能を実行してください。"));
    };
    connect(insert,&QPushButton::clicked,this,[=]{transfer(false);});
    connect(replace,&QPushButton::clicked,this,[=]{transfer(true);});
    connect(clear,&QPushButton::clicked,this,[=]{buffer->clear();status->setText(QStringLiteral("選択中のトレイを消去しました。"));});
    if(auto* mode=edit_->window()->findChild<QCheckBox*>("incognitoModeCheckBox")){
      connect(mode,&QCheckBox::toggled,this,[=,this](bool){
        if(Private()){clear_all();toggle->setChecked(false);}
        toggle->setEnabled(!Private());refresh();
      });
    }
    if(Private())toggle->setEnabled(false);
  }

  bool Private() const {
    auto* box = edit_->window()->findChild<QCheckBox*>("incognitoModeCheckBox");
    const auto allowed = edit_->property("rekeyPrivacyProbe").value<RekeyPrivacyProbe>();
    return !box || box->isChecked() || !allowed || !allowed();
  }
  bool Learning() const {
    auto* level = edit_->window()->findChild<QComboBox*>("historyLearningLevelComboBox");
    return level && level->currentIndex() == 0 &&
           edit_->property("rekeyLearning").toBool();
  }
  void Notify(const QString& text) { if (info_) info_->setText(text); }
  bool Confirm(const QString& text) {
    return QMessageBox::question(this, windowTitle(), text,
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) == QMessageBox::Yes;
  }
  bool CopyText(const QString& text) {
    const bool ok = Copy(this, text);
    Notify(ok ? QStringLiteral("コピーしました。貼り付け先を確認して Ctrl+V を押してください。")
              : QStringLiteral("コピーできません。クリップボードの状態を確認してください。"));
    return ok;
  }
  std::optional<QString> ExpandedPhrase(const QString& text) const {
    const auto bytes = text.toUtf8();
    auto expanded = rekey_tools::ExpandLocalTemplate(
        std::string_view(bytes.constData(), bytes.size()),
        rekey_tools::LocalTemplateClock());
    if (!expanded) return std::nullopt;
    return QString::fromUtf8(expanded->data(), expanded->size());
  }
  bool FillPhraseDialog(const QString& raw) {
    if (Private()) {
      Notify(QStringLiteral("プライベート入力中は差し込みフォームを使用できません。"));
      return false;
    }
    const auto utf8 = raw.toUtf8();
    const std::string source(utf8.constData(), utf8.size());
    const auto fields = rekey_tools::ManualTemplateFields(source);
    if (!fields || fields->empty()) {
      Notify(QStringLiteral("入力欄の指定を確認してください。"));
      return false;
    }
    // One clock snapshot for this explicit preview/copy. No edits to the
    // original registered phrase and no storage of the entered values.
    const auto clock = rekey_tools::LocalTemplateClock();
    QDialog dialog(this);
    dialog.setObjectName("rekeyFillPhraseDialog");
    dialog.setWindowTitle(QStringLiteral("定型文の入力・コピー"));
    auto* layout = new QVBoxLayout(&dialog);
    layout->addWidget(Hint(QStringLiteral(
        "必要な項目を入力して完成文を確認してください。同じ項目は一度の入力で反映します。"
        "入力内容は設定や履歴に保存しません。機密情報は入力しないでください。")));
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto* container = new QWidget;
    auto* form = new QFormLayout(container);
    scroll->setWidget(container);
    layout->addWidget(scroll, 1);
    std::vector<std::pair<std::string,QLineEdit*>> inputs;
    for (const auto& field : *fields) {
      const auto name = QString::fromUtf8(field.data(), field.size());
      auto* input = new QLineEdit;
      input->setObjectName("rekeyFillField");
      input->setAccessibleName(name);
      input->setMaxLength(1024);
      input->setPlaceholderText(QStringLiteral("入力してください"));
      inputs.emplace_back(field,input);
      form->addRow(Hint(name),input);
    }
    layout->addWidget(Hint(QStringLiteral("完成文プレビュー")));
    auto* preview = new QPlainTextEdit;
    preview->setReadOnly(true);
    preview->setObjectName("rekeyFillResult");
    layout->addWidget(preview, 1);
    auto* status = Hint(QStringLiteral("すべての項目を入力してください。"));
    layout->addWidget(status);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* copy = buttons->addButton(QStringLiteral("完成文をコピー"),QDialogButtonBox::AcceptRole);
    copy->setObjectName("rekeyFillCopy");
    copy->setAutoDefault(false);
    copy->setEnabled(false);
    layout->addWidget(buttons);
    auto completed = std::make_shared<std::optional<std::string>>();
    const auto update = [source,clock,inputs,preview,status,copy,completed] {
      std::map<std::string,std::string> values;
      for (const auto& field : inputs) {
        const auto bytes = field.second->text().toUtf8();
        values.emplace(field.first,std::string(bytes.constData(),bytes.size()));
      }
      *completed = rekey_tools::FillManualTemplate(source,clock,values);
      copy->setEnabled(completed->has_value());
      if (*completed) {
        const auto& value = **completed;
        preview->setPlainText(QString::fromUtf8(value.data(),value.size()));
        status->setText(QStringLiteral("入力完了。コピー前に内容を確認してください。"));
      } else {
        preview->clear();
        status->setText(QStringLiteral("未入力・無効な文字・または長すぎる入力があります。"));
      }
    };
    for (const auto& field : inputs)
      connect(field.second,&QLineEdit::textChanged,&dialog,update);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(copy,&QPushButton::clicked,&dialog,[this,&dialog,completed] {
      if (Private() || !*completed) return;
      const auto& value = **completed;
      if (CopyText(QString::fromUtf8(value.data(),value.size()))) dialog.accept();
    });
    dialog.resize(530, std::min(570, screen()->availableGeometry().height()-70));
    inputs.front().second->setFocus();
    update();
    return dialog.exec() == QDialog::Accepted;
  }
  void BuildTableTools(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral(
        "CSV・タブ区切りの表をPC内で整形します。先頭の0、空欄、引用符付き改行を保持します。"
        "入力や結果は保存しません。")));
    auto* mode = new QComboBox;
    mode->setObjectName("rekeyTableMode");
    mode->setAccessibleName(QStringLiteral("表の処理方法"));
    using Mode = rekey_tools::TableMode;
    auto option = [mode](const char* label, Mode value) {
      mode->addItem(Str(label), static_cast<int>(value));
    };
    option("CSV → TSV（Excel等に貼り付け）", Mode::kCsvToTsv);
    option("TSV → CSV", Mode::kTsvToCsv);
    option("CSVの完全一致する重複行を除く", Mode::kUniqueCsv);
    option("TSVの完全一致する重複行を除く", Mode::kUniqueTsv);
    option("CSVの行・列を入れ替える", Mode::kTransposeCsv);
    option("TSVの行・列を入れ替える", Mode::kTransposeTsv);
    option("CSV → Markdown表（先頭行を見出しに）", Mode::kMarkdownCsv);
    option("TSV → Markdown表（先頭行を見出しに）", Mode::kMarkdownTsv);
    option("CSV → 項目別テキスト（先頭行を項目名に）", Mode::kRecordsCsv);
    option("TSV → 項目別テキスト（先頭行を項目名に）", Mode::kRecordsTsv);
    v->addWidget(mode);
    auto* source = new QPlainTextEdit;
    source->setObjectName("rekeyTableSource");
    source->setAccessibleName(QStringLiteral("元の表データ"));
    source->setInputMethodHints(Qt::ImhSensitiveData | Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("CSVまたはタブ区切りの表を貼り付け"));
    source->setLineWrapMode(QPlainTextEdit::NoWrap);
    source->setMinimumHeight(110);
    v->addWidget(source, 1);
    auto* output = new QPlainTextEdit;
    output->setObjectName("rekeyTableOutput");
    output->setAccessibleName(QStringLiteral("整形した表データ"));
    output->setReadOnly(true);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);
    output->setMinimumHeight(110);
    auto* status = Hint(QString());
    auto convert = [mode, source, output, status] {
      output->clear();
      const auto input = source->toPlainText().toUtf8();
      const auto r = rekey_tools::TransformTable(
          std::string_view(input.constData(), input.size()),
          static_cast<Mode>(mode->currentData().toInt()));
      if (!r.error.empty()) {
        const QString msg = r.error == "quote" ? QStringLiteral("引用符が閉じていないか、位置が不正です。") :
                            r.error == "rectangle" ? QStringLiteral("この処理には各行の列数が同じ表が必要です。") :
                            r.error == "headers" ? QStringLiteral("先頭行の項目名に空欄・重複、または非対応の改行等があります。") :
                            r.error == "header_rows" ? QStringLiteral("先頭の見出しと1行以上のデータを入力してください。") :
                            r.error == "control" ? QStringLiteral("制御文字を含む表は変換できません。") :
                            QStringLiteral("表が空か、上限（256KiB・4096行・256列）を超えています。") ;
        status->setText(msg); return;
      }
      output->setPlainText(QString::fromUtf8(r.text.data(), r.text.size()));
      QString summary = QStringLiteral("%1行 / 最大%2列 / 重複除外%3行")
          .arg(static_cast<qulonglong>(r.rows)).arg(static_cast<qulonglong>(r.cols))
          .arg(static_cast<qulonglong>(r.removed));
      if(mode->currentIndex()>=6)summary=QStringLiteral("%1データ行 / %2列 / 改行を含むセル（見出し含む） %3").arg(qulonglong(r.rows)).arg(qulonglong(r.cols)).arg(qulonglong(r.multiline_cells));
      if(mode->currentIndex()==6||mode->currentIndex()==7)summary+=QStringLiteral("\nMarkdown対応先用。記号を文字として保持するための表記変換 %1セル。").arg(qulonglong(r.escaped_cells));
      if (r.formula_like) summary += QStringLiteral("\n注意：式に見える値があります。Excelでは必要に応じ文字列として貼り付けてください。");
      status->setText(summary);
    };
    Action(v, QStringLiteral("表を整形する"), convert);
    v->addWidget(output, 1);
    auto* copy = Action(v, QStringLiteral("結果をコピー"), [this, output] {
      if (!output->toPlainText().isEmpty()) CopyText(output->toPlainText());
    });
    copy->setEnabled(false);
    connect(output, &QPlainTextEdit::textChanged, copy, [copy, output] {
      copy->setEnabled(!output->toPlainText().isEmpty());
    });
    auto clear = [output, status] { output->clear(); status->clear(); };
    connect(source, &QPlainTextEdit::textChanged, this, clear);
    connect(mode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [clear](int){ clear(); });
    v->addWidget(status);
    v->addWidget(Hint(QStringLiteral("CSV/TSV相互変換では列数差を保持。転置・共有用整形では各行の列数が同じ表が必要です。Markdown表は元の記号をエスケープし、セル内改行を改行タグに変換します。Markdown非対応のチャットには項目別テキストを選択できます。元の文書を自動変更することはありません。")));
    v->addStretch();
  }
  void BuildTablePivot(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("部署×適用状況など、行と列の分類別に件数または数値合計を集計します。行・列・全体の合計も出力します。")));
    auto* format=new QComboBox;format->setObjectName("rekeyPivotFormat");
    format->addItems({QStringLiteral("TSV（タブ区切り）"),QStringLiteral("CSV")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭行は列名"));header->setObjectName("rekeyPivotHeader");header->setChecked(true);v->addWidget(header);
    auto* input=new QPlainTextEdit;input->setObjectName("rekeyPivotSource");input->setAccessibleName(QStringLiteral("集計元の表"));
    input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);input->setLineWrapMode(QPlainTextEdit::NoWrap);
    input->setPlaceholderText(QStringLiteral("部署\t状態\t容量\n情シス\t未適用\t123.45"));input->setMinimumHeight(100);v->addWidget(input,1);
    auto* fields=new QFormLayout;v->addLayout(fields);
    auto col=[&](const char* name,const QString& label,int min,int val){
      auto* box=new QSpinBox;box->setObjectName(name);box->setRange(min,256);box->setValue(val);
      fields->addRow(label,box);return box;
    };
    auto* row=col("rekeyPivotRow",QStringLiteral("行の分類列番号"),1,1);
    auto* column=col("rekeyPivotColumn",QStringLiteral("列の分類列番号"),1,2);
    auto* measure=col("rekeyPivotMeasure",QStringLiteral("合計する数値列番号"),0,0);
    measure->setSpecialValueText(QStringLiteral("件数だけ"));
    auto* status=Hint(QString());status->setObjectName("rekeyPivotStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyPivotOutput");output->setAccessibleName(QStringLiteral("クロス集計結果"));
    output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::TablePivotResult>();
    auto* view=new QComboBox;view->setObjectName("rekeyPivotView");
    view->addItems({QStringLiteral("クロス集計表"),QStringLiteral("選択した分類の原表")});view->setEnabled(false);v->addWidget(view);
    auto* select_row=new QComboBox;select_row->setObjectName("rekeyPivotDetailRow");select_row->setAccessibleName(QStringLiteral("明細の行分類"));
    auto* select_col=new QComboBox;select_col->setObjectName("rekeyPivotDetailColumn");select_col->setAccessibleName(QStringLiteral("明細の列分類"));
    v->addWidget(select_row);v->addWidget(select_col);
    select_row->hide();select_col->hide();
    auto clear=[=]{
      const QSignalBlocker a(view),b(select_row),c(select_col);
      *result={};view->setCurrentIndex(0);view->setEnabled(false);select_row->clear();select_col->clear();
      select_row->hide();select_col->hide();output->clear();status->clear();
    };
    auto show=[=]{
      if(!result->error.empty()||result->text.empty())return;
      const bool details=view->currentIndex()==1;
      select_row->setVisible(details);select_col->setVisible(details);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      QString msg;std::string value;bool formula=false;
      if(details){
        const auto d=rekey_tools::ExtractPivotDetail(*result,static_cast<size_t>(select_row->currentIndex()),static_cast<size_t>(select_col->currentIndex()));
        if(!d.error.empty()){output->clear();status->setText(QStringLiteral("明細が出力上限を超えたか選択が無効です。"));return;}
        value=d.text;formula=d.formula_like;msg=QStringLiteral("該当する元データ %1行（元の行順）").arg(n(d.rows));
        if(result->measure_col)msg+=QStringLiteral(" / 数値 %1 / 空欄 %2").arg(n(d.values)).arg(n(d.missing));
        if(!d.rows)msg+=QStringLiteral("\n選択した分類の組み合わせに該当するデータはありません。");
      }else{
        value=result->text;formula=result->formula_like;
        msg=QStringLiteral("%1行を集計：行 %2分類 × 列 %3分類").arg(n(result->input_rows)).arg(n(result->row_groups)).arg(n(result->column_groups));
        if(result->measure_col)msg+=QStringLiteral(" / 数値 %1 / 空欄 %2").arg(n(result->values)).arg(n(result->missing));
      }
      output->setPlainText(QString::fromUtf8(value.data(),value.size()));
      if(formula)msg+=QStringLiteral("\n式に見える値があります。Excelでは文字列として貼り付けてください。");
      status->setText(msg);
    };
    auto* run=Action(v,QStringLiteral("クロス集計する"),[=]{
      clear();rekey_tools::TablePivotOptions o;
      o.csv=format->currentIndex()==1;o.header=header->isChecked();
      o.row_col=row->value();o.column_col=column->value();o.measure_col=measure->value();
      auto bytes=input->toPlainText().toUtf8();*result=rekey_tools::PivotTable(std::string_view(bytes.constData(),bytes.size()),o);const auto& r=*result;
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!r.error.empty()){
        QString msg=QStringLiteral("入力の表形式・サイズを確認してください。");
        if(r.error=="columns")msg=QStringLiteral("行・列・数値の列番号は異なる実在する列を指定してください。");
        else if(r.error=="rectangle")msg=QStringLiteral("%1行目の列数が違います。").arg(n(r.error_row));
        else if(r.error=="number")msg=QStringLiteral("%1行目の数値が不正です。符号付き10進数（小数6桁まで）を指定してください。").arg(n(r.error_row));
        else if(r.error=="groups")msg=QStringLiteral("行256分類、列64分類までです。対象を絞ってください。");
        status->setText(msg);return;
      }
      {
        const QSignalBlocker a(select_row),b(select_col),c(view);
        auto populate=[](QComboBox* box,const std::vector<std::string>& names,const QString& prefix){
          box->addItem(prefix+QStringLiteral("：すべて"));
          for(size_t i=0;i<names.size();++i){
            auto name=QString::fromStdString(names[i]);
            if(name.isEmpty())name=QStringLiteral("（空欄）");
            name.replace('\n',QStringLiteral("↵"));name.replace('\t',QStringLiteral("⇥"));
            box->addItem(prefix+QStringLiteral(" %1：%2").arg(static_cast<qulonglong>(i+1)).arg(name.left(64)));
          }
          box->setCurrentIndex(0);
        };
        populate(select_row,r.row_names,QStringLiteral("行"));populate(select_col,r.column_names,QStringLiteral("列"));
        view->setEnabled(true);
      }
      show();
    });run->setObjectName("rekeyPivotRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyPivotCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    connect(select_row,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    connect(select_col,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    connect(input,&QPlainTextEdit::textChanged,this,clear);
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    for(auto* box:{row,column,measure})connect(box,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    v->addWidget(status);v->addWidget(Hint(QStringLiteral("分類は完全一致・初出順。件数は該当なしを0、合計は有効な数値がなければ空欄にします。明細表示では行・列を選ぶと小計やセルを構成する元の全列を確認・コピーできます。元の表は変更・保存・通信しません。")));v->addStretch();
  }

  void BuildTableGroup(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("部署・端末状態・分類などの組み合わせ別に件数と容量・数量の合計、最小、最大を集計します。空欄の数値は別集計します。")));
    auto* format=new QComboBox;format->setObjectName("rekeyGroupFormat");
    format->addItems({QStringLiteral("TSV（タブ区切り）"),QStringLiteral("CSV")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭行は列名"));header->setObjectName("rekeyGroupHeader");header->setChecked(true);v->addWidget(header);
    auto* input=new QPlainTextEdit;input->setObjectName("rekeyGroupSource");input->setAccessibleName(QStringLiteral("集計元の表"));
    input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    input->setPlaceholderText(QStringLiteral("部署\t状態\t容量\n情シス\t未適用\t123.45"));
    input->setLineWrapMode(QPlainTextEdit::NoWrap);input->setMinimumHeight(100);v->addWidget(input,1);
    auto* keys=new QLineEdit("1");keys->setObjectName("rekeyGroupKeys");keys->setAccessibleName(QStringLiteral("分類列番号"));
    keys->setPlaceholderText(QStringLiteral("分類列：例 1,2（1～8列）"));v->addWidget(keys);
    auto* measure=new QSpinBox;measure->setObjectName("rekeyGroupMeasure");measure->setRange(0,256);measure->setSpecialValueText(QStringLiteral("件数だけ集計"));
    measure->setPrefix(QStringLiteral("数値列 "));v->addWidget(measure);
    auto* compare=new QCheckBox(QStringLiteral("2時点の分類集計を比較する（A→B）"));compare->setObjectName("rekeyGroupCompare");v->addWidget(compare);
    auto* bpanel=new QWidget;auto* bform=new QVBoxLayout(bpanel);bform->setContentsMargins(0,0,0,0);v->addWidget(bpanel);bpanel->hide();
    auto* bsource=new QPlainTextEdit;bsource->setObjectName("rekeyGroupBSource");bsource->setAccessibleName(QStringLiteral("比較先Bの表"));
    bsource->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);bsource->setLineWrapMode(QPlainTextEdit::NoWrap);bsource->setMinimumHeight(88);
    bsource->setPlaceholderText(QStringLiteral("比較先B：部署\t状態\t容量"));bform->addWidget(bsource);
    auto* bformat=new QComboBox;bformat->setObjectName("rekeyGroupBFormat");bformat->addItems({QStringLiteral("B: TSV"),QStringLiteral("B: CSV")});bform->addWidget(bformat);
    auto* bheader=new QCheckBox(QStringLiteral("Bの先頭行は列名"));bheader->setObjectName("rekeyGroupBHeader");bheader->setChecked(true);bform->addWidget(bheader);
    auto* bkeys=new QLineEdit("1");bkeys->setObjectName("rekeyGroupBKeys");bkeys->setAccessibleName(QStringLiteral("Bの対応する分類列番号"));bkeys->setPlaceholderText(QStringLiteral("B分類列（Aと同じ意味・順序）"));bform->addWidget(bkeys);
    auto* bmeasure=new QSpinBox;bmeasure->setObjectName("rekeyGroupBMeasure");bmeasure->setRange(0,256);bmeasure->setSpecialValueText(QStringLiteral("B: 件数だけ"));bmeasure->setPrefix(QStringLiteral("B数値列 "));bform->addWidget(bmeasure);
    auto* category=new QCheckBox(QStringLiteral("指定した列を文字列として比較（状態・OS版など）"));category->setObjectName("rekeyGroupCategory");bform->addWidget(category);
    auto* status=Hint(QString());status->setObjectName("rekeyGroupStatus");
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyGroupOutput");output->setAccessibleName(QStringLiteral("集計結果または分類別の原表"));output->setReadOnly(true);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto* group_view=new QComboBox;group_view->setObjectName("rekeyGroupView");group_view->setAccessibleName(QStringLiteral("集計表または分類別の原表"));group_view->addItem(QStringLiteral("全分類の集計"));group_view->setEnabled(false);v->addWidget(group_view);
    auto result=std::make_shared<rekey_tools::TableGroupResult>();
    auto group_comparison=std::make_shared<rekey_tools::TableGroupComparison>();
    auto reset=[=]{const QSignalBlocker blocker(group_view);*result={};*group_comparison={};group_view->clear();group_view->addItem(compare->isChecked()?QStringLiteral("両時点の分類差分"):QStringLiteral("全分類の集計"));group_view->setEnabled(false);output->clear();status->clear();};
    auto show=[=]{
      if(compare->isChecked()){
        const auto& c=*group_comparison;if(!c.error.empty()||c.text.empty()){output->clear();return;}
        const int selected=group_view->currentIndex();
        if(c.value_delta_available&&selected==static_cast<int>(2+2*c.members.size())){
          output->setPlainText(QString::fromUtf8(c.value_delta.data(),c.value_delta.size()));
          QString msg=(c.text_values?QStringLiteral("文字列の内訳差：%1分類 / %2種類（原文の完全一致。空欄・先頭ゼロを区別）"):QStringLiteral("数値の内訳差：%1分類 / %2種類（同じ数値の件数変化。空欄は0と別扱い）")).arg(static_cast<qulonglong>(c.value_difference_groups)).arg(static_cast<qulonglong>(c.value_differences));
          if(c.value_delta_limited)msg=QStringLiteral("内訳差の出力上限を超えました。既存の集計・原表は表示できます。");
          else if(c.value_delta_formula_like)msg+=QStringLiteral("\n式に見える値があります。Excelでは文字列として貼り付けてください。");
          status->setText(msg);return;
        }
        if(selected>=2){
          const size_t group=static_cast<size_t>(selected-2)/2,side=static_cast<size_t>(selected-2)%2;
          const auto detail=rekey_tools::ExtractComparedTableGroup(c,group,side);
          const QString label=side?QStringLiteral("B"):QStringLiteral("A");
          if(!detail.error.empty()){output->clear();status->setText(QStringLiteral("元データの出力上限を超えたか選択が無効です。"));return;}
          output->setPlainText(QString::fromUtf8(detail.text.data(),detail.text.size()));
          QString msg=QStringLiteral("%1の原表：分類 %2、%3件（元の行順・元の列）").arg(label).arg(static_cast<qulonglong>(group+1)).arg(static_cast<qulonglong>(detail.rows));
          if(!detail.rows)msg+=QStringLiteral("\nこの時点に該当する行はありません。");
          if(detail.formula_like)msg+=QStringLiteral("\n式に見える値があります。Excelでは文字列として貼り付けてください。");
          status->setText(msg);return;
        }
        const bool only=selected==1;const auto& data=only?c.changed:c.text;
        output->setPlainText(QString::fromUtf8(data.data(),data.size()));
        auto n=[](size_t v){return static_cast<qulonglong>(v);};
        QString msg=QStringLiteral("A %1行 / B %2行、両方 %3分類 / Aのみ %4 / Bのみ %5 / 集計差あり %6").arg(n(c.a_rows)).arg(n(c.b_rows)).arg(n(c.both)).arg(n(c.a_only)).arg(n(c.b_only)).arg(n(c.differences));
        if(only?c.changed_formula_like:c.formula_like)msg+=QStringLiteral("\n式に見える値があります。Excelでは文字列として貼り付けてください。");
        status->setText(msg);return;
      }
      if(!result->error.empty()||result->text.empty()){output->clear();return;}
      const int selected=group_view->currentIndex();
      auto n=[](size_t v){return static_cast<qulonglong>(v);};
      QString msg;bool formula=false;std::string value;
      if(selected<=0){value=result->text;formula=result->formula_like;msg=QStringLiteral("%1件 → %2グループ").arg(n(result->input_rows)).arg(n(result->groups));}
      else if(static_cast<size_t>(selected)==result->members.size()+1){
        value=result->shares;formula=result->share_formula_like;
        msg=QStringLiteral("全%1件の構成比（小数2桁、四捨五入）").arg(n(result->input_rows));
        if(result->share_limited)msg+=QStringLiteral("\n構成比表が上限を超えました。既存集計は表示できます。");
        if(!result->numeric_share_note.empty())msg+=QStringLiteral("\n")+QString::fromStdString(result->numeric_share_note);
      }else if(static_cast<size_t>(selected)==result->members.size()+2){
        value=result->distribution;formula=result->distribution_formula_like;
        msg=QStringLiteral("数値の分布：平均・中央値は小数6桁で四捨五入、P90・P95は実測の順位値（nearest rank）。空欄は除外。");
        if(result->distribution_limited)msg+=QStringLiteral("\n分布表が上限を超えました。既存集計は表示できます。");
      }else{
        const auto d=rekey_tools::ExtractTableGroup(*result,static_cast<size_t>(selected-1));
        if(!d.error.empty()){output->clear();status->setText(QStringLiteral("分類別の出力上限を超えたか選択が無効です。"));return;}
        value=d.text;formula=d.formula_like;msg=QStringLiteral("分類 %1：元の行順で %2件（%3）").arg(selected).arg(n(d.rows)).arg(result->header?QStringLiteral("見出しあり"):QStringLiteral("見出しなし"));
      }
      output->setPlainText(QString::fromUtf8(value.data(),value.size()));
      if(formula)msg+=QStringLiteral("\n式に見える値があります。Excelでは文字列として貼り付けてください。");
      status->setText(msg);
    };
    auto* run=Action(v,QStringLiteral("分類ごとに集計する"),[=]{
      reset();rekey_tools::TableGroupOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();
      o.keys=keys->text().toUtf8().toStdString();o.measure_col=static_cast<size_t>(measure->value());
      auto bytes=input->toPlainText().toUtf8();
      if(compare->isChecked()){
        rekey_tools::TableGroupOptions bo;bo.csv=bformat->currentIndex()==1;bo.header=bheader->isChecked();bo.keys=bkeys->text().toUtf8().toStdString();bo.measure_col=static_cast<size_t>(bmeasure->value());
        auto bb=bsource->toPlainText().toUtf8();
        *group_comparison=rekey_tools::CompareTableGroups(std::string_view(bytes.constData(),bytes.size()),std::string_view(bb.constData(),bb.size()),o,bo,category->isChecked());const auto& c=*group_comparison;
        if(!c.error.empty()){
          if(c.error=="key_pair"||c.error=="measure_pair"){status->setText(category->isChecked()?QStringLiteral("A・Bの分類列数を揃え、両方の比較列番号を指定してください。"):QStringLiteral("A・Bの分類列数と数値集計の有無を揃えてください。"));return;}
          status->setText(QStringLiteral("%1の集計を停止：%2（%3行目）。列番号、引用符、数値、入力上限をご確認ください。").arg(c.error_side==1?QStringLiteral("A"):c.error_side==2?QStringLiteral("B"):QStringLiteral("比較")).arg(QString::fromStdString(c.error)).arg(static_cast<qulonglong>(c.error_row)));return;
        }
        {
          const QSignalBlocker blocker(group_view);group_view->addItem(QStringLiteral("集計差がある分類だけ"));
          for(size_t i=0;i<c.members.size();++i){
            const auto& member=c.members[i];QStringList parts;
            for(const auto& key:member.key){
              auto label=QString::fromStdString(key);
              if(label.isEmpty())label=QStringLiteral("（空欄）");
              else {label.replace('\n',QStringLiteral("↵"));label.replace('\t',QStringLiteral("⇥"));label=QStringLiteral("「")+label.left(48)+QStringLiteral("」");}
              parts<<label;
            }
            for(size_t side=0;side<2;++side){
              const auto index=member.index[side];
              const size_t count=index?c.sources[side].members[*index].rows.size():0;
              group_view->addItem(QStringLiteral("%1：%2の原表 %3 (%4件)").arg(static_cast<qulonglong>(i+1)).arg(side?QStringLiteral("B"):QStringLiteral("A")).arg(parts.join(QStringLiteral(" / "))).arg(static_cast<qulonglong>(count)));
            }
          }
          if(c.value_delta_available)group_view->addItem(c.text_values?QStringLiteral("文字列の内訳差（同じ値の件数変化）"):QStringLiteral("数値の内訳差（同じ値の件数変化）"));
          group_view->setEnabled(true);
        }
        show();return;
      }
      *result=rekey_tools::GroupTable(std::string_view(bytes.constData(),bytes.size()),o);const auto& r=*result;
      if(!r.error.empty()){
        QString msg=QStringLiteral("集計できません。引用符・入力上限を確認してください。");
        if(r.error=="rectangle")msg=QStringLiteral("%1行目の列数が一致しません。").arg(static_cast<qulonglong>(r.error_row));
        if(r.error=="number")msg=QStringLiteral("%1行目の数値が不正です。符号付き10進数（小数6桁まで）を指定してください。").arg(static_cast<qulonglong>(r.error_row));
        if(r.error=="keys")msg=QStringLiteral("分類列は1～8個、実在する列番号を重複なく指定してください。");
        if(r.error=="measure")msg=QStringLiteral("数値列が表にありません。");status->setText(msg);return;
      }
      {
        const QSignalBlocker blocker(group_view);
        for(size_t i=0;i<r.members.size();++i){
          QStringList parts;
          for(const auto& key:r.members[i].key){
            auto label=QString::fromStdString(key);
            if(label.isEmpty())label=QStringLiteral("（空欄）");
            else {label.replace('\n',QStringLiteral("↵"));label.replace('\t',QStringLiteral("⇥"));label=QStringLiteral("「")+label.left(48)+QStringLiteral("」");}
            parts<<label;
          }
          group_view->addItem(QStringLiteral("%1：%2 (%3件)").arg(static_cast<qulonglong>(i+1)).arg(parts.join(QStringLiteral(" / "))).arg(static_cast<qulonglong>(r.members[i].rows.size())));
        }
        group_view->addItem(QStringLiteral("全分類の構成比（件数・数値）"));
        if(o.measure_col)group_view->addItem(QStringLiteral("数値の分布（平均・中央値・P90・P95）"));
        group_view->setCurrentIndex(0);group_view->setEnabled(!r.members.empty());
      }
      show();
    });run->setObjectName("rekeyGroupRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の表をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyGroupCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(group_view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    connect(input,&QPlainTextEdit::textChanged,this,reset);
    connect(keys,&QLineEdit::textChanged,this,[=](const QString&){reset();});
    connect(header,&QCheckBox::toggled,this,[=](bool){reset();});
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){reset();});
    connect(measure,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){reset();});
    auto update_measure_labels=[=]{const bool text=compare->isChecked()&&category->isChecked();measure->setPrefix(text?QStringLiteral("A比較列 "):QStringLiteral("数値列 "));bmeasure->setPrefix(text?QStringLiteral("B比較列 "):QStringLiteral("B数値列 "));reset();};
    connect(compare,&QCheckBox::toggled,this,[=](bool on){bpanel->setVisible(on);run->setText(on?QStringLiteral("A・Bの分類集計を比較する"):QStringLiteral("分類ごとに集計する"));update_measure_labels();});
    connect(category,&QCheckBox::toggled,this,[=](bool){update_measure_labels();});
    connect(bsource,&QPlainTextEdit::textChanged,this,reset);connect(bkeys,&QLineEdit::textChanged,this,[=](const QString&){reset();});
    connect(bheader,&QCheckBox::toggled,this,[=](bool){reset();});connect(bformat,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){reset();});connect(bmeasure,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){reset();});
    v->addWidget(Hint(QStringLiteral("比較では同じ意味の分類列をA/Bで指定。片側にない分類は件数0、数値合計は空欄。両時点に数値がある場合だけ合計差を算出します。各分類のA/B原表を確認でき、内訳差では同じ値ごとの件数変化も分かります。状態・OS版などは文字列比較を選びます。集計が同じでも個々の元レコードが一致するとは限りません。")));
    v->addWidget(status);v->addWidget(Hint(QStringLiteral("分類は元の文字列で完全一致（空欄、先頭ゼロも保持）。各分類の原表を選ぶと、全列・元の行順・見出し（指定した場合）を維持してTSVでコピーできます。数値は空欄以外を厳密に合計。構成比は正の合計で負数がない場合のみ数値比を表示し、空欄だけの分類には数値比を出しません。分布表示では平均・中央値・P90・P95を空欄と区別して確認できます。元の表は変更・保存・通信しません。")));v->addStretch();
  }
  void BuildLatestRows(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("端末名・資産IDなどが重複するCSV/TSVから、キーごとに最終更新・最終接続が最新の1行を抽出します。最大値の抽出にも対応。比較値の欠落や同順位があるキーは自動採用せず、監査結果で確認できます。")));
    auto* format=new QComboBox;format->setObjectName("rekeyLatestFormat");
    format->addItems({QStringLiteral("TSV（タブ区切り）"),QStringLiteral("CSV")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭行は列名"));header->setChecked(true);v->addWidget(header);
    auto* input=new QPlainTextEdit;input->setObjectName("rekeyLatestSource");
    input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    input->setPlaceholderText(QStringLiteral("PC名\t最終接続\t状態\nPC01\t2026/12/25\t済\nPC01\t2026/12/20\t未適用"));
    input->setLineWrapMode(QPlainTextEdit::NoWrap);input->setMinimumHeight(100);v->addWidget(input,1);
    auto* form=new QFormLayout;
    auto* keys=new QLineEdit("1");keys->setObjectName("rekeyLatestKeys");
    keys->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    form->addRow(QStringLiteral("キー列（例 1,3）"),keys);
    auto* order=new QSpinBox;order->setObjectName("rekeyLatestOrder");order->setRange(1,256);order->setValue(2);
    form->addRow(QStringLiteral("比較列"),order);
    auto* mode=new QComboBox;mode->setObjectName("rekeyLatestMode");
    mode->addItems({QStringLiteral("日付（YYYY/MM/DD）"),QStringLiteral("日時（秒・時刻帯指定、未指定はJST）"),QStringLiteral("数値（最大値）")});form->addRow(QStringLiteral("比較方法"),mode);
    auto* changes=new QLineEdit;changes->setObjectName("rekeyLatestHistoryCols");
    changes->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    changes->setPlaceholderText(QStringLiteral("例 3,4（空欄なら抽出のみ）"));
    form->addRow(QStringLiteral("変更履歴を調べる列"),changes);
    auto* cutoff=new QLineEdit;cutoff->setObjectName("rekeyLatestCutoff");
    cutoff->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    cutoff->setPlaceholderText(QStringLiteral("任意・比較方法と同じ形式"));
    form->addRow(QStringLiteral("比較・過去時点の基準値 B"),cutoff);
    auto* asof_from=new QLineEdit;asof_from->setObjectName("rekeyLatestAsOfFrom");
    asof_from->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    asof_from->setPlaceholderText(QStringLiteral("任意・Bと同じ形式、B以前"));
    form->addRow(QStringLiteral("2時点比較の基準値 A"),asof_from);
    v->addLayout(form);
    auto* status=Hint(QString());status->setObjectName("rekeyLatestStatus");
    auto* view=new QComboBox;view->setObjectName("rekeyLatestView");
    view->addItems({QStringLiteral("抽出された最新行"),QStringLiteral("全行の監査結果"),QStringLiteral("時系列の変更履歴"),QStringLiteral("キー別の変更集計"),QStringLiteral("変更内容別の集計"),QStringLiteral("最新行の基準値判定"),QStringLiteral("基準値時点の採用行"),QStringLiteral("基準値時点の全行監査"),QStringLiteral("2時点比較・キー別判定"),QStringLiteral("2時点比較・変更項目")});v->addWidget(view);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyLatestOutput");output->setReadOnly(true);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(110);
    auto result=std::make_shared<rekey_tools::LatestRowsResult>();
    auto show=[=]{
      const auto& text=view->currentIndex()==0?result->text:view->currentIndex()==1?result->audit:view->currentIndex()==2?result->history:view->currentIndex()==3?result->history_keys:view->currentIndex()==4?result->history_transitions:view->currentIndex()==5?result->cutoff_audit:view->currentIndex()==6?result->asof_text:view->currentIndex()==7?result->asof_audit:view->currentIndex()==8?result->asof_compare_keys:result->asof_compare_changes;
      output->setPlainText(QString::fromUtf8(text.data(),text.size()));
    };
    auto* run=Action(v,QStringLiteral("最新行を抽出する"),[=]{
      rekey_tools::LatestRowsOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();
      o.keys=keys->text().toUtf8().toStdString();o.order_col=static_cast<size_t>(order->value());o.mode=mode->currentIndex();o.history_cols=changes->text().toUtf8().toStdString();o.cutoff=cutoff->text().toUtf8().toStdString();o.asof_from=asof_from->text().toUtf8().toStdString();
      *result=rekey_tools::SelectLatestRows(input->toPlainText().toUtf8().toStdString(),o);
      const auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!result->error.empty()){
        status->setText(result->error=="rectangle"?QStringLiteral("%1行目の列数が一致しません。").arg(n(result->error_row)):
          result->error=="keys"||result->error=="order"?QStringLiteral("実在するキー列と、キーとは異なる比較列を指定してください。"):
          QStringLiteral("入力の形式・件数・容量を確認してください。"));
      }else{
        QString summary=QStringLiteral("入力 %1行 / 抽出 %2行 / 旧データ %3行 / キー空欄 %4行")
          .arg(n(result->input_rows)).arg(n(result->selected)).arg(n(result->older)).arg(n(result->missing_key));
        summary+=QStringLiteral("\n保留 %1行（比較値不明 %2グループ・同順位 %3グループ）")
          .arg(n(result->held)).arg(n(result->invalid_groups)).arg(n(result->tied_groups));
        if(!o.history_cols.empty()){
          if(result->history_error=="columns")summary+=QStringLiteral("\n変更履歴：キー・比較列以外の異なる実在列を指定してください。");
          else{
            summary+=QStringLiteral("\n変更履歴 %1件 / 比較 %2組 / 保留 %3グループ %4行").arg(n(result->history_changes)).arg(n(result->history_pairs)).arg(n(result->history_held_groups)).arg(n(result->history_held_rows));
            summary+=QStringLiteral("\nキー別：変更 %1 / 同一 %2 / 1件のみ %3 / 変更内容 %4種類").arg(n(result->history_changed_groups)).arg(n(result->history_unchanged_groups)).arg(n(result->history_single_groups)).arg(n(result->history_transition_types));
            if(!result->history_error.empty())summary+=QStringLiteral("\n詳細履歴は容量上限のため出力なし。集計は全記録を対象とします。");
            if(!result->history_keys_error.empty())summary+=QStringLiteral("\nキー別集計は容量上限のため出力なし。");
            if(!result->history_transitions_error.empty())summary+=QStringLiteral("\n変更内容別集計は容量上限のため出力なし。");
          }
        }
        if(!o.cutoff.empty()){
          if(result->cutoff_error=="cutoff")summary+=QStringLiteral("\n基準値の形式が比較方法と一致しません。");
          else {
            summary+=QStringLiteral("\n最新行の基準値：未満 %1 / 一致 %2 / 超過 %3 / 保留 %4行 / キー空欄 %5行").arg(n(result->cutoff_before)).arg(n(result->cutoff_equal)).arg(n(result->cutoff_after)).arg(n(result->cutoff_held_rows)).arg(n(result->cutoff_missing_key_rows));
            if(!result->cutoff_error.empty())summary+=QStringLiteral("\n基準値判定一覧は容量上限のため出力なし。件数は全記録分です。");
            summary+=QStringLiteral("\n基準時点：採用 %1キー / 以前の記録なし %2キー / 比較値不明 %3キー / 同順位 %4キー / 基準より後 %5行").arg(n(result->asof_selected)).arg(n(result->asof_no_prior_groups)).arg(n(result->asof_invalid_groups)).arg(n(result->asof_tied_groups)).arg(n(result->asof_future_rows));
            if(!result->asof_error.empty()||!result->asof_audit_error.empty())summary+=QStringLiteral("\n基準時点の一部一覧は容量上限のため出力なし。");
          }
        }
        if(!o.asof_from.empty()){
          if(!result->asof_compare_error.empty())summary+=QStringLiteral("\n2時点比較：A/Bの基準形式と順序（A≦B）を確認してください。");
          else {
            summary+=QStringLiteral("\n2時点：変更 %1 / 観測値同一 %2 / 同じ観測行 %3 / 観測不足 %4 / 保留 %5キー / 変更 %6項目").arg(n(result->asof_compare_changed)).arg(n(result->asof_compare_same)).arg(n(result->asof_compare_same_row)).arg(n(result->asof_compare_unobserved)).arg(n(result->asof_compare_held)).arg(n(result->asof_compare_change_cells));
            if(!result->asof_compare_keys_error.empty()||!result->asof_compare_changes_error.empty())summary+=QStringLiteral("\n2時点比較の一部一覧は容量上限のため出力なし。");
          }
        }
        if(!result->selected)summary+=QStringLiteral("\n採用行がありません。監査結果を確認してください。");
        if(result->formula_like)summary+=QStringLiteral("\nExcelでは貼り付け先を文字列に設定してください。");
        status->setText(summary);
      }
      show();
    });run->setObjectName("rekeyLatestRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyLatestCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(input,&QPlainTextEdit::textChanged,this,clear);
    connect(keys,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(changes,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(cutoff,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(asof_from,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    for(auto* box:{format,mode})connect(box,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    connect(order,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    v->addWidget(status);v->addWidget(Hint(QStringLiteral("キーは元の文字列で完全一致。日付と日時は別方式です。同順位や不明のあるグループは全行保留し、空欄キーも別記。変更履歴は指定列の観測値を古い順に比較し、比較値不明・過去の同順位があるキーも全行保留します。値の空欄は原文のままです。キー別集計は観測期間と最新値、変更内容別集計は変化件数と該当キー数を区別します。1件しかないキーは未比較、保留も別表示。観測されなかった時期の変化は推定しません。基準値判定は現在の最新行との比較。基準時点の採用行は基準値以前の最後の観測だけを選び、未来の行を除外します。不明値・時点内最大値の同順位は保留。観測がなければ実際の状態は不明です。任意のA/B基準でキー別観測値と変更項目を比較し、同一観測・観測不足・保留を分離します。元データの変更・保存・通信は行いません。")));v->addStretch();
  }
  void BuildDateReview(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("端末の最終接続日・更新日などから基準日までの経過日数を計算し、100日以上などの一覧を抽出できます。期日モードでは期限超過・本日期限・期限間近を分けます。")));
    auto* format=new QComboBox;format->setObjectName("rekeyDateReviewFormat");
    format->addItems({QStringLiteral("TSV（タブ区切り）"),QStringLiteral("CSV")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭行は列名"));header->setChecked(true);v->addWidget(header);
    auto* input=new QPlainTextEdit;input->setObjectName("rekeyDateReviewSource");
    input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    input->setPlaceholderText(QStringLiteral("端末ID\t最終接続日\n001\t2026/12/25\n002\t2026/09/01"));
    input->setLineWrapMode(QPlainTextEdit::NoWrap);input->setMinimumHeight(100);v->addWidget(input,1);
    auto* form=new QFormLayout;
    auto* column=new QSpinBox;column->setObjectName("rekeyDateReviewColumn");column->setRange(1,256);column->setValue(2);
    form->addRow(QStringLiteral("日付・日時の列"),column);
    auto* reference=new QLineEdit(QDateTime::currentDateTime().date().toString("yyyy/MM/dd"));
    reference->setObjectName("rekeyDateReviewReference");reference->setPlaceholderText("YYYY/MM/DD");
    reference->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    form->addRow(QStringLiteral("固定の基準日"),reference);
    auto* ref_column=new QSpinBox;ref_column->setObjectName("rekeyDateReviewReferenceColumn");ref_column->setRange(0,256);ref_column->setSpecialValueText(QStringLiteral("固定"));
    form->addRow(QStringLiteral("行ごとの基準日列（任意）"),ref_column);
    auto* mode=new QComboBox;mode->setObjectName("rekeyDateReviewMode");
    mode->addItems({QStringLiteral("最終更新・接続日からの経過"),QStringLiteral("期限までの日数")});form->addRow(QStringLiteral("点検方法"),mode);
    auto* kind=new QComboBox;kind->setObjectName("rekeyDateReviewKind");
    kind->addItems({QStringLiteral("日付（YYYY/MM/DD）"),QStringLiteral("日時（JSTの日付に換算）")});form->addRow(QStringLiteral("入力形式"),kind);
    auto* threshold=new QSpinBox;threshold->setObjectName("rekeyDateReviewThreshold");threshold->setRange(1,365000);threshold->setValue(100);
    auto* threshold_label=new QLabel(QStringLiteral("経過の基準日数（以上）"));form->addRow(threshold_label,threshold);
    auto* days_column=new QSpinBox;days_column->setObjectName("rekeyDateReviewThresholdColumn");days_column->setRange(0,256);days_column->setSpecialValueText(QStringLiteral("固定"));
    form->addRow(QStringLiteral("行ごとの基準日数列（任意）"),days_column);
    v->addLayout(form);
    auto* status=Hint(QString());status->setObjectName("rekeyDateReviewStatus");
    auto* view=new QComboBox;view->setObjectName("rekeyDateReviewView");
    view->addItems({QStringLiteral("全行（判定付き）"),QStringLiteral("基準以上・期限対応対象"),QStringLiteral("日付不明・要確認")});v->addWidget(view);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyDateReviewOutput");output->setReadOnly(true);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(110);
    auto result=std::make_shared<rekey_tools::DateReviewResult>();
    auto show=[=]{
      const auto& text=view->currentIndex()==1?result->action:view->currentIndex()==2?result->unknown:result->all;
      output->setPlainText(QString::fromUtf8(text.data(),text.size()));
    };
    auto* run=Action(v,QStringLiteral("日付を点検する"),[=]{
      rekey_tools::DateReviewOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();
      o.date_col=static_cast<size_t>(column->value());o.reference=reference->text().toUtf8().toStdString();
      o.threshold=threshold->value();o.deadline=mode->currentIndex()==1;o.timestamp=kind->currentIndex()==1;
      o.reference_col=ref_column->value();o.threshold_col=days_column->value();
      *result=rekey_tools::ReviewTableDates(input->toPlainText().toUtf8().toStdString(),o);
      const auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!result->error.empty()){
        status->setText(result->error=="rectangle"?QStringLiteral("%1行目の列数が一致しません。").arg(n(result->error_row)):
          result->error=="reference"?QStringLiteral("実在する基準日と基準日数を指定してください。"):
          result->error=="column"?QStringLiteral("日付・基準日・基準日数を、存在する別々の列で指定してください。"):
          QStringLiteral("入力の形式・件数・容量を確認してください。"));
      }else{
        QString summary=QStringLiteral("入力 %1行 / 対応対象 %2行 / 基準内 %3行").arg(n(result->input_rows)).arg(n(result->action_rows)).arg(n(result->ok));
        if(o.deadline)summary+=QStringLiteral("\n期限超過 %1 / 本日期限 %2 / 期限間近 %3").arg(n(result->overdue)).arg(n(result->today)).arg(n(result->soon));
        summary+=QStringLiteral("\n空欄 %1 / 不正 %2 / 未来日・要確認 %3").arg(n(result->missing)).arg(n(result->invalid)).arg(n(result->future));
        if(o.reference_col||o.threshold_col)summary+=QStringLiteral("\n基準日空欄 %1 / 不正 %2 / 基準日数空欄 %3 / 不正 %4")
          .arg(n(result->missing_reference)).arg(n(result->invalid_reference)).arg(n(result->missing_threshold)).arg(n(result->invalid_threshold));
        if(result->formula_like)summary+=QStringLiteral("\nExcelでは貼り付け先を文字列形式に設定してください。");
        status->setText(summary);
      }
      show();
    });run->setObjectName("rekeyDateReviewRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyDateReviewCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(input,&QPlainTextEdit::textChanged,this,clear);
    connect(reference,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    for(auto* box:{format,kind})connect(box,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    connect(mode,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int i){
      threshold_label->setText(i==1?QStringLiteral("期限間近の日数（以下）"):QStringLiteral("経過の基準日数（以上）"));
      threshold->setValue(i==1?7:100);clear();
    });
    for(auto* spin:{column,threshold})connect(spin,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    connect(ref_column,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int i){reference->setEnabled(i==0);clear();});
    connect(days_column,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int i){threshold->setEnabled(i==0);clear();});
    v->addWidget(status);
    v->addWidget(Hint(QStringLiteral("日付は実在する暦日を厳密に判定。日時は明示された時刻帯を尊重し、時刻帯なしはJST扱い。未来の最終接続日、空欄、不正日付は要確認。過去のCSVは当時の基準日を指定。行別の基準日列は暦日、基準日数列は1～365000の半角整数。行別項目の空欄・不正は固定設定で補わず要確認とします（出力にも記載）。接続・更新日時の判定のみで、OS更新適用の確認ではありません。元データの変更・保存・通信は行いません。")));v->addStretch();
  }
  void BuildLedgerAudit(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("端末一覧・資産台帳などを貼り付け、必須項目、複合キーの重複、指定した形式の不正を同時に確認します。列は左から1、2、3…です。")));
    auto* format=new QComboBox;format->setObjectName("rekeyLedgerFormat");
    format->addItems({QStringLiteral("タブ区切り"),QStringLiteral("CSV")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭レコードは見出し"));header->setObjectName("rekeyLedgerHeader");header->setChecked(true);v->addWidget(header);
    auto* input=new QPlainTextEdit;input->setObjectName("rekeyLedgerSource");
    input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    input->setPlaceholderText(QStringLiteral("端末ID\tIPアドレス\t最終接続日\t部署\n001\t192.0.2.1\t2026/12/25\t情シス"));
    input->setLineWrapMode(QPlainTextEdit::NoWrap);input->setMinimumHeight(110);v->addWidget(input,1);
    auto* form=new QFormLayout;
    auto* required=new QLineEdit;required->setObjectName("rekeyLedgerRequired");required->setPlaceholderText(QStringLiteral("例：1,2,4（空欄なら検査しない）"));
    auto* keys=new QLineEdit;keys->setObjectName("rekeyLedgerKeys");keys->setPlaceholderText(QStringLiteral("例：1 または 1,4（複合キー）"));
    auto* rules=new QLineEdit;rules->setObjectName("rekeyLedgerRules");rules->setPlaceholderText(QStringLiteral("例：2:ipv4,3:date"));
    for(auto* edit:{required,keys,rules}){edit->setMaxLength(2048);edit->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);}
    form->addRow(QStringLiteral("必須列"),required);form->addRow(QStringLiteral("一意キー列"),keys);form->addRow(QStringLiteral("形式の指定"),rules);v->addLayout(form);
    auto* rulebar=new QHBoxLayout;auto* column=new QSpinBox;column->setRange(1,256);column->setValue(2);column->setAccessibleName(QStringLiteral("形式検査を追加する列"));
    auto* type=new QComboBox;type->setAccessibleName(QStringLiteral("追加形式"));
    for(const auto& pair:std::initializer_list<std::pair<const char*,const char*>>{
        {"IPv4","ipv4"},{"IPv6（ゾーンなし）","ipv6"},{"MAC","mac"},{"日付","date"},
        {"日時（時差明記）","datetime"},{"半角数字列","digits"},{"SHA-256","sha256"}})
      type->addItem(QString::fromUtf8(pair.first),QString::fromLatin1(pair.second));
    rulebar->addWidget(column);rulebar->addWidget(type,1);
    auto* add=new QPushButton(QStringLiteral("形式を追加"));rulebar->addWidget(add);v->addLayout(rulebar);
    connect(add,&QPushButton::clicked,this,[=]{
      const auto next=QString::number(column->value())+":"+type->currentData().toString();
      rules->setText(rules->text().isEmpty()?next:rules->text()+","+next);
    });
    auto* fold=new QCheckBox(QStringLiteral("一意キーのみ英字の大文字・小文字を区別しない"));
    fold->setObjectName("rekeyLedgerFold");v->addWidget(fold);
    auto* trim=new QCheckBox(QStringLiteral("一意キーのみ前後の半角スペースを無視"));
    trim->setObjectName("rekeyLedgerTrim");v->addWidget(trim);
    auto* canonical=new QCheckBox(QStringLiteral("IP・MACを一意キーにした場合、等価な表記を同じ値として照合"));
    canonical->setObjectName("rekeyLedgerCanonical");v->addWidget(canonical);
    auto* allowed=new QPlainTextEdit;allowed->setObjectName("rekeyLedgerAllowed");
    allowed->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    allowed->setPlaceholderText(QStringLiteral("許可値（任意・見出しなし）：列番号\t値\n4\t情シス\n4\t総務"));
    allowed->setMaximumHeight(86);v->addWidget(allowed);
    auto* conditional=new QPlainTextEdit;conditional->setObjectName("rekeyLedgerConditional");
    conditional->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    conditional->setPlaceholderText(QStringLiteral("条件付き必須（任意・見出しなし）：条件列\t値\t必須列\n4\t対象\t2,3\n4\t完了\t3"));
    conditional->setMaximumHeight(86);v->addWidget(conditional);
    auto* relations=new QPlainTextEdit;relations->setObjectName("rekeyLedgerRelations");
    relations->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    relations->setPlaceholderText(QStringLiteral("列間検査（任意）：左列\t比較\t右列 [\t条件列\t条件値]\n2\t日付以前\t3\n4\t文字一致\t5\t6\t完了"));
    relations->setMaximumHeight(92);v->addWidget(relations);
    auto* relation_bar=new QHBoxLayout;
    auto* lhs=new QSpinBox;lhs->setRange(1,256);lhs->setAccessibleName(QStringLiteral("比較の左列"));
    auto* relation_mode=new QComboBox;relation_mode->setAccessibleName(QStringLiteral("列間比較の種類"));
    relation_mode->addItems({QStringLiteral("文字一致"),QStringLiteral("文字不一致"),QStringLiteral("数値一致"),QStringLiteral("数値以下"),QStringLiteral("数値以上"),QStringLiteral("日付一致"),QStringLiteral("日付以前"),QStringLiteral("日付以後")});
    auto* rhs=new QSpinBox;rhs->setRange(1,256);rhs->setValue(2);rhs->setAccessibleName(QStringLiteral("比較の右列"));
    auto* add_relation=new QPushButton(QStringLiteral("列間検査を追加"));
    relation_bar->addWidget(lhs);relation_bar->addWidget(relation_mode,1);relation_bar->addWidget(rhs);relation_bar->addWidget(add_relation);v->addLayout(relation_bar);
    connect(add_relation,&QPushButton::clicked,this,[=]{
      const auto line=QString::number(lhs->value())+"\t"+relation_mode->currentText()+"\t"+QString::number(rhs->value());
      if(relations->toPlainText().isEmpty())relations->setPlainText(line);
      else relations->appendPlainText(line);
    });
    auto* status=Hint(QString());status->setObjectName("rekeyLedgerStatus");status->setTextFormat(Qt::PlainText);
    auto* view=new QComboBox;view->setObjectName("rekeyLedgerView");
    view->addItems({QStringLiteral("要確認のレコードのみ"),QStringLiteral("全レコードと判定"),QStringLiteral("指定項目内OKのみ"),QStringLiteral("列間検査のルール別集計")});v->addWidget(view);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyLedgerOutput");output->setReadOnly(true);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::LedgerAuditResult>();
    auto show=[=]{
      const auto& text=view->currentIndex()==1?result->all:view->currentIndex()==2?result->passed:view->currentIndex()==3?result->relations_report:result->issues;
      output->setPlainText(QString::fromUtf8(text.data(),text.size()));
    };
    auto* run=Action(v,QStringLiteral("台帳を検査する"),[=]{
      rekey_tools::LedgerAuditOptions o;
      o.csv=format->currentIndex()==1;o.header=header->isChecked();o.ignore_ascii_case=fold->isChecked();o.trim_ascii_spaces=trim->isChecked();
      o.required_columns=required->text().toUtf8().toStdString();o.unique_columns=keys->text().toUtf8().toStdString();o.format_rules=rules->text().toUtf8().toStdString();
      o.canonical_address_keys=canonical->isChecked();o.allowed_values_tsv=allowed->toPlainText().toUtf8().toStdString();
      o.conditional_required_tsv=conditional->toPlainText().toUtf8().toStdString();
      o.row_relations_tsv=relations->toPlainText().toUtf8().toStdString();
      *result=rekey_tools::AuditLedger(input->toPlainText().toUtf8().toStdString(),o);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!result->error.empty()){
        status->setText(result->error=="rectangle"?QStringLiteral("%1番目のレコードの列数が一致しません。").arg(n(result->error_row)):
          result->error=="columns"?QStringLiteral("必須・キー列は、存在する重複しない列番号を指定してください。"):
          result->error=="rules"?QStringLiteral("形式は列番号:形式（例 2:ipv4）。同じ列に複数形式は設定できません。"):
          result->error=="allowed"?QStringLiteral("許可値は列番号と値をタブで区切り、1レコードに1つ指定してください。"):
          result->error=="conditional"?QStringLiteral("条件付き必須は、条件列・空欄以外の条件値・必須列番号（例 2,3）をタブで指定。条件列自身は必須列にできません。"):
          result->error=="relations"?QStringLiteral("列間検査は異なる実在列と指定の比較種類をタブで指定。任意条件は条件列・空欄以外の値を追加してください。"):
          result->error=="no_checks"?QStringLiteral("必須・一意キー・形式・許可値・条件付き必須・列間検査のいずれかを指定してください。"):
          QStringLiteral("入力の形式・件数・容量を確認してください。"));
      }else{
        QString summary=QStringLiteral("入力 %1行 / 要確認 %2行 / 指定項目内OK %3行").arg(n(result->input_rows)).arg(n(result->issue_rows)).arg(n(result->ok_rows));
        summary+=QStringLiteral("\n必須空欄 %1セル / キー空欄 %2行 / 重複 %3キー・%4行 / 形式不正 %5セル / 形式未検査の空欄 %6セル")
          .arg(n(result->missing_cells)).arg(n(result->missing_key_rows)).arg(n(result->duplicate_keys)).arg(n(result->duplicate_rows)).arg(n(result->invalid_cells)).arg(n(result->blank_type_cells));
        summary+=QStringLiteral("\nIP/MACキー形式不正 %1行 / 許可値外 %2セル / 許可値未検査の空欄 %3セル")
          .arg(n(result->invalid_key_rows)).arg(n(result->disallowed_cells)).arg(n(result->blank_allowed_cells));
        if(!o.conditional_required_tsv.empty())summary+=QStringLiteral("\n条件一致 %1行 / 対象 %2セル / 条件付き空欄 %3セル・%4行（必須空欄と重複する場合あり）")
          .arg(n(result->conditional_rows)).arg(n(result->conditional_cells)).arg(n(result->conditional_missing)).arg(n(result->conditional_issue_rows));
        if(!o.row_relations_tsv.empty())summary+=QStringLiteral("\n列間検査 %1件 / 一致 %2件 / 不一致 %3件 / 比較不能 %4件 / 条件外 %5件 / 要確認 %6行")
          .arg(n(result->relations_checked)).arg(n(result->relations_passed)).arg(n(result->relations_failed)).arg(n(result->relations_unknown)).arg(n(result->relations_skipped)).arg(n(result->relations_issue_rows));
        if(result->formula_like)summary+=QStringLiteral("\nExcelでは貼り付け先を文字列形式に設定してください。");
        status->setText(summary);
      }
      show();
    });run->setObjectName("rekeyLedgerRun");v->addWidget(output,1);v->addWidget(status);
    auto* copy=Action(v,QStringLiteral("表示内容をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyLedgerCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(input,&QPlainTextEdit::textChanged,this,clear);
    for(auto* edit:{required,keys,rules})connect(edit,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(allowed,&QPlainTextEdit::textChanged,this,clear);
    connect(conditional,&QPlainTextEdit::textChanged,this,clear);
    connect(relations,&QPlainTextEdit::textChanged,this,clear);
    for(auto* check:{header,fold,trim,canonical})connect(check,&QCheckBox::toggled,this,[=](bool){clear();});
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    v->addWidget(Hint(QStringLiteral("一意キーは複合キーの組み合わせで照合。空欄・重複は別判定し重複全行を残します。形式は空欄を除く文字列の検査（必須指定で空欄も検査）。先頭0は保持。等価表記オプションは形式を指定済みのIP/MACキーのみ。許可値と条件値は入力どおり完全一致。複数条件の一致時は必要列をまとめ、同じ条件付き空欄は1セルとして数えます。列間検査は左値と右値の文字・10進数（小数6桁まで）・暦日を比較し、空欄や不正値は比較不能、条件値の不一致は条件外です。条件列が空欄なら要確認。「列間検査のルール別集計」で判定件数を確認できます。IDの文字比較は先頭0を区別します。その他の空欄は必須指定で検査。日付は実在する暦日、IP/MAC/SHA-256は表記のみを確認します。接続・実ファイル・端末の状態は検証しません。元データの変更・保存・通信なし。")));v->addStretch();
  }

  void BuildEventPair(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("開始と終了が別行になったログを、同一ジョブID等のキーごとに時刻順で照合し、実際の対になった記録の所要時間を集計します。")));
    auto* format=new QComboBox;format->setObjectName("rekeyEventPairFormat");
    format->addItems({QStringLiteral("タブ区切り"),QStringLiteral("CSV")});
    auto* zone=new QComboBox;zone->setObjectName("rekeyEventPairZone");
    zone->addItems({QStringLiteral("時差指定必須"),QStringLiteral("時差なしはJST"),QStringLiteral("時差なしはUTC")});zone->setCurrentIndex(1);
    v->addWidget(format);v->addWidget(zone);
    auto* header=new QCheckBox(QStringLiteral("先頭レコードは見出し"));header->setObjectName("rekeyEventPairHeader");header->setChecked(true);v->addWidget(header);
    auto* input=new QPlainTextEdit;input->setObjectName("rekeyEventPairSource");
    input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    input->setPlaceholderText(QStringLiteral("ジョブID\t時刻\tイベント\n001\t2026-12-25 09:00:00\t開始\n001\t2026-12-25 10:30:00\t終了"));
    input->setLineWrapMode(QPlainTextEdit::NoWrap);input->setMinimumHeight(110);v->addWidget(input,1);
    auto* form=new QFormLayout;
    auto* keys=new QLineEdit("1");keys->setObjectName("rekeyEventPairKeys");keys->setPlaceholderText(QStringLiteral("例：1 または 1,4"));
    auto* time=new QSpinBox;time->setObjectName("rekeyEventPairTime");time->setRange(1,256);time->setValue(2);
    auto* event=new QSpinBox;event->setObjectName("rekeyEventPairEvent");event->setRange(1,256);event->setValue(3);
    auto* begin=new QLineEdit(QStringLiteral("開始"));begin->setObjectName("rekeyEventPairBegin");
    auto* end=new QLineEdit(QStringLiteral("終了"));end->setObjectName("rekeyEventPairEnd");
    for(auto* q:{keys,begin,end}){q->setMaxLength(128);q->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);}
    form->addRow(QStringLiteral("照合キー列（左から1、2…）"),keys);
    form->addRow(QStringLiteral("時刻列"),time);form->addRow(QStringLiteral("イベント列"),event);
    form->addRow(QStringLiteral("開始の値（完全一致）"),begin);form->addRow(QStringLiteral("終了の値（完全一致）"),end);v->addLayout(form);
    AddExportPresets(v,"eventpair",{format,zone,header,time,event});
    auto* status=Hint(QString());status->setObjectName("rekeyEventPairStatus");status->setTextFormat(Qt::PlainText);
    auto* view=new QComboBox;view->setObjectName("rekeyEventPairView");view->addItems({QStringLiteral("照合済みの期間"),QStringLiteral("全レコードの確認表")});v->addWidget(view);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyEventPairOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::EventPairResult>();
    auto show=[=]{const auto& text=view->currentIndex()==0?result->pairs:result->audit;output->setPlainText(QString::fromUtf8(text.data(),text.size()));};
    auto* run=Action(v,QStringLiteral("開始・終了を照合"),[=]{
      rekey_tools::EventPairOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();o.zone=zone->currentIndex();
      o.key_columns=keys->text().toUtf8().toStdString();o.time_column=time->value();o.event_column=event->value();
      o.start_value=begin->text().toUtf8().toStdString();o.end_value=end->text().toUtf8().toStdString();
      *result=rekey_tools::PairEvents(input->toPlainText().toUtf8().toStdString(),o);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!result->error.empty()){
        status->setText(result->error=="rectangle"?QStringLiteral("%1番目のレコードの列数が不一致。").arg(n(result->error_row)):
          result->error=="columns"?QStringLiteral("キー・時刻・イベントは存在する別々の列を指定してください。"):
          result->error=="events"?QStringLiteral("開始・終了の値は別々の空欄でない文字列を指定してください。"):
          QStringLiteral("入力形式・件数・容量を確認してください。"));
      }else{
        QString summary=QStringLiteral("入力 %1行 / %2キー / 照合済み %3組 / 所要時間の合計 %4 ms")
          .arg(n(result->input_rows)).arg(n(result->groups)).arg(n(result->paired)).arg(QString::fromStdString(result->total_ms));
        summary+=QStringLiteral("\n開始未取得 %1行 / 終了未取得 %2行 / キー空欄 %3行 / 時刻不正 %4行 / 保留 %5キー・%6行 / 対象外 %7行")
          .arg(n(result->start_missing)).arg(n(result->end_missing)).arg(n(result->missing_key)).arg(n(result->invalid_time))
          .arg(n(result->held_groups)).arg(n(result->held_rows)).arg(n(result->ignored));
        if(result->formula_like)summary+=QStringLiteral("\nExcelの貼り付け先は文字列形式にしてください。");
        status->setText(summary);
      }show();
    });run->setObjectName("rekeyEventPairRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示内容をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyEventPairCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(input,&QPlainTextEdit::textChanged,this,clear);
    for(auto* edit:{keys,begin,end})connect(edit,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    for(auto* spin:{time,event})connect(spin,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    for(auto* q:{format,zone})connect(q,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("同一キーに時刻不正・同時刻・開始や終了の連続があればそのキーは保留。開始/終了の値は完全一致、その他は対象外。期間の合計は重複時間を含みます。ログ上の組み合わせのみで、成功や停止・障害は判断しません。元データの変更・保存・通信は行いません。")));v->addStretch();
  }

  void BuildTimeBuckets(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("ログや端末台帳の時刻をJSTに揃え、時間帯・日別・月別に記録件数を集計します。部署、端末、イベントなど複数の分類列も指定できます。")));
    auto* format=new QComboBox;format->setObjectName("rekeyBucketFormat");format->addItems({QStringLiteral("タブ区切り"),QStringLiteral("CSV")});v->addWidget(format);
    auto* zone=new QComboBox;zone->setObjectName("rekeyBucketZone");zone->addItems({QStringLiteral("時差指定必須"),QStringLiteral("時差なしはJST"),QStringLiteral("時差なしはUTC")});zone->setCurrentIndex(1);v->addWidget(zone);
    auto* grain=new QComboBox;grain->setObjectName("rekeyBucketGrain");grain->addItems({QStringLiteral("1時間ごと"),QStringLiteral("日別"),QStringLiteral("月別")});v->addWidget(grain);
    auto* header=new QCheckBox(QStringLiteral("先頭レコードは見出し"));header->setObjectName("rekeyBucketHeader");header->setChecked(true);v->addWidget(header);
    auto* input=new QPlainTextEdit;input->setObjectName("rekeyBucketSource");input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    input->setPlaceholderText(QStringLiteral("時刻\t端末\tイベント\n2026-12-25 09:00:00\tPC001\t接続\n2026-12-25 09:30:00\tPC001\t切断"));input->setLineWrapMode(QPlainTextEdit::NoWrap);input->setMinimumHeight(110);v->addWidget(input,1);
    auto* form=new QFormLayout;auto* time=new QSpinBox;time->setObjectName("rekeyBucketTime");time->setRange(1,256);time->setValue(1);
    auto* groups=new QLineEdit;groups->setObjectName("rekeyBucketGroups");groups->setPlaceholderText(QStringLiteral("空欄＝全体、例：2,3"));groups->setMaxLength(128);groups->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    form->addRow(QStringLiteral("時刻列（左から1、2…）"),time);form->addRow(QStringLiteral("分類列（任意）"),groups);v->addLayout(form);
    auto* view=new QComboBox;view->setObjectName("rekeyBucketView");view->addItems({QStringLiteral("期間別集計"),QStringLiteral("全レコードの確認表")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyBucketStatus");
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyBucketOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::TimeBucketResult>();
    auto show=[=]{const auto& t=view->currentIndex()==0?result->counts:result->audit;output->setPlainText(QString::fromUtf8(t.data(),t.size()));};
    auto* run=Action(v,QStringLiteral("時系列の件数を集計"),[=]{
      rekey_tools::TimeBucketOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();o.zone=zone->currentIndex();o.granularity=grain->currentIndex();o.time_column=time->value();o.group_columns=groups->text().toUtf8().toStdString();
      *result=rekey_tools::CountTimeBuckets(input->toPlainText().toUtf8().toStdString(),o);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!result->error.empty())status->setText(result->error=="rectangle"?QStringLiteral("%1番目のレコードの列数が不一致。").arg(n(result->error_row)):result->error=="columns"?QStringLiteral("時刻列・分類列に異なる実在列を指定してください。"):QStringLiteral("入力形式・件数・容量を確認してください。"));
      else {QString msg=QStringLiteral("入力 %1行 / 集計済み %2行 / 期間・分類 %3組\n時刻不正 %4行 / 分類空欄 %5行").arg(n(result->input_rows)).arg(n(result->valid_rows)).arg(n(result->buckets)).arg(n(result->invalid_time)).arg(n(result->missing_group));if(result->formula_like)msg+=QStringLiteral("\nExcelの貼り付け先は文字列形式にしてください。");status->setText(msg);}show();
    });run->setObjectName("rekeyBucketRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示内容をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyBucketCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};connect(input,&QPlainTextEdit::textChanged,this,clear);connect(groups,&QLineEdit::textChanged,this,[=](const QString&){clear();});connect(time,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    for(auto* q:{format,zone,grain})connect(q,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("入力された記録の件数のみを集計します。同じ時刻・内容の行も個別の記録として数えます。未記録の時間帯は0件と断定せず出力しません。稼働率や障害の有無は判断しません。元データの変更・保存・通信なし。")));v->addStretch();
  }

  void BuildScheduleAudit(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("バックアップや点検などの予定一覧と実績一覧を、指定した時間幅と同一キーで照合します。予定がない・記録がない・候補が重複する場合を分けて確認できます。")));
    struct Side {QPlainTextEdit* text; QComboBox* format;QComboBox* zone;QLineEdit* keys;QSpinBox* time;};
    auto* cols=new QHBoxLayout;
    auto make=[&](const QString& title,const QString& prefix){
      auto* box=new QVBoxLayout;box->addWidget(new QLabel(title));
      auto* text=new QPlainTextEdit;text->setObjectName(prefix+"Text");text->setAccessibleName(title);
      text->setPlaceholderText(QStringLiteral("ジョブID\t時刻\n001\t2026-12-25 22:00:00"));
      text->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);text->setMinimumHeight(110);text->setLineWrapMode(QPlainTextEdit::NoWrap);box->addWidget(text,1);
      auto* format=new QComboBox;format->setObjectName(prefix+"Format");format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});box->addWidget(format);
      auto* zone=new QComboBox;zone->setObjectName(prefix+"Zone");zone->addItems({QStringLiteral("時差指定必須"),QStringLiteral("時差なしはJST"),QStringLiteral("時差なしはUTC")});zone->setCurrentIndex(1);box->addWidget(zone);
      auto* form=new QFormLayout;auto* keys=new QLineEdit("1");keys->setObjectName(prefix+"Keys");keys->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);keys->setPlaceholderText(QStringLiteral("例：1,3 / 空＝全体"));
      auto* time=new QSpinBox;time->setObjectName(prefix+"Time");time->setRange(1,256);time->setValue(2);
      form->addRow(QStringLiteral("一致キー列"),keys);form->addRow(QStringLiteral("時刻列"),time);box->addLayout(form);cols->addLayout(box,1);
      return Side{text,format,zone,keys,time};
    };
    const auto a=make(QStringLiteral("A：予定表"),"rekeyScheduleA"),b=make(QStringLiteral("B：実績表"),"rekeyScheduleB");v->addLayout(cols,1);
    auto* header=new QCheckBox(QStringLiteral("両表の先頭は見出し（実績0件はBに見出しのみ）"));header->setObjectName("rekeyScheduleHeader");header->setChecked(true);v->addWidget(header);
    auto* form=new QFormLayout;auto* early=new QSpinBox;early->setObjectName("rekeyScheduleEarly");early->setRange(0,1440);early->setValue(5);
    auto* late=new QSpinBox;late->setObjectName("rekeyScheduleLate");late->setRange(0,1440);late->setValue(30);
    form->addRow(QStringLiteral("予定より前の許容分"),early);form->addRow(QStringLiteral("予定より後の許容分"),late);
    auto* cutoff=new QLineEdit;cutoff->setObjectName("rekeyScheduleCutoff");cutoff->setPlaceholderText(QStringLiteral("空欄＝全期間 / 例：2026-12-25 22:00:00+09:00"));
    cutoff->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    cutoff->setToolTip(QStringLiteral("この時刻までに期限・許容時間を過ぎた予定だけを未照合として確認します。時差省略時はAの設定。自動で現在時刻を入力しません。"));
    form->addRow(QStringLiteral("監査基準時刻（任意）"),cutoff);v->addLayout(form);
    AddExportPresets(v,"schedule",{a.format,a.zone,a.time,b.format,b.zone,b.time,header,early,late});
    auto* generator=new QCheckBox(QStringLiteral("定期間隔の予定表を作成"));generator->setObjectName("rekeyScheduleGridToggle");v->addWidget(generator);
    auto* grid_box=new QWidget;grid_box->setObjectName("rekeyScheduleGridBox");grid_box->hide();auto* grid_form=new QFormLayout(grid_box);
    auto field=[&](const char* id,const QString& title,const QString& example){auto* q=new QLineEdit;q->setObjectName(id);q->setPlaceholderText(example);q->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);grid_form->addRow(title,q);return q;};
    auto* start=field("rekeyScheduleGridStart",QStringLiteral("開始時刻"),QStringLiteral("2026-12-24 00:00:00"));
    auto* end=field("rekeyScheduleGridEnd",QStringLiteral("終了上限時刻"),QStringLiteral("2026-12-24 23:00:00"));
    auto* job=field("rekeyScheduleGridJob",QStringLiteral("ジョブID"),QStringLiteral("Snapshot"));
    auto* interval=new QSpinBox;interval->setObjectName("rekeyScheduleGridMinutes");interval->setRange(1,527040);interval->setValue(60);grid_form->addRow(QStringLiteral("間隔（分）"),interval);
    auto* multi=new QCheckBox(QStringLiteral("複数ジョブ・期間を表で指定"));multi->setObjectName("rekeyScheduleGridMulti");grid_form->addRow(multi);
    auto* multi_rules=new QPlainTextEdit;multi_rules->setObjectName("rekeyScheduleGridRules");multi_rules->setMinimumHeight(100);multi_rules->setLineWrapMode(QPlainTextEdit::NoWrap);multi_rules->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    multi_rules->setPlaceholderText(QStringLiteral("ジョブID\t開始時刻\t終了上限時刻\t間隔（分）\t曜日（JST）\t除外日（JST）\n001\t2026-12-24 00:00:00\t2026-12-31 23:00:00\t60\t月,火,水,木,金\t2026-12-30\n002\t2026-12-24 22:00:00\t2026-12-31 22:00:00\t1440\t日\t"));
    multi_rules->setToolTip(QStringLiteral("旧4列TSVも利用可能。曜日は毎日または月,火,水,木,金,土,日から選択。除外日はYYYY-MM-DDのカンマ区切り。いずれも日本時間。祝日は自動除外しません。"));
    grid_form->addRow(multi_rules);multi_rules->hide();
    connect(multi,&QCheckBox::toggled,this,[=](bool checked){multi_rules->setVisible(checked);for(auto* q:{start,end,job})q->setEnabled(!checked);interval->setEnabled(!checked);});
    auto* generate=new QPushButton(QStringLiteral("予定表を生成（コピー用）"));generate->setObjectName("rekeyScheduleGridRun");grid_form->addRow(generate);
    auto* direct=new QPushButton(QStringLiteral("生成予定と実績Bを直接照合"));direct->setObjectName("rekeyScheduleGridAudit");grid_form->addRow(direct);v->addWidget(grid_box);
    connect(generator,&QCheckBox::toggled,grid_box,&QWidget::setVisible);
    auto* view=new QComboBox;view->setObjectName("rekeyScheduleView");view->addItems({QStringLiteral("予定表の照合結果"),QStringLiteral("実績表の照合結果"),QStringLiteral("生成した予定表"),QStringLiteral("要確認一覧（時刻差・未照合・保留）"),QStringLiteral("ジョブ・キー別の集計"),QStringLiteral("実績記録の欠落区間"),QStringLiteral("ジョブ別の最新実績・次回予定")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyScheduleStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyScheduleOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::ScheduleAuditResult>();
    auto generated=std::make_shared<rekey_tools::ScheduleGridResult>();
    auto generate_plan=[=]{return multi->isChecked()?rekey_tools::GenerateScheduleGridBatch(multi_rules->toPlainText().toUtf8().toStdString(),a.zone->currentIndex()):rekey_tools::GenerateScheduleGrid(start->text().toUtf8().toStdString(),end->text().toUtf8().toStdString(),interval->value(),a.zone->currentIndex(),job->text().toUtf8().toStdString());};
    auto show=[=]{const auto& t=view->currentIndex()==0?result->plan:view->currentIndex()==1?result->actual:view->currentIndex()==2?generated->text:view->currentIndex()==3?result->review:view->currentIndex()==4?result->summary:view->currentIndex()==5?result->gaps:result->checkpoints;output->setPlainText(QString::fromUtf8(t.data(),t.size()));};
    connect(generate,&QPushButton::clicked,this,[=]{
      *result={};*generated=generate_plan();
      view->setCurrentIndex(2);show();
      if(!generated->error.empty()){status->setText(QStringLiteral("開始・終了・間隔・ジョブID・曜日・除外日・同一予定の重複を確認（%1 / ルール %2行）").arg(QString::fromStdString(generated->error)).arg(qulonglong(generated->error_rule)));return;}
      QString msg=QStringLiteral("予定 %1件（%2ルール）を生成。時差は予定表Aの設定、出力はJST明記。実績ではありません。必要ならコピーしてAへ貼り付けてください。").arg(qulonglong(generated->rows)).arg(qulonglong(generated->rules));
      if(!generated->end_on_grid)msg+=QStringLiteral("\n終了上限は間隔の途中です。上限を超える予定は生成していません。");
      if(generated->formula_like)msg+=QStringLiteral("\nExcelの貼り付け先は文字列形式にしてください。");status->setText(msg);
    });
    connect(direct,&QPushButton::clicked,this,[=]{
      *result={};*generated=generate_plan();
      if(!generated->error.empty()){view->setCurrentIndex(2);show();status->setText(QStringLiteral("予定生成を停止：開始・終了・間隔・ジョブID・曜日・除外日・重複を確認（%1 / ルール %2行）").arg(QString::fromStdString(generated->error)).arg(qulonglong(generated->error_rule)));return;}
      rekey_tools::ScheduleAuditOptions o;
      o.csv_b=b.format->currentIndex()==1;o.header=header->isChecked();o.zone_b=b.zone->currentIndex();o.keys_b=b.keys->text().toUtf8().toStdString();o.time_b=b.time->value();o.early_minutes=early->value();o.late_minutes=late->value();o.cutoff=cutoff->text().toUtf8().toStdString();o.cutoff_zone=a.zone->currentIndex();
      *result=rekey_tools::AuditGeneratedSchedule(*generated,b.text->toPlainText().toUtf8().toStdString(),o);
      view->setCurrentIndex(0);show();const auto& r=*result;
      if(!r.error.empty()){status->setText(QStringLiteral("予定表は生成済み。実績Bの列・形式・上限を確認（%1）").arg(QString::fromStdString(r.error)));return;}
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      QString msg=QStringLiteral("生成予定 %1件 / 実績B %2件 / 一意照合 %3件（早い %4 / 一致 %5 / 遅い %6）\n実績記録なし %7 / 予定なし %8 / 保留 A %9・B %10 / 実績時刻不正 %11・キー空欄 %12\n入力資料内の照合です。実際の取得成功・復元可否は別途確認してください。")
        .arg(n(r.plan_rows)).arg(n(r.actual_rows)).arg(n(r.matched)).arg(n(r.early)).arg(n(r.on_time)).arg(n(r.late)).arg(n(r.plan_unmatched)).arg(n(r.actual_unmatched)).arg(n(r.plan_held)).arg(n(r.actual_held)).arg(n(r.actual_invalid)).arg(n(r.actual_blank));
      if(!generated->end_on_grid)msg+=QStringLiteral("\n終了上限は間隔の途中です。上限を超える予定は生成していません。");
      if(!o.cutoff.empty())msg+=QStringLiteral("\n監査基準時刻：未到来 %1 / 許容時間内 %2 / 基準時刻後の実績 %3").arg(n(r.plan_not_due)).arg(n(r.plan_in_grace)).arg(n(r.actual_after_cutoff));
      msg+=QStringLiteral("\n要確認一覧：%1件（許容範囲内の時刻差も含む）").arg(n(r.review_rows));
      if(r.review_limit)msg+=QStringLiteral(" / 一覧の出力上限超過。予定・実績別の結果を利用してください。");
      msg+=QStringLiteral("\nキー別集計：%1組").arg(n(r.summary_rows));
      if(r.summary_limit)msg+=QStringLiteral(" / 集計の出力上限超過。個別結果は保持。");
      msg+=QStringLiteral("\n記録欠落の連続区間：%1組（%2予定行）。重複時刻等は個別結果を確認。停止時間・障害判定ではありません。").arg(n(r.gap_rows)).arg(n(r.gap_plans));
      if(r.gap_limit)msg+=QStringLiteral(" / 区間の出力上限超過。個別結果は保持。");
      msg+=QStringLiteral("\n最新実績・次回予定：%1組（記録の確認用）").arg(n(r.checkpoint_rows));
      if(r.checkpoint_limit)msg+=QStringLiteral(" / 出力上限超過。個別結果は保持。");
      if(r.formula_like||generated->formula_like)msg+=QStringLiteral("\nExcelの貼り付け先は文字列形式にしてください。");
      status->setText(msg);
    });
    auto* run=Action(v,QStringLiteral("予定と実績を照合する"),[=]{
      rekey_tools::ScheduleAuditOptions o;o.csv_a=a.format->currentIndex()==1;o.csv_b=b.format->currentIndex()==1;o.header=header->isChecked();o.zone_a=a.zone->currentIndex();o.zone_b=b.zone->currentIndex();o.keys_a=a.keys->text().toUtf8().toStdString();o.keys_b=b.keys->text().toUtf8().toStdString();o.time_a=a.time->value();o.time_b=b.time->value();o.early_minutes=early->value();o.late_minutes=late->value();o.cutoff=cutoff->text().toUtf8().toStdString();o.cutoff_zone=a.zone->currentIndex();
      *generated={};if(view->currentIndex()==2)view->setCurrentIndex(0);
      *result=rekey_tools::AuditSchedule(a.text->toPlainText().toUtf8().toStdString(),b.text->toPlainText().toUtf8().toStdString(),o);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};const auto& r=*result;
      if(!r.error.empty())status->setText(QStringLiteral("表の形式・列番号・入力上限を確認してください。問題レコード：%1").arg(n(r.error_row)));
      else{
        QString msg=QStringLiteral("予定 %1行 / 実績 %2行 / 一意照合 %3件（早い %4 / 一致 %5 / 遅い %6）\n実績なし %7 / 予定なし %8 / 保留 A %9・B %10\n時刻不正 A %11・B %12 / キー空欄 A %13・B %14")
          .arg(n(r.plan_rows)).arg(n(r.actual_rows)).arg(n(r.matched)).arg(n(r.early)).arg(n(r.on_time)).arg(n(r.late)).arg(n(r.plan_unmatched)).arg(n(r.actual_unmatched)).arg(n(r.plan_held)).arg(n(r.actual_held)).arg(n(r.plan_invalid)).arg(n(r.actual_invalid)).arg(n(r.plan_blank)).arg(n(r.actual_blank));
        if(!o.cutoff.empty())msg+=QStringLiteral("\n監査基準時刻：未到来 %1 / 許容時間内 %2 / 基準時刻後の実績 %3").arg(n(r.plan_not_due)).arg(n(r.plan_in_grace)).arg(n(r.actual_after_cutoff));
      msg+=QStringLiteral("\n要確認一覧：%1件（許容範囲内の時刻差も含む）").arg(n(r.review_rows));
        if(r.review_limit)msg+=QStringLiteral(" / 一覧の出力上限超過。予定・実績別の結果を利用してください。");
      msg+=QStringLiteral("\nキー別集計：%1組").arg(n(r.summary_rows));
      if(r.summary_limit)msg+=QStringLiteral(" / 集計の出力上限超過。個別結果は保持。");
      msg+=QStringLiteral("\n記録欠落の連続区間：%1組（%2予定行）。重複時刻等は個別結果を確認。停止時間・障害判定ではありません。").arg(n(r.gap_rows)).arg(n(r.gap_plans));
      if(r.gap_limit)msg+=QStringLiteral(" / 区間の出力上限超過。個別結果は保持。");
      msg+=QStringLiteral("\n最新実績・次回予定：%1組（記録の確認用）").arg(n(r.checkpoint_rows));
      if(r.checkpoint_limit)msg+=QStringLiteral(" / 出力上限超過。個別結果は保持。");
        if(r.formula_like)msg+=QStringLiteral("\nExcelの貼り付け先は文字列形式にしてください。");status->setText(msg);
      }show();
    });run->setObjectName("rekeyScheduleRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示内容をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyScheduleCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};*generated={};output->clear();status->clear();};
    for(auto* q:{start,end,job,cutoff})connect(q,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(interval,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    connect(multi,&QCheckBox::toggled,this,[=](bool){clear();});connect(multi_rules,&QPlainTextEdit::textChanged,this,clear);
    for(auto side:{a,b}){connect(side.text,&QPlainTextEdit::textChanged,this,clear);connect(side.keys,&QLineEdit::textChanged,this,[=](const QString&){clear();});for(auto* q:{side.format,side.zone})connect(q,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});connect(side.time,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});}
    for(auto* q:{early,late})connect(q,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("指定した時間幅の内側で両方が一意に対応する場合だけ照合します。時刻不正の同一キー・候補重複は保留。予定なし／実績なしは入力資料内の判定で、実行失敗や成功は断定しません。元の行と時刻は保持。保存・通信・設定変更なし。")));v->addStretch();
  }

  void BuildRelationDiff(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("ADグループ所属、共有フォルダのACL、担当者と設備など、1つの主体に複数の値がある一覧を2時点で比較します。指定した列の組み合わせだけを、重複を残して照合します。")));
    struct Side {QPlainTextEdit* text;QComboBox* format;QLineEdit* group;QLineEdit* member;};
    auto* sides=new QHBoxLayout;
    auto build=[&](QString title,QString prefix){
      auto* box=new QVBoxLayout;box->addWidget(new QLabel(title));
      auto* format=new QComboBox;format->setObjectName(prefix+"Format");format->addItems({QStringLiteral("TSV（タブ区切り）"),QStringLiteral("CSV")});box->addWidget(format);
      auto* source=new QPlainTextEdit;source->setObjectName(prefix+"Source");
      source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(112);
      source->setPlaceholderText(QStringLiteral("グループ\tユーザー\n情シス\t001\n情シス\t002"));box->addWidget(source,1);
      auto* form=new QFormLayout;auto* group=new QLineEdit("1");group->setObjectName(prefix+"Group");
      auto* member=new QLineEdit("2");member->setObjectName(prefix+"Member");
      group->setPlaceholderText(QStringLiteral("例：1"));member->setPlaceholderText(QStringLiteral("例：2,3"));
      for(auto* q:{group,member}){q->setMaxLength(128);q->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);}
      form->addRow(QStringLiteral("主体の列"),group);form->addRow(QStringLiteral("関連値の列"),member);box->addLayout(form);
      sides->addLayout(box,1);return Side{source,format,group,member};
    };
    const auto a=build(QStringLiteral("A：変更前・基準"),QStringLiteral("rekeyRelationA"));
    const auto b=build(QStringLiteral("B：変更後・比較"),QStringLiteral("rekeyRelationB"));
    v->addLayout(sides);
    auto* header=new QCheckBox(QStringLiteral("両表の先頭レコードは見出し"));header->setObjectName("rekeyRelationHeader");header->setChecked(true);v->addWidget(header);
    auto* view=new QComboBox;view->setObjectName("rekeyRelationView");
    view->addItems({QStringLiteral("相違・重複・空欄のみ"),QStringLiteral("すべての組み合わせ"),QStringLiteral("主体別の件数集計")});v->addWidget(view);
    auto* status=Hint(QString());status->setTextFormat(Qt::PlainText);status->setObjectName("rekeyRelationStatus");
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyRelationOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(132);
    auto result=std::make_shared<rekey_tools::RelationDiffResult>();
    auto show=[=]{const auto& text=view->currentIndex()==0?result->differences:view->currentIndex()==1?result->all:result->summary;output->setPlainText(QString::fromUtf8(text.data(),text.size()));};
    auto* run=Action(v,QStringLiteral("所属・権限の差分を確認"),[=]{
      rekey_tools::RelationDiffOptions o;o.csv_a=a.format->currentIndex()==1;o.csv_b=b.format->currentIndex()==1;o.header=header->isChecked();
      o.group_a=a.group->text().toUtf8().toStdString();o.group_b=b.group->text().toUtf8().toStdString();
      o.member_a=a.member->text().toUtf8().toStdString();o.member_b=b.member->text().toUtf8().toStdString();
      *result=rekey_tools::CompareRelations(a.text->toPlainText().toUtf8().toStdString(),b.text->toPlainText().toUtf8().toStdString(),o);
      auto n=[](size_t i){return static_cast<qulonglong>(i);};
      if(!result->error.empty()){
        status->setText(result->error.ends_with(":rectangle")?QStringLiteral("%1表の%2番目のレコードで列数が不一致。").arg(QString::fromStdString(result->error.substr(0,1))).arg(n(result->error_row)):
          result->error=="columns"?QStringLiteral("A/Bの主体列数と関連値列数をそれぞれ揃え、重ならない実在列を指定してください。"):
          QStringLiteral("入力形式・件数・容量を確認してください。空の表は見出しのみ入力できます。"));
      }else{
        QString summary=QStringLiteral("A %1行 / B %2行 / %3主体 / %4種類の関係\n共通 %5 / Aのみ %6 / Bのみ %7 / 重複関係 %8")
          .arg(n(result->a_rows)).arg(n(result->b_rows)).arg(n(result->groups)).arg(n(result->relations))
          .arg(n(result->shared)).arg(n(result->a_only)).arg(n(result->b_only)).arg(n(result->duplicate_relations));
        summary+=QStringLiteral("\n余分な重複行 A %1 / B %2、空欄行 A %3 / B %4（主体不明 A %5 / B %6）")
          .arg(n(result->duplicate_a)).arg(n(result->duplicate_b)).arg(n(result->blank_a)).arg(n(result->blank_b)).arg(n(result->ungrouped_a)).arg(n(result->ungrouped_b));
        if(result->formula_like)summary+=QStringLiteral("\nExcelの貼り付け先は文字列形式にしてください。");
        status->setText(summary);
      }show();
    });run->setObjectName("rekeyRelationRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示内容をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyRelationCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};status->clear();output->clear();};
    for(auto side:{a,b}){
      connect(side.text,&QPlainTextEdit::textChanged,this,clear);
      for(auto* q:{side.group,side.member})connect(q,&QLineEdit::textChanged,this,[=](const QString&){clear();});
      connect(side.format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    }
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("例えばACL一覧は主体に共有パス、関連値にユーザーID・権限・許可/拒否・継承区分・適用先を明示。実際のSMBアクセスは別途確認。A/Bの列順は指定で合わせられます。先頭0・大文字小文字・空白を維持して完全一致で照合します。同一主体に複数の関係があっても正常に扱い、完全重複と空欄は元レコード番号付きで表示。Aのみ/Bのみは貼り付けた2表の差で、実際の付与・削除・有効権限とは断定しません。AD・NAS等への接続、権限変更、入力保存、通信は行いません。")));v->addStretch();
  }

  void BuildEventXml(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("Windowsイベントビューアーなどから取得したXML（Event 1件、または Events 内の複数Event）を貼り付け、イベント一覧・詳細項目・種類別件数・端末ごとの件数・ActivityID関連記録・名前付きDataの抽出に整形します。")));
    auto* input=new QPlainTextEdit;input->setObjectName("rekeyEventXmlSource");
    input->setAccessibleName(QStringLiteral("WindowsイベントXML"));
    input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    input->setLineWrapMode(QPlainTextEdit::NoWrap);input->setMinimumHeight(124);
    input->setPlaceholderText(QStringLiteral("<Events><Event><System><Provider Name=\"Example\"/><EventID>100</EventID><TimeCreated SystemTime=\"2026-12-25T12:00:00.1234567Z\"/></System><EventData><Data Name=\"Status\">OK</Data></EventData></Event></Events>"));v->addWidget(input,1);
    auto* view=new QComboBox;view->setObjectName("rekeyEventXmlView");view->setAccessibleName(QStringLiteral("イベントXML出力種類"));
    view->addItems({QStringLiteral("イベント一覧"),QStringLiteral("詳細（属性・項目値）"),QStringLiteral("Provider / ID / Level / Channel別集計"),QStringLiteral("端末・イベント別集計"),QStringLiteral("ActivityID / RelatedActivityID 関連記録"),QStringLiteral("名前付きデータ（記録元付き）")});v->addWidget(view);
    auto* name_filter=new QComboBox;name_filter->setObjectName("rekeyEventXmlNameFilter");name_filter->setAccessibleName(QStringLiteral("Data Nameの完全一致で抽出"));
    name_filter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    name_filter->setMinimumContentsLength(15);name_filter->addItem(QStringLiteral("すべてのData Name"),QString());
    name_filter->hide();v->addWidget(name_filter);
    auto* status=Hint(QString());status->setTextFormat(Qt::PlainText);status->setObjectName("rekeyEventXmlStatus");
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyEventXmlOutput");output->setAccessibleName(QStringLiteral("イベントXMLの変換結果"));
    output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(132);
    auto result=std::make_shared<tools_panel::EventXmlReport>();
    auto value=[=]()->QString{
      switch(view->currentIndex()){case 0:return result->events_tsv;case 1:return result->fields_tsv;
        case 2:return result->groups_tsv;case 3:return result->hosts_tsv;case 4:return result->activities_tsv;case 5:return tools_panel::NamedEventDataTsv(*result,name_filter->currentData().toString());default:return {};}
    };
    auto show=[=]{name_filter->setVisible(view->currentIndex()==5);output->setPlainText(value());};
    auto reset_names=[=]{
      const QSignalBlocker guard(name_filter);
      name_filter->clear();name_filter->addItem(QStringLiteral("すべてのData Name"),QString());
      for(auto it=result->named_lines.cbegin();it!=result->named_lines.cend();++it)
        name_filter->addItem(it.key(),it.key());
      name_filter->setEnabled(!result->named_lines.isEmpty());
    };
    auto* run=Action(v,QStringLiteral("XMLを変換する"),[=]{
      *result=tools_panel::ParseEventXml(input->toPlainText());reset_names();show();
      if(!result->error.isEmpty()){
        const auto e=result->error;status->setText(e=="dtd"||e=="instruction"?QStringLiteral("DTD・外部実体・処理命令を含むXMLには対応しません。"):
          e=="duplicate"?QStringLiteral("同一の標準項目が複数あるため要確認。XML行 %1").arg(result->error_line):
          QStringLiteral("XMLの形式・対応するルート要素または上限を確認してください。XML行 %1").arg(result->error_line));return;
      }
      QString msg=QStringLiteral("イベント %1件 / 詳細項目 %2件 / 種類 %3組\nIDなし %4件 / SystemTimeなし %5件\n端末別 %6組（Computerなし %7件） / 関連ID %8記録（両IDなし %9件）")
        .arg(result->events).arg(result->fields).arg(result->group_count).arg(result->missing_id).arg(result->missing_time)
        .arg(result->host_group_count).arg(result->missing_computer).arg(result->activity_links).arg(result->missing_activity);
      msg+=result->named_output_limited?QStringLiteral("\n名前付きData %1件：出力上限超過のため詳細表示で確認").arg(result->named_data_count):
        QStringLiteral("\n名前付きData %1件（%2種類）").arg(result->named_data_count).arg(result->named_lines.size());
      msg+=QStringLiteral("\nExcelへはID・時刻・値の列を文字列形式として取り込んでください。");
      if(result->formula_like)msg+=QStringLiteral(" 数式に見える値あり。");
      status->setText(msg);
    });run->setObjectName("rekeyEventXmlRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示結果をTSVでコピー"),[this,value]{const auto text=value();if(!text.isEmpty())CopyText(text);});
    copy->setObjectName("rekeyEventXmlCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!value().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    connect(name_filter,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    connect(input,&QPlainTextEdit::textChanged,this,[=]{*result={};reset_names();status->clear();output->clear();copy->setEnabled(false);});
    v->addWidget(Hint(QStringLiteral("記録された時刻・ID・文字を変換せず、重複したDataや名前なしDataも元のイベント番号で保持します。詳細はXML解析後の属性と値であり、元XMLの完全復元用ではありません。端末別集計ではComputerの原文が空欄の記録を別組にします。関連記録は両IDの原文完全一致を同じ列に並べ、記録区分を残します。関連IDの一致は因果関係、同一実行、経過時間を保証しません。名前付きデータは直接のEventData/Dataを記録元Computer・元RecordID・時刻と結び付けます。Computerは記録が発生した端末であり、接続先とは限りません。過去ログに記録された接続先の現状は確認しません。記録の真偽・エラー原因・欠落補完は判定しません。最大256KiB・1000イベント・8000項目。ネットワークアクセス、自動保存、元ログの変更は行いません。")));v->addStretch();
  }

  void BuildPortRanges(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("ポート台帳を貼り付け、TCP・UDPの同じプロトコル内でポート番号の重複範囲を確認。通信先やルールの効果までは判定しません。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyPortRangeSource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(145);source->setPlaceholderText(QStringLiteral("用途\tプロトコル\tポート\nA\tTCP\t8000-8010\nB\tTCP\t8005"));v->addWidget(source,1);
    auto* row=new QHBoxLayout;auto* format=new QComboBox;format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});row->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭は見出し"));header->setChecked(true);row->addWidget(header);
    auto* proto=new QSpinBox;proto->setObjectName("rekeyPortRangeProtocol");proto->setRange(1,256);proto->setValue(2);row->addWidget(new QLabel(QStringLiteral("プロトコル列")));row->addWidget(proto);
    auto* port=new QSpinBox;port->setObjectName("rekeyPortRangePort");port->setRange(1,256);port->setValue(3);row->addWidget(new QLabel(QStringLiteral("ポート列")));row->addWidget(port);v->addLayout(row);
    auto* view=new QComboBox;view->setObjectName("rekeyPortRangeView");view->addItems({QStringLiteral("重複した行の組み合わせ"),QStringLiteral("原表と全行の判定")});v->addWidget(view);
    auto* status=Hint(QString());status->setTextFormat(Qt::PlainText);v->addWidget(status);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyPortRangeOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(140);
    auto result=std::make_shared<rekey_tools::PortRangeResult>();
    auto show=[=]{const auto& t=view->currentIndex()==0?result->pairs:result->audit;output->setPlainText(QString::fromUtf8(t.data(),t.size()));};
    auto* run=Action(v,QStringLiteral("重複範囲を点検"),[=]{
      rekey_tools::PortRangeOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();o.protocol_col=proto->value();o.port_col=port->value();
      *result=rekey_tools::AuditPortRanges(source->toPlainText().toUtf8().toStdString(),o);
      const auto& r=*result;auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!r.error.empty())status->setText(QStringLiteral("点検停止：入力列・形式・上限1024行を確認（%1 / %2行）").arg(QString::fromStdString(r.error)).arg(n(r.error_row)));
      else{QString msg=QStringLiteral("有効 %1 / 要確認 %2 / 重複あり %3行 / %4組\n重複を除く番号数：TCP %5 / UDP %6").arg(n(r.valid)).arg(n(r.invalid)).arg(n(r.overlapping_rows)).arg(n(r.pair_count)).arg(n(r.tcp_ports)).arg(n(r.udp_ports));
       if(r.truncated)msg+=QStringLiteral("\n組み合わせは最初の %1組のみ表示。全行の件数は集計済み。").arg(n(r.shown));if(r.formula_like)msg+=QStringLiteral("\n表計算へ貼る際は文字列形式にしてください。");status->setText(msg);}show();
    });run->setObjectName("rekeyPortRangeRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyPortRangeCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(source,&QPlainTextEdit::textChanged,this,clear);
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    for(auto* q:{proto,port})connect(q,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("1～65535の単一番号または開始-終了。TCP/UDP以外、0、複数範囲を含むセル、サービス名、空欄は要確認。重複だけでファイアウォールの競合・許可・接続可否を断定しません。元表・ネットワーク設定は変更せず、通信・スキャン・自動保存なし。")));
    v->addStretch();
  }

  void BuildNumericAudit(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("容量・所要時間・件数など、同じ単位で並べた基準値と実測値を比較。指定した絶対差以下なら許容範囲内とし、増加・減少の超過を分けます。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyNumericAuditSource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("対象\t基準\t実測\n001\t100.00\t100.25"));source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(145);v->addWidget(source,1);
    auto* row=new QHBoxLayout;auto* format=new QComboBox;format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});row->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭は見出し"));header->setChecked(true);row->addWidget(header);
    auto* expected=new QSpinBox;expected->setObjectName("rekeyNumericAuditExpected");expected->setRange(1,256);expected->setValue(2);
    row->addWidget(new QLabel(QStringLiteral("基準列")));row->addWidget(expected);
    auto* observed=new QSpinBox;observed->setObjectName("rekeyNumericAuditObserved");observed->setRange(1,256);observed->setValue(3);
    row->addWidget(new QLabel(QStringLiteral("実測列")));row->addWidget(observed);v->addLayout(row);
    auto* form=new QFormLayout;auto* tolerance=new QLineEdit("0");tolerance->setObjectName("rekeyNumericAuditTolerance");tolerance->setMaxLength(128);form->addRow(QStringLiteral("絶対許容差（同じ単位）"),tolerance);v->addLayout(form);
    auto* view=new QComboBox;view->setObjectName("rekeyNumericAuditView");view->addItems({QStringLiteral("超過・要確認のみ"),QStringLiteral("全行と判定")});v->addWidget(view);
    auto* status=Hint(QString());status->setTextFormat(Qt::PlainText);v->addWidget(status);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyNumericAuditOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(145);
    auto result=std::make_shared<rekey_tools::NumericAuditResult>();
    auto show=[=]{const auto& t=view->currentIndex()==0?result->exceptions:result->full;output->setPlainText(QString::fromUtf8(t.data(),t.size()));};
    auto* run=Action(v,QStringLiteral("数値差を点検"),[=]{
      rekey_tools::NumericAuditOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();o.expected_col=expected->value();o.observed_col=observed->value();o.tolerance=tolerance->text().toUtf8().toStdString();
      *result=rekey_tools::AuditNumericDifference(source->toPlainText().toUtf8().toStdString(),o);
      const auto& r=*result;auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!r.error.empty())status->setText(QStringLiteral("点検停止：列・許容差・表形式を確認（%1 / %2行）").arg(QString::fromStdString(r.error)).arg(n(r.error_row)));
      else{QString msg=QStringLiteral("全 %1 / 一致 %2 / 許容内 %3 / 増加超過 %4 / 減少超過 %5\n空欄 %6 / 数値不正 %7").arg(n(r.rows)).arg(n(r.equal)).arg(n(r.within)).arg(n(r.above)).arg(n(r.below)).arg(n(r.missing)).arg(n(r.invalid));if(r.formula_like)msg+=QStringLiteral("\n表計算へ貼る際は文字列形式にしてください。");status->setText(msg);}show();
    });run->setObjectName("rekeyNumericAuditRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyNumericAuditCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(source,&QPlainTextEdit::textChanged,this,clear);connect(tolerance,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    for(auto* q:{expected,observed})connect(q,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("小数点以下6桁まで（末尾0は除く）、符号付き10進数のみ。単位、カンマ、指数表記は自動解釈しません。元の行・値を保持。空欄や不正は合格扱いにしません。入力資料内の数値差であり、実機の異常を断定しません。通信・自動保存なし。")));
    v->addStretch();
  }

  void BuildTextDiff(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("変更前・変更後の設定文、連絡文、ログなどを貼り付け、行順を考慮した差分を確認します。追加と削除を原文・行番号つきで表示します。")));
    auto* input=new QHBoxLayout;
    auto make=[&](const QString& name,const QString& title){
      auto* box=new QVBoxLayout;box->addWidget(new QLabel(title));auto* edit=new QPlainTextEdit;
      edit->setObjectName(name);edit->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      edit->setLineWrapMode(QPlainTextEdit::NoWrap);edit->setMinimumHeight(140);box->addWidget(edit,1);input->addLayout(box,1);return edit;
    };
    auto* a=make("rekeyTextDiffA",QStringLiteral("A：変更前"));
    auto* b=make("rekeyTextDiffB",QStringLiteral("B：変更後"));v->addLayout(input,1);
    auto* trim=new QCheckBox(QStringLiteral("行の前後の半角空白・タブを照合時のみ無視"));trim->setObjectName("rekeyTextDiffTrim");v->addWidget(trim);
    auto* width=new QCheckBox(QStringLiteral("全角ASCIIと半角ASCIIの違いを照合時のみ無視"));width->setObjectName("rekeyTextDiffAsciiWidth");v->addWidget(width);
    auto* spaces=new QCheckBox(QStringLiteral("全角空白・改行しない空白を半角空白と照合"));spaces->setObjectName("rekeyTextDiffSpaceWidth");v->addWidget(spaces);
    auto* zero=new QCheckBox(QStringLiteral("ゼロ幅空白・BOMの違いを照合時のみ無視"));zero->setObjectName("rekeyTextDiffZeroWidth");v->addWidget(zero);
    auto raw=[](QPlainTextEdit* edit){auto t=edit->document()->toRawText();t.replace(QChar::ParagraphSeparator,QChar('\n'));return t;};
    auto options=[=]{rekey_tools::TextDiffOptions o;o.ignore_edge_space=trim->isChecked();o.ignore_ascii_width=width->isChecked();o.ignore_space_width=spaces->isChecked();o.ignore_zero_width=zero->isChecked();return o;};
    auto* view=new QComboBox;view->setObjectName("rekeyTextDiffView");view->addItems({QStringLiteral("差分のみ"),QStringLiteral("すべての行を並べる"),QStringLiteral("行内の変化範囲"),QStringLiteral("変更ブロック（選択用）"),QStringLiteral("選択反映後の本文")});v->addWidget(view);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyTextDiffOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(155);
    auto* status=Hint(QString());status->setTextFormat(Qt::PlainText);
    auto result=std::make_shared<rekey_tools::TextDiffResult>();
    auto selected=std::make_shared<rekey_tools::TextDiffSelectionResult>();
    auto compared=std::make_shared<bool>(false);
    auto ready=std::make_shared<bool>(false);
    auto* selection_row=new QHBoxLayout;
    auto* selection=new QLineEdit;selection->setObjectName("rekeyTextDiffSelection");
    selection->setAccessibleName(QStringLiteral("反映する変更番号"));
    selection->setPlaceholderText(QStringLiteral("変更番号 例：1,3-5 / 全て / なし"));
    selection->setMaxLength(8192);selection->setEnabled(false);
    selection_row->addWidget(selection,1);
    auto* apply=new QPushButton(QStringLiteral("選んだ変更を反映"));
    apply->setObjectName("rekeyTextDiffApply");apply->setEnabled(false);apply->setAutoDefault(false);
    selection_row->addWidget(apply);v->addLayout(selection_row);
    auto show=[=]{
      const auto& t=view->currentIndex()==0?result->changes:
          view->currentIndex()==1?result->full:
          view->currentIndex()==2?result->changed_spans:
          view->currentIndex()==3?result->block_list:selected->text;
      output->setPlainText(QString::fromUtf8(t.data(),t.size()));
    };
    auto* run=Action(v,QStringLiteral("差分を比較する"),[=]{
      *result=rekey_tools::ComparePastedText(raw(a).toUtf8().toStdString(),raw(b).toUtf8().toStdString(),options());
      *selected={};*ready=false;
      {const QSignalBlocker block(selection);selection->clear();}
      *compared=result->error.empty()&&!result->block_over_limit;
      selection->setEnabled(*compared);apply->setEnabled(*compared);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};const auto& r=*result;
      if(!r.error.empty())status->setText(QStringLiteral("比較できません。制御文字または入力・出力上限を確認してください（各2048行）。"));
      else{QString msg=QStringLiteral("A %1行 / B %2行 / 一致 %3 / 前後空白差 %4 / 文字表記差 %5 / 削除 %6 / 追加 %7").arg(n(r.a_rows)).arg(n(r.b_rows)).arg(n(r.equal)).arg(n(r.space_only)).arg(n(r.unicode_only)).arg(n(r.removed)).arg(n(r.added));msg+=QStringLiteral("\n1対1の範囲 %1行 / 対応付けなし %2行").arg(n(r.span_pairs)).arg(n(r.span_unpaired));if(r.span_over_limit)msg+=QStringLiteral("\n行内の変化範囲は容量上限を超えたため表示不可。他の表示は使用できます。");if(r.span_invalid)msg+=QStringLiteral("\n文字位置を判定できない行があります。");if(r.formula_like||r.span_formula_like)msg+=QStringLiteral("\n表計算へ貼る場合は文字列として取り込んでください。");msg+=QStringLiteral("\n変更ブロック %1件（番号を指定した変更だけを反映可能）").arg(n(r.blocks.size()));if(r.block_over_limit)msg+=QStringLiteral("\nブロック一覧は容量上限のため反映不可。");status->setText(msg);}if(view->currentIndex()==4)view->setCurrentIndex(3);show();
    });run->setObjectName("rekeyTextDiffRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示内容をコピー（表・本文）"),[this,output,raw]{if(!raw(output).isEmpty())CopyText(raw(output));});copy->setObjectName("rekeyTextDiffCopy");copy->setEnabled(false);
    auto refresh_copy=[=]{copy->setEnabled(!output->toPlainText().isEmpty()&&(view->currentIndex()!=4||*ready));};
    connect(output,&QPlainTextEdit::textChanged,copy,refresh_copy);
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();refresh_copy();});
    connect(apply,&QPushButton::clicked,this,[=]{
      if(!*compared)return;
      *selected=rekey_tools::SelectTextDiff(raw(a).toUtf8().toStdString(),raw(b).toUtf8().toStdString(),selection->text().toUtf8().toStdString(),options());
      *ready=selected->error.empty();
      view->setCurrentIndex(4);show();refresh_copy();
      if(!*ready)status->setText(QStringLiteral("変更番号を確認してください（1,3-5 / 全て / なし）。原文は変更していません。"));
      else status->setText(QStringLiteral("選択反映 %1件 / Aを保持 %2件 / 結果 %3文字。原文A・Bはそのままです。")
          .arg(static_cast<qulonglong>(selected->selected)).arg(static_cast<qulonglong>(selected->kept)).arg(output->toPlainText().size()));
    });
    connect(selection,&QLineEdit::textChanged,this,[=](const QString&){
      *selected={};*ready=false;if(view->currentIndex()==4){show();status->setText(QStringLiteral("選択反映を再実行してください。"));}
      refresh_copy();
    });
    auto clear=[=]{
      *result={};*selected={};*compared=false;*ready=false;
      {const QSignalBlocker block(selection);selection->clear();}
      selection->setEnabled(false);apply->setEnabled(false);output->clear();status->clear();refresh_copy();
    };
    for(auto* e:{a,b})connect(e,&QPlainTextEdit::textChanged,this,clear);
    for(auto* box:{trim,width,spaces,zero})connect(box,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("照合オプションは行の対応付けだけに使用し、元の表記を「文字表記差」として残します。結合文字・異体字・方向制御は無視しません。貼り付け後の本文を比較するため、改行コードの種類自体は比較しません。最終行の改行有無・元の空欄・重複行は保持。複数の最短差分がある場合はA側の削除を先に表示します。行内の変化範囲は1対1の変更行だけ、共通の先頭・末尾を除いた範囲を表示します。複数行の変更は対応付けません。位置はUnicode文字（コードポイント）を1から数えます。範囲内に未変更の文字を含むことがあります。選択反映は「変更ブロック」の番号単位（連続する複数行の変更は一括）でBの行を採用し、指定外はAを保持します。空欄は保持・「全て」は全変更を反映します。元のA・B、ファイルは書き換えません。通信・自動保存なし。")));
    v->addStretch();
  }

  void BuildColumnMask(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("端末台帳・名簿などの共有用コピーを作成。指定した列の値だけを伏字・列内の連番・列ごとの削除にできます。選択しない列には元の値が残ります。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyColumnMaskSource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("端末名\t利用者\t状態\nPC-001\t利用者A\t確認済"));source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(120);v->addWidget(source,1);
    auto* form=new QFormLayout;
    auto* columns=new QLineEdit;columns->setObjectName("rekeyColumnMaskColumns");columns->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);columns->setPlaceholderText(QStringLiteral("例：1,2（左からの列番号）"));columns->setMaxLength(1024);form->addRow(QStringLiteral("処理する列"),columns);
    auto* mode=new QComboBox;mode->setObjectName("rekeyColumnMaskMode");mode->addItems({QStringLiteral("値をすべて伏字"),QStringLiteral("列内の同じ値を同じ連番に"),QStringLiteral("指定列そのものを削除")});form->addRow(QStringLiteral("処理方法"),mode);
    auto* format=new QComboBox;format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});form->addRow(QStringLiteral("入力形式"),format);
    auto* header=new QCheckBox(QStringLiteral("先頭は見出し（伏字・連番では残す）"));header->setChecked(true);form->addRow(header);v->addLayout(form);
    auto* status=Hint(QString());status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyColumnMaskOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto* run=Action(v,QStringLiteral("共有用の表を作る"),[=]{
      rekey_tools::ColumnMaskOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();o.mode=static_cast<rekey_tools::ColumnMaskMode>(mode->currentIndex());o.columns=columns->text().toUtf8().toStdString();
      auto r=rekey_tools::MaskTableColumns(source->toPlainText().toUtf8().toStdString(),o);auto n=[](size_t x){return static_cast<qulonglong>(x);};
      output->setPlainText(QString::fromUtf8(r.text.data(),r.text.size()));
      if(!r.error.empty())status->setText(QStringLiteral("処理できません。列番号・表形式・予約文字列を確認（%1 / %2行）").arg(QString::fromStdString(r.error)).arg(n(r.error_row)));
      else{
        QString msg=QStringLiteral("%1データ行 / 指定 %2列 / 処理した値 %3件 / 空欄 %4件 / 出力 %5列").arg(n(r.rows)).arg(n(r.selected)).arg(n(r.changed)).arg(n(r.blank)).arg(n(r.columns));
        if(o.mode==rekey_tools::ColumnMaskMode::kPseudonym)msg+=QStringLiteral(" / 列別の異なる値 %1件").arg(n(r.unique));
        if(r.formula_like)msg+=QStringLiteral("\nExcelへ貼る際は文字列形式にしてください。");
        status->setText(msg);
      }
    });run->setObjectName("rekeyColumnMaskRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("確認済みの表をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyColumnMaskCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{output->clear();status->clear();};
    connect(source,&QPlainTextEdit::textChanged,this,clear);connect(columns,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    for(auto* q:{format,mode})connect(q,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("連番は一回の処理・列ごとに割り当て、対応表は出力・保存しません。元の行順と空欄は保持。見出し・備考・未選択列の個人情報や、連番の頻度からの再識別には注意が必要です。完全匿名化ではありません。元表の書き換え・通信・自動コピーなし。")));
    v->addStretch();
  }

  void BuildCadence(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("スナップショット・バックアップなど、1つの対象の定期記録を点検。開始・終了の予定時刻と間隔を指定すると、該当記録なし・単一記録・複数記録を区別します。")));
    auto* form=new QFormLayout;
    auto* start=new QLineEdit;start->setObjectName("rekeyCadenceStart");start->setPlaceholderText("2026-12-25 00:00:00");
    auto* end=new QLineEdit;end->setObjectName("rekeyCadenceEnd");end->setPlaceholderText("2026-12-25 23:00:00");
    form->addRow(QStringLiteral("最初の予定時刻"),start);form->addRow(QStringLiteral("最後の予定時刻"),end);
    auto* step=new QSpinBox;step->setRange(1,10080);step->setValue(60);form->addRow(QStringLiteral("予定間隔（分）"),step);
    auto* tolerance=new QSpinBox;tolerance->setRange(0,5039);tolerance->setValue(5);form->addRow(QStringLiteral("前後の許容幅（分）"),tolerance);
    auto* zone=new QComboBox;zone->addItems({QStringLiteral("時差指定必須"),QStringLiteral("時差なしはJST"),QStringLiteral("時差なしはUTC")});zone->setCurrentIndex(1);form->addRow(QStringLiteral("時差の扱い"),zone);v->addLayout(form);
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyCadenceSource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("時刻\t備考\n2026-12-25 00:00:12\t記録1"));source->setMinimumHeight(110);source->setLineWrapMode(QPlainTextEdit::NoWrap);v->addWidget(source,1);
    auto* row=new QHBoxLayout;auto* format=new QComboBox;format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});row->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭は見出し"));header->setChecked(true);row->addWidget(header);
    auto* col=new QSpinBox;col->setRange(1,252);col->setValue(1);row->addWidget(new QLabel(QStringLiteral("時刻列")));row->addWidget(col);v->addLayout(row);
    auto* event_form=new QFormLayout;
    auto* event_col=new QSpinBox;event_col->setObjectName("rekeyCadenceEventColumn");event_col->setRange(0,252);event_col->setSpecialValueText(QStringLiteral("全種類"));
    event_form->addRow(QStringLiteral("記録種類の列（任意）"),event_col);
    auto* event_value=new QLineEdit;event_value->setObjectName("rekeyCadenceEventValue");event_value->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);event_value->setMaxLength(256);event_value->setEnabled(false);event_value->setPlaceholderText(QStringLiteral("例：開始 または 作成済み（完全一致）"));event_form->addRow(QStringLiteral("照合対象の種類"),event_value);v->addLayout(event_form);
    auto* view=new QComboBox;view->setObjectName("rekeyCadenceView");view->addItems({QStringLiteral("予定枠の一覧"),QStringLiteral("元記録と判定")});v->addWidget(view);
    auto* status=Hint(QString());status->setTextFormat(Qt::PlainText);v->addWidget(status);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyCadenceOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::CadenceResult>();
    auto show=[=]{const auto& t=view->currentIndex()==0?result->schedule_rows:result->audit;output->setPlainText(QString::fromUtf8(t.data(),t.size()));};
    auto* run=Action(v,QStringLiteral("予定枠と記録を点検"),[=]{
      rekey_tools::CadenceOptions o;o.start=start->text().toUtf8().toStdString();o.end=end->text().toUtf8().toStdString();o.zone=zone->currentIndex();o.minutes=step->value();o.tolerance=tolerance->value();o.csv=format->currentIndex()==1;o.header=header->isChecked();o.time_column=col->value();o.event_column=event_col->value();if(o.event_column)o.event_value=event_value->text().toUtf8().toStdString();
      *result=rekey_tools::AuditCadence(source->toPlainText().toUtf8().toStdString(),o);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};const auto& r=*result;
      if(!r.error.empty())status->setText(r.error=="event"?QStringLiteral("記録種類の列は時刻列と異なる実在列、値は空欄以外を指定してください。"):
        QStringLiteral("点検を停止：期間・間隔・許容幅・列を確認（%1 / %2行）").arg(QString::fromStdString(r.error)).arg(n(r.error_row)));
      else{QString msg=QStringLiteral("予定 %1枠 / 単一 %2 / 記録なし %3 / 複数 %4\n最長連続欠落 %5枠 / 予定枠外 %6件 / 時刻不正 %7件").arg(n(r.expected)).arg(n(r.single)).arg(n(r.missing)).arg(n(r.multiple)).arg(n(r.longest_missing)).arg(n(r.outside)).arg(n(r.invalid));if(o.event_column)msg+=QStringLiteral("\n原記録 %1件 / 指定種類 %2件 / 対象外 %3件（原記録と判定に保持）").arg(n(r.observed)).arg(n(r.included)).arg(n(r.excluded));msg+=QStringLiteral("\n単一記録は正常完了を示しません。");if(r.formula_like)msg+=QStringLiteral("\n表計算へ貼る際は文字列形式にしてください。");status->setText(msg);}
      show();
    });run->setObjectName("rekeyCadenceRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示内容をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyCadenceCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    for(auto* t:{start,end})connect(t,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(source,&QPlainTextEdit::textChanged,this,clear);
    for(auto* q:{format,zone})connect(q,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    for(auto* q:{step,tolerance,col})connect(q,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    connect(event_col,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int i){event_value->setEnabled(i>0);clear();});
    connect(event_value,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    v->addWidget(Hint(QStringLiteral("予定最終時刻は間隔に合わせ、許容幅は間隔の半分未満。1対象ずつ確認してください。記録が0件なら見出しだけ入力。連続欠落は記録上の未取得であり、復元可能性や処理失敗を示すものではありません。単一記録は正常完了を示しません。開始・完了・スキップ・エラーが混在するログは確認したい種類を完全一致で選び、元記録と判定の結果欄も確認してください。開始予定に完了時刻を照合しないでください。通信・設定変更・自動保存なし。")));v->addStretch();
  }

  void BuildUpdateMatrix(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("対象端末×対象KBの記録を一括点検。WSUS・端末台帳などからコピーした観測記録だけを参照します。未記録は未適用ではありません。")));
    auto make_input=[=](const char* name,const QString& label,const QString& example,int height){
      v->addWidget(Hint(label));auto* t=new QPlainTextEdit;t->setObjectName(name);
      t->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      t->setPlaceholderText(example);t->setMinimumHeight(height);t->setLineWrapMode(QPlainTextEdit::NoWrap);v->addWidget(t,1);return t;
    };
    auto* devices=make_input("rekeyUpdateDevices",QStringLiteral("対象端末（1行1端末・見出しなし）"),QStringLiteral("PC001\nPC002"),60);
    auto* kbs=make_input("rekeyUpdateKBs",QStringLiteral("対象KB（1行1番号・見出しなし）"),QStringLiteral("KB1234567\nKB2345678"),60);
    auto* source=make_input("rekeyUpdateSource",QStringLiteral("取得済みの記録（CSV/TSV）"),QStringLiteral("端末\tKB\t状態\nPC001\tKB1234567\tInstalled"),100);
    auto* format=new QComboBox;format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("記録の先頭は見出し"));header->setChecked(true);v->addWidget(header);
    auto* form=new QFormLayout;
    auto field=[=](const QString& label,int n){auto* box=new QSpinBox;box->setRange(1,254);box->setValue(n);form->addRow(label,box);return box;};
    auto* device=field(QStringLiteral("端末ID列"),1);auto* kb=field(QStringLiteral("KB列"),2);auto* state=field(QStringLiteral("状態列"),3);v->addLayout(form);
    device->setObjectName("rekeyUpdateDeviceColumn");kb->setObjectName("rekeyUpdateKBColumn");state->setObjectName("rekeyUpdateStateColumn");
    format->setObjectName("rekeyUpdateFormat");header->setObjectName("rekeyUpdateHeader");
    AddExportPresets(v,"updates",{format,header,device,kb,state});
    auto* state_form=new QFormLayout;
    auto state_values=[=](const QString& title,const char* name,const QString& hint){
      auto* entry=new QPlainTextEdit;entry->setObjectName(name);entry->setPlaceholderText(hint);
      entry->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);entry->setMaximumHeight(64);entry->setMinimumHeight(40);
      state_form->addRow(title,entry);return entry;
    };
    auto* complete=state_values(QStringLiteral("完了扱いの状態名（任意・1行1値）"),"rekeyUpdateComplete",QStringLiteral("例：実際の状態名 Installed"));
    auto* action_values=state_values(QStringLiteral("要対応扱いの状態名（任意・1行1値）"),"rekeyUpdateAction",QStringLiteral("例：実際の状態名 Failed"));
    v->addLayout(state_form);
    auto* view=new QComboBox;view->setObjectName("rekeyUpdateView");view->addItems({QStringLiteral("端末×KB一覧"),QStringLiteral("KB別の記録件数"),QStringLiteral("元の記録と対象判定"),QStringLiteral("端末別の状態点検"),QStringLiteral("確認対象の一覧")});v->addWidget(view);
    auto* status=Hint(QString());status->setTextFormat(Qt::PlainText);v->addWidget(status);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyUpdateOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::UpdateMatrixResult>();
    auto show=[=]{output->clear();if(!result->error.empty())return;const auto& data=view->currentIndex()==0?result->matrix:(view->currentIndex()==1?result->summary:(view->currentIndex()==2?result->observations:(view->currentIndex()==3?result->device_summary:result->review)));output->setPlainText(QString::fromUtf8(data.data(),data.size()));};
    auto* run=Action(v,QStringLiteral("記録を点検"),[=]{
      rekey_tools::UpdateMatrixOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();o.device=device->value();o.kb=kb->value();o.status=state->value();
      o.complete_values=complete->toPlainText().toUtf8().toStdString();
      o.action_values=action_values->toPlainText().toUtf8().toStdString();
      *result=rekey_tools::CheckUpdateMatrix(devices->toPlainText().toUtf8().toStdString(),kbs->toPlainText().toUtf8().toStdString(),source->toPlainText().toUtf8().toStdString(),o);
      const auto& t=*result;auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!t.error.empty())status->setText(QStringLiteral("点検を停止：対象・列・形式を確認（%1 / %2行）").arg(QString::fromStdString(t.error)).arg(n(t.error_row)));
      else{QString msg=QStringLiteral("対象 %1件 / 記録なし %2 / 単一状態あり %3 / 状態空欄 %4 / 複数同一 %5 / 複数異なる %6\n対象外の元記録 %7 / 識別子不明・不正 %8").arg(n(t.pairs)).arg(n(t.missing)).arg(n(t.single)).arg(n(t.blank)).arg(n(t.repeated)).arg(n(t.conflict)).arg(n(t.outside)).arg(n(t.invalid));msg+=QStringLiteral("\n確認対象 %1件（単一の指定完了状態は除く）").arg(n(t.review_pairs));if(t.review_over_limit)msg+=QStringLiteral("\n確認対象一覧は容量上限を超えたため表示不可。他の表示は利用可能です。");if(t.formula_like)msg+=QStringLiteral("\n表計算に貼る際は文字列形式を選択してください。");status->setText(msg);}
      show();
    });run->setObjectName("rekeyUpdateRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示内容をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyUpdateCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    for(auto* t:{devices,kbs,source,complete,action_values})connect(t,&QPlainTextEdit::textChanged,this,clear);
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    for(auto* col:{device,kb,state})connect(col,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("端末IDは大文字小文字・先頭ゼロを含め完全一致。KBの英字のみ大小を統一。重複状態・空欄・対象外を残し、実際の適用成功や失敗は推定しません。 状態名を指定した場合のみ端末別に単一観測を分類します。複数記録や未分類は確認対象で、実機の適用保証ではありません。旧KBの記録がないだけでは未適用と判断できません。最新基準を満たすかは対象OSビルドと適用範囲を別途確認してください。確認対象一覧には元レコード番号（見出しを含む論理レコード番号）を表示します。端末・WSUSへの通信や設定変更・自動保存なし。")));v->addStretch();
  }

  void BuildRowExplode(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("1セルに複数の値がある台帳（端末IDと所属、更新番号、担当など）を1項目1行に展開。元の物理列・入力順・先頭ゼロ・空欄を保持します。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyRowExplodeSource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("端末ID\t所属\n001\tA,B,A\n002\tC,,D"));source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(110);v->addWidget(source,1);
    auto* format=new QComboBox;format->setObjectName("rekeyRowExplodeFormat");format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭レコードは見出し"));header->setChecked(true);v->addWidget(header);
    auto* form=new QFormLayout;auto* col=new QSpinBox;col->setObjectName("rekeyRowExplodeColumn");col->setRange(1,252);col->setValue(2);form->addRow(QStringLiteral("展開する列番号"),col);
    auto* sep=new QComboBox;sep->setObjectName("rekeyRowExplodeSeparator");sep->addItems({QStringLiteral("カンマ ,"),QStringLiteral("セミコロン ;"),QStringLiteral("読点 、"),QStringLiteral("改行 (CRLF/LF/CR)"),QStringLiteral("任意の文字列")});form->addRow(QStringLiteral("セル内区切り"),sep);
    auto* custom=new QLineEdit;custom->setObjectName("rekeyRowExplodeCustom");custom->setEnabled(false);form->addRow(QStringLiteral("任意区切り"),custom);v->addLayout(form);
    auto* trim=new QCheckBox(QStringLiteral("展開値の前後の半角空白・タブだけ除去"));v->addWidget(trim);
    auto* view=new QComboBox;view->setObjectName("rekeyRowExplodeView");view->addItems({QStringLiteral("展開一覧"),QStringLiteral("値別の件数")});v->addWidget(view);
    auto* status=Hint(QString());status->setTextFormat(Qt::PlainText);v->addWidget(status);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyRowExplodeOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::RowExplodeResult>();
    auto show=[=]{output->clear();if(!result->error.empty())return;const auto& data=view->currentIndex()==0?result->table:result->summary;output->setPlainText(QString::fromUtf8(data.data(),data.size()));};
    auto* run=Action(v,QStringLiteral("複数値を行へ展開"),[=]{
      rekey_tools::RowExplodeOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();o.column=col->value();o.trim=trim->isChecked();o.newlines=sep->currentIndex()==3;
      if(sep->currentIndex()==4)o.delimiter=custom->text().toUtf8().toStdString();else if(sep->currentIndex()<3)o.delimiter=std::array<std::string,3>{",",";","、"}[sep->currentIndex()];
      *result=rekey_tools::ExplodeRows(source->toPlainText().toUtf8().toStdString(),o);const auto& t=*result;auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!t.error.empty())status->setText(QStringLiteral("展開を停止：形式・列・区切り・上限を確認（%1 / %2行）").arg(QString::fromStdString(t.error)).arg(n(t.error_row)));
      else {QString msg=QStringLiteral("原表 %1行 → 展開 %2行 / 空欄項目 %3 / 値の種別 %4").arg(n(t.input_rows)).arg(n(t.output_rows)).arg(n(t.blank_items)).arg(n(t.unique_values));if(t.formula_like)msg+=QStringLiteral("\n表計算の貼り付け先を文字列形式にしてください。");status->setText(msg);}
      show();
    });run->setObjectName("rekeyRowExplodeRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示内容をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyRowExplodeCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};connect(source,&QPlainTextEdit::textChanged,this,clear);connect(custom,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});connect(sep,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int i){custom->setEnabled(i==4);clear();});connect(col,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    for(auto* opt:{trim,header})connect(opt,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("区切り文字は文字どおりに扱い、セル内の引用符を別のCSVとして解釈しません。空欄・重複もそれぞれ保持。値別件数の「原表行数」は同じ行内の重複を1回と数えます。元表は変更・保存・通信しません。")));v->addStretch();
  }

  // Only format/heading/column widgets are passed here. No source or output
  // editor is reachable by this code. Existing draft/apply/reject applies.
  void AddExportPresets(QVBoxLayout* v,const QString& tool,
                        std::initializer_list<QWidget*> widgets){
    const std::vector<QWidget*> controls(widgets);
    const QString prefix="rekeyExportPreset_"+tool+"_";
    v->addWidget(Hint(QStringLiteral("表示形式・列番号等の設定プリセット（数値・選択肢のみ。原文・結果・文字列設定は保存しません）")));
    auto* selector=new QComboBox;selector->setObjectName(prefix+"List");
    auto* name=new QLineEdit;name->setObjectName(prefix+"Name");name->setMaxLength(40);
    name->setPlaceholderText(QStringLiteral("例：週次出力形式（機密情報は入力不要）"));
    name->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    auto* load=new QPushButton(QStringLiteral("読込"));load->setObjectName(prefix+"Load");
    auto* remove=new QPushButton(QStringLiteral("削除"));remove->setObjectName(prefix+"Remove");
    auto* save=new QPushButton(QStringLiteral("登録 / 選択中を更新"));save->setObjectName(prefix+"Save");
    auto* status=Hint(QString());status->setObjectName(prefix+"Status");status->setTextFormat(Qt::PlainText);
    auto* row=new QHBoxLayout;row->addWidget(selector,1);row->addWidget(load);row->addWidget(remove);v->addLayout(row);
    row=new QHBoxLayout;row->addWidget(name,1);row->addWidget(save);v->addLayout(row);v->addWidget(status);
    const auto refresh=[=,this](const QString& selection){
      const QSignalBlocker block(selector);selector->clear();selector->addItem(QStringLiteral("保存した列設定を選択"),QString());
      for(qsizetype i=0;i<draft_.export_presets.size();++i){
        const auto item=draft_.export_presets.at(i).toObject();
        if(item.value("tool").toString()==tool)selector->addItem(item.value("name").toString(),item.value("name").toString());
      }
      selector->setCurrentIndex(selection.isEmpty()?0:qMax(0,selector->findData(selection,Qt::UserRole,Qt::MatchExactly)));
      load->setEnabled(selector->currentIndex()>0);remove->setEnabled(selector->currentIndex()>0);
    };
    refresh({});
    const auto lookup=[=,this]()->int{
      const QString name=selector->currentData().toString();
      if(name.isEmpty())return -1;
      for(qsizetype i=0;i<draft_.export_presets.size();++i){
        const auto item=draft_.export_presets.at(i).toObject();
        if(item.value("tool").toString()==tool&&item.value("name").toString()==name)return static_cast<int>(i);
      }
      return -1;
    };
    for(auto* button:{load,remove,save})button->setAutoDefault(false);
    connect(selector,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int i){load->setEnabled(i>0);remove->setEnabled(i>0);status->clear();});
    connect(load,&QPushButton::clicked,this,[=,this]{
      const int index=lookup();
      if(index<0||index>=draft_.export_presets.size())return;
      const auto item=draft_.export_presets.at(index).toObject();
      const auto values=item.value("values").toArray();
      if(item.value("tool").toString()!=tool||!ValidExportValues(tool,values)||values.size()!=static_cast<qsizetype>(controls.size()))return;
      for(qsizetype i=0;i<values.size();++i){
        const int value=values.at(i).toInt();
        if(auto* c=qobject_cast<QComboBox*>(controls[i]))c->setCurrentIndex(value);
        else if(auto* c=qobject_cast<QCheckBox*>(controls[i]))c->setChecked(value!=0);
        else if(auto* c=qobject_cast<QSpinBox*>(controls[i]))c->setValue(value);
      }
      name->setText(item.value("name").toString());
      status->setText(QStringLiteral("列設定を読み込みました。貼り付けた原文はそのままです。必要に応じて再計算してください。"));
    });
    connect(save,&QPushButton::clicked,this,[=,this]{
      QJsonArray values;
      for(auto* widget:controls){
        if(auto* c=qobject_cast<QComboBox*>(widget))values.append(c->currentIndex());
        else if(auto* c=qobject_cast<QCheckBox*>(widget))values.append(c->isChecked()?1:0);
        else if(auto* c=qobject_cast<QSpinBox*>(widget))values.append(c->value());
        else return;
      }
      const QString title=name->text();
      auto next=draft_.export_presets;int existing=-1;
      for(qsizetype i=0;i<next.size();++i){
        const auto item=next.at(i).toObject();
        if(item.value("tool").toString()==tool&&item.value("name").toString()==title){existing=static_cast<int>(i);break;}
      }
      if(existing>=0&&lookup()!=existing){
        status->setText(QStringLiteral("同名があります。更新する設定を明示選択してください。"));return;
      }
      const QJsonObject item{{"tool",tool},{"name",title},{"values",values}};
      if(existing>=0)next.replace(existing,item);else next.append(item);
      const auto checked=tools_panel::CanonicalExportPresets(next);
      if(checked!=next){status->setText(QStringLiteral("名称・列番号の重複・組み合わせ・各機能8件の上限を確認してください。"));return;}
      draft_.export_presets=checked;refresh(title);
      status->setText(QStringLiteral("変更案に登録しました。設定に戻って適用してください。原文や結果は保存しません。"));
    });
    connect(remove,&QPushButton::clicked,this,[=,this]{
      const int i=lookup();
      if(i<0||i>=draft_.export_presets.size()||draft_.export_presets.at(i).toObject().value("tool").toString()!=tool)return;
      draft_.export_presets.removeAt(i);refresh({});name->clear();
      status->setText(QStringLiteral("変更案から削除しました。設定変更を破棄すれば元に戻ります。"));
    });
  }

  void BuildInspectionSample(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("端末台帳や復元確認用のファイル一覧から、分類ごとに指定件数を抽出します。識別子と抽出番号が同じなら元表の並べ順を変えても対象は同じです。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyInspectionSource");
    source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("ID\t部署\t対象\n0001\t営業\tPC01\n0002\t技術\tPC02"));
    source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(110);v->addWidget(source,1);
    auto* format=new QComboBox;format->setObjectName("rekeyInspectionFormat");format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭は見出し"));header->setObjectName("rekeyInspectionHeader");header->setChecked(true);v->addWidget(header);
    auto* form=new QFormLayout;
    auto field=[=](const char* name,const QString& title,int min,int max,int initial){auto* x=new QSpinBox;x->setObjectName(name);x->setRange(min,max);x->setValue(initial);form->addRow(title,x);return x;};
    auto* key=field("rekeyInspectionKey",QStringLiteral("一意な識別子列"),1,254,1);
    auto* group=field("rekeyInspectionGroup",QStringLiteral("分類列（0＝全体）"),0,254,2);
    auto* limit=field("rekeyInspectionCount",QStringLiteral("分類ごとの抽出件数"),1,1000,3);
    auto* seed=field("rekeyInspectionSeed",QStringLiteral("抽出番号（再現用）"),0,1000000000,1);
    v->addLayout(form);
    auto* status=Hint(QString());status->setObjectName("rekeyInspectionStatus");status->setTextFormat(Qt::PlainText);
    auto* view=new QComboBox;view->setObjectName("rekeyInspectionView");view->addItems({QStringLiteral("抽出した元レコード"),QStringLiteral("分類別の件数・不足"),QStringLiteral("除外元レコード")});v->addWidget(view);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyInspectionOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::InspectionSampleResult>();
    auto show=[=]{const auto& text=view->currentIndex()==0?result->selected:view->currentIndex()==1?result->coverage:result->excluded;output->setPlainText(QString::fromUtf8(text.data(),text.size()));};
    auto* run=Action(v,QStringLiteral("検証対象を抽出"),[=]{
      rekey_tools::InspectionSampleOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();o.key=key->value();o.group=group->value();o.per_group=limit->value();o.seed=static_cast<uint32_t>(seed->value());
      *result=rekey_tools::SampleInspectionRows(source->toPlainText().toUtf8().toStdString(),o);show();
      auto n=[](size_t v){return static_cast<qulonglong>(v);};
      if(!result->error.empty()){status->setText(QStringLiteral("入力形式・列番号・件数を確認してください（%1 / %2行）").arg(QString::fromStdString(result->error)).arg(n(result->error_row)));return;}
      QString text=QStringLiteral("入力 %1件 / 抽出可能 %2件 / 抽出 %3件 / 分類 %4 / 不足 %5件\n識別子空欄 %6 / 識別子重複の全行 %7 / 分類空欄 %8").arg(n(result->rows)).arg(n(result->eligible)).arg(n(result->picked)).arg(n(result->groups)).arg(n(result->shortfall)).arg(n(result->blank_key)).arg(n(result->duplicates)).arg(n(result->blank_group));
      if(result->formula_like)text+=QStringLiteral("\n表計算には文字列形式で貼り付けてください。");status->setText(text);
    });run->setObjectName("rekeyInspectionRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の表をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyInspectionCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(source,&QPlainTextEdit::textChanged,this,clear);
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    for(auto* x:{key,group,limit,seed})connect(x,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    v->addWidget(Hint(QStringLiteral("識別子は先頭ゼロ・大小を区別して完全一致。重複識別子は分類をまたいでも全行除外し、除外表で確認できます。指定件数に足りない分類は不足数を表示。抽出番号を固定した再現用の順序であり、代表性や復元成功・適用成功を保証するものではありません。端末や共有へのアクセス・元表変更・入力の自動保存は行いません。")));v->addStretch();
  }

  void BuildInspectionAudit(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("抽出済みの検証予定表と実施記録を照合。識別子列を指定し、実施記録は「成功」「失敗」「未実施」の完全一致だけを集計します。記録なし・重複・その他の結果は成功や失敗と区別します。")));
    auto* form=new QFormLayout;
    auto input=[&](const char* name,const QString& label,const QString& sample){
      v->addWidget(Hint(label));auto* e=new QPlainTextEdit;e->setObjectName(name);e->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      e->setLineWrapMode(QPlainTextEdit::NoWrap);e->setMinimumHeight(96);e->setPlaceholderText(sample);v->addWidget(e,1);return e;};
    auto* a=input("rekeyInspectAuditPlan",QStringLiteral("検証予定（抽出した元レコードも使用可）"),QStringLiteral("ID\t部署\n0001\t営業\n0002\t技術"));
    auto* b=input("rekeyInspectAuditEvidence",QStringLiteral("実施記録（結果・備考など）"),QStringLiteral("ID\t結果\t備考\n0001\t成功\t確認済み"));
    auto format=[&](const char* name,const QString& label){auto* x=new QComboBox;x->setObjectName(name);x->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});form->addRow(label,x);return x;};
    auto* af=format("rekeyInspectAuditPlanFormat",QStringLiteral("予定形式"));auto* bf=format("rekeyInspectAuditEvidenceFormat",QStringLiteral("記録形式"));
    auto header=[&](const char* name,const QString& label){auto* x=new QCheckBox(label);x->setObjectName(name);x->setChecked(true);form->addRow(x);return x;};
    auto* ah=header("rekeyInspectAuditPlanHeader",QStringLiteral("予定先頭は見出し"));auto* bh=header("rekeyInspectAuditEvidenceHeader",QStringLiteral("記録先頭は見出し"));
    auto field=[&](const char* name,const QString& label,int lo,int hi,int initial){auto* x=new QSpinBox;x->setObjectName(name);x->setRange(lo,hi);x->setValue(initial);form->addRow(label,x);return x;};
    auto* ak=field("rekeyInspectAuditPlanKey",QStringLiteral("予定の識別子列"),1,252,1);
    auto* ag=field("rekeyInspectAuditGroup",QStringLiteral("予定の分類列（0＝全体）"),0,252,2);
    auto* bk=field("rekeyInspectAuditEvidenceKey",QStringLiteral("記録の識別子列"),1,254,1);
    auto* bo=field("rekeyInspectAuditOutcome",QStringLiteral("記録の結果列"),1,254,2);v->addLayout(form);
    auto* status=Hint(QString());status->setObjectName("rekeyInspectAuditStatus");status->setTextFormat(Qt::PlainText);
    auto* view=new QComboBox;view->setObjectName("rekeyInspectAuditView");view->addItems({QStringLiteral("予定ごとの判定"),QStringLiteral("分類別の集計"),QStringLiteral("全記録の対応状態")});v->addWidget(view);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyInspectAuditOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::InspectionAuditResult>();
    auto show=[=]{const auto& t=view->currentIndex()==0?result->detail:view->currentIndex()==1?result->coverage:result->evidence;output->setPlainText(QString::fromUtf8(t.data(),t.size()));};
    auto* run=Action(v,QStringLiteral("検証結果を照合"),[=]{
      rekey_tools::InspectionAuditOptions o;o.csv_plan=af->currentIndex()==1;o.csv_evidence=bf->currentIndex()==1;o.header_plan=ah->isChecked();o.header_evidence=bh->isChecked();
      o.plan_key=ak->value();o.group=ag->value();o.evidence_key=bk->value();o.outcome=bo->value();
      *result=rekey_tools::AuditInspectionResults(a->toPlainText().toUtf8().toStdString(),b->toPlainText().toUtf8().toStdString(),o);show();
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!result->error.empty()){status->setText(QStringLiteral("照合停止：形式・列番号・表の幅を確認（%1 / 元行 %2）").arg(QString::fromStdString(result->error)).arg(n(result->error_row)));return;}
      const auto& c=result->counts;
      QString t=QStringLiteral("予定 %1行 / 成功 %2 / 失敗 %3 / 未実施 %4 / 結果要確認 %5 / 記録なし %6 / 記録重複 %7 / 予定要確認 %8").arg(n(result->planned)).arg(n(c[0])).arg(n(c[1])).arg(n(c[2])).arg(n(c[3])).arg(n(c[4])).arg(n(c[5])).arg(n(c[6]));
      t+=QStringLiteral("\n記録 %1行 / 予定外 %2 / 識別子空欄 %3 / 重複・対応要確認 %4").arg(n(result->evidence_rows)).arg(n(result->unexpected)).arg(n(result->blank_evidence)).arg(n(result->ambiguous_evidence));
      if(result->formula_like)t+=QStringLiteral("\n表計算には文字列形式で貼り付けてください。");status->setText(t);
    });run->setObjectName("rekeyInspectAuditRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の表をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyInspectAuditCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    for(auto* x:{a,b})connect(x,&QPlainTextEdit::textChanged,this,clear);
    for(auto* x:{af,bf})connect(x,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    for(auto* x:{ah,bh})connect(x,&QCheckBox::toggled,this,[=](bool){clear();});
    for(auto* x:{ak,ag,bk,bo})connect(x,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    v->addWidget(Hint(QStringLiteral("IDは大小・先頭ゼロを保持します。予定表の重複は全行要確認、実施記録の重複は勝手に新旧を選びません。元の行・結果・備考は各表に保持。記録の照合であり実際の機器や復元の成否を確認する機能ではありません。入力・結果の保存、通信なし。")));v->addStretch();
  }

  void BuildDocumentReflow(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("PDFやメールからコピーした文章の途中改行を整えます。日本語は空白なし、英語は必要に応じて空白1つで結合。段落・文末・見出し・箇条書き・表・URLなどは候補から外します。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyReflowSource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);source->setMinimumHeight(140);v->addWidget(source,1);
    auto* form=new QFormLayout;
    auto* mode=new QComboBox;mode->setObjectName("rekeyReflowMode");mode->addItems({QStringLiteral("和文の候補を結合（空白なし）"),QStringLiteral("英文の候補を結合（空白1つ）"),QStringLiteral("指定行のみ（空白なし）"),QStringLiteral("指定行のみ（空白1つ）")});form->addRow(QStringLiteral("整形方法"),mode);
    auto* min_line=new QSpinBox;min_line->setObjectName("rekeyReflowMin");min_line->setRange(1,200);min_line->setValue(18);form->addRow(QStringLiteral("自動候補の元行の最低文字数"),min_line);
    auto* boundaries=new QLineEdit;boundaries->setObjectName("rekeyReflowBoundaries");boundaries->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);boundaries->setMaxLength(8192);boundaries->setPlaceholderText(QStringLiteral("2,5-7 （その行の直後の改行）"));form->addRow(QStringLiteral("指定行（半角番号・範囲）"),boundaries);boundaries->setEnabled(false);v->addLayout(form);
    auto* status=Hint(QString());status->setObjectName("rekeyReflowStatus");status->setTextFormat(Qt::PlainText);
    auto* view=new QComboBox;view->setObjectName("rekeyReflowView");view->addItems({QStringLiteral("整形後の文章"),QStringLiteral("改行ごとの結合・保持理由")});v->addWidget(view);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyReflowOutput");output->setReadOnly(true);output->setMinimumHeight(140);
    auto result=std::make_shared<rekey_tools::DocumentReflowResult>();
    auto show=[=]{const auto& t=view->currentIndex()==0?result->text:result->audit;output->setPlainText(QString::fromUtf8(t.data(),t.size()));output->setLineWrapMode(view->currentIndex()==0?QPlainTextEdit::WidgetWidth:QPlainTextEdit::NoWrap);};
    auto* run=Action(v,QStringLiteral("整形候補を表示"),[=]{
      rekey_tools::DocumentReflowOptions o;o.mode=mode->currentIndex();o.min_line=min_line->value();o.boundaries=boundaries->text().toUtf8().toStdString();
      *result=rekey_tools::ReflowDocument(source->toPlainText().toUtf8().toStdString(),o);show();
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!result->error.empty()){status->setText(QStringLiteral("整形停止：%1（元行 %2）").arg(QString::fromStdString(result->error)).arg(n(result->error_row)));return;}
      status->setText(QStringLiteral("元 %1行 / 結合 %2箇所 / 保持 %3箇所 / 挿入空白 %4個").arg(n(result->rows)).arg(n(result->joined)).arg(n(result->held)).arg(n(result->spaces_inserted)));
    });run->setObjectName("rekeyReflowRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の結果をコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyReflowCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(source,&QPlainTextEdit::textChanged,this,clear);connect(boundaries,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(min_line,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    connect(mode,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int m){min_line->setEnabled(m<2);boundaries->setEnabled(m>=2);clear();});
    v->addWidget(Hint(QStringLiteral("改行以外の元文字は削除・置換しません。ハイフンや文の内容を推測して直す機能ではありません。コピー後の改行コードはLFになります。候補が意図と違う場合は理由表の元行番号で指定できます。空行の結合は不可。入力・結果は保存・送信・自動コピーしません。")));v->addStretch();
  }

  void BuildRecordFields(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("PowerShell Format-Listや機器の取得済みログなど、項目名と値が1行ずつある文章を表にします。対象の項目・区切りを自分で指定し、元の値・行番号を確認できます。")));
    auto* fields=new QPlainTextEdit;fields->setObjectName("rekeyRecordFieldsLabels");fields->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    fields->setPlaceholderText(QStringLiteral("抽出する項目名を1行ずつ（例）\nComputerName\nStatus\nLastBootTime"));
    fields->setMinimumHeight(72);fields->setMaximumHeight(104);v->addWidget(fields);
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyRecordFieldsSource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(125);source->setPlaceholderText(QStringLiteral("ComputerName : PC-001\nStatus : 確認済\nLastBootTime : 2026-12-28 09:00:00\n\nComputerName : PC-002"));v->addWidget(source,1);
    auto* form=new QFormLayout;
    auto* delimiter=new QComboBox;delimiter->setObjectName("rekeyRecordFieldsDelimiter");
    delimiter->addItems({QStringLiteral("半角コロン :"),QStringLiteral("全角コロン ："),QStringLiteral("等号 ="),QStringLiteral("タブ")});form->addRow(QStringLiteral("項目名と値の区切り"),delimiter);
    auto* split=new QComboBox;split->setObjectName("rekeyRecordFieldsSplit");split->addItems({QStringLiteral("空行で区切る"),QStringLiteral("指定行と完全一致で区切る")});form->addRow(QStringLiteral("レコード区切り"),split);
    auto* marker=new QLineEdit;marker->setObjectName("rekeyRecordFieldsMarker");marker->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);marker->setMaxLength(256);marker->setPlaceholderText(QStringLiteral("例：----"));marker->setEnabled(false);form->addRow(QStringLiteral("区切り行（任意）"),marker);
    auto* space=new QCheckBox(QStringLiteral("区切り直後の半角空白を1個だけ除く"));space->setObjectName("rekeyRecordFieldsSpace");form->addRow(space);v->addLayout(form);
    auto* view=new QComboBox;view->setObjectName("rekeyRecordFieldsView");view->addItems({QStringLiteral("抽出された表（TSV）"),QStringLiteral("項目別の記録状態・元行"),QStringLiteral("全原文行の監査")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyRecordFieldsStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyRecordFieldsOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(125);
    auto result=std::make_shared<rekey_tools::RecordFieldsResult>();
    auto show=[=]{const auto& t=view->currentIndex()==0?result->table:view->currentIndex()==1?result->field_audit:result->line_audit;output->setPlainText(QString::fromUtf8(t.data(),t.size()));};
    auto* run=Action(v,QStringLiteral("項目を抽出して表にする"),[=]{
      rekey_tools::RecordFieldsOptions o;o.delimiter=delimiter->currentIndex();o.marker_mode=split->currentIndex()==1;o.marker=marker->text().toUtf8().toStdString();o.strip_separator_space=space->isChecked();
      *result=rekey_tools::ExtractRecordFields(source->toPlainText().toUtf8().toStdString(),fields->toPlainText().toUtf8().toStdString(),o);show();
      const auto& r=*result;auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!r.error.empty()){status->setText(QStringLiteral("抽出停止：%1（元行または指定項目行 %2）").arg(QString::fromStdString(r.error)).arg(n(r.error_row)));return;}
      QString msg=QStringLiteral("%1レコード / 指定 %2項目 / 記録あり %3 / 空欄 %4 / 未記録 %5").arg(n(r.records)).arg(n(r.fields)).arg(n(r.values)).arg(n(r.empty)).arg(n(r.missing));
      msg+=QStringLiteral("\n重複項目 %1・%2行 / 未指定 %3行 / 未解析 %4行 / 区切り %5行").arg(n(r.duplicate_fields)).arg(n(r.duplicate_lines)).arg(n(r.unknown)).arg(n(r.unparsed)).arg(n(r.separators));
      if(r.formula_like)msg+=QStringLiteral("\n表計算へ貼り付ける場合は文字列として取り込んでください。");status->setText(msg);
    });run->setObjectName("rekeyRecordFieldsRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の表をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyRecordFieldsCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    for(auto* p:{fields,source})connect(p,&QPlainTextEdit::textChanged,this,clear);
    connect(delimiter,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    connect(split,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int m){marker->setEnabled(m==1);clear();});
    connect(marker,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(space,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("項目名は前後の半角空白・タブを除き、完全一致（大文字小文字も区別）。最初の区切り以後は元の値のまま。空欄、未記録、重複は区別し、重複した値は選ばず全原文行に残します。複数行の値を推測せず、元の行を確認できます。実機・ネットワークへの接続、元文の変更、保存、通信、自動コピーなし。")));v->addStretch();
  }

  void BuildVersionInventory(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("取得済みのソフトウェア台帳を製品ごとの基準版と照合します。7.6.10と7.6.9などを文字列ではなく数値の各桁で比較し、要確認の行・製品別記録数をまとめます。")));
    auto* rules=new QPlainTextEdit;rules->setObjectName("rekeyVersionRules");rules->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);rules->setMinimumHeight(78);
    rules->setPlaceholderText(QStringLiteral("見出しなし：製品名<TAB>比較方法<TAB>基準版（1行1製品）\n製品A\t>=\t7.6.9\n製品B\t=\t22.0.0\n製品C\t<=\t10.0.1"));v->addWidget(rules,1);
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyVersionSource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);source->setMinimumHeight(100);source->setLineWrapMode(QPlainTextEdit::NoWrap);
    source->setPlaceholderText(QStringLiteral("端末ID\t製品名\t取得版\n001\t製品A\t7.6.10\n002\t製品B\t22.0.0"));v->addWidget(source,1);
    auto* form=new QFormLayout;
    auto* format=new QComboBox;format->setObjectName("rekeyVersionFormat");format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});form->addRow(QStringLiteral("実績の形式"),format);
    auto* header=new QCheckBox(QStringLiteral("実績の先頭は見出し"));header->setObjectName("rekeyVersionHeader");header->setChecked(true);form->addRow(header);
    auto* name=new QSpinBox;name->setObjectName("rekeyVersionName");name->setRange(1,256);name->setValue(2);form->addRow(QStringLiteral("製品名の列番号"),name);
    auto* version=new QSpinBox;version->setObjectName("rekeyVersionColumn");version->setRange(1,256);version->setValue(3);form->addRow(QStringLiteral("取得版の列番号"),version);
    auto* pad=new QCheckBox(QStringLiteral("末尾の未記載の桁を0として比較する（7.6.9＝7.6.9.0）"));pad->setObjectName("rekeyVersionPad");form->addRow(pad);v->addLayout(form);
    auto* view=new QComboBox;view->setObjectName("rekeyVersionView");view->addItems({QStringLiteral("要確認の実績行"),QStringLiteral("全実績行"),QStringLiteral("製品別集計・実績なし")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyVersionStatus");status->setTextFormat(Qt::PlainText);
    auto* out=new QPlainTextEdit;out->setObjectName("rekeyVersionOutput");out->setReadOnly(true);out->setLineWrapMode(QPlainTextEdit::NoWrap);out->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::VersionInventoryResult>();
    auto show=[=]{const auto& s=view->currentIndex()==0?result->issues:view->currentIndex()==1?result->all:result->summary;out->setPlainText(QString::fromUtf8(s.data(),s.size()));};
    auto* run=Action(v,QStringLiteral("取得版を一括点検"),[=]{
      rekey_tools::VersionInventoryOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();o.zero_pad=pad->isChecked();o.name_column=name->value();o.version_column=version->value();
      *result=rekey_tools::AuditVersionInventory(source->toPlainText().toUtf8().toStdString(),rules->toPlainText().toUtf8().toStdString(),o);show();const auto& r=*result;auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!r.error.empty()){status->setText(QStringLiteral("点検停止：%1（レコード %2）").arg(QString::fromStdString(r.error)).arg(n(r.error_row)));return;}
      QString msg=QStringLiteral("%1実績行 / 基準内 %2 / 古い %3 / 新しい %4 / 版未記録 %5 / 形式未対応 %6").arg(n(r.rows)).arg(n(r.passed)).arg(n(r.older)).arg(n(r.newer)).arg(n(r.missing)).arg(n(r.invalid));
      msg+=QStringLiteral("\n桁数不一致 %1 / 基準なし %2 / 製品名未記録 %3 / 実績がない基準製品 %4").arg(n(r.precision)).arg(n(r.unlisted)).arg(n(r.blank_name)).arg(n(r.unobserved));
      if(r.formula_like)msg+=QStringLiteral("\n表計算へ貼り付ける場合は文字列として取り込んでください。");status->setText(msg);
    });run->setObjectName("rekeyVersionRun");v->addWidget(status);v->addWidget(out,1);
    auto* copy=Action(v,QStringLiteral("表示中の表をTSVでコピー"),[this,out]{if(!out->toPlainText().isEmpty())CopyText(out->toPlainText());});copy->setObjectName("rekeyVersionCopy");copy->setEnabled(false);
    connect(out,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!out->toPlainText().isEmpty());});connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};out->clear();status->clear();};
    connect(source,&QPlainTextEdit::textChanged,this,clear);connect(rules,&QPlainTextEdit::textChanged,this,clear);
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    for(auto* check:{header,pad})connect(check,&QCheckBox::toggled,this,[=](bool){clear();});
    for(auto* spin:{name,version})connect(spin,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    v->addWidget(Hint(QStringLiteral("製品名は大文字小文字も含め完全一致。基準は >=（以上）、=（同じ）、<=（以下）。1～4個の半角数字の版だけ比較し、26H2・beta・v付きなどは保留します。桁数が異なる版も既定では保留。実績行数は台数ではなく重複も残します。未記録は未導入の証明ではありません。製品の更新や照会、通信、元データ変更・保存なし。")));v->addStretch();
  }

  void BuildCapacityNormalization(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("容量台帳のTB・TiB・GB・GiBなどが混在する列を一括換算し、元の記録をそのまま残して比較できる表を作ります。元の数値の精度を保つため、浮動小数点を使わず計算します。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyCapacitySource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);source->setMinimumHeight(120);source->setLineWrapMode(QPlainTextEdit::NoWrap);
    source->setPlaceholderText(QStringLiteral("保存先\t容量\t分類\nNAS-A\t11.01TiB\tバックアップ\nNAS-B\t1,234.5 GB\tファイル\nNAS-C\t\tバックアップ"));v->addWidget(source,1);
    auto* form=new QFormLayout;
    auto* format=new QComboBox;format->setObjectName("rekeyCapacityFormat");format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});form->addRow(QStringLiteral("実績形式"),format);
    auto* header=new QCheckBox(QStringLiteral("先頭レコードは見出し"));header->setObjectName("rekeyCapacityHeader");header->setChecked(true);form->addRow(header);
    auto* col=new QSpinBox;col->setObjectName("rekeyCapacityColumn");col->setRange(1,256);col->setValue(2);form->addRow(QStringLiteral("容量列番号"),col);
    auto* group=new QSpinBox;group->setObjectName("rekeyCapacityGroup");group->setRange(0,256);group->setSpecialValueText(QStringLiteral("分類なし"));form->addRow(QStringLiteral("分類列（任意）"),group);
    auto* fallback=new QComboBox;fallback->setObjectName("rekeyCapacityDefault");fallback->addItem(QStringLiteral("単位のない行は保留"),QString());
    auto* target=new QComboBox;target->setObjectName("rekeyCapacityTarget");
    for(const auto& u:rekey_tools::kCapacityUnits){const auto name=QString::fromLatin1(u.label.data(),u.label.size());fallback->addItem(name,name);target->addItem(name,name);}
    target->setCurrentIndex(target->findData(QStringLiteral("GB")));form->addRow(QStringLiteral("単位未記載の扱い"),fallback);form->addRow(QStringLiteral("換算先"),target);v->addLayout(form);
    auto* view=new QComboBox;view->setObjectName("rekeyCapacityView");view->addItems({QStringLiteral("元の全行と換算値"),QStringLiteral("未記録・未対応・端数バイト"),QStringLiteral("全記録・分類別合計")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyCapacityStatus");status->setTextFormat(Qt::PlainText);
    auto* out=new QPlainTextEdit;out->setObjectName("rekeyCapacityOutput");out->setReadOnly(true);out->setLineWrapMode(QPlainTextEdit::NoWrap);out->setMinimumHeight(130);
    auto result=std::make_shared<rekey_tools::CapacityNormalizeResult>();
    auto show=[=]{const auto& value=view->currentIndex()==0?result->all:view->currentIndex()==1?result->issues:result->summary;out->setPlainText(QString::fromUtf8(value.data(),value.size()));};
    auto* run=Action(v,QStringLiteral("容量単位を一括換算"),[=]{
      rekey_tools::CapacityNormalizeOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();o.column=col->value();o.group=group->value();o.default_unit=fallback->currentData().toString().toStdString();o.target_unit=target->currentData().toString().toStdString();
      *result=rekey_tools::NormalizeCapacityTable(source->toPlainText().toUtf8().toStdString(),o);show();auto n=[](size_t x){return static_cast<qulonglong>(x);};const auto& r=*result;
      if(!r.error.empty()){status->setText(QStringLiteral("換算停止：%1（レコード %2）").arg(QString::fromStdString(r.error)).arg(n(r.error_row)));return;}
      QString msg=QStringLiteral("%1行 / 換算 %2 / 指定単位使用 %3 / 空欄 %4 / 単位未指定 %5 / 未対応 %6").arg(n(r.rows)).arg(n(r.converted)).arg(n(r.defaulted)).arg(n(r.missing)).arg(n(r.unit_missing)).arg(n(r.invalid));
      msg+=QStringLiteral("\n丸め表示 %1 / 端数バイト %2 / 分類 %3").arg(n(r.rounded)).arg(n(r.fractional)).arg(n(r.groups));
      if(r.formula_like)msg+=QStringLiteral("\n表計算へ貼る場合は文字列として取り込んでください。");status->setText(msg);
    });run->setObjectName("rekeyCapacityRun");v->addWidget(status);v->addWidget(out,1);
    auto* copy=Action(v,QStringLiteral("表示中の表をTSVでコピー"),[this,out]{if(!out->toPlainText().isEmpty())CopyText(out->toPlainText());});copy->setObjectName("rekeyCapacityCopy");copy->setEnabled(false);
    connect(out,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!out->toPlainText().isEmpty());});connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};out->clear();status->clear();};connect(source,&QPlainTextEdit::textChanged,this,clear);
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    for(auto* combo:{format,fallback,target})connect(combo,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    for(auto* spin:{col,group})connect(spin,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    v->addWidget(Hint(QStringLiteral("KB～PBは1000進、KiB～PiBは1024進。大文字小文字を区別し、ビット・速度・通貨・指数表記は対象外。小数は6桁、桁区切りは3桁ごとのカンマまで。計算バイト数は入力値から正確に算出し、換算先は小数6桁で丸め有無を表示します。端数バイトは入力の丸めなどによる計算値で、実測ではありません。集計は換算できた行だけを足し、重複・親子フォルダ・共有容量を除外しないため、実使用量を保証しません。端末・ファイル・NASへのアクセス、元表の変更、保存・通信なし。")));v->addStretch();
  }

  void BuildMultiHeader(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("Excelなどの複数行見出しを、1行の列名に変換します。入力した見出し行だけを加工し、データ行は変更しません。空欄・重複のある列名は確認表に表示します。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyMultiHeaderSource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);source->setMinimumHeight(130);v->addWidget(source,1);
    auto* csv=new QCheckBox(QStringLiteral("入力はCSV（既定はExcel貼り付けTSV）"));csv->setObjectName("rekeyMultiHeaderCsv");v->addWidget(csv);
    auto* settings=new QHBoxLayout;settings->addWidget(Hint(QStringLiteral("見出し行数")));auto* count=new QSpinBox;count->setObjectName("rekeyMultiHeaderCount");count->setRange(1,8);count->setValue(2);settings->addWidget(count);
    settings->addWidget(Hint(QStringLiteral("階層の区切り")));auto* sep=new QLineEdit(QStringLiteral(" / "));sep->setObjectName("rekeyMultiHeaderSeparator");sep->setMaxLength(16);settings->addWidget(sep,1);v->addLayout(settings);
    auto* fill=new QCheckBox(QStringLiteral("結合セルの空欄を左の見出しで補完（上位見出しの境界を越えない）"));fill->setObjectName("rekeyMultiHeaderFill");v->addWidget(fill);
    auto* qualify=new QCheckBox(QStringLiteral("空欄・重複する列名にだけ列番号を付与する"));qualify->setObjectName("rekeyMultiHeaderQualify");v->addWidget(qualify);
    auto* view=new QComboBox;view->setObjectName("rekeyMultiHeaderView");view->addItems({QStringLiteral("列名の確認表"),QStringLiteral("変換後の表（TSV）")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyMultiHeaderStatus");status->setTextFormat(Qt::PlainText);
    auto* out=new QPlainTextEdit;out->setObjectName("rekeyMultiHeaderOutput");out->setReadOnly(true);out->setLineWrapMode(QPlainTextEdit::NoWrap);out->setMinimumHeight(135);
    auto result=std::make_shared<rekey_tools::MultiHeaderResult>();
    auto show=[=]{const auto& text=view->currentIndex()==0?result->audit:result->text;out->setPlainText(QString::fromUtf8(text.data(),text.size()));};
    auto* run=Action(v,QStringLiteral("見出しを確認・変換"),[=]{
      rekey_tools::MultiHeaderOptions o;o.csv=csv->isChecked();o.header_rows=count->value();o.separator=sep->text().toUtf8().toStdString();o.fill_horizontal=fill->isChecked();o.qualify_ambiguous=qualify->isChecked();
      auto raw=source->document()->toRawText();raw.replace(QChar::ParagraphSeparator,QChar('\n'));
      *result=rekey_tools::FlattenMultiHeader(raw.toUtf8().toStdString(),o);
      const QSignalBlocker block(view);view->setCurrentIndex(0);show();const auto& r=*result;
      if(!r.error.empty()){status->setText(QStringLiteral("変換停止：%1（元行 %2）").arg(QString::fromStdString(r.error)).arg(static_cast<qulonglong>(r.error_row)));return;}
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      status->setText(QStringLiteral("%1列 / データ %2行 / 左補完 %3箇所 / 空欄 %4列 / 重複 %5列 / 列番号付与 %6列\n%7%8").arg(n(r.columns)).arg(n(r.data_rows)).arg(n(r.filled)).arg(n(r.blank)).arg(n(r.duplicate)).arg(n(r.qualified)).arg(r.ready?QStringLiteral("変換後の表を表示できます。"):QStringLiteral("列名が曖昧です。確認表で確認後、必要に応じて列番号付与を選択してください。")).arg(r.formula_like||r.audit_formula_like?QStringLiteral(" 数式として扱われる可能性のある文字列があります。Excelでは文字列として取り込んでください。"):QString()));
    });run->setObjectName("rekeyMultiHeaderRun");v->addWidget(status);v->addWidget(out,1);
    auto* copy=Action(v,QStringLiteral("表示中の内容をコピー"),[this,result,view]{const auto& text=view->currentIndex()==0?result->audit:result->text;if(!text.empty())CopyText(QString::fromUtf8(text.data(),text.size()));});copy->setObjectName("rekeyMultiHeaderCopy");copy->setEnabled(false);
    connect(out,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!out->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};out->clear();status->clear();};connect(source,&QPlainTextEdit::textChanged,this,clear);connect(sep,&QLineEdit::textChanged,this,[=](const QString&){clear();});connect(count,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    for(auto* check:{csv,fill,qualify})connect(check,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("左補完は指定した見出し内だけに適用します。元の列と階層を確認表に残し、先頭ゼロ・空欄・改行を含むデータはそのまま出力します。通信やファイル変更は行いません。")));v->addStretch();
  }

  void BuildUnicodeAudit(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("見た目が同じなのに台帳や文章の照合が合わないとき、全角ASCII・特殊空白・ゼロ幅文字・方向制御などを、元の文字位置とコードポイントで確認できます。既定では変更しません。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyUnicodeSource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);source->setMinimumHeight(130);v->addWidget(source,1);
    auto* width=new QCheckBox(QStringLiteral("全角ASCIIを半角化（かな・漢字は対象外）"));width->setObjectName("rekeyUnicodeWidth");v->addWidget(width);
    auto* spaces=new QCheckBox(QStringLiteral("全角・改行しない空白を半角空白へ"));spaces->setObjectName("rekeyUnicodeSpaces");v->addWidget(spaces);
    auto* zero=new QCheckBox(QStringLiteral("ゼロ幅空白・BOMを除去"));zero->setObjectName("rekeyUnicodeZero");v->addWidget(zero);
    auto* trailing=new QCheckBox(QStringLiteral("行末の半角空白だけ除去（タブを保持）"));trailing->setObjectName("rekeyUnicodeTrailing");v->addWidget(trailing);
    auto* view=new QComboBox;view->setObjectName("rekeyUnicodeView");view->addItems({QStringLiteral("検出箇所（行・文字・UTF-8位置）"),QStringLiteral("分類別集計"),QStringLiteral("指定変更後の本文")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyUnicodeStatus");status->setTextFormat(Qt::PlainText);
    auto* out=new QPlainTextEdit;out->setObjectName("rekeyUnicodeOutput");out->setReadOnly(true);out->setLineWrapMode(QPlainTextEdit::NoWrap);out->setMinimumHeight(135);
    auto result=std::make_shared<rekey_tools::UnicodeAuditResult>();
    auto show=[=]{const auto& value=view->currentIndex()==0?result->audit:view->currentIndex()==1?result->summary:result->text;out->setPlainText(QString::fromUtf8(value.data(),value.size()));};
    auto* run=Action(v,QStringLiteral("見えない文字を点検"),[=]{
      rekey_tools::UnicodeAuditOptions o;o.ascii_width=width->isChecked();o.space_width=spaces->isChecked();o.strip_zero_width=zero->isChecked();o.strip_trailing_ascii_space=trailing->isChecked();
      auto raw=source->document()->toRawText();raw.replace(QChar::ParagraphSeparator,QChar('\n'));
      *result=rekey_tools::AuditUnicodeText(raw.toUtf8().toStdString(),o);show();const auto& r=*result;
      if(!r.error.empty()){status->setText(QStringLiteral("点検停止：%1").arg(QString::fromStdString(r.error)));return;}
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      status->setText(QStringLiteral("%1行 / %2文字 / 検出 %3（%4行） / 変更 %5 / 保護・要確認 %6").arg(n(r.lines)).arg(n(r.scalars)).arg(n(r.findings)).arg(n(r.affected_lines)).arg(n(r.changed)).arg(n(r.protected_count)));
    });run->setObjectName("rekeyUnicodeRun");v->addWidget(status);v->addWidget(out,1);
    auto* copy=Action(v,QStringLiteral("表示中の内容をコピー"),[this,result,view]{const auto& raw=view->currentIndex()==0?result->audit:view->currentIndex()==1?result->summary:result->text; if(!raw.empty())CopyText(QString::fromUtf8(raw.data(),raw.size()));});copy->setObjectName("rekeyUnicodeCopy");copy->setEnabled(false);
    connect(out,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!out->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};out->clear();status->clear();};connect(source,&QPlainTextEdit::textChanged,this,clear);
    for(auto* check:{width,spaces,zero,trailing})connect(check,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("方向制御・絵文字の結合・異体字セレクタ・特殊書式は表示だけ行い、自動で削除しません。本文の変更は選択カテゴリだけ。行末空白は元入力の位置で判定します。文字位置はUnicodeスカラー単位、改行は入力欄に取り込まれた段落をLFとして扱う（CRLF・段落区切りの元形式は区別不可）とします。元文書・台帳の変更、保存、通信なし。")));v->addStretch();
  }

  void BuildIPInventory(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("IP台帳の指定列をCIDR分類表で一括分類。端末名やIDなど元の列を残し、同じ最長プレフィックスに複数の候補があれば要確認として出します。IPの種類数・重複記録も確認でき、任意の端末キーは完全一致で集計します。重複や端末別の複数IPは台帳上の記録であり、IP競合・IP変更の時期・同時接続・空きIP数の証明ではありません。")));
    auto* ranges=new QPlainTextEdit;ranges->setObjectName("rekeyIPInventoryRanges");ranges->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    ranges->setPlaceholderText(QStringLiteral("CIDR<TAB>分類名（1行ずつ）\n192.0.2.0/24\t例A\n192.0.2.0/26\t例B\n2001:db8::/32\t例C"));ranges->setMinimumHeight(85);v->addWidget(ranges,1);
    auto* format=new QComboBox;format->setObjectName("rekeyIPInventoryFormat");format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("台帳の先頭レコードは見出し"));header->setChecked(true);v->addWidget(header);
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyIPInventorySource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("端末ID\tIP\n001\t192.0.2.7\n002\t2001:db8::1"));source->setMinimumHeight(90);v->addWidget(source,1);
    auto* form=new QFormLayout;auto* ipcol=new QSpinBox;ipcol->setObjectName("rekeyIPInventoryColumn");ipcol->setRange(1,248);ipcol->setValue(2);form->addRow(QStringLiteral("台帳のIP列番号"),ipcol);
    auto* keycol=new QSpinBox;keycol->setObjectName("rekeyIPInventoryKeyColumn");keycol->setRange(0,248);keycol->setSpecialValueText(QStringLiteral("未指定"));keycol->setValue(0);
    form->addRow(QStringLiteral("端末キー列（任意）"),keycol);v->addLayout(form);
    header->setObjectName("rekeyIPInventoryHeader");AddExportPresets(v,"inventory",{format,header,ipcol,keycol});
    auto* view=new QComboBox;view->setObjectName("rekeyIPInventoryView");view->addItems({QStringLiteral("台帳分類一覧"),QStringLiteral("CIDR別件数・IP種類数"),QStringLiteral("重複IP・端末キー確認"),QStringLiteral("端末キー別IP記録")});v->addWidget(view);
    auto* status=Hint(QString());status->setTextFormat(Qt::PlainText);v->addWidget(status);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyIPInventoryOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(110);
    auto result=std::make_shared<rekey_tools::network_match::InventoryResult>();
    auto show=[=]{output->clear();if(!result->error.empty())return;const auto& data=view->currentIndex()==0?result->table:view->currentIndex()==1?result->summary:view->currentIndex()==2?result->duplicate_ips:result->device_ips;output->setPlainText(QString::fromUtf8(data.data(),data.size()));};
    auto* run=Action(v,QStringLiteral("IP台帳を分類"),[=]{
      *result=rekey_tools::network_match::ClassifyInventory(ranges->toPlainText().toUtf8().toStdString(),source->toPlainText().toUtf8().toStdString(),ipcol->value(),format->currentIndex()==1,header->isChecked(),keycol->value());
      const auto& t=*result;auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!t.error.empty())status->setText(QStringLiteral("分類を停止：CIDR・ホスト部・台帳列・形式を確認（%1 / %2行）").arg(QString::fromStdString(t.error)).arg(n(t.error_row)));
      else {QString msg=QStringLiteral("%1行 / 一意 %2 / 最長同率 %3 / 該当なし %4 / 空欄 %5 / 不正 %6").arg(n(t.rows)).arg(n(t.unique)).arg(n(t.ambiguous)).arg(n(t.outside)).arg(n(t.blank)).arg(n(t.invalid));msg+=QStringLiteral("\nIP種類 %1 / 重複IP %2種類・%3行").arg(n(t.distinct_ips)).arg(n(t.duplicate_ip_groups)).arg(n(t.duplicate_ip_rows));
      if(keycol->value())msg+=QStringLiteral(" / 複数キー %1種類 / キー空欄あり %2種類").arg(n(t.multiple_key_groups)).arg(n(t.unknown_key_groups));
      if(keycol->value())msg+=QStringLiteral("\n既知キー %1種類 / 複数IP記録 %2種類 / 有効IPなし %3種類 / キー空欄 %4行").arg(n(t.known_device_keys)).arg(n(t.multi_address_keys)).arg(n(t.no_valid_address_keys)).arg(n(t.keyless_rows));
      else msg+=QStringLiteral("\n端末キー別IP記録を使うには端末キー列を指定してください。");
      if(!t.duplicate_error.empty())msg+=QStringLiteral("\n重複IP一覧は容量上限のため出力なし。分類と集計は全記録分です。");
      if(!t.device_error.empty())msg+=QStringLiteral("\n端末キー別一覧は容量上限のため出力なし。件数は全記録分です。");
      if(t.formula_like)msg+=QStringLiteral("\n表計算の貼り付け先は文字列形式にしてください。");status->setText(msg);}
      show();
    });run->setObjectName("rekeyIPInventoryRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示内容をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyIPInventoryCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};for(auto* edit:{ranges,source})connect(edit,&QPlainTextEdit::textChanged,this,clear);
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});connect(ipcol,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});connect(keycol,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(Hint(QStringLiteral("CIDRはネットワークアドレスのみ。IPv4とIPv6を区別し、重複した最長CIDRを勝手に選びません。最長同率候補件数は同じ台帳行を複数CIDRで数えることがあります。これは範囲分類だけで実際の経路・制御・通信可否は判定しません。元表の保存・通信・設定変更なし。")));v->addStretch();
  }

  void BuildIPv4PoolAudit(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("IPv4のDHCPスコープや割当表を、取得済みIP台帳と照合。除外範囲を除いた総数、記録率、重複、一覧に未記録の連続範囲を計算します。通信・実際の空きIP判定は行いません。")));
    auto field=[&](const char* name,const QString& title,const QString& example,int height){
      v->addWidget(Hint(title));auto* e=new QPlainTextEdit;e->setObjectName(name);e->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);e->setPlaceholderText(example);e->setLineWrapMode(QPlainTextEdit::NoWrap);e->setMinimumHeight(height);v->addWidget(e,1);return e;
    };
    auto* pools=field("rekeyPoolScopes",QStringLiteral("CIDR、開始IP、終了IP、名称（タブ区切り、見出しなし。CIDRだけでも可）"),QStringLiteral("192.0.2.0/24\t192.0.2.20\t192.0.2.200\t例A\n198.51.100.0/26"),75);
    auto* exclusions=field("rekeyPoolExclusions",QStringLiteral("割り当て対象外のIP・範囲（1行ずつ、任意）"),QStringLiteral("192.0.2.30\n192.0.2.40-192.0.2.50"),65);
    auto* format=new QComboBox;format->setObjectName("rekeyPoolFormat");format->addItems({QStringLiteral("TSV（Excel貼り付け）"),QStringLiteral("CSV")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("台帳先頭レコードは見出し"));header->setObjectName("rekeyPoolHeader");header->setChecked(true);v->addWidget(header);
    auto* source=field("rekeyPoolInventory",QStringLiteral("取得済みのIPv4台帳（元の列を保持）"),QStringLiteral("端末ID\tIP\n001\t192.0.2.21"),90);
    auto* form=new QFormLayout;auto* ipcol=new QSpinBox;ipcol->setObjectName("rekeyPoolIPColumn");ipcol->setRange(1,250);ipcol->setValue(2);form->addRow(QStringLiteral("IPの列番号"),ipcol);v->addLayout(form);
    AddExportPresets(v,"pool",{format,header,ipcol});
    auto* view=new QComboBox;view->setObjectName("rekeyPoolView");view->addItems({QStringLiteral("スコープ別の件数・記録率"),QStringLiteral("一覧に未記録の連続範囲"),QStringLiteral("台帳の元行・重複・除外の確認")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyPoolStatus");
    auto* out=new QPlainTextEdit;out->setObjectName("rekeyPoolOutput");out->setReadOnly(true);out->setLineWrapMode(QPlainTextEdit::NoWrap);out->setMinimumHeight(110);
    auto result=std::make_shared<rekey_tools::network_match::PoolAudit>();
    auto show=[=]{const auto& data=view->currentIndex()==0?result->summary:view->currentIndex()==1?result->gaps:result->audit;out->setPlainText(QString::fromUtf8(data.data(),data.size()));};
    auto* run=Action(v,QStringLiteral("記録を照合"),[=]{
      *result=rekey_tools::network_match::AuditIPv4Pools(pools->toPlainText().toUtf8().toStdString(),exclusions->toPlainText().toUtf8().toStdString(),source->toPlainText().toUtf8().toStdString(),ipcol->value(),format->currentIndex()==1,header->isChecked());
      const auto& t=*result;auto n=[](uint64_t x){return static_cast<qulonglong>(x);};
      if(!t.error.empty())status->setText(QStringLiteral("照合停止：CIDR・開始終了・除外範囲・台帳列を確認（%1 / 元行 %2）").arg(QString::fromStdString(t.error)).arg(n(t.error_row)));
      else{QString text=QStringLiteral("照合対象 %1 IP / 記録あり %2 / 一覧に未記録 %3 / 除外 %4\n台帳 %5行 / 範囲外 %6 / 不正 %7 / 空欄 %8 / 重複記録 %9行 / 除外にも記録 %10行").arg(n(t.capacity)).arg(n(t.recorded)).arg(n(t.unrecorded)).arg(n(t.excluded)).arg(n(t.rows)).arg(n(t.outside)).arg(n(t.invalid)).arg(n(t.blank)).arg(n(t.duplicate_rows)).arg(n(t.excluded_rows));
      if(t.formula_like)text+=QStringLiteral("\nExcelの貼り付け先は文字列形式にしてください。");status->setText(text);}
      show();
    });run->setObjectName("rekeyPoolRun");v->addWidget(status);v->addWidget(out,1);
    auto* copy=Action(v,QStringLiteral("表示内容をTSVでコピー"),[this,out]{if(!out->toPlainText().isEmpty())CopyText(out->toPlainText());});copy->setObjectName("rekeyPoolCopy");copy->setEnabled(false);
    connect(out,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!out->toPlainText().isEmpty());});
    auto clear=[=]{*result={};out->clear();status->clear();};
    for(auto* e:{pools,exclusions,source})connect(e,&QPlainTextEdit::textChanged,this,clear);
    connect(ipcol,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    v->addWidget(Hint(QStringLiteral("ネットワーク・ブロードキャストを除外し、/31・/32はDHCPプール対象外。開始・終了IPは両方を指定するか両方空欄にしてください。重複プールや範囲外除外は処理を停止します。重複した除外範囲は一度だけ数え、除外にも記録されたIPは別管理。未記録＝入力した一覧内に無いだけです。実際に未使用・割当可能とは断定できません。元表変更・保存・通信・設定変更なし。")));v->addStretch();
  }

  void BuildDnsAudit(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("A/AAAAとPTRの取得済み一覧を貼り付け、名前とIPの組み合わせを照合します。DNSサーバーへの問い合わせは行いません。")));
    auto input=[&](const char* object,const char* format_name,const QString& title,const QString& example){
      v->addWidget(Hint(title));
      auto* format=new QComboBox;format->setObjectName(format_name);
      format->addItems({QStringLiteral("TSV（Excel貼り付け）"),QStringLiteral("CSV")});v->addWidget(format);
      auto* edit=new QPlainTextEdit;edit->setObjectName(object);edit->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      edit->setMinimumHeight(90);edit->setLineWrapMode(QPlainTextEdit::NoWrap);edit->setPlaceholderText(example);v->addWidget(edit,1);
      return std::pair{edit,format};
    };
    const auto [forward,fa]=input("rekeyDnsForward","rekeyDnsForwardFormat",QStringLiteral("正引き：名前、IPを含む一覧"),QStringLiteral("名前\tIP\nserver.example.test\t192.0.2.10"));
    const auto [reverse,fb]=input("rekeyDnsReverse","rekeyDnsReverseFormat",QStringLiteral("逆引き：IPまたは逆引き名、PTR名を含む一覧"),QStringLiteral("IP\tPTR\n10.2.0.192.in-addr.arpa.\tserver.example.test."));
    auto* header=new QCheckBox(QStringLiteral("両方とも先頭行は見出し"));header->setObjectName("rekeyDnsHeader");header->setChecked(true);v->addWidget(header);
    auto* cols=new QFormLayout;
    auto col=[&](const char* object,const QString& title,int value,bool optional=false){
      auto* spin=new QSpinBox;spin->setObjectName(object);spin->setRange(optional?0:1,256);
      if(optional)spin->setSpecialValueText(QStringLiteral("指定しない"));
      spin->setValue(value);cols->addRow(title,spin);return spin;
    };
    auto* a_name=col("rekeyDnsAName",QStringLiteral("正引き：名前の列"),1);
    auto* a_ip=col("rekeyDnsAIP",QStringLiteral("正引き：IPの列"),2);
    auto* a_type=col("rekeyDnsAType",QStringLiteral("正引き：種別列（A/AAAAのみ）"),0,true);
    auto* b_ip=col("rekeyDnsBIP",QStringLiteral("逆引き：IP・逆引き名の列"),1);
    auto* b_name=col("rekeyDnsBName",QStringLiteral("逆引き：PTR名の列"),2);
    auto* b_type=col("rekeyDnsBType",QStringLiteral("逆引き：種別列（PTRのみ）"),0,true);
    v->addLayout(cols);
    AddExportPresets(v,"dns",{fa,fb,header,a_name,a_ip,a_type,b_ip,b_name,b_type});
    auto* view=new QComboBox;view->setObjectName("rekeyDnsView");view->addItems({QStringLiteral("名前・IP別の照合結果"),QStringLiteral("未一致・重複・不正の元行"),QStringLiteral("入力全行の確認")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyDnsStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyDnsOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::DnsAuditResult>();
    auto refresh=[=]{
      const auto& text=view->currentIndex()==0?result->pairs:view->currentIndex()==1?result->issues:result->details;
      output->setPlainText(QString::fromUtf8(text.data(),text.size()));
    };
    auto* run=Action(v,QStringLiteral("正引き・逆引きの記録を照合"),[=]{
      *result={};output->clear();status->clear();
      rekey_tools::DnsAuditOptions o;o.csv_forward=fa->currentIndex()==1;o.csv_reverse=fb->currentIndex()==1;o.header=header->isChecked();
      o.forward_name=a_name->value();o.forward_ip=a_ip->value();o.forward_type=a_type->value();o.reverse_ip=b_ip->value();o.reverse_name=b_name->value();o.reverse_type=b_type->value();
      *result=rekey_tools::AuditDnsPairs(forward->toPlainText().toUtf8().toStdString(),reverse->toPlainText().toUtf8().toStdString(),o);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!result->error.empty()){status->setText(QStringLiteral("正引き・PTRの列指定、件数・文字を確認してください。%1 元行 %2").arg(QString::fromStdString(result->error)).arg(n(result->error_row)));return;}
      const auto& r=*result;
      QString msg=QStringLiteral("正引き %1行 / PTR %2行\n正逆一致 %3組 / 正引きのみ %4組 / PTRのみ %5組\n不正な正引き %6行 / 不正PTR %7行 / 重複 %8組\n複数IPの名前 %9件 / 複数PTR名のIP %10件（必ずしも異常ではない）")
        .arg(n(r.forward_rows)).arg(n(r.reverse_rows)).arg(n(r.matched)).arg(n(r.forward_only)).arg(n(r.reverse_only)).arg(n(r.invalid_forward)).arg(n(r.invalid_reverse)).arg(n(r.duplicate_pairs)).arg(n(r.multi_forward_ips)).arg(n(r.multi_ptr_names));
      msg+=QStringLiteral("\n対象外レコード：正引き %1行 / PTR %2行").arg(n(r.skipped_forward)).arg(n(r.skipped_reverse));
      if(r.formula_like)msg+=QStringLiteral("\nExcelの貼り付け先は文字列形式にしてください。");
      status->setText(msg);refresh();
    });run->setObjectName("rekeyDnsRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyDnsCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{*result={};output->clear();status->clear();};
    for(auto* e:{forward,reverse})connect(e,&QPlainTextEdit::textChanged,this,clear);
    for(auto* f:{fa,fb})connect(f,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    for(auto* c:{a_name,a_ip,a_type,b_ip,b_name,b_type})connect(c,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){refresh();});
    v->addWidget(Hint(QStringLiteral("名前はASCIIの大文字小文字・末尾ドット・前後の半角空白を同一視し、短縮名のドメイン補完・CNAME追跡はしません。IPv4/IPv6および完全なin-addr.arpa／ip6.arpaに対応。CIDR・ポート・ゾーンIDは対象外です。任意の列を選べます。種別列を指定した場合はA/AAAA/PTRのみ照合し、その他の種別は元行表示に残します。種別空欄やA/AAAAとIP種別の不一致は要確認です。複数A/AAAA・PTRは正当な場合もあります。未収録は貼り付けた一覧内に無いことのみを示し、DNS設定の異常・実際の到達性は断定しません。元記録を残したまま確認し、保存・通信・設定変更は行いません。")));v->addStretch();
  }

  void BuildStorageTrend(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("NAS・バックアップ保存先などの観測時刻と実使用容量を貼り付け、対象別の増減推移と上限までの参考日数を計算します。")));
    auto* format=new QComboBox;format->setObjectName("rekeyStorageTrendFormat");format->addItems({QStringLiteral("TSV（Excel貼り付け）"),QStringLiteral("CSV")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭レコードは見出し"));header->setObjectName("rekeyStorageTrendHeader");header->setChecked(true);v->addWidget(header);
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyStorageTrendSource");source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);source->setMinimumHeight(110);source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setPlaceholderText(QStringLiteral("保存先\t観測時刻\t使用容量\t上限\nNAS-A\t2026-12-20 09:00:00\t10TB\t20TB\nNAS-A\t2026-12-22 09:00:00\t11TB\t20TB"));v->addWidget(source,1);
    auto* form=new QFormLayout;
    auto make=[&](const char* name,const QString& title,int index,bool optional=false){auto* q=new QSpinBox;q->setObjectName(name);q->setRange(optional?0:1,256);if(optional)q->setSpecialValueText(QStringLiteral("指定なし"));q->setValue(index);form->addRow(title,q);return q;};
    auto* target=make("rekeyStorageTrendTarget",QStringLiteral("対象IDの列"),1);
    auto* time=make("rekeyStorageTrendTime",QStringLiteral("観測時刻の列"),2);
    auto* used=make("rekeyStorageTrendUsed",QStringLiteral("実使用容量の列"),3);
    auto* limit=make("rekeyStorageTrendLimit",QStringLiteral("上限・警戒値の列"),4,true);
    auto* zone=new QComboBox;zone->setObjectName("rekeyStorageTrendZone");zone->addItems({QStringLiteral("時差の明記必須"),QStringLiteral("時差なしはJST"),QStringLiteral("時差なしはUTC")});zone->setCurrentIndex(1);form->addRow(QStringLiteral("時差の扱い"),zone);
    auto* horizon=new QSpinBox;horizon->setObjectName("rekeyStorageTrendHorizon");horizon->setRange(1,3650);horizon->setValue(30);horizon->setSuffix(QStringLiteral(" 日後"));form->addRow(QStringLiteral("容量計画の試算期間"),horizon);v->addLayout(form);
    AddExportPresets(v,"storage",{format,header,target,time,used,limit,zone,horizon});
    auto* view=new QComboBox;view->setObjectName("rekeyStorageTrendView");view->addItems({QStringLiteral("対象ごとの推移と条件付き目安"),QStringLiteral("元の全行・直前観測との比較"),QStringLiteral("入力内の初回からの増減（報告用）"),QStringLiteral("指定日数後の容量計画（条件付き）")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyStorageTrendStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyStorageTrendOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto result=std::make_shared<rekey_tools::StorageTrendResult>();
    auto show=[=]{const auto& s=view->currentIndex()==0?result->summary:view->currentIndex()==1?result->audit:view->currentIndex()==2?result->baseline_report:result->scenario_report;output->setPlainText(QString::fromUtf8(s.data(),s.size()));};
    auto* run=Action(v,QStringLiteral("容量推移を計算"),[=]{
      output->clear();rekey_tools::StorageTrendOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();o.target=target->value();o.time=time->value();o.used=used->value();o.limit=limit->value();o.zone=zone->currentIndex();o.horizon_days=horizon->value();
      *result=rekey_tools::AnalyzeStorageTrend(source->toPlainText().toUtf8().toStdString(),o);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!result->error.empty()){status->setText(QStringLiteral("入力形式・列指定・件数上限を確認してください。元レコード：%1").arg(n(result->error_row)));return;}
      show();
      QString msg=QStringLiteral("観測 %1行 / 対象 %2件 / 比較区間 %3件 / 条件付き目安 %4件 / 上限到達済 %5件\n推移保留 %6件（重複 %7件） / 時刻・容量不明 %8行 / 対象空欄 %9行")
        .arg(n(result->rows)).arg(n(result->groups)).arg(n(result->intervals)).arg(n(result->forecasts)).arg(n(result->reached)).arg(n(result->held)).arg(n(result->tied)).arg(n(result->invalid)).arg(n(result->missing_key));
      if(result->formula_like)msg+=QStringLiteral("\nExcelの貼り付け先は文字列形式にしてください。");status->setText(msg);
    });run->setObjectName("rekeyStorageTrendRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の表をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyStorageTrendCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(source,&QPlainTextEdit::textChanged,this,clear);connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    for(auto* q:{target,time,used,limit,horizon})connect(q,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    for(auto* q:{format,zone})connect(q,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    v->addWidget(Hint(QStringLiteral("TB/GBは10進、TiB/GiBは2進としてGBに換算。対象IDは完全一致、時刻順に比較します。同時刻重複や時刻・容量の不明な記録がある対象は推移を保留。上限は最新観測に入力した値のみ使用し、未指定なら推移だけ表示。報告用は入力内の最初と最新の実使用容量を比較します。初回がバックアップ前とは自動判定せず、他の使用容量変動を除外しません。到達目安は直近の正の純増ペースが今後も続くと仮定した日数で、削除・世代管理・圧縮・保持期間や実際の容量不足時刻を保証しません。容量計画では直近区間と入力全期間の実測ペースを別々に指定日数後へ延長し、最新上限に対する余裕・超過を比較します。負の想定使用量は保留、上限不明時は空欄。元表の保存・通信・実機取得・容量変更なし。")));v->addStretch();
  }

  void BuildBackupBatch(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("バックアップ検証や転送ログの容量・件数・経過時間から、容量差・保存容量比・削減率・転送速度・処理件数を行ごとに計算します。元の行はすべて残します。")));
    auto* format=new QComboBox;format->setObjectName("rekeyBackupBatchFormat");format->addItems({QStringLiteral("TSV（タブ区切り）"),QStringLiteral("CSV")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭レコードは見出し"));header->setObjectName("rekeyBackupBatchHeader");header->setChecked(true);v->addWidget(header);
    auto* input=new QPlainTextEdit;input->setObjectName("rekeyBackupBatchSource");input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    input->setPlaceholderText(QStringLiteral("作業\t元容量\t保存容量\t転送容量\t件数\t経過時間\n例A\t10TB\t4TB\t\t100000\t4:00:00\n例B\t\t\t0.2TB\t2500\t1:00:00"));
    input->setLineWrapMode(QPlainTextEdit::NoWrap);input->setMinimumHeight(110);v->addWidget(input,1);
    auto* form=new QFormLayout;
    auto make=[&](const char* name,const QString& title,int index){auto* q=new QSpinBox;q->setObjectName(name);q->setRange(0,256);q->setSpecialValueText(QStringLiteral("指定なし"));q->setValue(index);form->addRow(title,q);return q;};
    auto* src=make("rekeyBackupBatchOriginal",QStringLiteral("元容量の列"),2);
    auto* stored=make("rekeyBackupBatchStored",QStringLiteral("保存容量の列"),3);
    auto* sent=make("rekeyBackupBatchTransferred",QStringLiteral("実転送容量の列"),4);
    auto* files=make("rekeyBackupBatchFiles",QStringLiteral("処理件数の列"),5);
    auto* elapsed=make("rekeyBackupBatchElapsed",QStringLiteral("経過時間の列"),6);
    auto* storage_before=make("rekeyBackupStorageBefore",QStringLiteral("前回の保存先容量列"),0);
    auto* storage_after=make("rekeyBackupStorageAfter",QStringLiteral("今回の保存先容量列"),0);
    auto* destination_only=new QPushButton(QStringLiteral("保存先の容量増減だけ計算する"));destination_only->setObjectName("rekeyBackupStorageOnly");
    form->addRow(destination_only);
    connect(destination_only,&QPushButton::clicked,this,[=]{for(auto* q:{src,stored,sent,files,elapsed})q->setValue(0);storage_before->setValue(2);storage_after->setValue(3);});
    v->addLayout(form);
    AddExportPresets(v,"backup",{format,header,src,stored,sent,files,elapsed,storage_before,storage_after});
    auto* status=Hint(QString());status->setObjectName("rekeyBackupBatchStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyBackupBatchOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto* run=Action(v,QStringLiteral("計測一覧を計算"),[=]{
      output->clear();rekey_tools::BackupBatchOptions o;o.csv=format->currentIndex()==1;o.header=header->isChecked();o.source=src->value();o.stored=stored->value();o.transferred=sent->value();o.files=files->value();o.elapsed=elapsed->value();o.storage_before=storage_before->value();o.storage_after=storage_after->value();
      const auto r=rekey_tools::MeasureBackupTable(input->toPlainText().toUtf8().toStdString(),o);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!r.error.empty()){status->setText(r.error=="columns"?QStringLiteral("容量比較または速度計算ができる実在列を重複なく指定してください。"):QStringLiteral("入力の形式・件数・容量を確認してください。問題レコード：%1").arg(n(r.error_row)));return;}
      output->setPlainText(QString::fromUtf8(r.table.data(),r.table.size()));
      QString msg=QStringLiteral("入力 %1行 / 容量差 %2行 / 比率 %3行 / 転送速度 %4行 / 件数速度 %5行\n空欄あり %6行 / 不正あり %7行 / 元容量0 %8行 / 経過0秒 %9行（項目単位で判定）")
        .arg(n(r.rows)).arg(n(r.capacity_rows)).arg(n(r.ratio_rows)).arg(n(r.transfer_rows)).arg(n(r.file_rows)).arg(n(r.missing_rows)).arg(n(r.invalid_rows)).arg(n(r.zero_basis_rows)).arg(n(r.zero_duration_rows));
      if(o.storage_before&&o.storage_after)msg+=QStringLiteral("\n保存先増減 %1行 / 増減率 %2行 / 前回0 %3行（増減率なし）").arg(n(r.growth_rows)).arg(n(r.growth_ratio_rows)).arg(n(r.growth_zero_basis));
      if(r.formula_like)msg+=QStringLiteral("\nExcelの貼り付け先は文字列形式にしてください。");status->setText(msg);
    });run->setObjectName("rekeyBackupBatchRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("計算結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyBackupBatchCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{output->clear();status->clear();};connect(input,&QPlainTextEdit::textChanged,this,clear);
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    for(auto* q:{src,stored,sent,files,elapsed,storage_before,storage_after})connect(q,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    v->addWidget(Hint(QStringLiteral("容量は30TB、11.01TiB等の単位付き、件数は半角整数、時間はH:MMまたはH:MM:SS（24時間超も可）。TB/GBは10進、TiB/GiBは2進。入力値から約6桁で計算し、削減率のマイナスは増加です。実転送容量は元容量と別列。保存先容量増減は、同じ保存先の前回と今回を入力。増減(TB/TiB)を別表示し、実転送量や削減率とは区別します。空欄・不正・0の分母を推定で埋めず、他の有効な項目は計算します。圧縮・重複排除・通信・バックアップ成功の判定ではありません。元ファイル変更・保存・通信なし。")));v->addStretch();
  }

  void BuildRelativePathCompare(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("異なる共有フォルダ等の選定サンプルについて、相対パス名を照合キーにします。絶対パスや元の行番号は一致条件に含めず、容量・提示ハッシュも任意で比較できます。")));
    auto fields=[v](const char* base_id,const char* source_id,const QString& title){
      auto* base=new QLineEdit;base->setObjectName(base_id);base->setPlaceholderText(title+QStringLiteral(" 基準フォルダ"));
      base->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);v->addWidget(base);
      auto* source=new QPlainTextEdit;source->setObjectName(source_id);source->setPlaceholderText(title+QStringLiteral(" パス一覧（1行1パス）"));
      source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(90);v->addWidget(source,1);
      return std::make_pair(base,source);
    };
    const auto a=fields("rekeyRelativeBaseA","rekeyRelativeSourceA",QStringLiteral("A"));
    const auto b=fields("rekeyRelativeBaseB","rekeyRelativeSourceB",QStringLiteral("B"));
    auto* fold=new QCheckBox(QStringLiteral("半角英字の大小を無視"));fold->setObjectName("rekeyRelativeFold");v->addWidget(fold);
    auto* empty=new QCheckBox(QStringLiteral("空欄の一覧を意図した0件として比較"));empty->setObjectName("rekeyRelativeEmpty");v->addWidget(empty);
    auto* metadata=new QCheckBox(QStringLiteral("バイト数と提示SHA-256も照合（タブ区切り）"));metadata->setObjectName("rekeyRelativeMetadata");v->addWidget(metadata);
    v->addWidget(Hint(QStringLiteral("追加照合時は1行に絶対パス、バイト数、SHA-256をタブで区切ります。容量・ハッシュが不明なら空欄。入力値を比較するだけで、実ファイルの計測やハッシュ計算はしません。")));
    auto* status=Hint(QString());status->setObjectName("rekeyRelativeStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyRelativeOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(110);
    auto* run=Action(v,QStringLiteral("相対パス名を照合"),[=]{
      output->clear();const auto r=rekey_tools::CompareRelativePaths(
        a.second->toPlainText().toUtf8().toStdString(),a.first->text().toUtf8().toStdString(),
        b.second->toPlainText().toUtf8().toStdString(),b.first->text().toUtf8().toStdString(),fold->isChecked(),empty->isChecked(),metadata->isChecked());
      const auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!r.error.empty()){
        status->setText(r.error=="baseA"||r.error=="baseB"?QStringLiteral("A/Bの絶対基準フォルダを確認してください。"):
          r.error=="inputA"||r.error=="inputB"?QStringLiteral("両方の一覧を確認してください。意図的な0件は明示選択できます。"):
          QStringLiteral("入力の文字・上限または結果のサイズを確認してください。"));return;
      }
      output->setPlainText(QString::fromUtf8(r.text.data(),r.text.size()));
      QString msg=QStringLiteral("名称一致 %1 / A一覧のみ %2 / B一覧のみ %3 / 重複要確認 %4").arg(n(r.matched)).arg(n(r.a_only)).arg(n(r.b_only)).arg(n(r.duplicate_keys));
      msg+=QStringLiteral("\nA対象 %1・除外 %2 / B対象 %3・除外 %4").arg(n(r.eligible[0])).arg(n(r.excluded[0])).arg(n(r.eligible[1])).arg(n(r.excluded[1]));
      if(metadata->isChecked()){
        msg+=QStringLiteral("\n容量 一致 %1 / 不一致 %2 / 未確認 %3 / 不正 %4")
          .arg(n(r.size_status[0])).arg(n(r.size_status[1])).arg(n(r.size_status[2])).arg(n(r.size_status[3]));
        msg+=QStringLiteral("\n提示ハッシュ 一致 %1 / 不一致 %2 / 未確認 %3 / 不正 %4")
          .arg(n(r.hash_status[0])).arg(n(r.hash_status[1])).arg(n(r.hash_status[2])).arg(n(r.hash_status[3]));
      }
      if(!r.eligible[0]||!r.eligible[1])msg+=QStringLiteral("\n片側に有効な相対名称がありません。抽出対象を確認してください。");
      if(r.formula_like)msg+=QStringLiteral("\n表計算では貼り付け先を文字列形式に設定してください。");
      status->setText(msg);
    });run->setObjectName("rekeyRelativeRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("照合結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyRelativeCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{output->clear();status->clear();};
    for(auto* field:{a.first,b.first})connect(field,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    for(auto* field:{a.second,b.second})connect(field,&QPlainTextEdit::textChanged,this,clear);
    for(auto* option:{fold,empty,metadata})connect(option,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(status);
    v->addWidget(Hint(QStringLiteral("照合結果は入力された名前と任意メタ情報の比較のみです。ファイルの実測内容・復元の成否・権限・存在は未確認。基準自体、基準外、重複、構文不良を別表示。実ファイルの操作・保存・通信なし。")));
  }

  void BuildJsonTable(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("APIのJSONを貼り付け、オブジェクトの各項目を表へ変換します。大きなID・数値は数値型へ丸めず原文の桁を保持します。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyJsonSource");
    source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setAccessibleName(QStringLiteral("JSON入力"));source->setLineWrapMode(QPlainTextEdit::NoWrap);
    source->setMinimumHeight(120);v->addWidget(source,1);
    auto* types=new QCheckBox(QStringLiteral("型の列も表示（null・空文字・未取得を区別）"));types->setObjectName("rekeyJsonTypes");types->setChecked(true);v->addWidget(types);
    auto* status=Hint(QString());status->setObjectName("rekeyJsonStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyJsonOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto* run=Action(v,QStringLiteral("JSONを表に変換"),[=]{
      output->clear();const auto r=rekey_tools::JsonRecordsToTsv(source->toPlainText().toUtf8().toStdString(),types->isChecked());
      const auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!r.error.empty()){
        status->setText(r.error=="json"?QStringLiteral("JSON形式・重複キー・対応文字・件数を確認してください（UTF-8位置 %1）。").arg(n(r.error_offset)):
          QStringLiteral("最大256KiB・4096行・64項目、出力1MiBです。"));return;
      }
      output->setPlainText(QString::fromUtf8(r.text.data(),r.text.size()));
      QString msg=QStringLiteral("%1件 / %2項目 / null %3 / 未取得 %4").arg(n(r.rows)).arg(n(r.columns)).arg(n(r.nulls)).arg(n(r.missing));
      if(!types->isChecked())msg+=QStringLiteral("\n型なしでは文字列null・nullや空文字・未取得を区別できません。");
      if(r.formula_like)msg+=QStringLiteral("\n式に見える値があります。");
      status->setText(msg);
    });run->setObjectName("rekeyJsonRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyJsonCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{output->clear();status->clear();};
    connect(source,&QPlainTextEdit::textChanged,this,clear);
    connect(types,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(status);
    v->addWidget(Hint(QStringLiteral("先頭のオブジェクトまたはオブジェクトの配列を受け付けます。入れ子はJSON原文のまま。表計算では貼り付け先を文字列形式に設定してください。重複キー・表示不能文字は全体停止。保存・通信なし。")));
  }

  void BuildPathInventory(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("Windowsのドライブ・共有パスを1行ずつ貼り付け、親パス・末尾名・拡張子候補・重複元行を一覧化します。基準フォルダを指定すると、文字列照合で相対パスも表示します。")));
    auto* base=new QLineEdit;base->setObjectName("rekeyPathBase");
    base->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    base->setAccessibleName(QStringLiteral("基準フォルダ（任意）"));base->setPlaceholderText(QStringLiteral("基準フォルダ（任意）"));v->addWidget(base);
    auto* fold=new QCheckBox(QStringLiteral("照合で半角英字の大小を無視する"));fold->setObjectName("rekeyPathFold");v->addWidget(fold);
    auto* capacity=new QCheckBox(QStringLiteral("パス＋バイト数を容量集計"));capacity->setObjectName("rekeyPathCapacity");v->addWidget(capacity);
    auto* group_row=new QHBoxLayout;
    auto* depth=new QSpinBox;depth->setObjectName("rekeyPathCapacityDepth");depth->setRange(0,8);depth->setValue(1);
    depth->setSpecialValueText(QStringLiteral("基準全体"));depth->setPrefix(QStringLiteral("親階層 "));depth->setEnabled(false);group_row->addWidget(depth);
    auto* extensions=new QCheckBox(QStringLiteral("拡張子候補でも分ける"));extensions->setObjectName("rekeyPathCapacityExtension");extensions->setEnabled(false);group_row->addWidget(extensions);v->addLayout(group_row);
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyPathSource");
    source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setAccessibleName(QStringLiteral("パス一覧"));source->setPlaceholderText(QStringLiteral("1行に1パス（引用符付きも可）"));
    source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(110);v->addWidget(source,1);
    auto* status=Hint(QString());status->setObjectName("rekeyPathStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyPathOutput");output->setReadOnly(true);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto* detail=new QPlainTextEdit;detail->setObjectName("rekeyPathCapacityDetail");detail->setReadOnly(true);
    detail->setLineWrapMode(QPlainTextEdit::NoWrap);detail->setMinimumHeight(95);detail->setVisible(false);
    auto* run=Action(v,QStringLiteral("パスを一覧化する"),[=]{
      output->clear();detail->clear();
      if(capacity->isChecked()){
        const auto res=rekey_tools::InventoryPathCapacity(source->toPlainText().toUtf8().toStdString(),base->text().toUtf8().toStdString(),depth->value(),extensions->isChecked(),fold->isChecked());
        if(!res.error.empty()){
          status->setText(res.error=="base"?QStringLiteral("容量集計には有効な基準フォルダが必要です。"):QStringLiteral("入力形式・文字・データ量を確認してください。最大4096行・256KiB。"));return;
        }
        output->setPlainText(QString::fromUtf8(res.summary.data(),res.summary.size()));
        detail->setPlainText(QString::fromUtf8(res.detail.data(),res.detail.size()));
        const auto n=[](size_t x){return static_cast<qulonglong>(x);};
        QString message=QStringLiteral("一意対象 %1 / 容量確認 %2 / 未入力 %3 / 不正 %4 / 重複除外 %5 / その他除外 %6\n既知バイト合計 %7（実使用量ではありません）")
            .arg(n(res.unique)).arg(n(res.known)).arg(n(res.missing)).arg(n(res.invalid_size))
            .arg(n(res.duplicate_rows)).arg(n(res.excluded)).arg(QString::fromStdString(res.total_bytes));
        if(res.formula_like)message+=QStringLiteral("\n式に見える値があります。文字列として貼り付けてください。");
        status->setText(message);return;
      }
      auto res=rekey_tools::InventoryWindowsPaths(source->toPlainText().toUtf8().toStdString(),base->text().toUtf8().toStdString(),fold->isChecked());
      if(!res.error.empty()){
        status->setText(res.error=="base"?QStringLiteral("基準フォルダの形式を確認してください。"):
          QStringLiteral("文字・データ量の上限を確認してください。最大4096行・256KiB、1行4096バイト。"));return;
      }
      output->setPlainText(QString::fromUtf8(res.text.data(),res.text.size()));
      const auto n=[](size_t x){return static_cast<qulonglong>(x);};
      QString msg=QStringLiteral("構文確認 %1行 / 要確認 %2行 / 重複候補 %3行").arg(n(res.valid)).arg(n(res.invalid)).arg(n(res.duplicate));
      if(!base->text().isEmpty())msg+=QStringLiteral(" / 基準内 %1行・基準外 %2行").arg(n(res.below_base)).arg(n(res.outside_base));
      if(res.formula_like)msg+=QStringLiteral("\n表計算では数式化を避けるため貼り付け先を文字列形式に設定してください。");
      status->setText(msg);
    });run->setObjectName("rekeyPathRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("一覧をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyPathCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    v->addWidget(detail,1);
    auto* copy_detail=Action(v,QStringLiteral("元行別の内訳をTSVでコピー"),[this,detail]{if(!detail->toPlainText().isEmpty())CopyText(detail->toPlainText());});
    copy_detail->setObjectName("rekeyPathCapacityDetailCopy");copy_detail->setEnabled(false);copy_detail->setVisible(false);
    connect(detail,&QPlainTextEdit::textChanged,copy_detail,[=]{copy_detail->setEnabled(!detail->toPlainText().isEmpty());});
    auto clear=[=]{output->clear();detail->clear();status->clear();};
    connect(capacity,&QCheckBox::toggled,this,[=](bool on){
      depth->setEnabled(on);extensions->setEnabled(on);detail->setVisible(on);copy_detail->setVisible(on);
      base->setPlaceholderText(on?QStringLiteral("基準フォルダ（必須）"):QStringLiteral("基準フォルダ（任意）"));
      base->setAccessibleName(base->placeholderText());
      run->setText(on?QStringLiteral("容量と件数を集計する"):QStringLiteral("パスを一覧化する"));
      copy->setText(on?QStringLiteral("集計をTSVでコピー"):QStringLiteral("一覧をTSVでコピー"));
      source->setPlaceholderText(on?QStringLiteral("1行にパス＋タブ＋バイト数（例：C:\\Data\\file.zip\t123456）"):QStringLiteral("1行に1パス（引用符付きも可）"));
      clear();
    });
    connect(depth,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    connect(extensions,&QCheckBox::toggled,this,[=](bool){clear();});
    connect(source,&QPlainTextEdit::textChanged,this,clear);
    connect(base,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(fold,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(status);
    v->addWidget(Hint(QStringLiteral("容量集計では指定された数値だけを合計し、相対パス重複は全行除外。0バイトと未入力を区別します。基準直下（階層0では全体）は「.」。パスの存在・ファイル種別・実使用量・実際の同一性は確認しません。元ファイル・保存・通信への操作はありません。")));
  }

  void BuildTableStack(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("2～8つの端末一覧や月次レポートを列名で合わせ、入力順に縦結合します。完全一致した見出しで対応し、各表の元行を残します。")));
    auto* input_a=new QPlainTextEdit;input_a->setObjectName("rekeyStackA");
    auto* input_b=new QPlainTextEdit;input_b->setObjectName("rekeyStackB");
    for(auto* item:{input_a,input_b}){
      item->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      item->setMinimumHeight(90);item->setLineWrapMode(QPlainTextEdit::NoWrap);
    }
    input_a->setAccessibleName(QStringLiteral("表 A"));input_b->setAccessibleName(QStringLiteral("表 B"));
    input_a->setPlaceholderText(QStringLiteral("表 A（先頭行は列名）"));input_b->setPlaceholderText(QStringLiteral("表 B（先頭行は列名）"));
    auto* bar=new QHBoxLayout;
    auto* format_a=new QComboBox;format_a->setObjectName("rekeyStackFormatA");format_a->addItems({QStringLiteral("A: TSV"),QStringLiteral("A: CSV")});
    auto* format_b=new QComboBox;format_b->setObjectName("rekeyStackFormatB");format_b->addItems({QStringLiteral("B: TSV"),QStringLiteral("B: CSV")});
    auto* unite=new QCheckBox(QStringLiteral("一部の表にしかない列も残す"));unite->setObjectName("rekeyStackUnion");
    bar->addWidget(format_a);bar->addWidget(format_b);bar->addWidget(unite);v->addLayout(bar);
    v->addWidget(input_a,1);v->addWidget(input_b,1);
    struct ExtraStackInput {QWidget* box;QPlainTextEdit* text;QComboBox* format;};
    auto extras=std::make_shared<std::vector<ExtraStackInput>>();
    auto* extra_layout=new QVBoxLayout;v->addLayout(extra_layout);
    auto* extra_bar=new QHBoxLayout;v->addLayout(extra_bar);
    auto* add_extra=new QPushButton(QStringLiteral("表を追加（最大8表）"));add_extra->setObjectName("rekeyStackAdd");extra_bar->addWidget(add_extra);
    auto* remove_extra=new QPushButton(QStringLiteral("最後の表を除く"));remove_extra->setObjectName("rekeyStackRemove");remove_extra->setEnabled(false);extra_bar->addWidget(remove_extra);
    auto* coverage=new QCheckBox(QStringLiteral("キーごとの表別出現数を照合"));coverage->setObjectName("rekeyStackCoverage");v->addWidget(coverage);
    auto* coverage_keys=new QPlainTextEdit;coverage_keys->setObjectName("rekeyStackCoverageKeys");coverage_keys->setPlaceholderText(QStringLiteral("照合する列名を1行ずつ（端末名、KB番号など）"));coverage_keys->setMaximumHeight(65);coverage_keys->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);coverage_keys->hide();v->addWidget(coverage_keys);
    auto* coverage_values=new QPlainTextEdit;coverage_values->setObjectName("rekeyStackCoverageValues");coverage_values->setPlaceholderText(QStringLiteral("比較する値の列名（任意、1行ずつ。空欄なら出現数のみ）"));coverage_values->setMaximumHeight(65);coverage_values->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);coverage_values->hide();v->addWidget(coverage_values);
    auto* numeric_fields=new QPlainTextEdit;numeric_fields->setObjectName("rekeyStackNumericFields");numeric_fields->setPlaceholderText(QStringLiteral("数値として比較する列名（任意、上記比較列のうち1行ずつ）"));numeric_fields->setMaximumHeight(55);numeric_fields->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);numeric_fields->hide();v->addWidget(numeric_fields);
    auto* numeric_tolerance=new QLineEdit("0");numeric_tolerance->setObjectName("rekeyStackNumericTolerance");numeric_tolerance->setPlaceholderText(QStringLiteral("最大値−最小値の許容差（同じ単位、初期値0）"));numeric_tolerance->setToolTip(QStringLiteral("全表の最大値−最小値で比較。単位換算は行いません。"));numeric_tolerance->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);numeric_tolerance->hide();v->addWidget(numeric_tolerance);
    auto* coverage_view=new QComboBox;coverage_view->setObjectName("rekeyStackCoverageView");coverage_view->addItems({QStringLiteral("キー別の照合明細"),QStringLiteral("表別の出現・欠落集計"),QStringLiteral("共通・片側の出現パターン"),QStringLiteral("差分・要確認のみ")});coverage_view->hide();v->addWidget(coverage_view);
    auto* status=Hint(QString());status->setObjectName("rekeyStackStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyStackOutput");output->setReadOnly(true);output->setMinimumHeight(100);output->setLineWrapMode(QPlainTextEdit::NoWrap);
    auto* run=Action(v,QStringLiteral("列名で縦結合する"),[=]{
      output->clear();
      if(!extras->empty()||coverage->isChecked()){
        std::vector<QByteArray> bytes;bytes.reserve(8);
        std::vector<bool> csv;csv.reserve(8);
        bytes.push_back(input_a->toPlainText().toUtf8());csv.push_back(format_a->currentIndex()==1);
        bytes.push_back(input_b->toPlainText().toUtf8());csv.push_back(format_b->currentIndex()==1);
        for(const auto& extra:*extras){bytes.push_back(extra.text->toPlainText().toUtf8());csv.push_back(extra.format->currentIndex()==1);}
        std::vector<rekey_tools::ManyStackInput> inputs;
        for(size_t i=0;i<bytes.size();++i)inputs.push_back({std::string_view(bytes[i].constData(),bytes[i].size()),csv[i]});
        if(coverage->isChecked()){
          rekey_tools::TableRow keys;
          for(const auto& key:coverage_keys->toPlainText().split('\n'))keys.push_back(key.toUtf8().toStdString());
          rekey_tools::TableRow values;
          if(!coverage_values->toPlainText().isEmpty())for(const auto& key:coverage_values->toPlainText().split('\n'))values.push_back(key.toUtf8().toStdString());
          rekey_tools::TableRow numeric;
          if(!numeric_fields->toPlainText().isEmpty())for(const auto& key:numeric_fields->toPlainText().split('\n'))numeric.push_back(key.toUtf8().toStdString());
          const auto r=rekey_tools::CoverManyTables(inputs,keys,values,numeric,numeric_tolerance->text().toUtf8().toStdString());
          if(!r.error.empty()){status->setText(QStringLiteral("照合列・表 %1・%2 レコードの入力を確認（%3）").arg(r.error_source?QString(QChar::fromLatin1('A'+r.error_source-1)):QStringLiteral("全体")).arg(qulonglong(r.error_row)).arg(QString::fromStdString(r.error)));return;}
          if(coverage_view->currentIndex()==3&&r.issue_limit){status->setText(QStringLiteral("要確認 %1行：結果が大きすぎます。照合対象を絞って再実行してください。").arg(qulonglong(r.issues)));return;}
          const auto& shown=coverage_view->currentIndex()==1?r.summary_text:coverage_view->currentIndex()==2?r.pattern_text:coverage_view->currentIndex()==3?r.issue_text:r.text;
          output->setPlainText(QString::fromUtf8(shown.data(),shown.size()));
          QString msg=QStringLiteral("キー %1 / 全表 %2 / 一部 %3 / 重複キー %4 / 空欄キー行 %5").arg(qulonglong(r.keys)).arg(qulonglong(r.all)).arg(qulonglong(r.partial)).arg(qulonglong(r.duplicates)).arg(qulonglong(r.blank));
          if(!values.empty())msg+=QStringLiteral("\n値比較：一致 %1 / 差分 %2 / 保留 %3（重複・未出現・空欄・数値不正は判定しない）").arg(qulonglong(r.value_equal)).arg(qulonglong(r.value_changed)).arg(qulonglong(r.value_held));
          if(!numeric.empty())msg+=QStringLiteral("\n許容範囲内 %1（最大値−最小値、単位換算なし）").arg(qulonglong(r.value_within));
          msg+=QStringLiteral("\n要確認 %1行（未出現・重複・差分・値保留・空欄キー）").arg(qulonglong(r.issues));
          if(r.formula_like)msg+=QStringLiteral("\n式に見える項目があります。貼り付け先を文字列に設定してください。");
          status->setText(msg);return;
        }
        const auto r=rekey_tools::StackManyTables(inputs,unite->isChecked());
        QString msg;
        if(r.error.empty()){
          output->setPlainText(QString::fromUtf8(r.text.data(),r.text.size()));
          msg=QStringLiteral("%1表 / 合計 %2行 / 列が存在しない補足空欄 %3セル").arg(qulonglong(r.sources.size())).arg(qulonglong(r.rows)).arg(qulonglong(r.missing_cells));
        }else if(r.error=="schema")msg=QStringLiteral("列名集合が異なります。一部の表にしかない列も残す場合だけ明示選択してください。");
        else{status->setText(QStringLiteral("表 %1 の %2レコード：入力形式・見出し・列数・制限を確認（%3）").arg(r.error_source?QString(QChar::fromLatin1('A'+r.error_source-1)):QStringLiteral("全体")).arg(qulonglong(r.error_row)).arg(QString::fromStdString(r.error)));return;}
        for(size_t i=0;i<r.sources.size();++i){
          const auto& source=r.sources[i];QStringList missing;for(const auto& name:source.absent_columns)missing.append(QString::fromStdString(name));
          msg+=QStringLiteral("\n表 %1：%2行 / 存在しない列：%3").arg(QChar::fromLatin1('A'+i)).arg(qulonglong(source.rows)).arg(missing.isEmpty()?QStringLiteral("なし"):missing.join(QStringLiteral(" / ")));
        }
        if(r.formula_like)msg+=QStringLiteral("\n式に見える項目があります。貼り付け先を文字列に設定してください。");
        status->setText(msg);return;
      }
      rekey_tools::TableStackOptions o;o.csv_a=format_a->currentIndex()==1;o.csv_b=format_b->currentIndex()==1;o.allow_union=unite->isChecked();
      auto r=rekey_tools::StackTables(input_a->toPlainText().toUtf8().toStdString(),input_b->toPlainText().toUtf8().toStdString(),o);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      auto names=[](const rekey_tools::TableRow& list){
        QStringList labels;for(const auto& name:list)labels.append(QString::fromUtf8(name.data(),name.size()));
        return labels.isEmpty()?QStringLiteral("なし"):labels.join(QStringLiteral(" / "));
      };
      QString diff=QStringLiteral("\nAのみの列：%1\nBのみの列：%2").arg(names(r.only_a),names(r.only_b));
      if(!r.error.empty()){
        QString msg=QStringLiteral("入力形式または結果の上限を確認してください。");
        if(r.error=="schema")msg=QStringLiteral("列名の集合が異なります。「片側にしかない列も残す」を明示選択できます。")+diff;
        else if(r.error=="header")msg=QStringLiteral("表 %1 の先頭行に空欄または重複した列名があります。").arg(QChar::fromLatin1(r.error_input));
        else if(r.error=="rectangle")msg=QStringLiteral("表 %1 の%2レコード目の列数が異なります。").arg(QChar::fromLatin1(r.error_input)).arg(n(r.error_row));
        else if(r.error=="empty")msg=QStringLiteral("両方の表にデータ行がありません。");
        else if(r.error_input!='-')msg+=QStringLiteral(" 表 %1").arg(QChar::fromLatin1(r.error_input));
        status->setText(msg);return;
      }
      output->setPlainText(QString::fromUtf8(r.text.data(),r.text.size()));
      QString msg=QStringLiteral("A %1行 ＋ B %2行 / 存在しない列の補足空欄 %3セル").arg(n(r.rows_a)).arg(n(r.rows_b)).arg(n(r.missing_cells));
      if(!r.only_a.empty()||!r.only_b.empty())msg+=diff;
      if(r.formula_like)msg+=QStringLiteral("\n式に見える項目があります。貼り付け先を文字列に設定してください。");
      status->setText(msg);
    });run->setObjectName("rekeyStackRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("結合結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setEnabled(false);copy->setObjectName("rekeyStackCopy");
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{output->clear();status->clear();};
    connect(coverage,&QCheckBox::toggled,this,[=](bool checked){coverage_keys->setVisible(checked);coverage_values->setVisible(checked);numeric_fields->setVisible(checked);numeric_tolerance->setVisible(checked);coverage_view->setVisible(checked);unite->setEnabled(!checked);run->setText(checked?QStringLiteral("キーの表別出現数を照合"):QStringLiteral("列名で縦結合する"));copy->setText(checked?QStringLiteral("照合結果をTSVでコピー"):QStringLiteral("結合結果をTSVでコピー"));clear();});
    connect(coverage_keys,&QPlainTextEdit::textChanged,this,clear);
    connect(coverage_values,&QPlainTextEdit::textChanged,this,clear);
    connect(numeric_fields,&QPlainTextEdit::textChanged,this,clear);
    connect(numeric_tolerance,&QLineEdit::textChanged,this,clear);
    connect(coverage_view,qOverload<int>(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    for(auto* item:{input_a,input_b})connect(item,&QPlainTextEdit::textChanged,this,clear);
    for(auto* format:{format_a,format_b})connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    connect(unite,&QCheckBox::toggled,this,[=](bool){clear();});
    connect(add_extra,&QPushButton::clicked,this,[=]{
      if(extras->size()>=6)return;
      const QString name=QString(QChar::fromLatin1('C'+extras->size()));
      auto* box=new QWidget;auto* layout=new QVBoxLayout(box);layout->setContentsMargins(0,0,0,0);
      auto* format=new QComboBox;format->setObjectName(QStringLiteral("rekeyStackFormat")+name);format->addItems({name+QStringLiteral(": TSV"),name+QStringLiteral(": CSV")});layout->addWidget(format);
      auto* source=new QPlainTextEdit;source->setObjectName(QStringLiteral("rekeyStack")+name);source->setPlaceholderText(QStringLiteral("表 %1（先頭行は列名）").arg(name));source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);source->setMinimumHeight(90);source->setLineWrapMode(QPlainTextEdit::NoWrap);layout->addWidget(source);
      extra_layout->addWidget(box);extras->push_back({box,source,format});
      connect(source,&QPlainTextEdit::textChanged,this,clear);connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
      add_extra->setEnabled(extras->size()<6);remove_extra->setEnabled(true);clear();
    });
    connect(remove_extra,&QPushButton::clicked,this,[=]{
      if(extras->empty())return;
      auto item=extras->back();extras->pop_back();extra_layout->removeWidget(item.box);item.box->hide();item.box->deleteLater();
      add_extra->setEnabled(true);remove_extra->setEnabled(!extras->empty());clear();
    });
    v->addWidget(status);v->addWidget(Hint(QStringLiteral("列名は大小文字や空白を含め完全一致。重複行・先頭ゼロ・元セルを保持し、入力元・元レコード番号を追加します。列が存在しない場合の補足空欄と元の空欄は入力元・列一覧から区別できます。保存・通信・元表の変更なし。")));
  }

  void BuildUnpivot(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("端末一覧の曜日別・月別・項目別などの横長表を、キー・項目・値が1行ずつ並ぶ縦長表に変換します。元レコード番号と列番号で出典を残します。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyUnpivotSource");source->setAccessibleName(QStringLiteral("変換する横持ち表"));
    source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);source->setPlaceholderText(QStringLiteral("Excel等の表を貼り付け"));source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(110);v->addWidget(source,1);
    auto* bar=new QHBoxLayout;
    auto* format=new QComboBox;format->setObjectName("rekeyUnpivotFormat");format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});bar->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭行は列名"));header->setObjectName("rekeyUnpivotHeader");header->setChecked(true);bar->addWidget(header);
    auto* skip=new QCheckBox(QStringLiteral("空欄を除外する"));skip->setObjectName("rekeyUnpivotSkip");bar->addWidget(skip);v->addLayout(bar);
    auto keyfield=[v](const char* label,const char* id,const char* value){
      auto* row=new QHBoxLayout;row->addWidget(new QLabel(Str(label)));
      auto* edit=new QLineEdit(Str(value));edit->setObjectName(id);edit->setAccessibleName(Str(label));row->addWidget(edit,1);v->addLayout(row);return edit;
    };
    auto* keys=keyfield("残すキー列（例 1,2）","rekeyUnpivotKeys","1");
    auto* cols=keyfield("縦にする列（空欄は残り全列）","rekeyUnpivotColumns","");
    auto* status=Hint(QString());status->setObjectName("rekeyUnpivotStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyUnpivotOutput");output->setAccessibleName(QStringLiteral("縦持ち変換の結果"));output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(100);
    auto* run=Action(v,QStringLiteral("縦持ちに変換する"),[=]{
      output->clear();rekey_tools::TableUnpivotOptions o;
      o.csv=format->currentIndex()==1;o.header=header->isChecked();o.skip_empty=skip->isChecked();
      o.id_columns=keys->text().toUtf8().toStdString();o.value_columns=cols->text().toUtf8().toStdString();
      const auto bytes=source->toPlainText().toUtf8();const auto r=rekey_tools::UnpivotTable(std::string_view(bytes.constData(),bytes.size()),o);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!r.error.empty()){
        QString msg=QStringLiteral("列番号・表の形式を確認してください。");
        if(r.error=="overlap")msg=QStringLiteral("キー列と縦にする列が重複しています。");
        else if(r.error=="rectangle")msg=QStringLiteral("%1レコード目の列数が異なります。").arg(n(r.error_row));
        else if(r.error=="columns")msg=QStringLiteral("縦にする列を1～64個指定してください。");
        else if(r.error=="keys")msg=QStringLiteral("キー列は重複なしの1～16列、または空欄です。");
        else if(r.error=="limit")msg=QStringLiteral("結果が大きすぎます。元の表または対象の列を絞ってください。");
        status->setText(msg);return;
      }
      output->setPlainText(QString::fromUtf8(r.text.data(),r.text.size()));
      QString msg=QStringLiteral("元 %1レコード × 対象 %2列 → %3行 / 除外空欄 %4").arg(n(r.input_rows)).arg(n(r.value_columns)).arg(n(r.rows)).arg(n(r.skipped));
      if(r.formula_like)msg+=QStringLiteral("\n式に見える項目があります。貼り付け先を文字列に設定してください。");
      status->setText(msg);
    });run->setObjectName("rekeyUnpivotRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("変換結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyUnpivotCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{output->clear();status->clear();};
    connect(source,&QPlainTextEdit::textChanged,this,clear);
    for(auto* item:{keys,cols})connect(item,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    for(auto* item:{header,skip})connect(item,&QCheckBox::toggled,this,[=](bool){clear();});
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    v->addWidget(status);v->addWidget(Hint(QStringLiteral("キーの重複、列名の重複、先頭ゼロ、空欄をそのまま保持します。元レコードは見出しを含む1始まりのレコード番号で、引用符内の改行は数えません。空欄除外は明示選択時のみ。元データの変更・保存・通信はしません。")));
  }

  void BuildColumnProfile(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("台帳・CSVを点検する前に、列ごとの空欄、値の重複、一意キー候補、文字列の形式を一括で集計します。元データは変更しません。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyProfileSource");
    source->setAccessibleName(QStringLiteral("元の表"));source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("端末ID\t状態\tIP\n001\t完了\t192.0.2.1\n002\t完了\t192.0.2.2\n003\t\t192.0.2.3"));source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(110);v->addWidget(source,1);
    auto* format=new QComboBox;format->setObjectName("rekeyProfileFormat");format->addItems({QStringLiteral("TSV（タブ）"),QStringLiteral("CSV（カンマ）")});v->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭行を見出しとして扱う"));header->setObjectName("rekeyProfileHeader");header->setChecked(true);v->addWidget(header);
    auto* key_columns=new QLineEdit;key_columns->setObjectName("rekeyProfileKeyColumns");
    key_columns->setPlaceholderText(QStringLiteral("例：1,2,4（任意・最大8列）"));
    key_columns->setAccessibleName(QStringLiteral("複合キーの調査対象列番号"));
    v->addWidget(Hint(QStringLiteral("複合キー候補：調べたい列番号をカンマ区切りで指定（2～8列）。2列・3列の組合せを照合します。")));v->addWidget(key_columns);
    auto* view=new QComboBox;view->setObjectName("rekeyProfileView");view->addItems({QStringLiteral("列ごとの集計"),QStringLiteral("空欄・重複値の元レコード"),QStringLiteral("複合キー候補（2～3列）"),QStringLiteral("選択キー：欠損・重複行"),QStringLiteral("選択キー：全行の判定")});v->addWidget(view);
    auto* combo=new QComboBox;combo->setObjectName("rekeyProfileKeyChoice");combo->setAccessibleName(QStringLiteral("詳細を確認する複合キー"));combo->setEnabled(false);v->addWidget(combo);
    auto* detail_status=Hint(QString());detail_status->setObjectName("rekeyProfileKeyStatus");detail_status->setTextFormat(Qt::PlainText);v->addWidget(detail_status);
    auto* status=Hint(QString());status->setObjectName("rekeyProfileStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyProfileOutput");output->setAccessibleName(QStringLiteral("列の点検結果"));output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(110);
    auto result=std::make_shared<rekey_tools::ColumnProfileResult>();
    auto keys=std::make_shared<rekey_tools::CompositeKeyResult>();
    auto show=[=]{
      const int index=view->currentIndex();
      combo->setVisible(index>=3);detail_status->setVisible(index>=3);
      detail_status->clear();
      if(index<3){
        const auto& txt=index==0?result->summary:index==1?result->details:keys->text;
        output->setPlainText(QString::fromUtf8(txt.data(),txt.size()));return;
      }
      if(keys->observations.empty()||combo->currentIndex()<0){output->clear();return;}
      const auto audit=rekey_tools::AuditCompositeKey(source->toPlainText().toUtf8().toStdString(),format->currentIndex()==1,header->isChecked(),combo->currentData().toString().toUtf8().toStdString());
      if(!audit.error.empty()){output->clear();detail_status->setText(QStringLiteral("詳細を表示できません（%1）").arg(QString::fromStdString(audit.error)));return;}
      const auto& txt=index==3?audit.issues:audit.all;
      output->setPlainText(QString::fromUtf8(txt.data(),txt.size()));
      QString msg=QStringLiteral("キー欠損 %1行 / 重複 %2組・%3行。重複組は先頭の元レコード番号で識別。").arg(static_cast<qulonglong>(audit.blank_rows)).arg(static_cast<qulonglong>(audit.duplicate_groups)).arg(static_cast<qulonglong>(audit.duplicate_rows));
      if(audit.formula_like)msg+=QStringLiteral("\n式に見える値があります。表計算では文字列形式を使用。");
      detail_status->setText(msg);
    };
    combo->hide();detail_status->hide();
    auto* run=Action(v,QStringLiteral("全列を集計"),[=]{
      *result=rekey_tools::ProfileColumns(source->toPlainText().toUtf8().toStdString(),format->currentIndex()==1,header->isChecked());
      *keys={};
      if(result->error.empty()&&!key_columns->text().trimmed().isEmpty())
        *keys=rekey_tools::InspectCompositeKeys(source->toPlainText().toUtf8().toStdString(),format->currentIndex()==1,header->isChecked(),key_columns->text().toUtf8().toStdString());
      {
        const QSignalBlocker blocker(combo);combo->clear();
        for(const auto& key:keys->observations){
          QStringList parts;for(size_t c:key.columns)parts.push_back(QString::number(static_cast<qulonglong>(c)));
          const QString spec=parts.join(",");
          combo->addItem(QStringLiteral("列 %1（欠損 %2 / 重複 %3行）").arg(spec).arg(static_cast<qulonglong>(key.blank_rows)).arg(static_cast<qulonglong>(key.duplicate_rows)),spec);
        }
        combo->setEnabled(combo->count()>0);
      }
      show();
      const auto& r=*result;auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!r.error.empty()){status->setText(QStringLiteral("集計停止：表の形式・列数・上限を確認（%1 / %2レコード）").arg(QString::fromStdString(r.error)).arg(n(r.error_row)));return;}
      QString msg=QStringLiteral("%1データ行 × %2列 / 一意キー候補 %3列 / 重複値 %4組 / 空欄・空白 %5組").arg(n(r.rows)).arg(n(r.columns.size())).arg(n(r.key_candidates)).arg(n(r.duplicate_groups)).arg(n(r.blank_groups));
      if(!keys->error.empty())msg+=QStringLiteral("\n複合キーの列番号を確認してください（2～8列、重複不可）。");
      else if(!keys->observations.empty())msg+=QStringLiteral("\n複合キー：%1組を点検 / 最小候補 %2組（貼付範囲のみ）").arg(n(keys->observations.size())).arg(n(keys->minimal_candidates));
      if(r.detail_over_limit)msg+=QStringLiteral("\n詳細が上限を超えました。集計は全件、詳細は表を分割して再実行してください。");
      if(r.formula_like)msg+=QStringLiteral("\n式に見える値があります。表計算へ貼る場合は文字列形式を使用してください。");
      status->setText(msg);
    });run->setObjectName("rekeyProfileRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyProfileCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    connect(combo,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};*keys={};const QSignalBlocker blocker(combo);combo->clear();combo->setEnabled(false);output->clear();status->clear();detail_status->clear();};
    connect(key_columns,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(source,&QPlainTextEdit::textChanged,this,clear);connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    v->addWidget(Hint(QStringLiteral("完全一致で数え、空文字と空白のみを別集計します。一意キーは貼り付け範囲の2行以上でのみ候補とし、実際の主キーとは断定しません。各形式の件数は重なることがあります。元レコード番号は見出しを含む1始まり、引用符内の改行は数えません。複合キー候補は欠損がなく、より少ない列の組合せで一意にならないものだけです。選択した組合せの欠損・重複行（または全行）を、元レコード番号・全元列付きで確認できます。通信・保存・自動修正なし。")));
  }

  void BuildTerminology(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("報告書・手順書・議事録などに混在する表記を、自分で指定した対照表だけでまとめて統一します。原文に競合する箇所は変更しません。")));
    auto* original=new QPlainTextEdit;original->setObjectName("rekeyTermOriginal");original->setAccessibleName(QStringLiteral("元の文章"));
    original->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);original->setPlaceholderText(QStringLiteral("Fortigateの設定を更新しました。Fortigate-01は端末名です。"));original->setMinimumHeight(105);v->addWidget(original,1);
    auto* rules=new QPlainTextEdit;rules->setObjectName("rekeyTermRules");rules->setAccessibleName(QStringLiteral("用語の対照表（TSV）"));
    rules->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);rules->setLineWrapMode(QPlainTextEdit::NoWrap);rules->setMinimumHeight(90);
    rules->setPlainText(QStringLiteral("元の用語\t統一後\t一致方法\nFortiGate\tFortiGate\t全半角・大小無視\nハイパーバックアップ\tHyper Backup\t文字列"));
    v->addWidget(Hint(QStringLiteral("対照表：先頭行は 元の用語 / 統一後 / 一致方法。単語＝完全一致、大小無視＝英字の大小を無視、全半角無視＝英数字の幅を無視、全半角・大小無視＝両方、文字列＝日本語などの部分一致。")));v->addWidget(rules,1);
    auto* preset=new QComboBox;preset->setObjectName("rekeyTermPreset");preset->setAccessibleName(QStringLiteral("保存済み対照表"));
    auto* name=new QLineEdit;name->setObjectName("rekeyTermPresetName");name->setPlaceholderText(QStringLiteral("対照表名（例：業務用語）"));name->setMaxLength(40);
    auto* load=new QPushButton(QStringLiteral("読込"));load->setObjectName("rekeyTermPresetLoad");
    auto* save=new QPushButton(QStringLiteral("登録 / 選択中を更新"));save->setObjectName("rekeyTermPresetSave");
    auto* remove=new QPushButton(QStringLiteral("削除"));remove->setObjectName("rekeyTermPresetRemove");
    auto* rule_copy=new QPushButton(QStringLiteral("対照表をコピー"));rule_copy->setObjectName("rekeyTermPresetCopy");
    auto* preset_status=Hint(QString());preset_status->setObjectName("rekeyTermPresetStatus");preset_status->setTextFormat(Qt::PlainText);
    auto* controls=new QHBoxLayout;controls->addWidget(preset,1);controls->addWidget(load);controls->addWidget(remove);v->addLayout(controls);
    auto* save_row=new QHBoxLayout;save_row->addWidget(name,1);save_row->addWidget(save);save_row->addWidget(rule_copy);v->addLayout(save_row);
    v->addWidget(preset_status);
    const auto refresh_presets=[=,this](const QString& selection){
      const QSignalBlocker blocker(preset);preset->clear();preset->addItem(QStringLiteral("保存済み対照表を選択"),-1);
      for(int i=0;i<draft_.terminology_presets.size();++i)
        preset->addItem(draft_.terminology_presets.at(i).toObject().value("name").toString(),i);
      const int picked=selection.isEmpty()?0:preset->findText(selection,Qt::MatchExactly);
      preset->setCurrentIndex(qMax(0,picked));const bool chosen=preset->currentIndex()>0;load->setEnabled(chosen);remove->setEnabled(chosen);
    };
    refresh_presets({});
    connect(preset,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int i){
      load->setEnabled(i>0);remove->setEnabled(i>0);preset_status->clear();
    });
    connect(load,&QPushButton::clicked,this,[=,this]{
      const int i=preset->currentData().toInt();if(i<0||i>=draft_.terminology_presets.size())return;
      const auto row=draft_.terminology_presets.at(i).toObject();
      rules->setPlainText(row.value("rules").toString());name->setText(row.value("name").toString());
      preset_status->setText(QStringLiteral("対照表を読み込みました。原文・保存済み対照表は変更していません。"));
    });
    connect(save,&QPushButton::clicked,this,[=,this]{
      const auto title=name->text();const auto table=rules->toPlainText();
      auto next=draft_.terminology_presets;int existing=-1;
      for(int i=0;i<next.size();++i)if(next.at(i).toObject().value("name").toString()==title){existing=i;break;}
      if(existing>=0&&preset->currentData().toInt()!=existing){preset_status->setText(QStringLiteral("同名があります。更新する対照表を明示選択してください。"));return;}
      const QJsonObject value{{"name",title},{"rules",table}};
      if(existing>=0)next.replace(existing,value);else next.append(value);
      const auto validated=tools_panel::CanonicalTerminologyPresets(next);
      if(validated!=next){preset_status->setText(QStringLiteral("登録できません。名称、対照表、8件・合計256KiBの上限を確認してください。"));return;}
      draft_.terminology_presets=validated;refresh_presets(title);
      preset_status->setText(QStringLiteral("設定変更案に登録しました。設定に戻って適用すると保存されます。原文は保存しません。"));
    });
    connect(remove,&QPushButton::clicked,this,[=,this]{
      const int i=preset->currentData().toInt();if(i<0||i>=draft_.terminology_presets.size())return;
      draft_.terminology_presets.removeAt(i);refresh_presets({});name->clear();
      preset_status->setText(QStringLiteral("設定変更案から削除しました。設定変更を破棄すれば元に戻ります。"));
    });
    connect(rule_copy,&QPushButton::clicked,this,[=,this]{
      const QString table=rules->toPlainText();
      if(tools_panel::CanonicalTerminologyPresets(QJsonArray{QJsonObject{{"name","copy"},{"rules",table}}}).isEmpty()){
        preset_status->setText(QStringLiteral("対照表の形式を確認してください。"));return;
      }
      CopyText(table);preset_status->setText(QStringLiteral("対照表をコピーしました。原文はコピーしていません。"));
    });
    v->addWidget(Hint(QStringLiteral("保存対象は明示登録した対照表だけです。最大8件。読込は対照表欄のみを置換し、元の文章・自動変換辞書に影響しません。")));
    auto* view=new QComboBox;view->setObjectName("rekeyTermView");view->addItems({QStringLiteral("統一案（原文は変更しません）"),QStringLiteral("適用・保留位置"),QStringLiteral("ルール別集計")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyTermStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyTermOutput");output->setReadOnly(true);output->setMinimumHeight(100);
    auto result=std::make_shared<rekey_tools::TerminologyResult>();
    auto show=[=]{const auto& text=view->currentIndex()==0?result->text:view->currentIndex()==1?result->audit:result->summary;
      output->setLineWrapMode(view->currentIndex()==0?QPlainTextEdit::WidgetWidth:QPlainTextEdit::NoWrap);
      output->setPlainText(QString::fromUtf8(text.data(),text.size()));};
    auto* run=Action(v,QStringLiteral("用語統一案を作成"),[=]{
      *result=rekey_tools::NormalizeTerminology(original->toPlainText().toUtf8().toStdString(),rules->toPlainText().toUtf8().toStdString());show();
      auto n=[](size_t v){return static_cast<qulonglong>(v);};const auto& r=*result;
      if(!r.error.empty()){status->setText(QStringLiteral("処理を停止：元の文字列・対照表・一致方法・上限を確認（%1 / %2行）").arg(QString::fromStdString(r.error)).arg(n(r.error_row)));return;}
      QString text=QStringLiteral("適用案 %1件 / 既に統一済み %2件 / 競合候補 %3件（%4箇所は原文を保持）").arg(n(r.applied)).arg(n(r.unchanged)).arg(n(r.held)).arg(n(r.conflict_groups));
      if(r.formula_like)text+=QStringLiteral("\n監査表を表計算へ貼る際は文字列形式にしてください。");
      status->setText(text);
    });run->setObjectName("rekeyTermRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の統一案・監査表をコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyTermCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(original,&QPlainTextEdit::textChanged,this,clear);connect(rules,&QPlainTextEdit::textChanged,this,clear);
    v->addWidget(Hint(QStringLiteral("例：単語指定と幅・大小の無視は Fortigate-01、ＦｏｒｔｉＧａｔｅ－01、URL、ファイル名の一部を避けます。原文の表記・ルール指定を監査表に分けます。文字列指定は部分一致を許すため原文を確認してください。置換後を再処理せず、重なる候補は全部保留。行番号は貼り付けた文章（1始まり）、文字位置はUnicode文字単位。自動置換・辞書登録・原文保存・通信なし。")));v->addStretch();
  }

  void BuildRecoveryPoints(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("復元したい時刻の直前に存在する記録を、A（例：Hyper Backup）とB（例：スナップショット）で別々に照合します。記録は実際の復元成功を保証しません。")));
    auto input=[=](const char* id,const QString& label,const QString& example){
      v->addWidget(Hint(label));auto* e=new QPlainTextEdit;e->setObjectName(id);
      e->setAccessibleName(label);e->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      e->setPlaceholderText(example);e->setLineWrapMode(QPlainTextEdit::NoWrap);e->setMinimumHeight(60);v->addWidget(e,1);return e;
    };
    auto* targets=input("rekeyRecoveryTargets",QStringLiteral("希望時刻（1行1時刻・見出しなし）"),QStringLiteral("2026-12-24 16:35:00"));
    auto* a=input("rekeyRecoveryA",QStringLiteral("Aの取得済み記録時刻（例：Hyper Backup）"),QStringLiteral("2026-12-24 02:00:00"));
    auto* b=input("rekeyRecoveryB",QStringLiteral("Bの取得済み記録時刻（例：スナップショット）"),QStringLiteral("2026-12-24 16:00:00"));
    auto* form=new QFormLayout;
    auto* zone=new QComboBox;zone->setObjectName("rekeyRecoveryZone");zone->addItems({QStringLiteral("時差指定必須"),QStringLiteral("時差なしはJST"),QStringLiteral("時差なしはUTC")});zone->setCurrentIndex(1);form->addRow(QStringLiteral("時差の扱い"),zone);
    auto* max_a=new QSpinBox;max_a->setObjectName("rekeyRecoveryMaxA");max_a->setRange(0,527040);max_a->setValue(1440);form->addRow(QStringLiteral("A 記録との差の上限（分）"),max_a);
    auto* max_b=new QSpinBox;max_b->setObjectName("rekeyRecoveryMaxB");max_b->setRange(0,527040);max_b->setValue(60);form->addRow(QStringLiteral("B 記録との差の上限（分）"),max_b);
    auto role_input=[=](const char* id,const QString& label){
      auto* role=new QComboBox;role->setObjectName(id);
      for(auto x:rekey_tools::kRecoveryClockRoles)role->addItem(QString::fromUtf8(x.data(),x.size()));
      form->addRow(label,role);return role;
    };
    auto* role_a=role_input("rekeyRecoveryRoleA",QStringLiteral("A 時刻の種類"));
    auto* role_b=role_input("rekeyRecoveryRoleB",QStringLiteral("B 時刻の種類"));
    v->addLayout(form);
    AddExportPresets(v,"recovery",{zone,max_a,max_b,role_a,role_b});
    auto* view=new QComboBox;view->setObjectName("rekeyRecoveryView");view->addItems({QStringLiteral("希望時刻と候補記録の比較"),QStringLiteral("全元記録の確認"),QStringLiteral("共有用の候補時刻説明文"),QStringLiteral("観測範囲と最大記録間隔"),QStringLiteral("各記録間隔の一覧")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyRecoveryStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyRecoveryOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(100);
    auto result=std::make_shared<rekey_tools::RecoveryPointResult>();
    auto show=[=]{const auto& s=view->currentIndex()==0?result->text:view->currentIndex()==1?result->audit:view->currentIndex()==2?result->report:view->currentIndex()==3?result->coverage:result->gaps;output->setPlainText(QString::fromUtf8(s.data(),s.size()));};
    auto* run=Action(v,QStringLiteral("各希望時刻の直前記録を照合"),[=]{
      rekey_tools::RecoveryPointOptions o;o.zone=zone->currentIndex();o.max_age_minutes={max_a->value(),max_b->value()};
      o.clock_roles={role_a->currentIndex(),role_b->currentIndex()};
      *result=rekey_tools::CompareRecoveryPoints(targets->toPlainText().toUtf8().toStdString(),a->toPlainText().toUtf8().toStdString(),b->toPlainText().toUtf8().toStdString(),o);
      const auto& r=*result;show();
      auto n=[](size_t v){return static_cast<qulonglong>(v);};
      if(!r.error.empty()){status->setText(QStringLiteral("照合を停止：1行1時刻・上限をご確認ください（%1 / %2行）").arg(QString::fromStdString(r.error)).arg(n(r.error_row)));return;}
      QString text=QStringLiteral("希望 %1件 / 時刻不正 %2件。貼付記録だけの照合です。").arg(n(r.targets)).arg(n(r.invalid_targets));
      for(size_t k=0;k<2;++k)text+=QStringLiteral("\n%1：記録 %2 / 不正 %3 / 同時刻重複 %4 / 指定差以内 %5 / 超過 %6 / 以前なし %7 / 複数候補 %8")
        .arg(QString::fromStdString(rekey_tools::RecoveryClockLabel(k,o.clock_roles[k]))).arg(n(r.valid[k])).arg(n(r.invalid[k])).arg(n(r.duplicates[k])).arg(n(r.within[k])).arg(n(r.older[k])).arg(n(r.missing[k])).arg(n(r.ties[k]));
      if(r.formula_like)text+=QStringLiteral("\n貼り付け先を文字列形式にしてください。");
      status->setText(text);
    });run->setObjectName("rekeyRecoveryRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の結果をコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeyRecoveryCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    auto clear=[=]{*result={};output->clear();status->clear();};
    for(auto* t:{targets,a,b})connect(t,&QPlainTextEdit::textChanged,this,clear);
    for(auto* t:{max_a,max_b})connect(t,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    for(auto* t:{zone,role_a,role_b})connect(t,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    v->addWidget(Hint(QStringLiteral("A/Bの種類は利用者が明示選択します。バックアップ保存先のスナップショットは保存先の保護時点であり、元データの版の時刻や実際の復元可能時刻とは別です。希望より後の記録は候補にしません。元時刻、差、元行、同時刻重複、不正行を確認できます。希望時刻が空でも、貼付時刻の最古・最新・最大間隔・指定差上限を超えた区間を確認できます。長い観測間隔は欠落や復元不可を断定するものではありません。記録なしは復元不可と断定しません。実際に現在残っている世代・バックアップの内容・復元検証は別途確認してください。入力の自動保存・通信・復元操作なし。")));
    v->addStretch();
  }

  void BuildBatchPhrases(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("台帳の各行から連絡文・作業報告の下書きを作ります。列名と {{rekey-input:列名}} を完全一致で対応させ、作成済み本文を1件ずつ確認できます。送信機能はありません。")));
    auto* format=new QComboBox;format->setObjectName("rekeyBatchPhraseFormat");
    format->addItems({QStringLiteral("TSV（Excel貼り付け）"),QStringLiteral("CSV")});v->addWidget(format);
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyBatchPhraseSource");
    source->setAccessibleName(QStringLiteral("差し込む表（先頭は列名）"));
    source->setPlaceholderText(QStringLiteral("端末名\t対応日\t備考\nDEMO-PC\t2027/01/12\t再起動後の確認"));
    source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);source->setMinimumHeight(100);source->setLineWrapMode(QPlainTextEdit::NoWrap);v->addWidget(source,1);
    auto* pattern=new QPlainTextEdit;pattern->setObjectName("rekeyBatchPhrasePattern");
    pattern->setAccessibleName(QStringLiteral("差し込み文のテンプレート"));
    pattern->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);pattern->setMinimumHeight(95);
    pattern->setPlaceholderText(QStringLiteral("対象：{{rekey-input:端末名}}\n対応日：{{rekey-input:対応日}}\n備考：{{rekey-input:備考}}"));
    v->addWidget(pattern,1);
    auto* row=new QComboBox;row->setObjectName("rekeyBatchPhraseRow");row->setAccessibleName(QStringLiteral("下書きの元レコード"));row->setEnabled(false);
    auto* status=Hint(QString());status->setObjectName("rekeyBatchPhraseStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyBatchPhraseOutput");output->setReadOnly(true);output->setMinimumHeight(100);
    auto result=std::make_shared<rekey_tools::BatchPhraseResult>();
    auto* copy=Action(v,QStringLiteral("選択中の下書きをコピー"),[this,row,result]{
      const int i=row->currentIndex();if(i>=0&&static_cast<size_t>(i)<result->rows.size()&&result->rows[i].issue.empty()&&!result->rows[i].text.empty())
        CopyText(QString::fromStdString(result->rows[i].text));
    });copy->setObjectName("rekeyBatchPhraseCopy");copy->setEnabled(false);
    auto* all=Action(v,QStringLiteral("全行の状態・本文をTSVでコピー"),[this,result]{if(!result->tsv.empty())CopyText(QString::fromStdString(result->tsv));});
    all->setObjectName("rekeyBatchPhraseCopyAll");all->setEnabled(false);
    auto show=[=]{
      int i=row->currentIndex();output->clear();copy->setEnabled(false);
      if(i<0||static_cast<size_t>(i)>=result->rows.size())return;
      const auto& item=result->rows[i];
      if(item.issue.empty()){output->setPlainText(QString::fromStdString(item.text));copy->setEnabled(!item.text.empty());}
      else output->setPlainText(QStringLiteral("下書き未作成\n確認：")+QString::fromStdString(item.issue));
    };
    auto clear=[=]{*result={};row->clear();row->setEnabled(false);status->clear();output->clear();copy->setEnabled(false);all->setEnabled(false);};
    auto* run=Action(v,QStringLiteral("行ごとに下書きを作成"),[=]{
      clear();
      *result=rekey_tools::MergeBatchPhrases(source->toPlainText().toUtf8().toStdString(),format->currentIndex()==1,
          pattern->toPlainText().toUtf8().toStdString(),rekey_tools::LocalTemplateClock());
      if(!result->error.empty()){
        QString msg=QStringLiteral("入力形式・列名・上限を確認してください。");
        if(result->error=="fields"||result->error=="template")msg=QStringLiteral("有効なテンプレートと明示差し込み欄が必要です。");
        else if(result->error=="missing_header")msg=QStringLiteral("必要な元列がありません：")+QString::fromStdString(result->missing_field);
        else if(result->error=="headers")msg=QStringLiteral("元表の列名が空欄・不正・重複しています。");
        else if(result->error=="rectangle")msg=QStringLiteral("元表の列数が行によって異なります。");
        else if(result->error=="output_limit")msg=QStringLiteral("出力上限を超えました。対象を分割してください。");
        status->setText(msg);return;
      }
      for(const auto& item:result->rows)row->addItem(QStringLiteral("元レコード %1：%2").arg(static_cast<qulonglong>(item.row)).arg(item.issue.empty()?QStringLiteral("作成済"):QStringLiteral("要確認")));
      row->setEnabled(!result->rows.empty());all->setEnabled(!result->tsv.empty());show();
      QString msg=QStringLiteral("作成 %1件 / 空欄 %2件 / 不正 %3件。全件を確認してからコピーしてください。")
          .arg(static_cast<qulonglong>(result->generated)).arg(static_cast<qulonglong>(result->missing)).arg(static_cast<qulonglong>(result->invalid));
      if(result->formula_like)msg+=QStringLiteral(" 式に見える本文があります。Excelは文字列形式へ貼り付けてください。");
      status->setText(msg);
    });run->setObjectName("rekeyBatchPhraseRun");
    // Move action buttons after the preview without changing their handlers.
    v->removeWidget(copy);v->removeWidget(all);v->addWidget(status);v->addWidget(row);v->addWidget(output,1);
    v->addWidget(copy);v->addWidget(all);
    connect(row,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    connect(source,&QPlainTextEdit::textChanged,this,clear);connect(pattern,&QPlainTextEdit::textChanged,this,clear);
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    v->addWidget(Hint(QStringLiteral("同じ列名は1列だけ。空欄や不正値の行は本文を生成しません。表の元レコード順、先頭ゼロ、引用符内改行を保持。時計変数は生成時の同じ時刻を使用し、セル内の変数は文字列のままです。入力や結果の自動保存・通信・送信・自動コピーなし。")));
    v->addStretch();
  }

  void BuildSchemaMapping(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("CSV・TSVの列名を基準に、毎回同じ提出用の列順・列名に整えます。元表の行順・セル内容を保持。列がない場合と元の空欄は監査表で区別します。")));
    auto* format=new QComboBox;format->setObjectName("rekeySchemaFormat");format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});v->addWidget(format);
    auto* source=new QPlainTextEdit;source->setObjectName("rekeySchemaSource");source->setAccessibleName(QStringLiteral("元表（先頭行は列名）"));source->setPlaceholderText(QStringLiteral("元表を貼り付け：端末名\t資産番号\tIP\nPC-01\t0001\t192.0.2.1"));source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(100);v->addWidget(source,1);
    auto* rules=new QPlainTextEdit;rules->setObjectName("rekeySchemaRules");rules->setAccessibleName(QStringLiteral("列対応表（TSV）"));rules->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);rules->setLineWrapMode(QPlainTextEdit::NoWrap);rules->setMinimumHeight(115);
    rules->setPlainText(QStringLiteral("出力列名\t種別\t元列名または固定値\n管理番号\t列\t資産番号\nPC名\t列\t端末名\nIPアドレス\t任意列\tIP\n備考\t空欄\t"));
    v->addWidget(Hint(QStringLiteral("列対応表（タブ区切り）：列＝必須、任意列＝無い場合だけ空欄、候補列／任意候補列＝別名を | で区切る（2列以上該当は中止）、固定＝全行に指定文字、空欄＝明示空欄。列番号＝番号|現在の見出し（例 3|判定）。完全一致。出力列名は一意。")));v->addWidget(rules,1);
    auto* status=Hint(QString());status->setObjectName("rekeySchemaStatus");status->setTextFormat(Qt::PlainText);
    auto* view=new QComboBox;view->setObjectName("rekeySchemaView");view->addItems({QStringLiteral("標準化した表"),QStringLiteral("列対応・欠落・未使用監査")});v->addWidget(view);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeySchemaOutput");output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(100);
    auto result=std::make_shared<rekey_tools::TableSchemaResult>();
    auto show=[=]{const auto& text=view->currentIndex()==0?result->text:result->audit;output->setPlainText(QString::fromUtf8(text.data(),text.size()));};
    auto* run=Action(v,QStringLiteral("標準化する"),[=]{
      *result=rekey_tools::StandardizeTable(source->toPlainText().toUtf8().toStdString(),rules->toPlainText().toUtf8().toStdString(),format->currentIndex()==1);
      show();auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!result->error.empty()){
        QString message=QStringLiteral("入力形式・列名・上限を確認してください。");
        if(result->error=="missing_required")message=QStringLiteral("対応表の必須元列がありません。出力を停止しました。");
        else if(result->error=="ambiguous_alias")message=QStringLiteral("候補列が複数存在します。どの元列を使うか決めてください。出力を停止しました。");
        else if(result->error=="alias_names")message=QStringLiteral("候補列名は1〜8個、空欄・重複なしで指定してください。");
        else if(result->error=="position_rule")message=QStringLiteral("列番号は1始まりの実在する番号|元の見出しで指定してください。");
        else if(result->error=="position_header")message=QStringLiteral("指定した列番号の見出しが一致しません。元表と対応表を確認してください。");
        else if(result->error=="source_header")message=QStringLiteral("元表の列名が空欄または重複しています。列番号ひな形を使い、必要な列を目視で確認して指定してください。");
        else if(result->error=="mapping_header")message=QStringLiteral("対応表の見出しは指定の3列にしてください。");
        else if(result->error=="rectangle")message=QStringLiteral("元表の列数が一致しません。");
        status->setText(message+QStringLiteral("（%1 / %2行）").arg(QChar::fromLatin1(result->error_input)).arg(n(result->error_row)));return;
      }
      status->setText(QStringLiteral("%1行 / %2列 / 任意列の欠落 %3列（%4セル） / 未使用元列 %5列\nExcelへの貼り付け先は文字列形式に設定してください。").arg(n(result->rows)).arg(n(result->cols)).arg(n(result->missing_columns)).arg(n(result->missing_cells)).arg(n(result->unused)));
    });run->setObjectName("rekeySchemaRun");
    auto* starter=Action(v,QStringLiteral("元表の列名から対応表ひな形を作る"),[=]{
      *result=rekey_tools::SchemaTemplateFromTable(source->toPlainText().toUtf8().toStdString(),format->currentIndex()==1);
      view->setCurrentIndex(0);show();
      if(!result->error.empty()){status->setText(QStringLiteral("ひな形を作成できません。元表の列名・列数・形式を確認してください。"));return;}
      status->setText(QStringLiteral("対応表ひな形 %1列。既存対応表は変更していません。表示をコピーし、必要な部分を編集して対応表に貼り付けてください。").arg(static_cast<qulonglong>(result->cols)));
    });starter->setObjectName("rekeySchemaStarter");
    auto* by_position=Action(v,QStringLiteral("元列番号から確認用ひな形を作る"),[=]{
      *result=rekey_tools::SchemaTemplateFromTable(source->toPlainText().toUtf8().toStdString(),format->currentIndex()==1,true);
      view->setCurrentIndex(0);show();
      if(!result->error.empty()){status->setText(QStringLiteral("ひな形を作成できません。元表の列数・形式を確認してください。"));return;}
      status->setText(QStringLiteral("列番号ひな形 %1列。重複・空欄見出しもそのまま記録。必要な列を確認して出力列名を編集し、対応表へ貼り付けてください。").arg(static_cast<qulonglong>(result->cols)));
    });by_position->setObjectName("rekeySchemaPositionStarter");
    v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の表をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});copy->setObjectName("rekeySchemaCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(source,&QPlainTextEdit::textChanged,this,clear);connect(rules,&QPlainTextEdit::textChanged,this,clear);
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show();});
    v->addWidget(Hint(QStringLiteral("元見出しに重複・空欄がある場合、すべての元列を列番号|現在の見出しで明示する場合のみ許可します。見出しが同じ列の入れ替わりは自動判別できないため、毎回列順と内容を確認してください。名前での照合に自動変更しません。監査表で元番号と未使用列を確認できます。")));
    v->addWidget(Hint(QStringLiteral("元表と対応表は変更・保存・通信しません。定型の対応表は自分で控えて再利用できます。空欄・先頭ゼロ・長いID・引用セルをそのまま保持し、数式は実行しません。")));v->addStretch();
  }

  void BuildColumnTransform(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("元の列を残したまま、結合・分割・文字置換・表記統一・空欄補完を行った列を右側に追加します。表記統一で同じ値になる異なる元表記も確認できます。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyColumnSource");
    source->setAccessibleName(QStringLiteral("加工する表"));source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("Excel等の表を貼り付け"));source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(110);v->addWidget(source,1);
    auto* bar=new QHBoxLayout;
    auto* format=new QComboBox;format->setObjectName("rekeyColumnFormat");format->addItems({QStringLiteral("TSV"),QStringLiteral("CSV")});bar->addWidget(format);
    auto* header=new QCheckBox(QStringLiteral("先頭行は列名"));header->setChecked(true);bar->addWidget(header);
    auto* mode=new QComboBox;mode->setObjectName("rekeyColumnMode");mode->setAccessibleName(QStringLiteral("列加工の方法"));
    mode->addItems({QStringLiteral("結合"),QStringLiteral("分割"),QStringLiteral("文字置換"),QStringLiteral("表記統一（照合用）"),QStringLiteral("空欄補完（上の値）")});bar->addWidget(mode);v->addLayout(bar);
    auto edit=[v](const char* name,const char* id,const char* value){
      auto* row=new QHBoxLayout;row->addWidget(new QLabel(Str(name)));
      auto* field=new QLineEdit(Str(value));field->setObjectName(id);field->setAccessibleName(Str(name));
      field->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);row->addWidget(field,1);v->addLayout(row);return field;
    };
    auto* columns=edit("列番号（1,3など）","rekeyColumnNumbers","1,2");
    auto* separator=edit("区切り・検索文字","rekeyColumnSeparator","-");
    auto* replacement=edit("置換後の文字","rekeyColumnReplacement","");replacement->setEnabled(false);
    auto* heading=edit("新しい列名","rekeyColumnHeading","加工");
    auto* fill_group=new QWidget;auto* fg=new QFormLayout(fill_group);fg->setContentsMargins(0,0,0,0);
    auto* fill_cols=new QLineEdit;fill_cols->setObjectName("rekeyColumnFillGroups");fill_cols->setPlaceholderText(QStringLiteral("例：1,3（空欄なら全体）"));fill_cols->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    fg->addRow(QStringLiteral("区分列（任意）"),fill_cols);fg->addRow(Hint(QStringLiteral("結合セルなどの空欄に、同じ連続区分内の直前の元値を候補として表示します。元行番号も出力します。全体の空白行・区分不明で区切ります。")));
    fill_group->hide();v->addWidget(fill_group);
    auto* norm=new QWidget;auto* opts=new QVBoxLayout(norm);opts->setContentsMargins(0,0,0,0);
    auto* trim=new QCheckBox(QStringLiteral("前後の半角・全角空白、タブを除く"));trim->setObjectName("rekeyColumnNormTrim");trim->setChecked(true);opts->addWidget(trim);
    auto* width=new QCheckBox(QStringLiteral("全角英数字・記号・空白を半角にする"));width->setObjectName("rekeyColumnNormWidth");width->setChecked(true);opts->addWidget(width);
    auto* lower=new QCheckBox(QStringLiteral("ASCII英大文字を小文字にする"));lower->setObjectName("rekeyColumnNormLower");opts->addWidget(lower);
    norm->hide();v->addWidget(norm);
    auto* split_row=new QHBoxLayout;split_row->addWidget(new QLabel(QStringLiteral("分割後の列数")));
    auto* parts=new QSpinBox;parts->setObjectName("rekeyColumnParts");parts->setRange(2,16);parts->setValue(2);parts->setEnabled(false);split_row->addWidget(parts);v->addLayout(split_row);
    auto* status=Hint(QString());status->setObjectName("rekeyColumnStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyColumnOutput");output->setAccessibleName(QStringLiteral("加工済みの表"));output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(100);
    auto* run=Action(v,QStringLiteral("列を加工する"),[=]{
      output->clear();rekey_tools::ColumnTransformOptions o;
      o.csv=format->currentIndex()==1;o.header=header->isChecked();o.mode=static_cast<rekey_tools::ColumnTransformMode>(mode->currentIndex());
      o.columns=columns->text().toUtf8().toStdString();o.separator=separator->text().toUtf8().toStdString();o.replacement=replacement->text().toUtf8().toStdString();o.heading=heading->text().toUtf8().toStdString();o.parts=parts->value();o.normalize_mask=(trim->isChecked()?1u:0u)|(width->isChecked()?2u:0u)|(lower->isChecked()?4u:0u);o.fill_groups=fill_cols->text().toUtf8().toStdString();
      const auto bytes=source->toPlainText().toUtf8();const auto r=rekey_tools::TransformColumns(std::string_view(bytes.constData(),bytes.size()),o);
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(!r.error.empty()){
        QString msg=QStringLiteral("表の区切り、列番号、入力制限を確認してください。");
        if(r.error=="split_overflow")msg=QStringLiteral("%1行目：指定列数を超える分割結果があります。列数を増やしてください。").arg(n(r.error_row));
        else if(r.error=="parts")msg=QStringLiteral("分割は元の1列のみ指定してください。");
        else if(r.error=="separator")msg=QStringLiteral("分割・置換には空でない検索文字が必要です。");
        else if(r.error=="normalize")msg=QStringLiteral("表記統一の方法を1つ以上選択してください。");
        else if(r.error=="fill_groups")msg=QStringLiteral("区分には補完対象と異なる実在列を指定してください。");
        else if(r.error=="rectangle")msg=QStringLiteral("%1行目の列数が異なります。").arg(n(r.error_row));
        status->setText(msg);return;
      }
      output->setPlainText(QString::fromUtf8(r.text.data(),r.text.size()));
      QString msg=QStringLiteral("%1行・%2列（元のセルは保持）").arg(n(r.rows)).arg(n(r.cols));
      if(r.padded)msg+=QStringLiteral(" / 不足分割の空欄 %1").arg(n(r.padded));
      if(mode->currentIndex()==2)msg+=QStringLiteral(" / 変化した加工セル %1").arg(n(r.changed));
      if(mode->currentIndex()==3)msg+=QStringLiteral(" / 加工 %1セル / 表記統合 %2組（%3セル） / 空欄化 %4セル").arg(n(r.changed)).arg(n(r.collision_groups)).arg(n(r.collision_cells)).arg(n(r.blanked));
      if(mode->currentIndex()==4)msg+=QStringLiteral(" / 補完候補 %1セル / 未補完 %2セル / 区切り・区分不明 %3行").arg(n(r.filled)).arg(n(r.fill_held)).arg(n(r.fill_barriers));
      if(r.formula_like)msg+=QStringLiteral("\n式に見える項目があります。貼り付け先を文字列に設定してください。");
      status->setText(msg);
    });run->setObjectName("rekeyColumnRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("加工結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyColumnCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{output->clear();status->clear();};
    connect(source,&QPlainTextEdit::textChanged,this,clear);
    for(auto* item:{columns,separator,replacement,heading,fill_cols})connect(item,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    connect(parts,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    for(auto* item:{trim,width,lower})connect(item,&QCheckBox::toggled,this,[=](bool){clear();});
    connect(mode,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int i){parts->setEnabled(i==1);replacement->setEnabled(i==2);separator->setEnabled(i<3);norm->setVisible(i==3);fill_group->setVisible(i==4);clear();});
    v->addWidget(status);v->addWidget(Hint(QStringLiteral("結合は空欄も保持し、表示用ラベルに使います。台帳照合では連結せず元の列を複合キーに指定してください。分割は元に戻せるとは限りません。指定列数を超えると全体を停止、不足は空欄。置換は文字列の完全な部分一致。表記統一は選択した方法だけを適用し、異なる元の値が同じ加工値になる列は「表記統合・要確認」を表示します。空欄補完は元表を残し、元の論理行番号（見出しを含む）を付けます。区分列を指定したときは値が完全一致する連続した行だけ候補を作成し、空欄に見えても空白文字のあるセルは保持します。行の削除や結合はしません。カナ・漢字、改行、IDの先頭ゼロは保持します。Excelの貼り付け先は文字列形式を選択してください。入力と結果は保存・通信しません。")));
  }

  void BuildTableLookup(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("Aの端末一覧へBの資産台帳などから部署・管理情報を追加します。列追加ではAの全行を保持。両方向の差分ではAのみ・Bのみ・重複・空白キーをまとめて確認できます。")));
    struct Input {QPlainTextEdit* text;QComboBox* format;QLineEdit* keys;};
    auto* inputs=new QHBoxLayout;
    auto make=[inputs](const char* name,const char* prefix){
      auto* box=new QVBoxLayout;box->addWidget(new QLabel(Str(name)));
      auto* format=new QComboBox;format->setObjectName(QString::fromLatin1(prefix)+"Format");
      format->addItems({QStringLiteral("TSV（タブ区切り）"),QStringLiteral("CSV")});box->addWidget(format);
      auto* keys=new QLineEdit("1");keys->setObjectName(QString::fromLatin1(prefix)+"Keys");
      keys->setAccessibleName(Str(name)+QStringLiteral(" キー列番号"));box->addWidget(new QLabel(QStringLiteral("キー列（例 1,3）")));box->addWidget(keys);
      auto* text=new QPlainTextEdit;text->setObjectName(QString::fromLatin1(prefix)+"Text");
      text->setAccessibleName(Str(name));text->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      text->setPlaceholderText(QStringLiteral("表を貼り付け"));text->setLineWrapMode(QPlainTextEdit::NoWrap);text->setMinimumHeight(110);box->addWidget(text,1);
      inputs->addLayout(box,1);return Input{text,format,keys};
    };
    const auto a=make("A（元の一覧）","rekeyLookupA"),b=make("B（参照台帳）","rekeyLookupB");
    v->addLayout(inputs,1);
    auto* header=new QCheckBox(QStringLiteral("両方の先頭行は列名"));header->setObjectName("rekeyLookupHeader");header->setChecked(true);v->addWidget(header);
    auto* result_mode=new QComboBox;result_mode->setObjectName("rekeyLookupMode");
    result_mode->setAccessibleName(QStringLiteral("台帳照合の方式"));
    result_mode->addItems({QStringLiteral("AにBの列を追加"),QStringLiteral("両方向の差分だけ（Aのみ / Bのみ / 要確認）"),QStringLiteral("表記ゆれ候補（反映なし）")});v->addWidget(result_mode);
    auto* columns=new QLineEdit("2");columns->setObjectName("rekeyLookupColumns");columns->setAccessibleName(QStringLiteral("Bから追加する列番号"));
    v->addWidget(new QLabel(QStringLiteral("Bから追加する列（例 2,4,5）")));v->addWidget(columns);
    auto* norm_audit=new QWidget;auto* norm_opt=new QVBoxLayout(norm_audit);norm_opt->setContentsMargins(0,0,0,0);
    auto* audit_trim=new QCheckBox(QStringLiteral("前後の空白・タブを除く"));audit_trim->setObjectName("rekeyLookupNormTrim");audit_trim->setChecked(true);norm_opt->addWidget(audit_trim);
    auto* audit_width=new QCheckBox(QStringLiteral("全角英数字・記号・空白を半角に"));audit_width->setObjectName("rekeyLookupNormWidth");audit_width->setChecked(true);norm_opt->addWidget(audit_width);
    auto* audit_lower=new QCheckBox(QStringLiteral("ASCII英大文字を小文字に"));audit_lower->setObjectName("rekeyLookupNormLower");norm_opt->addWidget(audit_lower);
    norm_opt->addWidget(Hint(QStringLiteral("候補は照合の参考です。元のキー・行番号を確認してから判断してください。異なる値を自動で結合しません。 元キー・加工キーの見出しにはA/Bの列番号、1対1の表記差と各行の加工内容を表示します。共有・未割当端末の利用者は別途確認してください。")));
    norm_audit->hide();v->addWidget(norm_audit);
    auto* status=Hint(QString());status->setObjectName("rekeyLookupStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyLookupOutput");output->setAccessibleName(QStringLiteral("照合結果の表"));
    output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(120);
    auto* run=Action(v,QStringLiteral("台帳を照合する"),[=]{
      output->clear();rekey_tools::TableLookupOptions o;
      o.csv_a=a.format->currentIndex()==1;o.csv_b=b.format->currentIndex()==1;o.header=header->isChecked();
      o.keys_a=a.keys->text().toUtf8().toStdString();o.keys_b=b.keys->text().toUtf8().toStdString();
      o.columns_b=columns->text().toUtf8().toStdString();
      const auto x=a.text->toPlainText().toUtf8(),y=b.text->toPlainText().toUtf8();
      auto n=[](size_t x){return static_cast<qulonglong>(x);};
      if(result_mode->currentIndex()==2){
        const unsigned mask=(audit_trim->isChecked()?1u:0u)|(audit_width->isChecked()?2u:0u)|(audit_lower->isChecked()?4u:0u);
        const auto r=rekey_tools::AuditNormalizedKeys(std::string_view(x.constData(),x.size()),std::string_view(y.constData(),y.size()),o,mask);
        if(!r.error.empty()){
          status->setText(r.error=="normalize"?QStringLiteral("表記統一の方法を1つ以上指定してください。"):r.error=="keys"?QStringLiteral("A・Bの対応するキー列を確認してください。"):QStringLiteral("入力形式・大きさを確認してください。問題行：%1").arg(n(r.error_row)));return;
        }
        output->setPlainText(QString::fromUtf8(r.text.data(),r.text.size()));
        QString msg=QStringLiteral("表記ゆれ候補（反映なし）\nA %1行 / B %2行（全元レコードを表示）\n完全一致 %3組 / 表記ゆれ候補 %4組 / 重複・衝突 %5組\nAのみ %6組 / Bのみ %7組 / 空白キー A %8行 B %9行")
          .arg(n(r.a_rows)).arg(n(r.b_rows)).arg(n(r.exact)).arg(n(r.candidates)).arg(n(r.ambiguous)).arg(n(r.a_only)).arg(n(r.b_only)).arg(n(r.blank_a)).arg(n(r.blank_b));
        if(r.formula_like)msg+=QStringLiteral("\n式に見える項目があります。貼り付け先を文字列に設定してください。");
        status->setText(msg);return;
      }
      if(result_mode->currentIndex()==1){
        const auto r=rekey_tools::ReconcileTable(std::string_view(x.constData(),x.size()),std::string_view(y.constData(),y.size()),o);
        if(!r.error.empty()){
          status->setText(r.error=="keys"?QStringLiteral("A・Bの対応するキー列を確認してください。"):QStringLiteral("入力形式・大きさを確認してください。問題行：%1").arg(n(r.error_row)));return;
        }
        output->setPlainText(QString::fromUtf8(r.text.data(),r.text.size()));
        QString msg=QStringLiteral("A %1行 / B %2行\nAのみ %3 / Bのみ %4 / 一意に一致 %5 / 重複要確認 %6キー\n空白キー A %7行 / B %8行")
          .arg(n(r.a_rows)).arg(n(r.b_rows)).arg(n(r.a_only)).arg(n(r.b_only)).arg(n(r.shared)).arg(n(r.ambiguous)).arg(n(r.blank_a)).arg(n(r.blank_b));
        if(r.formula_like)msg+=QStringLiteral("\n式に見える項目があります。貼り付け先を文字列に設定してください。");
        status->setText(msg);return;
      }
      const auto r=rekey_tools::LookupTable(std::string_view(x.constData(),x.size()),std::string_view(y.constData(),y.size()),o);
      if(!r.error.empty()){
        QString msg=QStringLiteral("入力表の形式または大きさを確認してください。");
        if(r.error=="keys")msg=QStringLiteral("A・Bのキー列を1～8個、同じ個数・対応順で重複なく指定してください。");
        else if(r.error=="columns")msg=QStringLiteral("Bの追加列番号を1～64個、重複なく指定してください。");
        else if(r.error=="width"||r.error=="limit")msg=QStringLiteral("出力が大きすぎます。範囲を絞ってください。");
        else if(r.error=="A:empty")msg=QStringLiteral("Aにデータ行がありません。");
        else if(r.error.ends_with(":rectangle"))msg=QStringLiteral("%1の%2行目の列数が異なります。").arg(r.error.starts_with("A:")?QStringLiteral("A"):QStringLiteral("B")).arg(n(r.error_row));
        status->setText(msg);return;
      }
      output->setPlainText(QString::fromUtf8(r.text.data(),r.text.size()));
      QString msg=QStringLiteral("A %1行保持：一致 %2 / 未一致 %3 / B重複 %4 / 空白キー %5\nB側の重複キー行 %6 / 空白キー行 %7")
        .arg(n(r.rows)).arg(n(r.matched)).arg(n(r.not_found)).arg(n(r.ambiguous)).arg(n(r.blank)).arg(n(r.master_duplicate_rows)).arg(n(r.master_blank));
      if(r.formula_like)msg+=QStringLiteral("\n式に見える値があります。Excelでは文字列として貼り付けてください。");
      status->setText(msg);
    });run->setObjectName("rekeyLookupRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("照合結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyLookupCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{output->clear();status->clear();};
    for(auto side:{a,b}){
      connect(side.text,&QPlainTextEdit::textChanged,this,clear);
      connect(side.keys,&QLineEdit::textChanged,this,[=](const QString&){clear();});
      connect(side.format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    }
    connect(columns,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    for(auto* check:{audit_trim,audit_width,audit_lower})connect(check,&QCheckBox::toggled,this,[=](bool){clear();});
    connect(result_mode,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int mode){columns->setEnabled(mode==0);norm_audit->setVisible(mode==2);clear();});
    connect(header,&QCheckBox::toggled,this,[=](bool){clear();});
    v->addWidget(status);v->addWidget(Hint(QStringLiteral("列追加・両方向の差分は大小文字・先頭ゼロ・前後の空白を含め完全一致。表記ゆれ候補は選択した加工だけ行い、全元レコードのキーと行番号を表示。どちらかが重複・衝突した組は自動選択しません。空白キーは照合しません。列追加時はBの重複を選ばずAの行を保持。両方向では重複キーを不足扱いせず、件数と入力行を別記。Excelへ貼る前にID列を文字列形式に設定してください（先頭ゼロや16桁以上のID保護）。元の表は変更・保存・通信しません。")));v->addStretch();
  }
  void BuildTableQuery(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("CSV・TSVから必要な列を選び、条件で絞り込み、正確な順序で並べ替えできます。元の列番号で指定します。")));
    auto* format=new QComboBox;format->setObjectName("rekeyQueryFormat");
    format->addItems({QStringLiteral("TSV（タブ区切り）"),QStringLiteral("CSV")});
    auto* header=new QCheckBox(QStringLiteral("先頭行は列名（条件・並べ替えの対象外）"));
    header->setObjectName("rekeyQueryHeader");header->setChecked(true);v->addWidget(format);v->addWidget(header);
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyQuerySource");
    source->setAccessibleName(QStringLiteral("元の表"));
    source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("表を貼り付け（CSV・TSV）"));
    source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(100);v->addWidget(source,1);
    auto* columns=new QLineEdit;columns->setObjectName("rekeyQueryColumns");
    columns->setAccessibleName(QStringLiteral("出力列番号"));
    columns->setPlaceholderText(QStringLiteral("出力列：例 3,1,5（空欄なら全列）"));v->addWidget(columns);
    auto* filter=new QComboBox;filter->setObjectName("rekeyQueryFilter");
    filter->addItems({QStringLiteral("絞り込みなし"),QStringLiteral("完全一致"),QStringLiteral("含む"),
      QStringLiteral("完全不一致"),QStringLiteral("空欄のみ"),QStringLiteral("空欄以外"),
      QStringLiteral("数値 以上"),QStringLiteral("数値 以下"),QStringLiteral("数値 より大きい"),QStringLiteral("数値 未満")});
    auto* fc=new QSpinBox;fc->setObjectName("rekeyQueryFilterColumn");fc->setRange(1,256);fc->setPrefix(QStringLiteral("条件列 "));
    auto* term=new QLineEdit;term->setObjectName("rekeyQueryTerm");
    term->setAccessibleName(QStringLiteral("一致させる文字列"));term->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    term->setPlaceholderText(QStringLiteral("条件の文字列（大文字小文字を区別）"));
    auto* frow=new QHBoxLayout;frow->addWidget(fc);frow->addWidget(filter,1);v->addLayout(frow);v->addWidget(term);
    auto* more=new QCheckBox(QStringLiteral("複数条件（最大4つ）"));more->setObjectName("rekeyQueryMore");
    v->addWidget(more);
    auto* extra=new QWidget;auto* ebox=new QVBoxLayout(extra);ebox->setContentsMargins(0,0,0,0);
    auto* logic=new QComboBox;logic->setObjectName("rekeyQueryLogic");
    logic->addItems({QStringLiteral("すべての条件に一致（AND）"),QStringLiteral("いずれかに一致（OR）")});ebox->addWidget(logic);
    struct ConditionWidgets {QComboBox* mode;QSpinBox* col;QLineEdit* term;};
    std::array<ConditionWidgets,3> others{};
    for(size_t i=0;i<others.size();++i){
      const auto n=QString::number(int(i)+2);auto* row=new QHBoxLayout;
      auto* c=new QSpinBox;c->setRange(1,256);c->setPrefix(QStringLiteral("条件列 "));c->setObjectName(QStringLiteral("rekeyQueryExtraCol")+n);
      auto* mode=new QComboBox;mode->setObjectName(QStringLiteral("rekeyQueryExtraMode")+n);
      for(int j=0;j<filter->count();++j)mode->addItem(filter->itemText(j));
      auto* value=new QLineEdit;value->setObjectName(QStringLiteral("rekeyQueryExtraTerm")+n);
      value->setAccessibleName(QStringLiteral("条件")+n+QStringLiteral(" の値"));value->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      value->setPlaceholderText(QStringLiteral("文字列または10進数"));
      row->addWidget(c);row->addWidget(mode,1);ebox->addLayout(row);ebox->addWidget(value);
      others[i]={mode,c,value};
    }
    extra->setVisible(false);v->addWidget(extra);
    auto* sort=new QComboBox;sort->setObjectName("rekeyQuerySort");
    sort->addItems({QStringLiteral("元の行順"),QStringLiteral("文字列 昇順（文字コード順）"),
      QStringLiteral("文字列 降順"),QStringLiteral("数値 昇順"),QStringLiteral("数値 降順")});
    auto* sc=new QSpinBox;sc->setObjectName("rekeyQuerySortColumn");sc->setRange(1,256);sc->setPrefix(QStringLiteral("順序列 "));
    auto* srow=new QHBoxLayout;srow->addWidget(sc);srow->addWidget(sort,1);v->addLayout(srow);
    auto* more_sort=new QCheckBox(QStringLiteral("複数の並べ替え（最大4列・優先順）"));more_sort->setObjectName("rekeyQueryMoreSort");v->addWidget(more_sort);
    auto* sort_extra=new QWidget;auto* sort_box=new QVBoxLayout(sort_extra);sort_box->setContentsMargins(0,0,0,0);
    struct SortWidgets {QSpinBox* col;QComboBox* mode;};
    std::array<SortWidgets,3> other_sorts{};
    for(size_t i=0;i<other_sorts.size();++i){
      auto suffix=QString::number(int(i)+2);auto* row=new QHBoxLayout;
      auto* col=new QSpinBox;col->setRange(1,256);col->setPrefix(QStringLiteral("優先")+suffix+QStringLiteral(" 列 "));
      col->setObjectName(QStringLiteral("rekeyQuerySortCol")+suffix);
      auto* mode=new QComboBox;mode->setObjectName(QStringLiteral("rekeyQuerySortMode")+suffix);
      mode->addItem(QStringLiteral("使用しない"));
      for(int j=1;j<sort->count();++j)mode->addItem(sort->itemText(j));
      row->addWidget(col);row->addWidget(mode,1);sort_box->addLayout(row);other_sorts[i]={col,mode};
    }
    sort_extra->hide();v->addWidget(sort_extra);
    auto* status=Hint(QString());status->setObjectName("rekeyQueryStatus");
    auto* view=new QComboBox;view->setObjectName("rekeyQueryView");
    view->setAccessibleName(QStringLiteral("抽出結果の表示"));
    view->addItems({QStringLiteral("条件で抽出した表"),QStringLiteral("全元行の条件判定・出力先")});
    v->addWidget(view);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyQueryOutput");
    output->setAccessibleName(QStringLiteral("抽出結果"));output->setReadOnly(true);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(110);
    auto result=std::make_shared<rekey_tools::TableQueryResult>();
    auto ready=std::make_shared<bool>(false);
    auto show=[result,ready,view,output,status]{
      if(!*ready)return;
      const bool audit=view->currentIndex()==1;
      const auto& value=audit?result->audit:result->text;
      output->setPlainText(QString::fromUtf8(value.data(),value.size()));
      QString msg=QStringLiteral("データ %1行 → %2行 / %3列").arg(static_cast<qulonglong>(result->input_rows)).arg(static_cast<qulonglong>(result->rows)).arg(static_cast<qulonglong>(result->cols));
      if(result->rows==0)msg+=QStringLiteral("\n条件に一致するデータ行はありません。");
      if(audit&&result->audit_limited)msg+=QStringLiteral("\n判定表が上限を超えました。抽出結果は表示できます。");
      if(audit?result->audit_formula_like:result->formula_like)msg+=QStringLiteral("\n式に見える値があります。Excelでは文字列として貼り付けてください。");
      status->setText(msg);
    };
    auto* run=Action(v,QStringLiteral("条件で抽出する"),[source,format,header,columns,filter,fc,term,sort,sc,output,status,more,logic,others,more_sort,other_sorts,result,ready,show]{
      output->clear();*ready=false;*result={};rekey_tools::TableQueryOptions o;
      o.csv=format->currentIndex()==1;o.header=header->isChecked();o.columns=columns->text().toUtf8().toStdString();
      auto condition=[](QComboBox* mode,QSpinBox* col,QLineEdit* val){
        return rekey_tools::TableQueryCondition{static_cast<rekey_tools::QueryConditionMode>(mode->currentIndex()),
          static_cast<size_t>(col->value()),val->text().toUtf8().toStdString()};
      };
      o.conditions.push_back(condition(filter,fc,term));
      if(more->isChecked()){
        o.any_condition=logic->currentIndex()==1;
        for(const auto& c:others)o.conditions.push_back(condition(c.mode,c.col,c.term));
      }
      o.sort=static_cast<rekey_tools::QuerySort>(sort->currentIndex());o.sort_col=static_cast<size_t>(sc->value());
      if(more_sort->isChecked())for(const auto& key:other_sorts)
        o.additional_sort.push_back({static_cast<rekey_tools::QuerySort>(key.mode->currentIndex()),static_cast<size_t>(key.col->value())});
      auto bytes=source->toPlainText().toUtf8();auto r=rekey_tools::QueryTable(std::string_view(bytes.constData(),bytes.size()),o);
      if(!r.error.empty()){
        QString msg=QStringLiteral("表を抽出できません。引用符・入力・上限を確認してください。");
        if(r.error=="rectangle")msg=QStringLiteral("%1行目の列数が一致しません。").arg(static_cast<qulonglong>(r.error_row));
        else if(r.error=="number")msg=QStringLiteral("%1行目・優先%2の並べ替え列が厳密な10進数ではありません。").arg(qulonglong(r.error_row)).arg(qulonglong(r.error_sort));
        else if(r.error=="condition_number")msg=QStringLiteral("%1行目・条件%2の列が厳密な10進数ではありません。").arg(qulonglong(r.error_row)).arg(qulonglong(r.error_condition));
        else if(r.error=="condition_term")msg=QStringLiteral("条件%1の値を符号付き10進数で指定してください。").arg(qulonglong(r.error_condition));
        else if(r.error=="columns")msg=QStringLiteral("出力列は実在する列番号を重複なく指定してください。");
        else if(r.error=="sort_duplicate")msg=QStringLiteral("優先%1の列は重複しています。並べ替え列は異なる列を指定してください。").arg(qulonglong(r.error_sort));
        else if(r.error=="sort_col")msg=QStringLiteral("優先%1の順序列が表にありません。").arg(qulonglong(r.error_sort));
        else if(r.error=="filter_col")msg=QStringLiteral("条件列が表にありません。");
        status->setText(msg);return;
      }
      *result=std::move(r);*ready=true;show();
    });
    run->setObjectName("rekeyQueryRun");v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("抽出結果をTSVでコピー"),[this,output]{
      if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());
    });
    copy->setObjectName("rekeyQueryCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[copy,output]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[show](int){show();});
    auto clear=[output,status,filter,fc,term,sort,sc,more,extra,others,more_sort,sort_extra,other_sorts,result,ready]{
      *ready=false;*result={};output->clear();status->clear();fc->setEnabled(filter->currentIndex()!=0);
      const int mode=filter->currentIndex();term->setEnabled((mode>=1&&mode<=3)||mode>=6);sc->setEnabled(sort->currentIndex()!=0);
      extra->setVisible(more->isChecked());sort_extra->setVisible(more_sort->isChecked());
      for(const auto& key:other_sorts)key.col->setEnabled(key.mode->currentIndex()!=0);
      for(const auto& c:others){
        const int m=c.mode->currentIndex();c.col->setEnabled(m!=0);c.term->setEnabled((m>=1&&m<=3)||m>=6);
      }
    };
    connect(source,&QPlainTextEdit::textChanged,this,clear);connect(header,&QCheckBox::toggled,this,[clear](bool){clear();});
    for(auto* w:{format,filter,sort})connect(w,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[clear](int){clear();});
    for(auto* w:{columns,term})connect(w,&QLineEdit::textChanged,this,[clear](const QString&){clear();});
    for(auto* w:{fc,sc})connect(w,QOverload<int>::of(&QSpinBox::valueChanged),this,[clear](int){clear();});
    connect(more,&QCheckBox::toggled,this,[clear](bool){clear();});
    connect(logic,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[clear](int){clear();});
    for(const auto& c:others){
      connect(c.mode,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[clear](int){clear();});
      connect(c.col,QOverload<int>::of(&QSpinBox::valueChanged),this,[clear](int){clear();});
      connect(c.term,&QLineEdit::textChanged,this,[clear](const QString&){clear();});
    }
    connect(more_sort,&QCheckBox::toggled,this,[clear](bool){clear();});
    for(const auto& key:other_sorts){
      connect(key.mode,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[clear](int){clear();});
      connect(key.col,QOverload<int>::of(&QSpinBox::valueChanged),this,[clear](int){clear();});
    }
    clear();v->addWidget(status);
    v->addWidget(Hint(QStringLiteral("条件・数値順は符号付き10進数（小数対応）を厳密比較。数値条件では空欄を除外し、不正数値は処理を停止。複数順序列は優先順に比較し、各数値列の空欄は末尾、すべて同値なら元の順序。出力はTSV。全元行の判定では元の行番号・個々の条件・並べ替え後の出力行番号を確認できます。元のデータを変えず、自動保存・通信はありません。")));v->addStretch();
  }
  void OpenTypoRuleOrganizer() {
    if(Private()||!typo_editor_){Notify(QStringLiteral("プライベート入力中はルール編集を使用できません。"));return;}
    const QString original=typo_editor_->toPlainText();
    QJsonArray working;
    QString error;
    if(!ParseTypoRules(original,&working,&error)){Notify(error);return;}
    const auto baseline=working;
    std::optional<QJsonArray> previous;
    QDialog d(this);d.setObjectName("rekeyTypoOrganizer");
    d.setWindowTitle(QStringLiteral("補正ルール｜検索・編集"));
    auto* layout=new QVBoxLayout(&d);
    layout->addWidget(Hint(QStringLiteral("登録済みの読み・表示・適用範囲を検索して編集します。入力欄を変更したら「選択中を更新」を押してください。ここでの変更は下書きのみ。実際の変換は辞書・設定・入力状況によって異なります。")));
    auto* filters=new QHBoxLayout;layout->addLayout(filters);
    auto* search=new QLineEdit;search->setObjectName("rekeyTypoOrganizeSearch");
    search->setPlaceholderText(QStringLiteral("読み・表示から検索"));
    search->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);search->setMaxLength(128);
    filters->addWidget(search,1);
    auto* filter=new QComboBox;filter->setObjectName("rekeyTypoOrganizeFilter");
    filter->addItems({QStringLiteral("すべて"),QStringLiteral("読み全体"),QStringLiteral("末尾"),QStringLiteral("変換単位")});
    filters->addWidget(filter);
    auto* count=Hint({});count->setObjectName("rekeyTypoOrganizeCount");layout->addWidget(count);
    auto* list=new QListWidget;list->setObjectName("rekeyTypoOrganizeList");
    list->setSelectionMode(QAbstractItemView::SingleSelection);list->setMinimumHeight(120);
    layout->addWidget(list,1);
    auto* form=new QFormLayout;layout->addLayout(form);
    auto* typed=new QLineEdit;typed->setObjectName("rekeyTypoOrganizeTyped");
    auto* corrected=new QLineEdit;corrected->setObjectName("rekeyTypoOrganizeCorrected");
    auto* surface=new QLineEdit;surface->setObjectName("rekeyTypoOrganizeSurface");
    for(auto* e:{typed,corrected,surface}){
      e->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);e->setMaxLength(48);
    }
    form->addRow(QStringLiteral("間違えて入力する読み"),typed);
    form->addRow(QStringLiteral("正しい読み"),corrected);
    form->addRow(QStringLiteral("表示（任意）"),surface);
    auto* scope=new QComboBox;scope->setObjectName("rekeyTypoOrganizeScope");
    scope->addItems({QStringLiteral("読み全体"),QStringLiteral("末尾"),QStringLiteral("変換単位")});
    form->addRow(QStringLiteral("適用範囲"),scope);
    auto* preview=Hint({});preview->setObjectName("rekeyTypoOrganizePreview");layout->addWidget(preview);
    auto* actions=new QHBoxLayout;layout->addLayout(actions);
    auto* update=new QPushButton(QStringLiteral("選択中を更新"));update->setObjectName("rekeyTypoOrganizeUpdate");
    auto* remove=new QPushButton(QStringLiteral("削除（下書き）"));remove->setObjectName("rekeyTypoOrganizeRemove");
    auto* undo=new QPushButton(QStringLiteral("直前の変更を戻す"));undo->setObjectName("rekeyTypoOrganizeUndo");
    for(auto* b:{update,remove,undo}){b->setAutoDefault(false);actions->addWidget(b);}
    auto* status=Hint({});status->setObjectName("rekeyTypoOrganizeStatus");layout->addWidget(status);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* apply=buttons->addButton(QStringLiteral("下書きに反映"),QDialogButtonBox::AcceptRole);
    apply->setObjectName("rekeyTypoOrganizeApply");apply->setAutoDefault(false);
    layout->addWidget(buttons);
    const auto row_scope=[](const QJsonObject& r){
      return r.value("allow_suffix").toBool()?1:r.value("allow_segments").toBool()?2:0;};
    const auto selected=[&]{
      return list->currentItem()?list->currentItem()->data(Qt::UserRole).toInt():-1;};
    const auto form_row=[&]{
      QJsonObject row{{"typed",typed->text()},{"corrected",corrected->text()}};
      if(!surface->text().isEmpty())row.insert("surface",surface->text());
      if(scope->currentIndex()==1)row.insert("allow_suffix",true);
      if(scope->currentIndex()==2)row.insert("allow_segments",true);
      return row;
    };
    const auto form_dirty=[&]{
      const int at=selected();
      return at>=0&&at<working.size()&&form_row()!=working.at(at).toObject();
    };
    const auto refresh_preview=[&]{
      const int at=selected();
      preview->setText(at>=0&&at<working.size()?QStringLiteral("%1：%2 → %3（%4）")
        .arg(form_dirty()?QStringLiteral("未反映"):QStringLiteral("登録値"),typed->text(),
             surface->text().isEmpty()?corrected->text():surface->text(),scope->currentText()):
        QStringLiteral("ルールを選択してください。"));
    };
    const auto fields=[&]{
      const int at=selected();const bool valid=at>=0&&at<working.size();
      const QSignalBlocker a(typed),b(corrected),c(surface),e(scope);
      const auto row=valid?working.at(at).toObject():QJsonObject{};
      typed->setText(row.value("typed").toString());
      corrected->setText(row.value("corrected").toString());
      surface->setText(row.value("surface").toString());
      scope->setCurrentIndex(row_scope(row));
      for(auto* e:{typed,corrected,surface})e->setEnabled(valid);
      scope->setEnabled(valid);update->setEnabled(valid);remove->setEnabled(valid);
      refresh_preview();
    };
    const auto reload=[&](int prefer){
      list->clear();
      const auto term=search->text().trimmed();
      for(int i=0;i<working.size();++i){
        const auto r=working.at(i).toObject();const int k=row_scope(r);
        const auto input=r.value("typed").toString(),reading=r.value("corrected").toString(),output=r.value("surface").toString();
        if(filter->currentIndex()!=0&&filter->currentIndex()!=k+1)continue;
        if(!term.isEmpty()&&!input.contains(term,Qt::CaseInsensitive)&&
           !reading.contains(term,Qt::CaseInsensitive)&&!output.contains(term,Qt::CaseInsensitive))continue;
        auto* item=new QListWidgetItem(QStringLiteral("%1 → %2  [%3]")
            .arg(input,output.isEmpty()?reading:output,scope->itemText(k)),list);
        item->setData(Qt::UserRole,i);item->setToolTip(reading);
        if(i==prefer)list->setCurrentItem(item);
      }
      if(!list->currentItem()&&list->count())list->setCurrentRow(0);
      count->setText(QStringLiteral("%1 / %2件").arg(list->count()).arg(working.size()));
      apply->setEnabled(working!=baseline&&!Private());undo->setEnabled(previous.has_value()&&!Private());
      fields();
    };
    connect(list,&QListWidget::currentRowChanged,&d,[&](int){fields();});
    for(auto* input:{typed,corrected,surface})
      connect(input,&QLineEdit::textChanged,&d,[&](const QString&){refresh_preview();});
    connect(scope,QOverload<int>::of(&QComboBox::currentIndexChanged),&d,[&](int){refresh_preview();});
    connect(search,&QLineEdit::textChanged,&d,[&](const QString&){const int at=selected();reload(at);});
    connect(filter,QOverload<int>::of(&QComboBox::currentIndexChanged),&d,[&](int){const int at=selected();reload(at);});
    const auto change=[&](bool deleting){
      if(Private()){status->setText(QStringLiteral("プライベート入力中のため変更できません。"));return;}
      const int at=selected();
      std::optional<QJsonObject> replacement;
      if(!deleting)replacement=form_row();
      auto plan=EditTypoRuleDraft(FormatTypoRules(working),at,replacement);
      if(!plan.error.isEmpty()){status->setText(plan.error);return;}
      if(!plan.changed){status->setText(QStringLiteral("変更はありません。"));return;}
      previous=working;working=plan.rows;reload(deleting?-1:at);
      status->setText(deleting?QStringLiteral("選択した1件を下書きから削除しました。戻すこともできます。"):QStringLiteral("選択した1件を更新しました。"));
    };
    connect(update,&QPushButton::clicked,&d,[&]{change(false);});
    connect(remove,&QPushButton::clicked,&d,[&]{change(true);});
    connect(undo,&QPushButton::clicked,&d,[&]{
      if(Private()||!previous)return;
      working=*previous;previous.reset();reload(-1);status->setText(QStringLiteral("直前の変更を戻しました。"));
    });
    connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    connect(apply,&QPushButton::clicked,&d,[&]{
      if(Private()||working==baseline||typo_editor_->toPlainText()!=original){
        status->setText(QStringLiteral("設定や下書きが変わりました。変更せず閉じて開き直してください。"));return;}
      if(form_dirty()){
        status->setText(QStringLiteral("入力欄の変更は未反映です。「選択中を更新」を押してください。"));return;
      }
      d.accept();
    });
    reload(-1);d.resize(QSize(680,600).boundedTo(screen()->availableGeometry().size()*0.92));
    if(d.exec()==QDialog::Accepted&&!Private()&&typo_editor_->toPlainText()==original&&working!=baseline){
      typo_editor_->setPlainText(FormatTypoRules(working));
      Notify(QStringLiteral("補正ルールの編集を下書きに反映しました。元の画面で適用してください。"));
    }
  }

  void BuildPersonalTypos(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral(
        "自分がよく間違える読みを登録します。通常は読み全体が一致した場合のみ。「末尾」「変換単位」を選ぶと、登録した読み全体が実際の変換の区切りと一致する場合にも利用できます。"
        "最強＋ライブ変換では、1文字の誤りに限り未確定表示も補正します。句読点を含む入力では「変換単位」の登録済みルールを候補として提示し、句読点をまたがず、候補を選んだときだけ適用します。確定や文章の書き換えは自動で行いません。")));
    auto* form = new QFormLayout;
    v->addLayout(form);
    auto* typed = new QLineEdit;
    auto* corrected = new QLineEdit;
    auto* surface = new QLineEdit;
    typed->setPlaceholderText(QStringLiteral("かくんに"));
    corrected->setPlaceholderText(QStringLiteral("かくにん"));
    surface->setPlaceholderText(QStringLiteral("確認（空欄なら正しい読み）"));
    typed->setObjectName("PersonalTypoTyped");
    corrected->setObjectName("PersonalTypoCorrected");
    surface->setObjectName("PersonalTypoSurface");
    for (auto* field : {typed,corrected,surface})
      field->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    form->addRow(QStringLiteral("間違えて入力する読み"), typed);
    form->addRow(QStringLiteral("正しい読み"), corrected);
    form->addRow(QStringLiteral("表示する文字（任意）"), surface);
    auto* scope = new QComboBox;
    scope->setObjectName("PersonalTypoScope");
    scope->addItems({QStringLiteral("読み全体"),QStringLiteral("末尾でも"),QStringLiteral("変換単位でも")});
    scope->setToolTip(QStringLiteral("完全一致の読みだけを補正し、それ以外の変換結果は保持します。"));
    form->addRow(QStringLiteral("適用範囲"), scope);
    auto* actions = new QHBoxLayout;
    v->addLayout(actions);
    typo_editor_ = new QPlainTextEdit;
    typo_editor_->setObjectName("PersonalTypoEditor");
    typo_editor_->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    typo_editor_->setAccessibleName(QStringLiteral("登録済み補正ルール"));
    typo_editor_->setPlaceholderText(QStringLiteral("間違った読み[TAB]正しい読み[TAB]表示する文字（任意）[TAB]末尾 または 変換単位（任意）"));
    typo_editor_->setPlainText(FormatTypoRules(draft_.typo_rules));
    Action(actions, QStringLiteral("補正ルールを追加"), [this, typed, corrected, surface, scope] {
      auto text = typo_editor_->toPlainText();
      if (!text.isEmpty() && !text.endsWith(QChar('\n'))) text += QChar('\n');
      text += typed->text() + QChar('\t') + corrected->text();
      if (scope->currentIndex()!=0 || !surface->text().isEmpty())
        text += QChar('\t') + surface->text();
      if (scope->currentIndex()==1) text += QChar('\t') + QStringLiteral("末尾");
      else if (scope->currentIndex()==2) text += QChar('\t') + QStringLiteral("変換単位");
      QJsonArray rules;
      QString error;
      if (!ParseTypoRules(text, &rules, &error)) {
        Notify(error);
        return;
      }
      typo_editor_->setPlainText(text);
      typed->clear();
      corrected->clear();
      surface->clear();
      scope->setCurrentIndex(0);
      Notify(QStringLiteral("%1件の補正ルール。設定を適用すると反映されます。").arg(rules.size()));
    });
    auto* files = new QHBoxLayout;
    v->addLayout(files);
    Action(files,QStringLiteral("一覧・編集"),[this]{OpenTypoRuleOrganizer();});
    Action(files,QStringLiteral("補正ルールを読み込み"),[this] {
      const auto path=QFileDialog::getOpenFileName(this,QStringLiteral("補正ルールを追加"),{},QStringLiteral("UTF-8 タブ区切り (*.tsv *.txt)"));
      if (path.isEmpty()) return;
      QFile f(path);
      if (!f.open(QIODevice::ReadOnly)) { Notify(QStringLiteral("読み込めませんでした。"));return; }
      QString merged,error;
      int added=0,duplicates=0;
      QStringList conflicts;
      if (!MergeTypoRuleFile(f.read(kMaxFile+1),typo_editor_->toPlainText(),
                             &merged,&added,&duplicates,&conflicts,&error)) {
        Notify(error);return;
      }
      auto summary=QStringLiteral("追加 %1 件、同一 %2 件、競合 %3 件。競合した既存ルールは変更しません。")
                    .arg(added).arg(duplicates).arg(conflicts.size());
      if (!conflicts.isEmpty()) summary+=QStringLiteral("\n競合した読み：")+conflicts.mid(0,10).join(QStringLiteral("、"))+
          (conflicts.size()>10?QStringLiteral(" ほか"):QString());
      if (added==0) { Notify(summary);return; }
      if (!Confirm(summary+QStringLiteral("\nこの一覧を下書きに追加しますか？ 元の設定は「適用」まで変更されません。"))) return;
      typo_editor_->setPlainText(merged);
      Notify(QStringLiteral("%1件を下書きに追加しました。設定を適用すると反映されます。").arg(added));
    });
    Action(files,QStringLiteral("補正ルールを書き出す"),[this] {
      QString error;
      const auto bytes=ExportTypoRules(typo_editor_->toPlainText(),&error);
      if (bytes.isEmpty()) { Notify(error);return; }
      if (!Confirm(QStringLiteral("表示中の補正ルールを平文のTSVに書き出します。個人情報・保存先にご注意ください。"))) return;
      const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("補正ルールを書き出す"),QStringLiteral("Rekey-typo-rules.tsv"),QStringLiteral("UTF-8 タブ区切り (*.tsv)"));
      if (!path.isEmpty()) Notify(WriteFile(path,bytes)?QStringLiteral("書き出しました。"):QStringLiteral("保存できませんでした。"));
    });
    v->addWidget(Hint(QStringLiteral(
        "登録済みルール（1行に1件、タブ区切り、2〜4列。4列目は「末尾」または「変換単位」）。行を編集・削除できます。コピーした一覧も貼り付け可能です。"
        "既存のユーザー辞書・個人設定、シークレット入力は優先して保護します。")));
    typo_editor_->setMinimumHeight(180);
    v->addWidget(typo_editor_, 1);
  }
  void BuildListCompare(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral(
        "PC名、IP、IDなど2つの1列リストを比較します。Excelから1列ずつ貼り付け、"
        "Aだけ・Bだけ・共通・重複を抽出できます。見出しも貼る場合は先頭行除外を選択してください。入力や結果は保存しません。")));
    auto* inputs = new QHBoxLayout;
    auto input = [inputs](const char* name, const char* label) {
      auto* box = new QVBoxLayout;
      box->addWidget(new QLabel(Str(label)));
      auto* edit = new QPlainTextEdit;
      edit->setObjectName(name);
      edit->setAccessibleName(Str(label));
      edit->setInputMethodHints(Qt::ImhSensitiveData | Qt::ImhNoPredictiveText);
      edit->setPlaceholderText(QStringLiteral("1行に1項目"));
      edit->setLineWrapMode(QPlainTextEdit::NoWrap);
      edit->setMinimumHeight(115);
      box->addWidget(edit, 1);
      inputs->addLayout(box, 1);
      return edit;
    };
    auto* a = input("rekeyCompareA", "A（基準）");
    auto* b = input("rekeyCompareB", "B（比較先）");
    v->addLayout(inputs, 1);
    auto* headers = new QHBoxLayout;
    auto* header_a = new QCheckBox(QStringLiteral("Aの先頭行を除外"));
    auto* header_b = new QCheckBox(QStringLiteral("Bの先頭行を除外"));
    header_a->setObjectName("rekeyCompareHeaderA");
    header_b->setObjectName("rekeyCompareHeaderB");
    headers->addWidget(header_a);
    headers->addWidget(header_b);
    v->addLayout(headers);
    auto* ignore_case = new QCheckBox(QStringLiteral("英字の大文字・小文字を区別しない"));
    ignore_case->setObjectName("rekeyCompareCase");
    auto* trim = new QCheckBox(QStringLiteral("前後の半角スペースを無視"));
    trim->setObjectName("rekeyCompareTrim");
    v->addWidget(ignore_case);
    v->addWidget(trim);
    auto* category = new QComboBox;
    category->setObjectName("rekeyCompareCategory");
    category->setAccessibleName(QStringLiteral("表示する照合結果"));
    for (const char* label : {"Aだけ", "Bだけ", "共通（Aの表記）", "A内の重複", "B内の重複"})
      category->addItem(Str(label));
    auto* status = Hint(QString());
    status->setObjectName("rekeyCompareStatus");
    auto* output = new QPlainTextEdit;
    output->setObjectName("rekeyCompareOutput");
    output->setAccessibleName(QStringLiteral("照合結果"));
    output->setReadOnly(true);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);
    output->setMinimumHeight(105);
    auto result = std::make_shared<rekey_tools::ListCompareResult>();
    auto show = [result, category, output] {
      if (!result->error.empty()) { output->clear(); return; }
      const auto& text = result->outputs[category->currentIndex()];
      output->setPlainText(QString::fromUtf8(text.data(), text.size()));
    };
    auto compare = [a, b, ignore_case, trim, header_a, header_b, result, status, show] {
      const auto x = a->toPlainText().toUtf8();
      const auto y = b->toPlainText().toUtf8();
      *result = rekey_tools::CompareLists(
          std::string_view(x.constData(), x.size()), std::string_view(y.constData(), y.size()),
          {ignore_case->isChecked(), trim->isChecked(), header_a->isChecked(), header_b->isChecked()});
      show();
      if (!result->error.empty()) {
        if (result->error == "empty") status->setText(QStringLiteral("照合する項目がありません。"));
        else {
          const QString side = result->error.starts_with("A:") ? QStringLiteral("A") : QStringLiteral("B");
          status->setText(side + (result->error.ends_with(":control")
              ? QStringLiteral("：タブや制御文字があります。1列だけ入力してください。")
              : QStringLiteral("：上限（256KiB・4096行・1行4096バイト）を超えています。")));
        }
        return;
      }
      auto n = [](size_t value) { return static_cast<qulonglong>(value); };
      QString s = QStringLiteral("A %1件 / B %2件（重複除外後）\nAだけ %3件 / Bだけ %4件 / 共通 %5件\n"
                                 "重複行 A %6・B %7 / 空行 A %8・B %9")
          .arg(n(result->unique[0])).arg(n(result->unique[1]))
          .arg(n(result->counts[0])).arg(n(result->counts[1])).arg(n(result->counts[2]))
          .arg(n(result->repeated[0])).arg(n(result->repeated[1]))
          .arg(n(result->blank[0])).arg(n(result->blank[1]));
      if (result->empty_side[0] || result->empty_side[1]) {
        s.prepend(result->empty_side[0] ? QStringLiteral("注意：Aにデータがありません。貼り付け・先頭行除外を確認してください。\n")
                                        : QStringLiteral("注意：Bにデータがありません。貼り付け・先頭行除外を確認してください。\n"));
      }
      if (result->header_skipped[0] || result->header_skipped[1])
        s += QStringLiteral("\n先頭行除外：A %1 / B %2").arg(result->header_skipped[0] ? QStringLiteral("あり") : QStringLiteral("なし")).arg(result->header_skipped[1] ? QStringLiteral("あり") : QStringLiteral("なし"));
      if (result->formula_like) s += QStringLiteral("\n注意：式に見える値はExcelで文字列として貼り付けてください。");
      status->setText(s);
    };
    Action(v, QStringLiteral("リストを照合する"), compare);
    v->addWidget(status);
    v->addWidget(category);
    v->addWidget(output, 1);
    auto* copy = Action(v, QStringLiteral("表示中の照合結果をコピー"), [this, output] {
      if (!output->toPlainText().isEmpty()) CopyText(output->toPlainText());
    });
    copy->setEnabled(false);
    connect(output, &QPlainTextEdit::textChanged, copy, [copy, output] {
      copy->setEnabled(!output->toPlainText().isEmpty());
    });
    connect(category, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [show](int) { show(); });
    const auto clear = [result, status, output] {
      *result = {};
      status->clear();
      output->clear();
    };
    connect(a, &QPlainTextEdit::textChanged, this, clear);
    connect(b, &QPlainTextEdit::textChanged, this, clear);
    connect(ignore_case, &QCheckBox::toggled, this, [clear](bool) { clear(); });
    connect(trim, &QCheckBox::toggled, this, [clear](bool) { clear(); });
    connect(header_a, &QCheckBox::toggled, this, [clear](bool) { clear(); });
    connect(header_b, &QCheckBox::toggled, this, [clear](bool) { clear(); });
    v->addWidget(Hint(QStringLiteral("元の文字・順序を保持します。空行は除外、重複は同じ項目を1回だけ表示します。Excelへ戻す場合、先頭ゼロのあるIDは貼り付け先を文字列に設定してください。")));
    v->addStretch();
  }
  void BuildKeyedTableDiff(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral(
        "端末台帳・資産リストなどを1～8列のキーで突き合わせ、変更された項目とAだけ・Bだけの行を抽出します。"
        "入力と結果は保存しません。列名ありの場合は列の順番が違っても照合できます。")));
    auto* inputs = new QHBoxLayout;
    struct Input { QPlainTextEdit* text; QComboBox* format; QLineEdit* key; };
    auto input = [inputs](const char* title,const char* prefix) {
      auto* group = new QVBoxLayout;
      group->addWidget(new QLabel(Str(title)));
      auto* format = new QComboBox;
      format->setObjectName(QString::fromLatin1(prefix)+"Format");
      format->setAccessibleName(Str(title)+QStringLiteral("　形式"));
      format->addItem(QStringLiteral("TSV（Excel貼り付け）"));
      format->addItem(QStringLiteral("CSV"));
      group->addWidget(format);
      auto* key = new QLineEdit("1");
      key->setMaxLength(64);
      key->setObjectName(QString::fromLatin1(prefix)+"Key");
      key->setAccessibleName(Str(title)+QStringLiteral("　キー列番号"));
      auto* keyline=new QHBoxLayout;
      keyline->addWidget(new QLabel(QStringLiteral("キー列（例 1,3）")));
      keyline->addWidget(key);
      group->addLayout(keyline);
      auto* text = new QPlainTextEdit;
      text->setObjectName(QString::fromLatin1(prefix)+"Text");
      text->setAccessibleName(Str(title));
      text->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      text->setPlaceholderText(QStringLiteral("表をそのまま貼り付け"));
      text->setLineWrapMode(QPlainTextEdit::NoWrap);
      text->setMinimumHeight(110);
      group->addWidget(text,1);
      inputs->addLayout(group,1);
      return Input{text,format,key};
    };
    const auto a=input("A（基準）","rekeyKeyedA");
    const auto b=input("B（比較先）","rekeyKeyedB");
    v->addLayout(inputs,1);
    auto* headers=new QCheckBox(QStringLiteral("両方の1行目は列名（列名で対応付ける）"));
    headers->setObjectName("rekeyKeyedHeaders");
    auto* drift=new QCheckBox(QStringLiteral("列の追加・削除を許可（共通列のみ比較）"));
    drift->setObjectName("rekeyKeyedHeaderDrift");drift->setEnabled(false);
    auto* ignore_case=new QCheckBox(QStringLiteral("IDの英字の大文字・小文字を区別しない"));
    ignore_case->setObjectName("rekeyKeyedCase");
    auto* trim=new QCheckBox(QStringLiteral("IDの前後にある半角スペースを無視"));
    trim->setObjectName("rekeyKeyedTrim");
    v->addWidget(headers);v->addWidget(drift);v->addWidget(ignore_case);v->addWidget(trim);
    connect(headers,&QCheckBox::toggled,this,[drift](bool on){drift->setEnabled(on);if(!on)drift->setChecked(false);});
    auto* number_form=new QFormLayout;
    auto* numeric_columns=new QLineEdit;numeric_columns->setObjectName("rekeyKeyedNumericColumns");
    numeric_columns->setMaxLength(64);numeric_columns->setPlaceholderText(QStringLiteral("任意：例 3,5"));
    auto* numeric_tolerance=new QLineEdit("0");numeric_tolerance->setObjectName("rekeyKeyedNumericTolerance");numeric_tolerance->setMaxLength(64);
    number_form->addRow(QStringLiteral("数値差分のA列"),numeric_columns);
    number_form->addRow(QStringLiteral("許容差（同じ単位）"),numeric_tolerance);
    auto* transition_columns=new QLineEdit;transition_columns->setObjectName("rekeyKeyedTransitionColumns");
    transition_columns->setMaxLength(64);transition_columns->setPlaceholderText(QStringLiteral("任意：状態・OSなどのA列 例 2,4"));
    auto* transition_group=new QLineEdit;transition_group->setObjectName("rekeyKeyedTransitionGroup");
    transition_group->setMaxLength(8);transition_group->setPlaceholderText(QStringLiteral("任意：部署などのA列 例 3"));
    number_form->addRow(QStringLiteral("状態推移のA列"),transition_columns);
    number_form->addRow(QStringLiteral("状態推移の分類列"),transition_group);v->addLayout(number_form);
    v->addWidget(Hint(QStringLiteral("列名なしの場合、ID以外の列は順番を揃えてください。ID以外の値は完全一致で比較します。")));
    auto* status=Hint(QString());status->setObjectName("rekeyKeyedStatus");
    status->setTextFormat(Qt::PlainText);
    auto* category=new QComboBox;category->setObjectName("rekeyKeyedCategory");
    category->setAccessibleName(QStringLiteral("表示する台帳差分"));
    for(const char* label: {"変更項目（旧値 / 新値）","Aだけの行","Bだけの行","重複キー（要確認）","空白キー（要確認）","列別の変更集計","照合済み行の変更集計","数値差分（照合済み）","数値差分の列別集計","変更行の新旧横並び","照合済み全行の新旧横並び","片側・重複・空白キーの全元行","状態推移の件数（旧値→新値）","状態推移のID別明細","列の対応・追加削除"})
      category->addItem(Str(label));
    auto* output=new QPlainTextEdit;
    output->setObjectName("rekeyKeyedOutput");
    output->setAccessibleName(QStringLiteral("台帳差分の結果"));
    output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(110);
    auto result=std::make_shared<rekey_tools::KeyedTableResult>();
    auto show=[result,category,output]{
      if(!result->error.empty()){output->clear();return;}
      const auto& value=result->outputs[category->currentIndex()];
      output->setPlainText(QString::fromUtf8(value.data(),value.size()));
    };
    auto compare=[a,b,headers,drift,ignore_case,trim,numeric_columns,numeric_tolerance,transition_columns,transition_group,status,result,show] {
      const auto x=a.text->toPlainText().toUtf8(), y=b.text->toPlainText().toUtf8();
      rekey_tools::KeyedTableOptions o;
      o.csv_a=a.format->currentIndex()==1;o.csv_b=b.format->currentIndex()==1;
      o.headers=headers->isChecked();o.allow_header_drift=drift->isChecked();o.ignore_ascii_case=ignore_case->isChecked();o.trim_ascii_spaces=trim->isChecked();
      o.keys_a=a.key->text().toUtf8().toStdString();o.keys_b=b.key->text().toUtf8().toStdString();
      o.numeric_columns_a=numeric_columns->text().toUtf8().toStdString();
      o.numeric_tolerance=numeric_tolerance->text().toUtf8().toStdString();
      o.transition_columns_a=transition_columns->text().toUtf8().toStdString();
      o.transition_group_a=transition_group->text().toUtf8().toStdString();
      // Empty UI fields must not silently fall back to the first column.
      if(o.keys_a.empty())o.keys_a=" ";
      if(o.keys_b.empty())o.keys_b=" ";
      *result=rekey_tools::CompareKeyedTables(
          std::string_view(x.constData(),x.size()),std::string_view(y.constData(),y.size()),o);
      show();
      if(!result->error.empty()){
        const auto& e=result->error;
        QString msg=QStringLiteral("表の形式・大きさを確認してください。");
        if(e=="empty")msg=QStringLiteral("比較するデータ行がありません。");
        else if(e=="headers_missing")msg=QStringLiteral("列名ありの場合、A・B両方の列名が必要です。");
        else if(e=="headers_duplicate")msg=QStringLiteral("列名に空欄または重複があります。必要な列を確認したコピーを作り、A・Bそれぞれ一意な列名にして貼り付けてください。列順が違う場合は列名設定を解除しないでください。");
        else if(e=="headers_mismatch")msg=QStringLiteral("ID以外の列名が一致しません。列の対応を推定せず停止しました。");
        else if(e=="header_drift_requires_headers")msg=QStringLiteral("列の追加・削除を許可するには両方の列名が必要です。");
        else if(e=="no_common_columns")msg=QStringLiteral("キー以外に正確に一致する列名がありません。値の比較は停止しました。");
        else if(e=="keys")msg=QStringLiteral("A・Bで対応するキー列を1～8個、同じ個数・順番で重複なく指定してください。");
        else if(e=="key_column")msg=QStringLiteral("キー列（例 1,3）が表の列数を超えています。");
        else if(e=="numeric_columns")msg=QStringLiteral("数値差分にはAの非キー列を1～8個、重複なく指定してください。");
        else if(e=="transition_columns")msg=QStringLiteral("状態推移にはAの非キー列を1～8個、重複なく指定してください。");
        else if(e=="transition_group")msg=QStringLiteral("分類列は状態推移列とは異なるAの非キー列を1つ指定してください。");
        else if(e=="numeric_tolerance")msg=QStringLiteral("許容差は0以上の小数（小数6桁まで）を指定してください。");
        else if(e=="columns")msg=QStringLiteral("A・Bの列数が異なります。");
        else if(e.ends_with(":rectangle"))msg=(e.starts_with("A:")?QStringLiteral("A"):QStringLiteral("B"))+QStringLiteral("：行によって列数が異なります。");
        else if(e.ends_with(":quote"))msg=(e.starts_with("A:")?QStringLiteral("A"):QStringLiteral("B"))+QStringLiteral("：引用符の形式が不正です。");
        else if(e.ends_with(":control"))msg=(e.starts_with("A:")?QStringLiteral("A"):QStringLiteral("B"))+QStringLiteral("：制御文字が含まれます。");
        else if(e=="output_limit")msg=QStringLiteral("結果が大きいため停止しました。範囲を絞ってください。");
        status->setText(msg);return;
      }
      auto n=[](size_t v){return static_cast<qulonglong>(v);};
      // Plain labels from the parsed headings, never interpreted as markup.
      auto heading=[](const std::string& s) {
        return QString::fromUtf8(s.data(),s.size()).simplified().left(48);
      };
      QString msg=QStringLiteral("キー列 A: %1 / B: %2\nA %3行 / B %4行（有効な一意キー A %5 / B %6）\n照合済み %7件 / 変更 %8件（%9セル） / 変更なし %10件\nAのみ %11 / Bのみ %12 / 重複キー %13 / 空白キー %14（照合対象外）")
          .arg(heading(result->key_labels[0])).arg(heading(result->key_labels[1]))
          .arg(n(result->rows[0])).arg(n(result->rows[1])).arg(n(result->usable[0])).arg(n(result->usable[1]))
          .arg(n(result->matched())).arg(n(result->changed_keys)).arg(n(result->counts[0])).arg(n(result->unchanged))
          .arg(n(result->counts[1])).arg(n(result->counts[2])).arg(n(result->counts[3])).arg(n(result->counts[4]));
      if(result->schema_partial)msg+=QStringLiteral("\n共通列 %1 / Aのみの列 %2 / Bのみの列 %3（変更判定は共通列だけ）").arg(n(result->common_columns)).arg(n(result->only_a_columns)).arg(n(result->only_b_columns));
      if(!o.transition_columns_a.empty())msg+=QStringLiteral("\n状態推移：照合済み %1件 / 指定列の値が変化 %2件").arg(n(result->transition_keys)).arg(n(result->transition_changed));
      if(!result->rows[0] || !result->rows[1])
        msg.prepend(QStringLiteral("注意：片側にデータ行がありません。貼り付け・列名設定を確認してください。\n"));
      else if(!result->usable[0] || !result->usable[1])
        msg.prepend(QStringLiteral("注意：片側に有効な一意キーがありません。キー列と空白・重複を確認してください。\n"));
      else if(!result->matched())
        msg.prepend(QStringLiteral("注意：一致したIDが0件です。キー列と抽出対象の範囲を確認してください。別々の対象を比較した場合はこの結果を使用できます。\n"));
      if(std::any_of(result->summary_limited.begin(),result->summary_limited.end(),[](bool x){return x;}))msg+=QStringLiteral("\n一部の集計はサイズ上限を超えたため出力しません。既存の差分は確認できます。");
      if(result->formula_like)msg+=QStringLiteral("\n注意：式に見える値はExcelで文字列として貼り付けてください。");
      status->setText(msg);
    };
    auto* run=Action(v,QStringLiteral("台帳の差分を抽出する"),compare);
    run->setObjectName("rekeyKeyedRun");
    v->addWidget(status);v->addWidget(category);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の差分をコピー"),[this,output]{
      if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());
    });
    copy->setObjectName("rekeyKeyedCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[copy,output]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(category,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[show](int){show();});
    auto clear=[result,status,output]{*result={};status->clear();output->clear();};
    for(auto side:{a,b}){
      connect(side.text,&QPlainTextEdit::textChanged,this,clear);
      connect(side.format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[clear](int){clear();});
      connect(side.key,&QLineEdit::textChanged,this,[clear](const QString&){clear();});
    }
    for(auto* option:{headers,drift,ignore_case,trim})connect(option,&QCheckBox::toggled,this,[clear](bool){clear();});
    for(auto* field:{numeric_columns,numeric_tolerance,transition_columns,transition_group})connect(field,&QLineEdit::textChanged,this,[clear](const QString&){clear();});
    v->addWidget(Hint(QStringLiteral("列の追加・削除を許可した場合でも列名の完全一致だけで対応付けます。片側のみの列は比較対象外で、全行の横並びと未照合の全元行に側別の列として保持します。空欄と列そのものの欠落は別扱い。「列の対応・追加削除」で対応表を確認できます。")));
    v->addWidget(Hint(QStringLiteral("新旧横並びは一意に照合できた行の元行番号・変更列数と、全列のA/B値を並べます。変更行だけ、または照合済み全行を選択できます。各結果の上限は独立しています。「片側・重複・空白キーの全元行」は両側の未照合レコードを全列付きでまとめ、元行番号と照合できない理由を表示します。Bの列は確定した対応に合わせます。")));
    v->addWidget(Hint(QStringLiteral("状態推移は一意に照合できたIDの指定列だけ、旧値→新値を件数集計。分類列を指定するとA/Bの部署なども別々に残します。値は完全一致で比較し、空欄・先頭ゼロも区別。片側・重複・空白キーは推移に含めず未照合一覧へ。ID別明細で根拠を追跡できます。")));
    v->addWidget(Hint(QStringLiteral("数値差分は明示した同じ単位の列だけで、B-Aを小数6桁まで正確に算出。空欄・不正値・片側のみ・重複キーは合計に含めません。文字列差分と数値一致は別判定です。")));
    v->addWidget(Hint(QStringLiteral("結果はTSVでコピーします。いずれかのキー項目が空白、または同じ複合キーが重複した行は別一覧にします。"
        "列別・行別集計は両方に一意に存在するキーだけ（空欄は完全な空文字のみ）を対象とします。先頭ゼロのあるIDは貼り付け先を文字列に設定してください。引用符・改行を含むセルは、貼り付け先で列のずれがないか確認してください。")));
    v->addStretch();
  }
  void BuildNetworkMatch(QVBoxLayout* v) {
    using namespace rekey_tools::network_match;
    v->addWidget(Hint(QStringLiteral(
        "CIDR一覧とIP一覧の所属関係を一括で確認します。ネットワークへの接続・通信はせず、入力や結果は保存しません。"
        "ファイアウォールの許可・拒否やルール順序を評価する機能ではありません。")));
    auto* inputs=new QHBoxLayout;
    auto make=[inputs](const char* name,const char* id,const QString& placeholder){
      auto* group=new QVBoxLayout;
      group->addWidget(new QLabel(Str(name)));
      auto* text=new QPlainTextEdit;
      text->setObjectName(QString::fromLatin1(id));
      text->setAccessibleName(Str(name));
      text->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      text->setPlaceholderText(placeholder);
      text->setMinimumHeight(130);
      text->setLineWrapMode(QPlainTextEdit::NoWrap);
      group->addWidget(text,1);
      inputs->addLayout(group,1);
      return text;
    };
    auto* network=make("CIDR一覧（任意でタブ＋ラベル）","rekeyNetworkCIDRs",
                      QStringLiteral("192.0.2.0/24\t拠点A\n192.0.2.128/25\t予備\n2001:db8::/32"));
    auto* ips=make("IP一覧（1行1件）","rekeyNetworkIPs",
                  QStringLiteral("192.0.2.140\n192.0.2.10\n2001:db8::123"));
    v->addLayout(inputs,1);
    auto* status=Hint(QString());status->setObjectName("rekeyNetworkStatus");
    auto* category=new QComboBox;
    category->setObjectName("rekeyNetworkCategory");
    category->setAccessibleName(QStringLiteral("照合結果の絞り込み"));
    category->addItems({QStringLiteral("全IP"),QStringLiteral("一致"),QStringLiteral("対象外"),
                        QStringLiteral("不正入力"),QStringLiteral("CIDR監査・正規化・包含")});
    auto* output=new QPlainTextEdit;
    output->setObjectName("rekeyNetworkOutput");output->setReadOnly(true);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(180);
    auto result=std::make_shared<Result>();
    const auto q=[](const std::string& s){return QString::fromUtf8(s.data(),static_cast<qsizetype>(s.size()));};
    const auto n=[](size_t value){return static_cast<qulonglong>(value);};
    const auto show=[result,category,output,q,n]{
      output->clear();
      if(!result->error.empty())return;
      const int mode=category->currentIndex();
      QStringList rows;
      if(mode==4){
        rows<<QStringLiteral("行\t入力CIDR\t正規化CIDR\tラベル\tホスト部補正\t同一CIDR別行数\t最長包含元の行");
        for(const auto& net:result->networks)
          rows<<(QStringList{QString::number(n(net.line)),q(net.original),q(net.canonical),q(net.label),
                net.normalized?QStringLiteral("あり"):QStringLiteral("なし"),QString::number(n(net.duplicates)),
                net.parent_line?QString::number(n(net.parent_line)):QStringLiteral("―")}.join('\t'));
      }else{
        rows<<QStringLiteral("IP行\t入力IP\t正規化IP\t照合結果\t最長一致CIDR\t一致CIDR行数\t最長一致行数\t最長一致の行・ラベル");
        for(const auto& a:result->addresses){
          const int type=!a.valid?3:(a.matches?1:2);
          if(mode!=0&&mode!=type)continue;
          QString original=q(a.original);
          original.replace(QChar('\t'),QStringLiteral("⇥"));
          for(qsizetype i=0;i<original.size();++i)
            if(original.at(i).unicode()<32||original.at(i).unicode()==127)original[i]=QChar(0xFFFD);
          QString best;
          QStringList labels;
          for(size_t j:a.best){
            const auto& rule=result->networks[j];
            if(best.isEmpty())best=q(rule.canonical);
            labels<<(QString::number(n(rule.line))+QStringLiteral("行")+
                      (rule.label.empty()?QString():QStringLiteral("：")+q(rule.label)));
          }
          if(a.longest_count>a.best.size())labels<<QStringLiteral("ほか%1行").arg(n(a.longest_count-a.best.size()));
          rows<<(QStringList{QString::number(n(a.line)),original,q(a.canonical),
                type==1?QStringLiteral("一致"):type==2?QStringLiteral("対象外"):QStringLiteral("不正入力"),
                best,a.valid?QString::number(n(a.matches)):QStringLiteral("―"),
                a.valid?QString::number(n(a.longest_count)):QStringLiteral("―"),labels.join(QStringLiteral(" | "))}.join('\t'));
        }
      }
      if(rows.size()>1)output->setPlainText(rows.join('\n'));
    };
    auto* run=Action(v,QStringLiteral("IP・CIDRを照合する"),[network,ips,result,status,show,n]{
      const auto a=network->toPlainText().toUtf8(),b=ips->toPlainText().toUtf8();
      *result=Match(View(a.constData(),a.size()),View(b.constData(),b.size()));
      show();
      if(!result->error.empty()){
        if(result->error=="net_invalid"){
          QStringList lines;
          for(size_t i=0;i<std::min<size_t>(20,result->invalid_networks.size());++i)
            lines<<QString::number(n(result->invalid_networks[i]));
          status->setText(QStringLiteral("CIDR一覧の不正な行：%1（%2件）。誤判定防止のため照合を停止しました。")
                          .arg(lines.join(QStringLiteral("、"))).arg(n(result->invalid_networks.size())));
        }else if(result->error=="net_empty")status->setText(QStringLiteral("CIDR一覧が空です。"));
        else status->setText(QStringLiteral("範囲上限（CIDR2048行、IP4096行、各256KiB）を超えています。"));
        return;
      }
      QString msg=QStringLiteral("CIDR %1行 / ホスト部補正 %2行 / 重複CIDR %3行 / 包含されるCIDR %4行\nIP一致 %5 / 対象外 %6 / 不正入力 %7")
        .arg(n(result->networks.size())).arg(n(result->adjusted)).arg(n(result->duplicate_rows)).arg(n(result->contained))
        .arg(n(result->matched)).arg(n(result->outside)).arg(n(result->invalid));
      if(result->addresses.empty())msg+=QStringLiteral("\nIP未入力：CIDR監査のみ利用できます。");
      if(result->formula_like)msg+=QStringLiteral("\n注意：Excelでは数式扱いを避けるため文字列として貼り付けてください。");
      status->setText(msg);
    });
    run->setObjectName("rekeyNetworkRun");
    v->addWidget(status);v->addWidget(category);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示中の結果をTSVでコピー"),[this,output]{
      if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());
    });
    copy->setObjectName("rekeyNetworkCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[copy,output]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(category,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[show](int){show();});
    const auto clear=[result,status,output]{*result={};status->clear();output->clear();};
    connect(network,&QPlainTextEdit::textChanged,this,clear);
    connect(ips,&QPlainTextEdit::textChanged,this,clear);
    v->addWidget(Hint(QStringLiteral("IPv4とIPv6は別々に判定し、ポート付き・インターフェース名付きIPは受け付けません。"
                                      "CIDRのホスト部がある場合は監査で明示します。最長一致ラベルは先頭8行と件数を表示します。")));
    v->addStretch();
  }

  void BuildAddressMask(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("共有用ログのIPv4・IPv6・MACと指定文字列を伏字にします。同じ値は同じ伏字。指定していない部分・行順・ポート番号・CIDRの長さは保持します。")));
    auto* source=new QPlainTextEdit;source->setObjectName("rekeyMaskSource");
    source->setAccessibleName(QStringLiteral("伏字にするログ"));
    source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("ログを貼り付け（最大256KiB）"));source->setLineWrapMode(QPlainTextEdit::NoWrap);source->setMinimumHeight(110);
    v->addWidget(source,1);
    auto* literals=new QPlainTextEdit;literals->setObjectName("rekeyMaskLiterals");
    literals->setAccessibleName(QStringLiteral("追加で伏字にする文字列"));
    literals->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    literals->setPlaceholderText(QStringLiteral("任意：ホスト名・ユーザー名など（1行1件、64件まで）"));
    literals->setMaximumHeight(95);literals->setLineWrapMode(QPlainTextEdit::NoWrap);
    v->addWidget(literals);
    auto* status=Hint(QString());status->setObjectName("rekeyMaskStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyMaskOutput");
    output->setAccessibleName(QStringLiteral("伏字の結果"));
    output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(110);
    auto* run=Action(v,QStringLiteral("ログを伏字に変換"),[=]{
      const auto bytes=source->toPlainText().toUtf8();
      const auto manual=literals->toPlainText().toUtf8();
      const auto r=rekey_tools::MaskAddresses(std::string_view(bytes.constData(),bytes.size()),std::string_view(manual.constData(),manual.size()));
      if(!r.error.empty()){
        output->clear();
        status->setText(r.error=="reserved"?QStringLiteral("すでにRekeyの伏字記号が含まれています。元のログを入力してください。"):QStringLiteral("入力、容量、制御文字を確認してください。"));
        return;
      }
      const auto total=r.occurrences[0]+r.occurrences[1]+r.occurrences[2]+r.literal_occurrences+r.merged_occurrences;
      if(!total){
        output->clear();status->setText(QStringLiteral("置換できるアドレス・指定文字列はありません。共有前に必ず原文を確認してください。"));return;
      }
      output->setPlainText(QString::fromUtf8(r.text.data(),r.text.size()));
      status->setText(QStringLiteral("IPv4 %1件（%2種類） / IPv6 %3件（%4種類） / MAC %5件（%6種類）")
          .arg(qulonglong(r.occurrences[0])).arg(qulonglong(r.unique[0])).arg(qulonglong(r.occurrences[1])).arg(qulonglong(r.unique[1])).arg(qulonglong(r.occurrences[2])).arg(qulonglong(r.unique[2]))+
          QStringLiteral(" / 指定文字列 %1件 / 重複範囲の統合 %2件").arg(qulonglong(r.literal_occurrences)).arg(qulonglong(r.merged_occurrences)));
    });run->setObjectName("rekeyMaskRun");
    v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("伏字にした結果をコピー"),[this,output]{
      if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());
    });copy->setObjectName("rekeyMaskCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(source,&QPlainTextEdit::textChanged,this,[=]{output->clear();status->clear();});
    connect(literals,&QPlainTextEdit::textChanged,this,[=]{output->clear();status->clear();});
    v->addWidget(Hint(QStringLiteral("完全な匿名化ではありません。追加欄は大文字小文字・空白を含め完全一致、1行1件（64行まで、1件2～256バイト）。重なる範囲はまとめて伏字にします。指定していないホスト名、氏名、メール、パスワード、トークン、認識できない表記等は残るため、必ず結果を確認してください。バージョン番号も対象になる場合があります。伏字はこの変換の中だけで有効。通信・保存・自動コピーなし。")));
    v->addStretch();
  }

  void BuildAddressExtract(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral(
        "ログや ipconfig の結果からIPv4・IPv6・MACアドレスを抽出します。"
        "入力・結果はPC内でのみ処理し、保存・通信しません。")));
    auto* source=new QPlainTextEdit;
    source->setObjectName("rekeyAddressSource");
    source->setAccessibleName(QStringLiteral("抽出元のログ"));
    source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("ログや表を貼り付け（最大256KiB）"));
    source->setLineWrapMode(QPlainTextEdit::NoWrap);
    source->setMinimumHeight(110);
    v->addWidget(source,1);
    auto* kind=new QComboBox;
    kind->setObjectName("rekeyAddressKind");
    kind->setAccessibleName(QStringLiteral("抽出結果の種類"));
    for(const char* label:{"すべて","IPv4 / CIDR","IPv6 / CIDR","MAC"})kind->addItem(Str(label));
    auto* detail=new QCheckBox(QStringLiteral("種類・出現回数・最初／最後の行番号の表（TSV）"));
    detail->setObjectName("rekeyAddressDetail");
    auto* status=Hint(QString());
    status->setObjectName("rekeyAddressStatus");
    status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;
    output->setObjectName("rekeyAddressOutput");
    output->setAccessibleName(QStringLiteral("抽出したアドレス"));
    output->setReadOnly(true);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);
    output->setMinimumHeight(110);
    auto result=std::make_shared<rekey_tools::AddressExtractResult>();
    auto displayed=std::make_shared<std::vector<size_t>>();
    auto occurrence=std::make_shared<size_t>(0);
    auto selected=std::make_shared<std::optional<size_t>>();
    auto* jump_status=Hint(QStringLiteral("結果の行を選んで、元のログを確認できます。"));
    jump_status->setObjectName("rekeyAddressJumpStatus");
    jump_status->setTextFormat(Qt::PlainText);
    auto* navigation=new QHBoxLayout;
    auto* first=new QPushButton(QStringLiteral("最初"));
    auto* previous=new QPushButton(QStringLiteral("前へ"));
    auto* next=new QPushButton(QStringLiteral("次へ"));
    auto* last=new QPushButton(QStringLiteral("最後"));
    first->setObjectName("rekeyAddressFirst");
    previous->setObjectName("rekeyAddressPrevious");
    next->setObjectName("rekeyAddressNext");
    last->setObjectName("rekeyAddressLast");
    for(auto* b:{first,previous,next,last}) {
      b->setEnabled(false);
      navigation->addWidget(b);
    }
    auto sync=[=] {
      const int block=output->textCursor().blockNumber()-(detail->isChecked()?1:0);
      std::optional<size_t> index;
      if(block>=0&&static_cast<size_t>(block)<displayed->size())
        index=(*displayed)[block];
      if(index!=*selected) {
        *selected=index;*occurrence=0;
        source->setExtraSelections({});
      }
      if(!index||*index>=result->values.size()||result->values[*index].lines.empty()){
        for(auto* b:{first,previous,next,last})b->setEnabled(false);
        jump_status->setText(QStringLiteral("結果の行を選んで、元のログを確認できます。"));
        return;
      }
      const auto& lines=result->values[*index].lines;
      *occurrence=std::min(*occurrence,lines.size()-1);
      first->setEnabled(true);last->setEnabled(true);
      previous->setEnabled(*occurrence>0);next->setEnabled(*occurrence+1<lines.size());
      jump_status->setText(QStringLiteral("出現行 %1 / %2  •  元の%3行目")
          .arg(static_cast<qulonglong>(*occurrence+1)).arg(static_cast<qulonglong>(lines.size()))
          .arg(static_cast<qulonglong>(lines[*occurrence])));
    };
    auto jump=[=](int step){
      if(!*selected||**selected>=result->values.size())return;
      const auto& lines=result->values[**selected].lines;
      if(lines.empty())return;
      if(step==-2)*occurrence=0;
      else if(step==2)*occurrence=lines.size()-1;
      else if(step==-1&&*occurrence>0)--*occurrence;
      else if(step==1&&*occurrence+1<lines.size())++*occurrence;
      const auto block=source->document()->findBlockByNumber(static_cast<int>(lines[*occurrence]-1));
      if(!block.isValid())return;
      QTextCursor cursor(block);
      cursor.select(QTextCursor::LineUnderCursor);
      source->setTextCursor(cursor);source->centerCursor();
      QTextEdit::ExtraSelection highlight;
      highlight.cursor=cursor;
      highlight.format.setBackground(source->palette().highlight());
      highlight.format.setForeground(source->palette().highlightedText());
      source->setExtraSelections({highlight});
      sync();
    };
    connect(first,&QPushButton::clicked,this,[jump]{jump(-2);});
    connect(previous,&QPushButton::clicked,this,[jump]{jump(-1);});
    connect(next,&QPushButton::clicked,this,[jump]{jump(1);});
    connect(last,&QPushButton::clicked,this,[jump]{jump(2);});
    connect(output,&QPlainTextEdit::cursorPositionChanged,this,sync);
    auto render=[=] {
      QStringList rows;displayed->clear();
      const char* names[]={"IPv4","IPv6","MAC"};
      for(size_t i=0;i<result->values.size();++i) {
        const auto& a=result->values[i];
        const auto index=static_cast<int>(a.kind);
        if(kind->currentIndex()!=0&&kind->currentIndex()!=index+1)continue;
        displayed->push_back(i);
        const auto value=QString::fromUtf8(a.address.data(),a.address.size());
        if(detail->isChecked())
          rows.append(QStringLiteral("%1\t%2\t%3\t%4\t%5").arg(Str(names[index])).arg(value)
                  .arg(static_cast<qulonglong>(a.count)).arg(static_cast<qulonglong>(a.first_line))
                  .arg(static_cast<qulonglong>(a.lines.back())));
        else rows.append(value);
      }
      if(detail->isChecked()&&!rows.isEmpty())rows.prepend(QStringLiteral("種類\tアドレス\t出現回数\t最初の行\t最後の行"));
      *selected=std::nullopt;*occurrence=0;source->setExtraSelections({});
      output->setPlainText(rows.join('\n'));
      if(detail->isChecked()&&!displayed->empty()){
        QTextCursor cursor(output->document()->findBlockByNumber(1));
        output->setTextCursor(cursor);
      }
      sync();
    };
    auto* run=Action(v,QStringLiteral("アドレスを抽出する"),[source,status,result,render]{
      const auto input=source->toPlainText().toUtf8();
      *result=rekey_tools::ExtractAddresses(std::string_view(input.constData(),input.size()));
      render();
      if(!result->error.empty()) {
        status->setText(result->error=="size" ? QStringLiteral("入力が256KiBを超えています。範囲を絞ってください。")
                : QStringLiteral("一意アドレスが4096件を超えています。範囲を絞ってください。"));
        return;
      }
      if(result->values.empty()){status->setText(QStringLiteral("有効な形式のアドレスがありません。"));return;}
      auto n=[](size_t v){return static_cast<qulonglong>(v);};
      status->setText(QStringLiteral("一意 %1件 / 出現 IPv4 %2回・IPv6 %3回・MAC %4回")
          .arg(n(result->values.size())).arg(n(result->occurrences[0])).arg(n(result->occurrences[1])).arg(n(result->occurrences[2])));
    });
    run->setObjectName("rekeyAddressRun");
    v->addWidget(status);v->addWidget(kind);v->addWidget(detail);v->addWidget(output,1);
    v->addWidget(jump_status);v->addLayout(navigation);
    auto* copy=Action(v,QStringLiteral("抽出結果をコピー"),[this,output]{
      if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());
    });
    copy->setObjectName("rekeyAddressCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[copy,output]{copy->setEnabled(!output->toPlainText().isEmpty());});
    connect(source,&QPlainTextEdit::textChanged,this,[result,status,render]{*result={};status->clear();render();});
    connect(kind,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[render](int){render();});
    connect(detail,&QCheckBox::toggled,this,[render](bool){render();});
    v->addWidget(Hint(QStringLiteral(
        "出現順で重複をまとめ、IPv6とMACの表記を統一します。CIDRはホスト部分を変えず、ポート番号は除外します。"
        "IPv4と同じ形式のバージョン番号なども抽出されます。元の入力の候補であり、現在の接続先・ホスト名・疎通は確認しません。")));
    v->addStretch();
  }

  void BuildSubnetSplit(QVBoxLayout* v) {
    using namespace rekey_tools::network_match;
    v->addWidget(Hint(QStringLiteral("親CIDRを指定のプレフィックスで等分割します。IPv4・IPv6対応、最大4096区画。ホスト部のあるCIDRは範囲を勝手に広げず停止します。")));
    auto* form=new QFormLayout;v->addLayout(form);
    auto* source=new QLineEdit;source->setObjectName("rekeySplitSource");source->setAccessibleName(QStringLiteral("親CIDR"));
    source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("192.0.2.0/24 または 2001:db8::/48"));form->addRow(QStringLiteral("親CIDR"),source);
    auto* prefix=new QSpinBox;prefix->setObjectName("rekeySplitPrefix");prefix->setRange(0,128);prefix->setValue(27);
    prefix->setPrefix("/");form->addRow(QStringLiteral("分割後のプレフィックス"),prefix);
    auto* details=new QCheckBox(QStringLiteral("範囲・総数・IPv4使用可能範囲も表示（TSV）"));
    details->setObjectName("rekeySplitDetails");details->setChecked(true);v->addWidget(details);
    auto* status=Hint(QString());status->setObjectName("rekeySplitStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeySplitOutput");output->setAccessibleName(QStringLiteral("分割結果"));
    output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(160);
    auto result=std::make_shared<SubnetSplit>();
    auto show=[=]{const auto text=SubnetSplitText(*result,details->isChecked());output->setPlainText(QString::fromUtf8(text.data(),text.size()));};
    auto* run=Action(v,QStringLiteral("CIDRを等分割する"),[=]{
      const auto bytes=source->text().toUtf8();
      *result=SplitNetwork(std::string_view(bytes.constData(),bytes.size()),static_cast<unsigned>(prefix->value()));
      show();
      if(!result->error.empty()){
        QString msg=QStringLiteral("親CIDRの形式を確認してください。");
        if(result->error=="host_bits")msg=QStringLiteral("親CIDRにホスト部があります。意図しない範囲拡大を防ぐため停止しました。");
        else if(result->error=="prefix")msg=QStringLiteral("分割先は親以上、IPv4は32以下、IPv6は128以下を指定してください。");
        else if(result->error=="limit")msg=QStringLiteral("4096区画を超えています。分割幅を小さくしてください。");
        status->setText(msg);return;
      }
      const auto total=result->rows.front().total;
      status->setText(QStringLiteral("%1：%2区画 / 1区画あたり %3 アドレス")
          .arg(QString::fromUtf8(result->parent.data(),result->parent.size())).arg(static_cast<qulonglong>(result->rows.size())).arg(QString::fromUtf8(total.data(),total.size())));
    });run->setObjectName("rekeySplitRun");
    v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("分割結果をコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeySplitCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(source,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(prefix,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    connect(details,&QCheckBox::toggled,this,[=](bool){show();});
    v->addWidget(Hint(QStringLiteral("IPv4 /31はポイントツーポイント、/32は単一ホストの扱い。IPv6は総数のみで使用可能ホスト数・ブロードキャストを算出しません。接続確認や設定変更は行いません。")));v->addStretch();
  }
  void BuildCIDRDiff(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral(
      "変更前と変更後のIP範囲を比較します。CIDRの書き方・順序・重複が違っていても、同じアドレス集合なら差分なしです。"
      "許可/拒否やルール順序は評価しません。用途・条件が同じ範囲同士で比較してください。")));
    auto* lists=new QHBoxLayout;
    v->addLayout(lists);
    auto input=[&](const char* name,const QString& title,const QString& example){
      auto* col=new QVBoxLayout;
      lists->addLayout(col,1);
      col->addWidget(new QLabel(title));
      auto* edit=new QPlainTextEdit;
      edit->setObjectName(name);
      edit->setAccessibleName(title);
      edit->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      edit->setLineWrapMode(QPlainTextEdit::NoWrap);
      edit->setPlaceholderText(example);
      edit->setMinimumHeight(125);
      col->addWidget(edit);
      return edit;
    };
    auto* before=input("rekeyCIDRDiffBefore",QStringLiteral("変更前"),
                       QStringLiteral("192.0.2.0/24\n2001:db8::/32"));
    auto* after=input("rekeyCIDRDiffAfter",QStringLiteral("変更後"),
                      QStringLiteral("192.0.2.128/25\n203.0.113.1\n2001:db8::/32"));
    auto* status=Hint(QString());
    status->setObjectName("rekeyCIDRDiffStatus");
    auto result=std::make_shared<rekey_tools::network_match::RangeComparison>();
    auto* kind=new QComboBox;
    kind->setObjectName("rekeyCIDRDiffKind");
    kind->addItems({QStringLiteral("追加されたIP範囲"),QStringLiteral("削除されたIP範囲"),QStringLiteral("共通のIP範囲")});
    auto* output=new QPlainTextEdit;
    output->setObjectName("rekeyCIDRDiffOutput");
    output->setReadOnly(true);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);
    output->setMinimumHeight(150);
    auto show=[kind,output,result]{
      output->clear();
      if(!result->error.empty())return;
      const auto& group=kind->currentIndex()==0?result->added:
          kind->currentIndex()==1?result->removed:result->common;
      const auto value=rekey_tools::network_match::UnionText(group);
      output->setPlainText(QString::fromUtf8(value.data(),value.size()));
    };
    auto* run=Action(v,QStringLiteral("IP範囲の差分を照合"),[before,after,result,status,show]{
      const auto a=before->toPlainText().toUtf8();
      const auto b=after->toPlainText().toUtf8();
      *result=rekey_tools::network_match::CompareRanges(
          std::string_view(a.constData(),a.size()),std::string_view(b.constData(),b.size()));
      if(!result->error.empty()){
        QString msg=QStringLiteral("比較を停止しました。");
        auto report=[&](const QString& title,const rekey_tools::network_match::UnionResult& value){
          if(value.error.empty())return;
          msg+=QStringLiteral("\n")+title+QStringLiteral(": ");
          if(value.error=="empty"){msg+=QStringLiteral("入力してください。");return;}
          if(value.error=="limit"){msg+=QStringLiteral("2048行・256KiBを超えています。");return;}
          auto lines=[&](const QString& label,const std::vector<size_t>& list){
            if(list.empty())return;
            msg+=label;
            for(size_t i=0;i<std::min<size_t>(20,list.size());++i)
              msg+=QStringLiteral(" %1").arg(qulonglong(list[i]));
            if(list.size()>20)msg+=QStringLiteral(" …（全%1件）").arg(qulonglong(list.size()));
          };
          lines(QStringLiteral("不正行:"),value.invalid_lines);
          lines(QStringLiteral(" ホスト部のあるCIDR行:"),value.host_bit_lines);
        };
        report(QStringLiteral("変更前"),result->before);
        report(QStringLiteral("変更後"),result->after);
        if(result->error=="output_limit")msg+=QStringLiteral("\n結果の合計が8192CIDRを超えています。範囲を分けてください。");
        status->setText(msg);
      }else{
        QString msg=QStringLiteral("追加 %1 CIDR / 削除 %2 CIDR / 共通 %3 CIDR")
            .arg(qulonglong(result->added.cidrs.size()))
            .arg(qulonglong(result->removed.cidrs.size()))
            .arg(qulonglong(result->common.cidrs.size()));
        if(result->added.cidrs.empty()&&result->removed.cidrs.empty())
          msg+=QStringLiteral("\nアドレス集合に差分はありません。");
        status->setText(msg);
      }
      show();
    });
    run->setObjectName("rekeyCIDRDiffRun");
    v->addWidget(status);
    v->addWidget(kind);
    v->addWidget(output);
    auto* copy=Action(v,QStringLiteral("表示中のCIDR一覧をコピー"),[this,output]{
      if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());
    });
    copy->setObjectName("rekeyCIDRDiffCopy");
    copy->setEnabled(false);
    connect(kind,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[show](int){show();});
    connect(output,&QPlainTextEdit::textChanged,copy,[copy,output]{
      copy->setEnabled(!output->toPlainText().isEmpty());
    });
    auto clear=[result,status,output]{
      *result={};status->clear();output->clear();
    };
    connect(before,&QPlainTextEdit::textChanged,this,clear);
    connect(after,&QPlainTextEdit::textChanged,this,clear);
    v->addWidget(Hint(QStringLiteral("CIDR、単一IP、開始IP - 終了IPを1行ずつ入力。両欄必須。ホスト部・ラベル・不正行は拒否します。"
                                    "IPv4とIPv6を混ぜずに比較し、ネットワーク通信・設定変更・保存は行いません。")));
    v->addStretch();
  }

  void BuildCIDRUnion(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral(
      "1行にCIDR・単一IP・開始IP - 終了IP（両端を含む）のいずれかを入力。"
      "重複や連続する範囲を、対象外のIPを加えず最小個数のCIDRへまとめます。"
      "IPv4とIPv6は別々に処理し、端末内で計算するだけです。")));
    v->addWidget(Hint(QStringLiteral(
      "同じ用途・同じ許可条件の範囲だけをまとめてください。"
      "通信の許可／拒否・優先順位は判断しません。ラベル・コメントやホスト部が残ったCIDRは受け付けません。")));
    auto* source=new QPlainTextEdit;
    source->setObjectName("rekeyCIDRUnionSource");
    source->setAccessibleName(QStringLiteral("集約したいIP範囲"));
    source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setLineWrapMode(QPlainTextEdit::NoWrap);
    source->setPlaceholderText(QStringLiteral("192.0.2.0/25\n192.0.2.128 - 192.0.2.255\n2001:db8::1"));
    source->setMinimumHeight(150);
    v->addWidget(source);
    auto* output=new QPlainTextEdit;
    output->setObjectName("rekeyCIDRUnionOutput");
    output->setAccessibleName(QStringLiteral("正確に集約されたCIDR一覧"));
    output->setReadOnly(true);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);
    output->setMinimumHeight(160);
    auto* status=Hint(QString());
    status->setObjectName("rekeyCIDRUnionStatus");
    auto* run=Action(v,QStringLiteral("CIDRへ集約"),[source,output,status]{
      const auto bytes=source->toPlainText().toUtf8();
      const auto result=rekey_tools::network_match::ExactUnion(
          std::string_view(bytes.constData(),bytes.size()));
      output->clear();
      if(!result.error.empty()){
        QString message;
        if(result.error=="invalid"){
          message=QStringLiteral("集約を停止しました。");
          auto report=[&message](const QString& title,const std::vector<size_t>& lines){
            if(lines.empty())return;
            message+=QStringLiteral("\n")+title;
            for(size_t i=0;i<std::min<size_t>(20,lines.size());++i)
              message+=QStringLiteral(" %1").arg(qulonglong(lines[i]));
            if(lines.size()>20)message+=QStringLiteral(" …（全%1件）").arg(qulonglong(lines.size()));
          };
          report(QStringLiteral("不正行:"),result.invalid_lines);
          report(QStringLiteral("ホスト部のあるCIDR行:"),result.host_bit_lines);
        }else if(result.error=="empty")message=QStringLiteral("IP範囲を入力してください。");
        else if(result.error=="output_limit")message=QStringLiteral("結果が8192件を超えるため停止しました。範囲を分けてください。");
        else message=QStringLiteral("上限（2048行、256KiB）または計算エラー。");
        status->setText(message);return;
      }
      const auto text=rekey_tools::network_match::UnionText(result);
      output->setPlainText(QString::fromUtf8(text.data(),text.size()));
      status->setText(QStringLiteral("入力 %1行 → CIDR %2件（IPv4 %3 / IPv6 %4）・連続範囲 %5件")
        .arg(qulonglong(result.input_rows)).arg(qulonglong(result.cidrs.size()))
        .arg(qulonglong(result.ipv4_count)).arg(qulonglong(result.ipv6_count))
        .arg(qulonglong(result.merged_ranges)));
    });
    run->setObjectName("rekeyCIDRUnionRun");
    v->addWidget(status);
    v->addWidget(output);
    auto* copy=Action(v,QStringLiteral("CIDR一覧をコピー"),[this,output]{
      if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());
    });
    copy->setObjectName("rekeyCIDRUnionCopy");
    copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[copy,output]{
      copy->setEnabled(!output->toPlainText().isEmpty());
    });
    connect(source,&QPlainTextEdit::textChanged,this,[output,status]{output->clear();status->clear();});
    v->addWidget(Hint(QStringLiteral("入力・結果は設定や履歴に保存しません。コピーは一覧だけです。実際のルール変更は行いません。")));
    v->addStretch();
  }

  void BuildIntervalBatch(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("1行に開始時刻・タブ・終了時刻、任意でタブ＋ラベル。複数作業の所要時間と重複を除いた実時間を別々に合計します。")));
    auto* event_mode=new QCheckBox(QStringLiteral("実行ID・開始/終了・時刻の記録から照合"));
    event_mode->setObjectName("rekeyIntervalEvents");v->addWidget(event_mode);
    auto* zone=new QComboBox;zone->setObjectName("rekeyIntervalZone");zone->setAccessibleName(QStringLiteral("時刻に明記がない場合のタイムゾーン"));
    zone->addItems({QStringLiteral("時刻のタイムゾーン明記必須"),QStringLiteral("明記なしはJST（+09:00）"),QStringLiteral("明記なしはUTC（Z）")});v->addWidget(zone);
    auto* input=new QPlainTextEdit;input->setObjectName("rekeyIntervalSource");input->setAccessibleName(QStringLiteral("開始・終了時刻の一覧"));
    input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);input->setLineWrapMode(QPlainTextEdit::NoWrap);
    input->setPlaceholderText(QStringLiteral("2026-12-24 22:00:00+09:00\t2026-12-25 00:10:00+09:00\tバックアップ"));input->setMinimumHeight(110);v->addWidget(input,1);
    auto* window=new QCheckBox(QStringLiteral("確認対象の期間を指定して空白・重複を表示"));
    window->setObjectName("rekeyIntervalWindow");v->addWidget(window);
    auto* limits=new QWidget;auto* fields=new QHBoxLayout(limits);fields->setContentsMargins(0,0,0,0);
    auto* from=new QLineEdit;from->setObjectName("rekeyIntervalFrom");from->setAccessibleName(QStringLiteral("確認対象の開始時刻"));
    auto* until=new QLineEdit;until->setObjectName("rekeyIntervalUntil");until->setAccessibleName(QStringLiteral("確認対象の終了時刻"));
    from->setPlaceholderText(QStringLiteral("開始 YYYY-MM-DD HH:MM:SS"));until->setPlaceholderText(QStringLiteral("終了 YYYY-MM-DD HH:MM:SS"));
    for(auto* edit:{from,until}){edit->setMaxLength(95);edit->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);fields->addWidget(edit);}
    limits->hide();v->addWidget(limits);
    auto* view=new QComboBox;view->setObjectName("rekeyIntervalView");view->setAccessibleName(QStringLiteral("期間の表示内容"));
    view->addItems({QStringLiteral("元入力行と所要時間"),QStringLiteral("確認対象内の時系列・空白・重複"),QStringLiteral("開始・終了の全元行監査")});
    view->hide();v->addWidget(view);
    auto result=std::make_shared<rekey_tools::IntervalBatchResult>();
    auto* status=Hint(QString());status->setObjectName("rekeyIntervalStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyIntervalOutput");output->setAccessibleName(QStringLiteral("期間集計結果"));
    output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(130);
    auto show_view=[=]{
      const auto& text=event_mode->isChecked()&&view->currentIndex()==2?result->event_audit:window->isChecked()&&view->currentIndex()==1?result->coverage:result->text;
      output->setPlainText(QString::fromUtf8(text.data(),text.size()));
    };
    auto* run=Action(v,QStringLiteral("所要時間を一括計算"),[=]{
      const auto bytes=input->toPlainText().toUtf8();
      const auto a=from->text().toUtf8(),b=until->text().toUtf8();
      if(window->isChecked()&&(a.trimmed().isEmpty()||b.trimmed().isEmpty())){
        *result={};output->clear();status->setText(QStringLiteral("確認対象の開始・終了時刻を両方指定してください。"));return;
      }
      if(event_mode->isChecked()){
        *result=rekey_tools::IntervalEventBatch(std::string_view(bytes.constData(),bytes.size()),zone->currentIndex(),
          window->isChecked()?std::string_view(a.constData(),a.size()):std::string_view{},window->isChecked()?std::string_view(b.constData(),b.size()):std::string_view{});
      }else *result=window->isChecked()?rekey_tools::IntervalBatch(std::string_view(bytes.constData(),bytes.size()),zone->currentIndex(),
        std::string_view(a.constData(),a.size()),std::string_view(b.constData(),b.size())):
        rekey_tools::IntervalBatch(std::string_view(bytes.constData(),bytes.size()),zone->currentIndex());
      const auto& r=*result;
      if(!r.error.empty()){output->clear();status->setText(r.error=="window"?QStringLiteral("確認対象の時刻または順序が不正です。"):QStringLiteral("入力の形式・上限（1000行、256KiB）を確認してください。"));return;}
      show_view();
      QString msg=QStringLiteral("有効 %1 / 不正・逆順 %2").arg(qulonglong(r.valid)).arg(qulonglong(r.invalid));
      if(r.event_mode){
        msg=QStringLiteral("元記録 %1行 / 実行ID %2 / 採用 %3 / 保留 %4 / ID空欄・不正 %5行").arg(qulonglong(r.event_rows)).arg(qulonglong(r.event_groups)).arg(qulonglong(r.valid)).arg(qulonglong(r.invalid)).arg(qulonglong(r.event_missing_key));
        msg+=QStringLiteral("\n記録不正 %1ID / 重複 %2ID / 開始・終了不足 %3ID / 逆順 %4ID").arg(qulonglong(r.event_invalid_groups)).arg(qulonglong(r.event_duplicate_groups)).arg(qulonglong(r.event_missing_pairs)).arg(qulonglong(r.event_reversed_groups));
        if(!r.valid)msg+=QStringLiteral("\n採用できる区間がないため、時間集計なし。全元行監査を確認してください。");
      }
      if(r.valid)msg+=QStringLiteral("\n所要時間の合計 %1ms / 重複を除いた実時間 %2ms").arg(QString::fromUtf8(r.total_ms.data(),r.total_ms.size()),QString::fromUtf8(r.union_ms.data(),r.union_ms.size()));
      if(r.window_enabled){
        const auto q=[](const std::string& x){return QString::fromUtf8(x.data(),x.size());};
        msg+=QStringLiteral("\n対象期間 %1ms / 記録区間 %2ms / 入力上記録なし %3ms / 重複区間 %4ms")
          .arg(q(r.window_ms),q(r.covered_ms),q(r.uncovered_ms),q(r.overlap_ms));
        msg+=QStringLiteral("\n時:分:秒  対象 %1 / 記録 %2 / 記録なし %3 / 重複 %4（最長記録なし %5）")
          .arg(q(r.window_clock),q(r.covered_clock),q(r.uncovered_clock),q(r.overlap_clock),q(r.longest_gap_clock));
        msg+=QStringLiteral("\n記録なし区間 %1件（最長 %2ms）/ 最大同時入力区間 %3本 / 対象内 %4件（境界調整 %5件）/ 対象外 %6件 / 0秒 %7件")
          .arg(qulonglong(r.gaps)).arg(q(r.longest_gap_ms)).arg(qulonglong(r.peak)).arg(qulonglong(r.in_window))
          .arg(qulonglong(r.clipped)).arg(qulonglong(r.outside)).arg(qulonglong(r.zero));
        if(r.invalid)msg+=QStringLiteral("\n不正行を除いた入力上の集計です。記録なしは停止や障害を意味しません。");
      }
      if(r.escaped)msg+=QStringLiteral(" / 数式防止ラベル %1").arg(qulonglong(r.escaped));
      status->setText(msg);
    });run->setObjectName("rekeyIntervalRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyIntervalCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{*result={};output->clear();status->clear();};
    connect(window,&QCheckBox::toggled,this,[=](bool on){clear();limits->setVisible(on);view->setVisible(on||event_mode->isChecked());view->setCurrentIndex(on?1:0);});
    connect(event_mode,&QCheckBox::toggled,this,[=](bool on){
      clear();view->setVisible(on||window->isChecked());view->setCurrentIndex(0);
      input->setPlaceholderText(on?QStringLiteral("job-001\t開始\t2026-12-24 22:00:00+09:00\njob-001\t終了\t2026-12-25 00:10:00+09:00"):QStringLiteral("2026-12-24 22:00:00+09:00\t2026-12-25 00:10:00+09:00\tバックアップ"));
    });
    connect(from,&QLineEdit::textChanged,this,clear);connect(until,&QLineEdit::textChanged,this,clear);
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){show_view();});
    connect(input,&QPlainTextEdit::textChanged,this,clear);
    connect(zone,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    v->addWidget(Hint(QStringLiteral("明示された時差は優先します。逆順・欠損を推測で埋めず、集計から除外します。確認対象は開始を含み終了を含まない範囲です。記録なし＝停止・障害ではありません。同一入力の重複も区間本数に含まれます。時計の同期は確認しません。実行ID方式は1IDにつき開始・終了各1件のみ採用し、不明・重複を保留します。同じジョブの複数回実行は別IDを指定してください。入力・結果は保存・通信しません。")));v->addStretch();
  }

  void BuildLogClassify(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("ログを貼り付け、行頭の明示レベル（時刻付きも可）で分類します。同じレベル・メッセージをまとめ、最初と最後の入力行を残します。")));
    auto* input=new QPlainTextEdit;input->setObjectName("rekeyLogSource");input->setAccessibleName(QStringLiteral("分類するログ"));
    input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    input->setLineWrapMode(QPlainTextEdit::NoWrap);input->setMinimumHeight(120);v->addWidget(input,1);
    input->setPlaceholderText(QStringLiteral("2026-12-24 22:00:00 [ERROR] 接続失敗\n2026-12-24 22:01:00 [WARN] 再試行\n2026-12-24 22:02:00 [ERROR] 接続失敗"));
    auto* filter=new QComboBox;filter->setObjectName("rekeyLogFilter");filter->setAccessibleName(QStringLiteral("抽出するログレベル"));
    filter->addItem(QStringLiteral("全レベル"),-1);
    for(size_t i=0;i<rekey_tools::kLogLabels.size();++i){const auto l=rekey_tools::kLogLabels[i];filter->addItem(QString::fromUtf8(l.data(),l.size()),int(i));}
    v->addWidget(filter);
    auto* view=new QComboBox;view->setObjectName("rekeyLogView");view->setAccessibleName(QStringLiteral("表示するログ結果"));
    view->addItems({QStringLiteral("同一メッセージの集計"),QStringLiteral("元の入力順で全該当行")});v->addWidget(view);
    auto* status=Hint(QString());status->setObjectName("rekeyLogStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyLogOutput");output->setAccessibleName(QStringLiteral("ログ分類結果"));
    output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(140);
    auto* run=Action(v,QStringLiteral("ログを分類する"),[=]{
      const auto bytes=input->toPlainText().toUtf8();const auto r=rekey_tools::ClassifyLog(std::string_view(bytes.constData(),bytes.size()),filter->currentData().toInt());
      if(!r.error.empty()){
        output->clear();status->setText(QStringLiteral("空欄・入力形式・上限（4096行、256KiB）を確認してください。問題行：%1").arg(qulonglong(r.error_line)));return;
      }
      const auto& text=view->currentIndex()==0?r.groups:r.details;
      output->setPlainText(QString::fromUtf8(text.data(),text.size()));
      QString summary=QStringLiteral("重大 %1 / エラー %2 / 警告 %3 / 情報 %4 / デバッグ %5 / トレース %6 / 未分類 %7")
        .arg(qulonglong(r.counts[0])).arg(qulonglong(r.counts[1])).arg(qulonglong(r.counts[2])).arg(qulonglong(r.counts[3])).arg(qulonglong(r.counts[4])).arg(qulonglong(r.counts[5])).arg(qulonglong(r.counts[6]));
      summary+=QStringLiteral("\n抽出後のメッセージ種類 %1 / 空行 %2").arg(qulonglong(r.unique)).arg(qulonglong(r.blank));
      if(r.escaped)summary+=QStringLiteral(" / 数式に見える項目を保護");
      status->setText(summary);
    });run->setObjectName("rekeyLogRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("表示結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyLogCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{output->clear();status->clear();};
    connect(input,&QPlainTextEdit::textChanged,this,clear);
    connect(filter,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    connect(view,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    v->addWidget(Hint(QStringLiteral("本文中のerror等は重症度と判定しません。時刻は記載値のまま、推測なし。未分類も残します。レベル名・メッセージの完全一致のみ集計。通信・自動保存・元ログ変更なし。")));v->addStretch();
  }

  void BuildLogTimeline(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("2つのログを実際の記載時刻で並べ、イベントの時間差を見ます。UTC・JSTを併記し、元のログと行番号を維持します。")));
    struct Input {QPlainTextEdit* text;QComboBox* zone;};
    auto* sides=new QHBoxLayout;
    auto input=[&](const char* name,const char* prefix){
      auto* box=new QVBoxLayout;box->addWidget(new QLabel(Str(name)));
      auto* zone=new QComboBox;zone->setObjectName(QString::fromLatin1(prefix)+"Zone");
      zone->setAccessibleName(Str(name)+QStringLiteral(" 時差なしの時刻の扱い"));
      zone->addItems({QStringLiteral("時差明示のみ"),QStringLiteral("時差なしはJST"),QStringLiteral("時差なしはUTC")});box->addWidget(zone);
      auto* text=new QPlainTextEdit;text->setObjectName(QString::fromLatin1(prefix)+"Text");text->setAccessibleName(Str(name));
      text->setLineWrapMode(QPlainTextEdit::NoWrap);text->setMinimumHeight(120);
      text->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      text->setPlaceholderText(QStringLiteral("2026-12-25 09:00:00 [INFO] 処理開始"));
      box->addWidget(text,1);sides->addLayout(box,1);return Input{text,zone};
    };
    auto a=input("A（ログ1）","rekeyTimelineA"),b=input("B（ログ2）","rekeyTimelineB");v->addLayout(sides,1);
    auto* status=Hint(QString());status->setTextFormat(Qt::PlainText);status->setObjectName("rekeyTimelineStatus");
    auto* output=new QPlainTextEdit;output->setObjectName("rekeyTimelineOutput");output->setAccessibleName(QStringLiteral("時系列結果"));
    output->setReadOnly(true);output->setLineWrapMode(QPlainTextEdit::NoWrap);output->setMinimumHeight(160);
    auto* run=Action(v,QStringLiteral("ログを時系列に統合"),[=]{
      const auto x=a.text->toPlainText().toUtf8(),y=b.text->toPlainText().toUtf8();
      auto r=rekey_tools::MergeLogTimeline(std::string_view(x.constData(),x.size()),std::string_view(y.constData(),y.size()),a.zone->currentIndex(),b.zone->currentIndex());
      if(!r.error.empty()){
        output->clear();status->setText(QStringLiteral("入力形式・容量・空欄を確認してください。%1側 %2行").arg(r.error_side?QStringLiteral("B"):QStringLiteral("A")).arg(qulonglong(r.error_line)));return;
      }
      output->setPlainText(QString::fromUtf8(r.text.data(),r.text.size()));
      QString msg=QStringLiteral("A 時刻確認 %1 / 不明 %2　B 時刻確認 %3 / 不明 %4\n空行 A %5 / B %6。不明行は末尾に元の順序で表示。")
        .arg(qulonglong(r.timed[0])).arg(qulonglong(r.unknown[0])).arg(qulonglong(r.timed[1])).arg(qulonglong(r.unknown[1])).arg(qulonglong(r.blank[0])).arg(qulonglong(r.blank[1]));
      if(r.escaped)msg+=QStringLiteral(" 数式に見える項目を保護。");
      status->setText(msg);
    });run->setObjectName("rekeyTimelineRun");v->addWidget(status);v->addWidget(output,1);
    auto* copy=Action(v,QStringLiteral("時系列結果をTSVでコピー"),[this,output]{if(!output->toPlainText().isEmpty())CopyText(output->toPlainText());});
    copy->setObjectName("rekeyTimelineCopy");copy->setEnabled(false);
    connect(output,&QPlainTextEdit::textChanged,copy,[=]{copy->setEnabled(!output->toPlainText().isEmpty());});
    auto clear=[=]{output->clear();status->clear();};
    for(auto side:{a,b}){
      connect(side.text,&QPlainTextEdit::textChanged,this,clear);
      connect(side.zone,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){clear();});
    }
    v->addWidget(Hint(QStringLiteral("明示時差が最優先。日時のない行に時刻を割り当てず、不明行に差を計算しません。入力順の同時刻を維持します。時計の同期や因果関係は保証しません。各4096行・256KiB。元のファイル変更、保存・通信なし。")));v->addStretch();
  }

  void BuildTimestampBatch(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral(
      "1行にタイムゾーン付き時刻、任意でタブ＋ラベルを入力。UNIX値は unix: または unixms: と単位を明示してください。"
      "小数秒は最大9桁（WindowsイベントログのSystemTimeにも対応）。時系列・差は元の精度を維持します。PC内の計算だけで入力や結果を保存しません。")));
    auto* source=new QPlainTextEdit;
    source->setObjectName("rekeyTimestampBatchSource");
    source->setAccessibleName(QStringLiteral("時刻の一覧"));
    source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    source->setPlaceholderText(QStringLiteral("2026-12-24T12:00:00Z\t処理開始\n2026-12-24T21:00:01.250+09:00\t完了"));
    source->setMinimumHeight(140);
    v->addWidget(source);
    auto* sort=new QCheckBox(QStringLiteral("時刻順に並べ替える（不正行は末尾）"));
    sort->setObjectName("rekeyTimestampBatchSort");
    v->addWidget(sort);
    auto* result=new QPlainTextEdit;
    result->setReadOnly(true);
    result->setObjectName("rekeyTimestampBatchOutput");
    result->setMinimumHeight(180);
    auto* status=Hint(QString());
    status->setObjectName("rekeyTimestampBatchStatus");
    auto* calculate=Action(v,QStringLiteral("時刻を一括変換"),[source,sort,result,status]{
      const auto bytes=source->toPlainText().toUtf8();
      const auto rows=rekey_tools::TimestampBatch(std::string_view(bytes.constData(),bytes.size()),sort->isChecked());
      const auto output=rekey_tools::TimestampBatchTSV(rows);
      result->setPlainText(QString::fromUtf8(output.data(),output.size()));
      if(rows.too_large){status->setText(QStringLiteral("上限（1000行、256KiB）を超えています。"));return;}
      QString message=QStringLiteral("有効 %1 / 不正 %2").arg(qulonglong(rows.valid)).arg(qulonglong(rows.invalid));
      if(rows.span){
        const auto span=rekey_tools::TimestampDeltaMillis(*rows.span);
        message+=QStringLiteral(" / 最古〜最新 %1ms").arg(QString::fromUtf8(span.data(),span.size()));
      }
      if(rows.escaped)message+=QStringLiteral(" / 表計算向け数式防止を行ったラベル %1件").arg(qulonglong(rows.escaped));
      status->setText(message);
    });
    calculate->setObjectName("rekeyTimestampBatchRun");
    v->addWidget(status);
    v->addWidget(result);
    auto* copy=Action(v,QStringLiteral("TSVをコピー"),[this,result]{
      if(!result->toPlainText().isEmpty())CopyText(result->toPlainText());
    });
    copy->setObjectName("rekeyTimestampBatchCopy");
    copy->setEnabled(false);
    connect(result,&QPlainTextEdit::textChanged,copy,[copy,result]{copy->setEnabled(!result->toPlainText().isEmpty());});
    auto invalidate=[result,status]{result->clear();status->clear();};
    connect(source,&QPlainTextEdit::textChanged,this,invalidate);
    connect(sort,&QCheckBox::toggled,this,[invalidate](bool){invalidate();});
    v->addWidget(Hint(QStringLiteral("不正行は行番号で確認できます。入力順では不正な行をまたぐ差を計算しません。JSTは固定+09:00、夏時間は推定しません。UNIX(ms)欄のみミリ秒未満を切り下げます。時刻順は記録値の順序であり、時計が同期しているとは限りません。")));
    v->addStretch();
  }

  void BuildBusinessDays(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral("起算日を含めず、指定した営業日数だけ前後した日付を計算します。標準は月〜金。祝日や社休日・振替出勤日は自分で指定してください。")));
    auto* row=new QHBoxLayout;
    auto* start=new QLineEdit;start->setObjectName("rekeyBusinessStart");
    start->setAccessibleName(QStringLiteral("起算日"));start->setMaxLength(20);
    start->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    start->setPlaceholderText("YYYY/MM/DD");const auto today=rekey_tools::Today();
    if(today.ok())start->setText(Str(rekey_tools::BusinessIso(std::chrono::sys_days(today)).c_str()));
    row->addWidget(new QLabel(QStringLiteral("起算日")));row->addWidget(start,1);
    auto* days=new QSpinBox;days->setObjectName("rekeyBusinessOffset");
    days->setAccessibleName(QStringLiteral("営業日数（負数は前の日付）"));days->setRange(-3660,3660);days->setValue(5);
    row->addWidget(new QLabel(QStringLiteral("営業日数")));row->addWidget(days);v->addLayout(row);
    auto* exceptions=new QHBoxLayout;
    auto input=[&](const char* name,const QString& label){
      auto* box=new QVBoxLayout;box->addWidget(new QLabel(label));
      auto* edit=new QPlainTextEdit;edit->setObjectName(name);edit->setAccessibleName(label);
      edit->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      edit->setPlaceholderText("YYYY/MM/DD");edit->setMaximumHeight(110);box->addWidget(edit);exceptions->addLayout(box,1);return edit;
    };
    auto* holidays=input("rekeyBusinessHolidays",QStringLiteral("休日（1行1日）"));
    auto* workdays=input("rekeyBusinessWorkdays",QStringLiteral("振替出勤日（1行1日）"));
    v->addLayout(exceptions);
    auto* status=Hint(QString());status->setObjectName("rekeyBusinessStatus");status->setTextFormat(Qt::PlainText);
    auto* output=new QLineEdit;output->setObjectName("rekeyBusinessOutput");output->setAccessibleName(QStringLiteral("期日計算結果"));output->setReadOnly(true);
    auto* run=Action(v,QStringLiteral("営業日から期日を計算"),[=]{
      const auto a=start->text().toUtf8(),h=holidays->toPlainText().toUtf8(),w=workdays->toPlainText().toUtf8();
      auto r=rekey_tools::BusinessDayOffset(std::string_view(a.constData(),a.size()),days->value(),
          std::string_view(h.constData(),h.size()),std::string_view(w.constData(),w.size()));
      if(!r.error.empty()){
        output->clear();status->setText(r.error=="conflict"?QStringLiteral("同じ日付が休日と出勤日の両方にあります。"):QStringLiteral("日付の形式・数・範囲を確認してください。"));return;
      }
      output->setText(Str(r.label.c_str()));
      QString summary=QStringLiteral("暦日 %1日 / 土日除外 %2日 / 指定休日 %3日 / 指定出勤日 %4日。登録休日 %5日、出勤日 %6日。")
        .arg(qulonglong(r.elapsed)).arg(qulonglong(r.weekend)).arg(qulonglong(r.holiday)).arg(qulonglong(r.overrides)).arg(qulonglong(r.holiday_count)).arg(qulonglong(r.override_count));
      if(!r.working)summary+=QStringLiteral(" 結果日は休業日です（0日指定）。");
      if(!r.holiday_count)summary+=QStringLiteral(" 祝日・社休日は未指定。");
      status->setText(summary);
    });run->setObjectName("rekeyBusinessRun");v->addWidget(output);v->addWidget(status);
    auto* copy=Action(v,QStringLiteral("計算した日付をコピー"),[this,output]{if(!output->text().isEmpty())CopyText(output->text());});
    copy->setObjectName("rekeyBusinessCopy");copy->setEnabled(false);
    connect(output,&QLineEdit::textChanged,copy,[=]{copy->setEnabled(!output->text().isEmpty());});
    auto clear=[=]{output->clear();status->clear();};
    connect(start,&QLineEdit::textChanged,this,[=](const QString&){clear();});
    connect(days,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){clear();});
    connect(holidays,&QPlainTextEdit::textChanged,this,clear);connect(workdays,&QPlainTextEdit::textChanged,this,clear);
    v->addWidget(Hint(QStringLiteral("開始日を含めない。負数は前へ、0は起算日のまま。休日と出勤日の重複はエラー。祝日データや社内カレンダーの自動取得はしません。入力・結果の保存と通信なし。")));
    v->addWidget(Hint(QStringLiteral("台帳の期日を一括計算（上の休日・振替出勤日を使用）")));
    auto* batch_format=new QComboBox;batch_format->setObjectName("rekeyBusinessBatchFormat");
    batch_format->addItems({QStringLiteral("タブ区切り"),QStringLiteral("CSV")});v->addWidget(batch_format);
    auto* batch_header=new QCheckBox(QStringLiteral("先頭レコードは見出し"));batch_header->setChecked(true);v->addWidget(batch_header);
    auto* batch_source=new QPlainTextEdit;batch_source->setObjectName("rekeyBusinessBatchSource");batch_source->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
    batch_source->setPlaceholderText(QStringLiteral("ID\t起算日\t営業日数\t現在の期日\n001\t2026/12/25\t2\t2026/12/29"));
    batch_source->setLineWrapMode(QPlainTextEdit::NoWrap);batch_source->setMinimumHeight(110);v->addWidget(batch_source);
    auto* batch_form=new QFormLayout;
    auto* bstart=new QSpinBox;bstart->setObjectName("rekeyBusinessBatchStart");bstart->setRange(1,256);bstart->setValue(2);
    auto* boffset=new QSpinBox;boffset->setObjectName("rekeyBusinessBatchOffset");boffset->setRange(0,256);boffset->setSpecialValueText(QStringLiteral("上の固定営業日数"));
    auto* bactual=new QSpinBox;bactual->setObjectName("rekeyBusinessBatchActual");bactual->setRange(0,256);bactual->setSpecialValueText(QStringLiteral("比較しない"));
    batch_form->addRow(QStringLiteral("起算日列"),bstart);batch_form->addRow(QStringLiteral("営業日数列"),boffset);batch_form->addRow(QStringLiteral("既存期日列（任意）"),bactual);v->addLayout(batch_form);
    auto* bstatus=Hint(QString());bstatus->setObjectName("rekeyBusinessBatchStatus");bstatus->setTextFormat(Qt::PlainText);
    auto* bview=new QComboBox;bview->setObjectName("rekeyBusinessBatchView");bview->addItems({QStringLiteral("全件と期日"),QStringLiteral("要確認のみ")});v->addWidget(bview);
    auto* bout=new QPlainTextEdit;bout->setObjectName("rekeyBusinessBatchOutput");bout->setReadOnly(true);bout->setLineWrapMode(QPlainTextEdit::NoWrap);bout->setMinimumHeight(110);
    auto batch=std::make_shared<rekey_tools::BusinessDeadlineResult>();
    auto bshow=[=]{const auto& text=bview->currentIndex()==0?batch->all:batch->review;bout->setPlainText(QString::fromUtf8(text.data(),text.size()));};
    auto* brun=Action(v,QStringLiteral("台帳の期日を一括計算"),[=]{
      rekey_tools::BusinessDeadlineOptions o;
      o.csv=batch_format->currentIndex()==1;o.header=batch_header->isChecked();
      o.start_col=bstart->value();o.offset_col=boffset->value();o.actual_col=bactual->value();
      o.fixed_offset=days->value();o.holidays=holidays->toPlainText().toUtf8().toStdString();o.workdays=workdays->toPlainText().toUtf8().toStdString();
      *batch=rekey_tools::BusinessDeadlineTable(batch_source->toPlainText().toUtf8().toStdString(),o);
      auto n=[](size_t k){return qulonglong(k);};
      if(!batch->error.empty())bstatus->setText(batch->error=="conflict"?QStringLiteral("同じ日付が休日と出勤日の両方にあります。"):batch->error=="columns"?QStringLiteral("起算日・営業日数・既存期日は異なる実在列を指定してください。"):batch->error=="rectangle"?QStringLiteral("%1番目の行の列数が一致しません。").arg(n(batch->error_row)):QStringLiteral("入力・日付一覧・処理上限を確認してください。"));
      else{
        QString message=QStringLiteral("入力 %1行 / 計算済み %2行 / 計算不能 %3行 / 要確認 %4行 / 休業日 %5行").arg(n(batch->rows)).arg(n(batch->computed)).arg(n(batch->uncomputed)).arg(n(batch->review_rows)).arg(n(batch->nonworking));
        if(o.actual_col)message+=QStringLiteral("\n期日一致 %1 / 前 %2 / 後 %3 / 空欄 %4 / 不正 %5").arg(n(batch->matched)).arg(n(batch->earlier)).arg(n(batch->later)).arg(n(batch->actual_missing)).arg(n(batch->actual_invalid));
        message+=QStringLiteral("\n登録休日 %1日、指定出勤日 %2日。").arg(n(batch->holiday_count)).arg(n(batch->workday_count));
        if(!batch->holiday_count)message+=QStringLiteral(" 祝日・社休日未指定。");
        if(batch->formula_like)message+=QStringLiteral("\nExcelの貼り付け先を文字列形式にしてください。");
        bstatus->setText(message);
      }
      bshow();
    });brun->setObjectName("rekeyBusinessBatchRun");v->addWidget(bout);v->addWidget(bstatus);
    auto* bcopy=Action(v,QStringLiteral("表示中の期日表をTSVでコピー"),[this,bout]{if(!bout->toPlainText().isEmpty())CopyText(bout->toPlainText());});
    bcopy->setObjectName("rekeyBusinessBatchCopy");bcopy->setEnabled(false);
    connect(bout,&QPlainTextEdit::textChanged,bcopy,[=]{bcopy->setEnabled(!bout->toPlainText().isEmpty());});
    connect(bview,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){bshow();});
    auto bclear=[=]{*batch={};bout->clear();bstatus->clear();};
    connect(batch_source,&QPlainTextEdit::textChanged,this,bclear);
    for(auto* value:{bstart,boffset,bactual,days})connect(value,QOverload<int>::of(&QSpinBox::valueChanged),this,[=](int){bclear();});
    connect(batch_format,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[=](int){bclear();});
    connect(batch_header,&QCheckBox::toggled,this,[=](bool){bclear();});
    connect(holidays,&QPlainTextEdit::textChanged,this,bclear);connect(workdays,&QPlainTextEdit::textChanged,this,bclear);
    v->addWidget(Hint(QStringLiteral("一括計算は起算日列と営業日数列（または上の固定値）から計算。既存期日の差は入力期日−計算期日（暦日）。空欄・不正値を補完しません。期日以外の元データ、先頭ゼロ、引用符・改行を保持。元表を変更・保存・通信しません。")));v->addStretch();
  }

  void BuildCalculations(QVBoxLayout* v) {
    v->addWidget(Hint(QStringLiteral(
        "入力した式だけをPC内で計算します。式や結果は保存しません。"
        "IMEで使う場合は末尾に = を付けて変換し、候補から選択します。")));
    auto* examples = new QComboBox;
    examples->setAccessibleName(QStringLiteral("計算例"));
    examples->addItem(QStringLiteral("計算例を選ぶ"), QString());
    auto add = [examples](const char* label, const char* expression) {
      examples->addItem(Str(label), Str(expression));
    };
    add("四則演算", "(12+3)*4");
    add("容量換算（1024進）", "1.5TiB");
    add("ネットワークアドレス", "192.168.1.17/26");
    add("サブネットマスク", "mask:192.168.1.17/26");
    add("使用可能IP範囲", "range:192.168.1.17/26");
    add("使用可能IP数", "hosts:192.168.1.17/26");
    add("ブロードキャスト", "broadcast:192.168.1.17/26");
    add("ネットワーク情報一覧", "cidr:192.168.1.17/26");
    add("IPがサブネット内か判定", "in:192.168.1.20,192.168.1.17/26");
    add("作業時間の差（翌日にも対応）", "9:57~10:59");
    add("休憩を除いた作業時間", "work:9:00~18:00-1:00");
    add("作業時間の合計・差", "sum:1:30+2:45-0:15");
    add("日数の差（開始日を含めない）", "2026/12/17~2026/12/23");
    add("平日数（土日除外、祝日考慮なし）", "weekdays:2026/12/17~2026/12/23");
    add("平日の期日（土日除外、祝日考慮なし）","biz:2026/12/25+5");
    add("指定日から5平日後（祝日考慮なし）", "2026/12/23+5平日");
    add("転送時間の理論値", "30TB/1Gbps");
    add("実測の平均転送速度（容量, 経過時間）", "rate:1.6TB,2:00:00");
    add("実測の処理件数速度（件数, 経過時間）", "files:580000,2:00:00");
    add("保存容量の削減率（元容量, 保存容量）", "compression:30TB,11.01TB");
    add("容量差・増減率（以前, 現在）", "sizechange:787.69GB,12.18TB");
    add("残り時間（全量, 処理済み, 経過時間）", "eta:31TB,1.6TB,2:00");
    add("定期処理の一巡（全量, 1回量, 日間隔, 1回時間）", "cycle:31TB,1.6TB,7d,1:00");
    add("UTC・JST・UNIX時刻", "ts:2026-12-24T12:00:00.123456700Z");
    add("UNIX秒を時刻に変換", "unix:0");
    add("UNIXミリ秒を時刻に変換", "unixms:1");
    add("来週の金曜日", "来週金曜日");
    add("来月の最終日", "来月末");
    add("指定月の第2火曜日", "2027/01第2火曜日");
    add("来月の最終金曜日", "来月最終金曜日");
    add("翌月の同日（月末は最終日へ）", "2027/01/31+1ヶ月");
    add("指定日から2週間後", "2027/01/12+2週間");
    add("指定日から1年後（うるう日調整）", "2024/02/29+1年");
    add("10進数を16進数へ", "hex:255");
    add("16進数を2進数へ", "bin:0xA5");
    add("2進数を10進数へ", "dec:0b11111111");
    add("10進数を8進数へ", "oct:64");
    add("ビットAND", "and:0xff,0xf0");
    add("ビットOR", "or:0x80,1");
    add("ビットXOR", "xor:0xff,0x55");
    add("左シフト", "shl:1,8");
    add("右シフト", "shr:0xff,4");
    add("UNIX権限（通常のrwx）", "perm:755");
    add("権限表記から数値", "mode:rwxr-xr-x");
    v->addWidget(examples);
    auto* expression = new QLineEdit;
    expression->setObjectName("rekeyCalculationExpression");
    expression->setAccessibleName(QStringLiteral("計算式"));
    expression->setInputMethodHints(Qt::ImhSensitiveData | Qt::ImhNoPredictiveText);
    expression->setMaxLength(96);
    expression->setPlaceholderText(QStringLiteral("例：192.168.1.17/26"));
    v->addWidget(expression);
    connect(examples, QOverload<int>::of(&QComboBox::activated), this, [examples, expression](int i) {
      if (i > 0) expression->setText(examples->itemData(i).toString());
      expression->setFocus();
    });
    auto* result = new QLineEdit;
    result->setObjectName("rekeyCalculationResult");
    result->setAccessibleName(QStringLiteral("計算結果"));
    result->setReadOnly(true);
    result->setPlaceholderText(QStringLiteral("結果"));
    auto* status = Hint(QString());
    auto calculate = [expression, result, status] {
      const auto utf8 = expression->text().trimmed().toUtf8();
      std::string expr = rekey_tools::Normalize(std::string_view(utf8.constData(), utf8.size()));
      if (expr.ends_with('=')) expr.pop_back();
      std::string answer;
      if (!expr.empty() && expr.size() <= 95) {
        answer = rekey_tools::Calendar(expr + "=", rekey_tools::Today());
        if (answer.empty()) answer = rekey_tools::Compute(expr);
      }
      result->setText(QString::fromUtf8(answer.data(), answer.size()));
      status->setText(answer.empty() ? QStringLiteral("式または単位を確認してください。") : QString());
    };
    Action(v, QStringLiteral("計算する"), calculate);
    connect(expression, &QLineEdit::returnPressed, this, calculate);
    v->addWidget(result);
    auto* copy = Action(v, QStringLiteral("結果をコピー"), [this, result] {
      if (!result->text().isEmpty()) CopyText(result->text());
    });
    copy->setEnabled(false);
    connect(result, &QLineEdit::textChanged, copy, [copy](const QString& s) {
      copy->setEnabled(!s.isEmpty());
    });
    connect(expression, &QLineEdit::textChanged, this, [result, status] {
      result->clear();
      status->clear();
    });
    v->addWidget(status);
    v->addWidget(Hint(QStringLiteral(
        "IPv4の /31 はポイントツーポイントの2端点、/32 は1アドレスとして扱います。"
        "転送時間は一定速度の理論値です。実測の平均転送速度・件数は入力した容量や経過時間だけから計算します。容量比・差分は入力値の比較であり、圧縮方式や実際の通信状態は判定しません。"
        "通信先へのアクセスは行いません。平日の計算は土日のみ除外し、祝日・会社休日は含めます。"
        "月・年の加減算は対象月に同じ日がなければ月末へ調整します。存在しない第5曜日の指定は結果を出しません。")));
    v->addStretch();
  }
  bool InputAssetDialog() {
    if(Private()||!typo_editor_){Notify(QStringLiteral("プライベート入力中は移行できません。"));return false;}
    const auto old_phrases=draft_.phrases;
    const auto old_typo=typo_editor_->toPlainText();
    QDialog d(this);d.setObjectName("rekeyInputAssetDialog");d.setWindowTitle(QStringLiteral("入力資産のバックアップ・移行"));
    auto* layout=new QVBoxLayout(&d);
    layout->addWidget(Hint(QStringLiteral("定型文（読み・本文・分類・お気に入り）と個人補正ルールを一つのJSONにまとめます。既存の設定、学習履歴、クリップボード、入力統計は含みません。ファイルは平文です。機密情報に注意してください。")));
    auto* backup=new QPushButton(QStringLiteral("現在の2種類をJSONファイルに保存"));backup->setObjectName("rekeyInputAssetExport");backup->setAutoDefault(false);layout->addWidget(backup);
    auto* load=new QPushButton(QStringLiteral("移行JSONファイルを読み込む"));load->setObjectName("rekeyInputAssetLoad");load->setAutoDefault(false);layout->addWidget(load);
    auto* input=new QPlainTextEdit;input->setObjectName("rekeyInputAssetJson");input->setPlaceholderText(QStringLiteral("移行JSONを読み込むか、ここに貼り付けてください。"));
    input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);input->setMinimumHeight(130);layout->addWidget(input,1);
    auto* preview=new QPushButton(QStringLiteral("追加内容を確認"));preview->setObjectName("rekeyInputAssetPreview");preview->setAutoDefault(false);layout->addWidget(preview);
    auto* status=Hint(QStringLiteral("既存の同一内容・競合は残し、追加できる項目だけを候補にします。"));status->setObjectName("rekeyInputAssetStatus");status->setTextFormat(Qt::PlainText);layout->addWidget(status);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* apply=buttons->addButton(QStringLiteral("両方の追加を設定案に反映"),QDialogButtonBox::AcceptRole);
    apply->setObjectName("rekeyInputAssetApply");apply->setAutoDefault(false);apply->setEnabled(false);layout->addWidget(buttons);
    InputAssetPlan plan;QByteArray reviewed;
    const auto invalidate=[&]{plan={};reviewed.clear();apply->setEnabled(false);status->setText(QStringLiteral("追加内容を確認してください。"));};
    connect(input,&QPlainTextEdit::textChanged,&d,invalidate);
    connect(backup,&QPushButton::clicked,&d,[&]{
      if(Private())return;QString error;
      const auto bytes=ExportInputAssets(old_phrases,old_typo,&error);
      if(bytes.isEmpty()){status->setText(error);return;}
      if(!Confirm(QStringLiteral("定型文と補正ルールを平文のJSONに書き出します。保存先にご注意ください。"))||Private())return;
      const auto path=QFileDialog::getSaveFileName(&d,QStringLiteral("入力資産を書き出す"),QStringLiteral("Rekey-input-assets.json"),QStringLiteral("Rekey (*.json)"));
      if(!path.isEmpty()&&!Private())status->setText(WriteFile(path,bytes)?QStringLiteral("保存しました。"):QStringLiteral("保存できませんでした。"));
    });
    connect(load,&QPushButton::clicked,&d,[&]{
      if(Private())return;
      QFile file(QFileDialog::getOpenFileName(&d,QStringLiteral("入力資産を読み込む"),{},QStringLiteral("Rekey (*.json)")));
      if(file.fileName().isEmpty()||Private())return;
      invalidate();
      if(!file.open(QIODevice::ReadOnly)){status->setText(QStringLiteral("読み込めませんでした。"));return;}
      auto bytes=file.read(kMaxAssetPack+1);
      if(bytes.size()>kMaxAssetPack||QString::fromUtf8(bytes).toUtf8()!=bytes){status->setText(QStringLiteral("移行JSONは768 KiB以内のUTF-8にしてください。"));return;}
      bytes.replace("\xe2\x80\xa8","\\u2028");bytes.replace("\xe2\x80\xa9","\\u2029");
      if(bytes.size()>kMaxAssetPack){status->setText(QStringLiteral("移行JSONのサイズ上限を超えています。"));return;}
      input->setPlainText(QString::fromUtf8(bytes));
    });
    connect(preview,&QPushButton::clicked,&d,[&]{
      invalidate();if(Private())return;
      reviewed=input->toPlainText().toUtf8();
      plan=PreviewInputAssets(reviewed,old_phrases,old_typo);
      if(!plan.error.isEmpty()){status->setText(plan.error);return;}
      status->setText(QStringLiteral("定型文：追加 %1、重複 %2、競合保留 %3\n補正ルール：追加 %4、重複 %5、競合保留 %6\n競合は既存を保持します。保存は元の画面で適用してから。")
          .arg(plan.phrase_added).arg(plan.phrase_duplicates).arg(plan.phrase_conflicts).arg(plan.typo_added).arg(plan.typo_duplicates).arg(plan.typo_conflicts));
      apply->setEnabled(plan.phrase_added+plan.typo_added>0);
    });
    if(auto* box=edit_->window()->findChild<QCheckBox*>("incognitoModeCheckBox"))
      connect(box,&QCheckBox::toggled,&d,[&](bool on){if(on){input->clear();d.reject();}});
    connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&d,[&]{if(!Private()&&apply->isEnabled()&&reviewed==input->toPlainText().toUtf8())d.accept();});
    d.resize(560,420);
    if(d.exec()!=QDialog::Accepted||Private()||reviewed!=input->toPlainText().toUtf8()||
       !plan.error.isEmpty()||plan.phrase_added+plan.typo_added==0||
       draft_.phrases!=old_phrases||typo_editor_->toPlainText()!=old_typo)return false;
    draft_.phrases=plan.phrases;
    if(plan.typo_added>0)typo_editor_->setPlainText(plan.typo_text);
    Notify(QStringLiteral("定型文・補正ルールを設定案に追加しました。元の画面で適用してください。"));
    return true;
  }

  void BuildPhrases(QVBoxLayout* v) {
    auto* search = new QLineEdit;
    search->setObjectName("rekeyPhraseSearch");
    search->setPlaceholderText(QStringLiteral("よみ・本文・カテゴリーを検索"));
    search->setClearButtonEnabled(true);
    auto* star = new QCheckBox(QStringLiteral("お気に入りのみ"));
    auto* category = new QComboBox;
    category->setObjectName("rekeyPhraseCategory");
    category->setAccessibleName(QStringLiteral("カテゴリーで絞り込み"));
    category->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    category->setMinimumContentsLength(10);
    auto* count = Hint(QString());
    count->setObjectName("rekeyPhraseCount");
    auto* bar = new QHBoxLayout;
    bar->addWidget(category);
    bar->addWidget(search, 1);
    bar->addWidget(star);
    v->addLayout(bar);
    v->addWidget(count);
    auto* list = new QListWidget;
    list->setObjectName("rekeyPhraseList");
    list->setAlternatingRowColors(true);
    list->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    list->setMinimumHeight(90);
    v->addWidget(list, 1);
    auto* preview = new QPlainTextEdit;
    preview->setObjectName("rekeyPhrasePreview");
    preview->setReadOnly(true);
    preview->setFixedHeight(screen()->availableGeometry().height() < 650 ? 52 : 80);
    v->addWidget(preview);
    auto index = [list] {
      auto* row = list->currentItem();
      return row ? row->data(Qt::UserRole).toInt() : -1;
    };
    auto reload = [this, search, star, category, count, list](int selected) {
      const bool all = category->currentIndex() <= 0;
      const auto current = category->currentData().toString();
      QStringList groups;
      for (const auto& item : draft_.phrases) {
        const auto group = item.toObject().value("category").toString();
        if (!groups.contains(group)) groups.append(group);
      }
      groups.sort(Qt::CaseInsensitive);
      {
        const QSignalBlocker block(category);
        category->clear();
        category->addItem(QStringLiteral("すべてのカテゴリー"));
        for (const auto& group : groups)
          category->addItem(group.isEmpty() ? QStringLiteral("（未分類）") : group, group);
        int found = 0;
        if (!all) {
          for (int i = 1; i < category->count(); ++i)
            if (category->itemData(i).toString() == current) { found = i; break; }
        }
        category->setCurrentIndex(found);
      }
      list->clear();
      for (int i = 0; i < draft_.phrases.size(); ++i) {
        const auto p = draft_.phrases.at(i).toObject();
        const bool favorite = p.value("favorite").toBool();
        if (star->isChecked() && !favorite) continue;
        if (category->currentIndex() > 0 &&
            p.value("category").toString() != category->currentData().toString()) continue;
        const QString body = p.value("phrase").toString();
        const QString meta = p.value("category").toString() + "   " +
                             p.value("reading").toString();
        if (!(meta + body).contains(search->text(), Qt::CaseInsensitive)) continue;
        auto* row = new QListWidgetItem((favorite ? "★  " : "    ") + meta +
                                        "    " + Summary(body), list);
        row->setData(Qt::UserRole, i);
        if (i == selected) list->setCurrentItem(row);
      }
      if (!list->currentItem() && list->count()) list->setCurrentRow(0);
      count->setText(QStringLiteral("%1 / %2件").arg(list->count()).arg(draft_.phrases.size()));
    };
    connect(list, &QListWidget::currentRowChanged, this, [this, index, preview] {
      if (index() < 0) { preview->clear(); return; }
      const auto raw = draft_.phrases.at(index()).toObject().value("phrase").toString();
      preview->setPlainText(ExpandedPhrase(raw).value_or(
          QStringLiteral("日付・時刻の差し込み欄を確認してください。")));
    });
    connect(search, &QLineEdit::textChanged, this, [reload] { reload(-1); });
    connect(star, &QCheckBox::toggled, this, [reload] { reload(-1); });
    connect(category, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [reload] { reload(-1); });
    auto* edit = new QHBoxLayout;
    v->addLayout(edit);
    auto edit_row = [this, reload](int i, QJsonObject data) {
      QDialog d(this);
      d.setWindowTitle(i < 0 ? QStringLiteral("定型文の登録") : QStringLiteral("定型文の編集"));
      auto* form = new QFormLayout(&d);
      auto* key = new QLineEdit(data.value("reading").toString());
      key->setPlaceholderText(QStringLiteral("例：れんらく"));
      key->setObjectName("rekeyShortcut");
      auto* group = new QLineEdit(data.value("category").toString());
      auto* mark = new QCheckBox(QStringLiteral("お気に入り"));
      mark->setChecked(data.value("favorite").toBool());
      auto* body = new QPlainTextEdit(data.value("phrase").toString());
      body->setObjectName("rekeyBody");
      form->addRow(QStringLiteral("よみ"), key);
      form->addRow(QStringLiteral("カテゴリー"), group);
      form->addRow(mark);
      form->addRow(QStringLiteral("本文"), body);
      auto* fields = new QHBoxLayout;
      auto* field = new QComboBox;
      field->setObjectName("rekeyTemplateField");
      field->setAccessibleName(QStringLiteral("差し込み項目"));
      for (const auto item : rekey_tools::kTemplateFields)
        field->addItem(QString::fromUtf8(item.data(), item.size()));
      fields->addWidget(field, 1);
      auto* insert = new QPushButton(QStringLiteral("差し込み"));
      insert->setAutoDefault(false);
      insert->setObjectName("rekeyTemplateFieldInsert");
      fields->addWidget(insert);
      connect(insert, &QPushButton::clicked, &d, [field, body] {
        body->insertPlainText(QStringLiteral("{{rekey:%1}}").arg(field->currentText()));
        body->setFocus();
      });
      form->addRow(QStringLiteral("日付・時刻"), fields);
      auto* manual_row = new QHBoxLayout;
      auto* manual_name = new QLineEdit;
      manual_name->setObjectName("rekeyManualFieldName");
      manual_name->setPlaceholderText(QStringLiteral("例：対象者、作業内容"));
      manual_name->setMaxLength(32);
      auto* manual_insert = new QPushButton(QStringLiteral("入力欄を追加"));
      manual_insert->setObjectName("rekeyManualFieldInsert");
      manual_insert->setAutoDefault(false);
      manual_row->addWidget(manual_name,1);
      manual_row->addWidget(manual_insert);
      connect(manual_insert,&QPushButton::clicked,&d,[this,manual_name,body] {
        const auto text = manual_name->text().trimmed();
        const auto utf8 = text.toUtf8();
        if (!rekey_tools::SafeManualFieldText(
                std::string_view(utf8.constData(),utf8.size()),true)) {
          Notify(QStringLiteral("入力欄名は1〜64バイト、記号 { } : と制御文字は不可です。"));
          return;
        }
        body->insertPlainText(QStringLiteral("{{rekey-input:%1}}").arg(text));
        body->setFocus();
      });
      form->addRow(QStringLiteral("コピー時に入力"),manual_row);

      form->addRow(Hint(QStringLiteral(
          "日付・時刻は変換・コピー時にPCの現在日時で展開します。"
          "本文は4,096文字以内。改行・タブ・入力欄付きはコピー専用です。"
          "設定ファイルに保存されるため機密情報は登録しないでください。")));
      auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
      connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
      connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
      form->addRow(buttons);
      d.resize(495, 370);
      while (d.exec() == QDialog::Accepted) {
        const auto row = Phrase(key->text().trimmed(), body->toPlainText(),
                                group->text().trimmed(), mark->isChecked());
        bool duplicate = false;
        for (int j = 0; j < draft_.phrases.size(); ++j) {
          if (j != i && SamePhrase(row, draft_.phrases.at(j).toObject())) duplicate = true;
        }
        auto tmp = draft_.phrases;
        if (i >= 0) tmp.replace(i, row);
        else tmp.append(row);
        if (!ValidPhrase(row) || duplicate || tmp.size() > 500 ||
            ExportPhrases(tmp).size() > kMaxFile) {
          QMessageBox::warning(this, windowTitle(), QStringLiteral(
              "空欄・重複・制御文字または上限超過です。よみ96バイト、カテゴリー48文字、"
              "本文4,096文字、全体500件・512 KiB以内で登録してください。"));
          continue;
        }
        draft_.phrases = tmp;
        reload(i < 0 ? static_cast<int>(tmp.size()) - 1 : i);
        break;
      }
    };
    Action(edit, QStringLiteral("新規"), [edit_row] { edit_row(-1, {}); });
    auto modify = [this, edit_row, index] {
      if (index() >= 0) edit_row(index(), draft_.phrases.at(index()).toObject());
    };
    connect(list, &QListWidget::itemDoubleClicked, this, modify);
    auto* change = Action(edit, QStringLiteral("編集"), modify);
    auto* copy = Action(edit, QStringLiteral("コピー"), [this, index, preview] {
      if (index() < 0) return;
      const auto raw = draft_.phrases.at(index()).toObject().value("phrase").toString();
      const auto utf8 = raw.toUtf8();
      const auto fields = rekey_tools::ManualTemplateFields(
          std::string_view(utf8.constData(),utf8.size()));
      if (!fields) { Notify(QStringLiteral("入力欄の指定を確認してください。")); return; }
      if (!fields->empty()) { FillPhraseDialog(raw); return; }
      const auto expanded = ExpandedPhrase(raw);
      if (!expanded) { Notify(QStringLiteral("日付・時刻の差し込み欄を確認してください。")); return; }
      preview->setPlainText(*expanded);
      CopyText(*expanded);
    });
    auto* remove = Action(edit, QStringLiteral("削除"), [this, reload, index] {
      const int i = index();
      if (i < 0 || !Confirm(QStringLiteral("選択中の定型文を削除しますか？"))) return;
      draft_.phrases.removeAt(i);
      reload(i);
    });
    auto move = [this, index, reload](int delta) {
      const int i = index();
      if (i < 0 || i + delta < 0 || i + delta >= draft_.phrases.size()) return;
      const auto item = draft_.phrases.takeAt(i);
      draft_.phrases.insert(i + delta, item);
      reload(i + delta);
    };
    auto* up = Action(edit, QStringLiteral("上へ"), [move] { move(-1); });
    auto* down = Action(edit, QStringLiteral("下へ"), [move] { move(1); });
    connect(list, &QListWidget::currentRowChanged, this,
            [this, index, search, star, category, change, copy, remove, up, down] {
      const bool movable = index() >= 0 && search->text().isEmpty() &&
                           !star->isChecked() && category->currentIndex() == 0;
      change->setEnabled(index() >= 0);
      copy->setEnabled(index() >= 0);
      remove->setEnabled(index() >= 0);
      up->setEnabled(movable && index() > 0);
      down->setEnabled(movable && index() + 1 < draft_.phrases.size());
    });
    for (auto* b : {change, copy, remove, up, down}) b->setEnabled(false);
    auto* starter = new QComboBox;
    for (const auto& e : rekey_tools::kTemplates) {
      starter->addItem(Str(e.category) + "  " + Str(e.key) + "  " + Str(e.value));
    }
    starter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    starter->setMinimumContentsLength(18);
    auto* stock = new QHBoxLayout;
    v->addLayout(stock);
    stock->addWidget(starter, 1);
    Action(stock, QStringLiteral("例文から作る"), [edit_row, starter] {
      const auto& e = rekey_tools::kTemplates[starter->currentIndex()];
      edit_row(-1, Phrase(Str(e.key), Str(e.value), Str(e.category), false));
    });
    auto* table_actions=new QHBoxLayout;
    v->addLayout(table_actions);
    auto* bulk=Action(table_actions,QStringLiteral("表から一括登録"),[this,reload]{
      QDialog d(this);d.setWindowTitle(QStringLiteral("定型文｜表から一括登録"));
      auto* layout=new QVBoxLayout(&d);
      layout->addWidget(Hint(QStringLiteral("Excel等で作った表を貼り付けてください。よみ・本文は必須。カテゴリー・お気に入り（1/0）は任意。既存の同じよみ＋本文は上書きしません。単行は候補表示の対象、複数行・タブ・手入力欄付きは定型文一覧からコピー専用です。機密情報は貼り付けないでください。")));
      auto* options=new QHBoxLayout;
      auto* format=new QComboBox;format->setObjectName("rekeyPhraseBulkFormat");
      format->addItems({QStringLiteral("TSV（タブ区切り）"),QStringLiteral("CSV")});options->addWidget(format,1);
      auto* heading=new QCheckBox(QStringLiteral("先頭行は見出し"));heading->setChecked(true);
      heading->setObjectName("rekeyPhraseBulkHeader");options->addWidget(heading);layout->addLayout(options);
      auto* input=new QPlainTextEdit;input->setObjectName("rekeyPhraseBulkSource");
      input->setInputMethodHints(Qt::ImhSensitiveData|Qt::ImhNoPredictiveText);
      input->setPlaceholderText(QStringLiteral("よみ\t本文\tカテゴリー\tお気に入り\nかくにん\tご確認よろしくお願いいたします。\t業務\t1"));
      input->setLineWrapMode(QPlainTextEdit::NoWrap);input->setMinimumHeight(100);layout->addWidget(input,1);
      auto* status=Hint(QString());status->setObjectName("rekeyPhraseBulkStatus");layout->addWidget(status);
      auto* preview=new QPlainTextEdit;preview->setObjectName("rekeyPhraseBulkPreview");
      preview->setReadOnly(true);preview->setMinimumHeight(90);layout->addWidget(preview,1);
      auto* buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
      auto* apply=buttons->addButton(QStringLiteral("追加"),QDialogButtonBox::AcceptRole);
      apply->setObjectName("rekeyPhraseBulkApply");apply->setEnabled(false);apply->setAutoDefault(false);
      auto* review=new QPushButton(QStringLiteral("内容を確認"));
      review->setObjectName("rekeyPhraseBulkReview");review->setAutoDefault(false);layout->addWidget(review);layout->addWidget(buttons);
      PhraseTablePreview plan;
      auto clear=[&]{plan={};preview->clear();status->clear();apply->setEnabled(false);};
      connect(input,&QPlainTextEdit::textChanged,&d,clear);
      connect(format,QOverload<int>::of(&QComboBox::currentIndexChanged),&d,[&](int){clear();});
      connect(heading,&QCheckBox::toggled,&d,[&](bool){clear();});
      connect(review,&QPushButton::clicked,&d,[&]{
        clear();plan=PreviewPhraseTable(input->toPlainText(),format->currentIndex()==1,heading->isChecked(),draft_.phrases);
        if(!plan.error.isEmpty()){status->setText(plan.error);return;}
        status->setText(QStringLiteral("追加 %1件 / 同一 %2件 / メタデータ相違（既存保持）%3件")
            .arg(plan.added).arg(plan.duplicates).arg(plan.metadata_conflicts));
        preview->setPlainText(ExportPhraseTable(plan.additions));
        apply->setEnabled(plan.added>0&&!preview->toPlainText().isEmpty());
      });
      connect(buttons,&QDialogButtonBox::accepted,&d,[&]{if(apply->isEnabled())d.accept();});
      connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
      d.resize(580,500);
      if(d.exec()==QDialog::Accepted&&apply->isEnabled()&&plan.error.isEmpty()&&plan.added>0){
        const int old=static_cast<int>(draft_.phrases.size());draft_.phrases=plan.merged;reload(old);
        Notify(QStringLiteral("%1件を追加しました。元の設定画面で適用してください。").arg(plan.added));
      }
    });bulk->setObjectName("rekeyPhraseBulkOpen");
    Action(table_actions,QStringLiteral("全件を表形式でコピー"),[this]{
      if(draft_.phrases.isEmpty())return;
      const auto table=ExportPhraseTable(draft_.phrases);
      if(table.isEmpty()){Notify(QStringLiteral("表形式の上限を超えています。JSON書き出しを使用してください。"));return;}
      if(Confirm(QStringLiteral("登録済み定型文を平文のTSVとしてコピーします。Excelに貼り付ける際は列を文字列形式にしてください。")))
        CopyText(table);
    });
    auto* organize_row = new QHBoxLayout;
    v->addLayout(organize_row);
    auto* organize = Action(organize_row, QStringLiteral("まとめて整理"), [this, list, reload] {
      if (!list->count()) { Notify(QStringLiteral("対象の定型文がありません。")); return; }
      const auto snapshot = draft_.phrases;
      QDialog d(this);
      d.setWindowTitle(QStringLiteral("定型文｜まとめて整理"));
      auto* layout = new QVBoxLayout(&d);
      layout->addWidget(Hint(QStringLiteral("現在の一覧に表示されている定型文から対象を選びます。本文・よみ・順番は変えません。")));
      auto* rows = new QListWidget;
      rows->setObjectName("rekeyPhraseOrganizeRows");
      for (int j = 0; j < list->count(); ++j) {
        const auto* source = list->item(j);
        auto* row = new QListWidgetItem(source->text(), rows);
        row->setData(Qt::UserRole, source->data(Qt::UserRole));
        row->setFlags(row->flags() | Qt::ItemIsUserCheckable);
        row->setCheckState(Qt::Unchecked);
      }
      layout->addWidget(rows, 1);
      auto* select = new QHBoxLayout;
      layout->addLayout(select);
      auto* select_all = new QPushButton(QStringLiteral("表示分をすべて選択"));
      auto* select_none = new QPushButton(QStringLiteral("選択解除"));
      select_all->setObjectName("rekeyPhraseOrganizeSelectAll");
      select_none->setObjectName("rekeyPhraseOrganizeSelectNone");
      select_all->setAutoDefault(false);
      select_none->setAutoDefault(false);
      select->addWidget(select_all);
      select->addWidget(select_none);
      auto* form = new QFormLayout;
      layout->addLayout(form);
      auto* change_category = new QCheckBox(QStringLiteral("カテゴリーを変更"));
      change_category->setObjectName("rekeyPhraseOrganizeChangeCategory");
      auto* target = new QLineEdit;
      target->setObjectName("rekeyPhraseOrganizeCategory");
      target->setMaxLength(48);
      target->setPlaceholderText(QStringLiteral("空欄＝未分類"));
      target->setEnabled(false);
      form->addRow(change_category, target);
      connect(change_category, &QCheckBox::toggled, target, &QWidget::setEnabled);
      auto* favorite = new QComboBox;
      favorite->setObjectName("rekeyPhraseOrganizeFavorite");
      favorite->addItem(QStringLiteral("そのまま"), -1);
      favorite->addItem(QStringLiteral("解除"), 0);
      favorite->addItem(QStringLiteral("登録"), 1);
      form->addRow(QStringLiteral("お気に入り"), favorite);
      auto* status = Hint(QString());
      status->setObjectName("rekeyPhraseOrganizeStatus");
      layout->addWidget(status);
      auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
      auto* apply = buttons->addButton(QStringLiteral("変更"), QDialogButtonBox::AcceptRole);
      apply->setObjectName("rekeyPhraseOrganizeApply");
      apply->setAutoDefault(false);
      apply->setEnabled(false);
      layout->addWidget(buttons);
      PhraseOrganizePlan plan;
      auto update = [&] {
        QVector<int> selected;
        for (int i = 0; i < rows->count(); ++i)
          if (rows->item(i)->checkState() == Qt::Checked)
            selected.append(rows->item(i)->data(Qt::UserRole).toInt());
        const auto next_category = change_category->isChecked()
            ? std::optional<QString>(target->text().trimmed()) : std::nullopt;
        plan = OrganizePhrases(snapshot, selected, next_category, favorite->currentData().toInt());
        apply->setEnabled(plan.error.isEmpty() && plan.changed > 0);
        status->setText(plan.error.isEmpty()
            ? QStringLiteral("選択 %1件 / 変更 %2件").arg(selected.size()).arg(plan.changed)
            : QStringLiteral("選択 %1件｜%2").arg(selected.size()).arg(plan.error));
      };
      auto select_visible = [&](Qt::CheckState state) {
        {
          const QSignalBlocker blocker(rows);
          for (int i = 0; i < rows->count(); ++i) rows->item(i)->setCheckState(state);
        }
        update();
      };
      connect(select_all, &QPushButton::clicked, &d, [&] { select_visible(Qt::Checked); });
      connect(select_none, &QPushButton::clicked, &d, [&] { select_visible(Qt::Unchecked); });
      connect(rows, &QListWidget::itemChanged, &d, [&](QListWidgetItem*) { update(); });
      connect(change_category, &QCheckBox::toggled, &d, [&](bool) { update(); });
      connect(target, &QLineEdit::textChanged, &d, [&](const QString&) { update(); });
      connect(favorite, QOverload<int>::of(&QComboBox::currentIndexChanged), &d, [&](int) { update(); });
      connect(buttons, &QDialogButtonBox::accepted, &d, [&] {
        if (apply->isEnabled()) d.accept();
      });
      connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
      update();
      d.resize(510, 420);
      if (d.exec() == QDialog::Accepted && draft_.phrases == snapshot &&
          plan.error.isEmpty() && plan.changed > 0) {
        draft_.phrases = plan.merged;
        reload(-1);
        Notify(QStringLiteral("%1件の分類を変更しました。元の画面で適用してください。").arg(plan.changed));
      }
    });
    organize->setObjectName("rekeyPhraseOrganizeOpen");
    auto* transfer=Action(organize_row,QStringLiteral("入力資産の移行"),[this,reload]{if(InputAssetDialog())reload(-1);});
    transfer->setObjectName("rekeyInputAssetOpen");
    auto* files = organize_row;
    Action(files, QStringLiteral("読み込み・追加"), [this, reload] {
      QFile f(QFileDialog::getOpenFileName(this, QStringLiteral("定型文を追加"), {},
                                           QStringLiteral("Rekey (*.json)")));
      if (f.fileName().isEmpty()) return;
      const int old = static_cast<int>(draft_.phrases.size());
      if (!f.open(QIODevice::ReadOnly) ||
          !ImportPhrases(f.read(kMaxFile + 1), &draft_.phrases)) {
        Notify(QStringLiteral("形式・サイズを確認してください。既存の定型文は変更していません。"));
        return;
      }
      reload(old);
      Notify(QStringLiteral("重複を除いて %1 件追加しました。元の画面で適用してください。")
             .arg(draft_.phrases.size() - old));
    });
    Action(files, QStringLiteral("全件を書き出す"), [this] {
      if (draft_.phrases.isEmpty()) { Notify(QStringLiteral("登録済みの定型文がありません。")); return; }
      if (!Confirm(QStringLiteral("すべての登録済み定型文を平文の JSON に書き出します。個人情報と保存先にご注意ください。"))) return;
      const auto path = QFileDialog::getSaveFileName(this, QStringLiteral("定型文を書き出す"),
          QStringLiteral("Rekey-phrases.json"), QStringLiteral("Rekey (*.json)"));
      if (!path.isEmpty()) Notify(WriteFile(path, ExportPhrases(draft_.phrases))
                                  ? QStringLiteral("書き出しました。") : QStringLiteral("保存できませんでした。"));
    });
    v->addWidget(Hint(QStringLiteral(
        "登録したよみを変換すると通常候補の後に表示。例文は登録なしでも使えます。改行・タブや入力欄がある本文はコピー専用。入力欄付きはコピー時にフォームを開きます。")));
    reload(0);
  }

  void BuildSymbols(QVBoxLayout* v) {
    auto* search = new QLineEdit;
    search->setObjectName("rekeySymbolSearch");
    search->setPlaceholderText(QStringLiteral("日本語で検索  例：ありがとう、野球"));
    search->setClearButtonEnabled(true);
    auto* group = new QComboBox;
    group->addItems({QStringLiteral("すべて"), QStringLiteral("お気に入り"),
                     QStringLiteral("最近コピー"), QStringLiteral("よく使う")});
    for (const auto& s : rekey_tools::kSymbols) {
      if (group->findText(Str(s.group)) < 0) group->addItem(Str(s.group));
    }
    auto* bar = new QHBoxLayout;
    bar->addWidget(group);
    bar->addWidget(search, 1);
    v->addLayout(bar);
    auto* list = new QListWidget;
    list->setObjectName("rekeySymbolList");
    list->setViewMode(QListView::IconMode);
    list->setMovement(QListView::Static);
    list->setResizeMode(QListView::Adjust);
    list->setGridSize(QSize(124, 58));
    list->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    list->setMinimumHeight(120);
    auto font = list->font();
    font.setPointSize(14);
    list->setFont(font);
    v->addWidget(list, 1);
    auto glyph = [list] {
      return list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString() : QString{};
    };
    auto refresh = [this, group, list, search](const QString& select) {
      list->clear();
      const int mode = group->currentIndex();
      QStringList keys;
      for (const auto& s : rekey_tools::kSymbols) {
        const auto g = Str(s.glyph);
        const auto pref = draft_.picker.value(g).toObject();
        if (!(g + Str(s.terms) + Str(s.reading) + Str(s.group)).contains(search->text())) continue;
        if (mode == 1 && !pref.value("star").toBool()) continue;
        if ((mode == 2 || mode == 3) && !pref.value("count").toInt()) continue;
        if (mode >= 4 && group->currentText() != Str(s.group)) continue;
        keys.append(g);
      }
      if (mode == 2 || mode == 3) {
        const auto field = mode == 2 ? "last" : "count";
        std::stable_sort(keys.begin(), keys.end(), [&](const QString& a, const QString& b) {
          return draft_.picker.value(a).toObject().value(field).toInteger() >
                 draft_.picker.value(b).toObject().value(field).toInteger();
        });
      }
      for (const auto& g : keys) {
        const auto p = draft_.picker.value(g).toObject();
        auto* row = new QListWidgetItem(g, list);
        row->setData(Qt::UserRole, g);
        row->setToolTip(QStringLiteral("コピー %1 回").arg(p.value("count").toInt()));
        if (select == g) list->setCurrentItem(row);
      }
      if (!list->currentItem() && list->count()) list->setCurrentRow(0);
    };
    connect(search, &QLineEdit::textChanged, this, [refresh] { refresh({}); });
    connect(group, &QComboBox::currentIndexChanged, this, [refresh] { refresh({}); });
    auto* actions = new QHBoxLayout;
    v->addLayout(actions);
    auto select = [this, glyph, refresh] {
      const auto g = glyph();
      if (g.isEmpty() || !CopyText(g) || Private() || !Learning()) return;
      auto p = draft_.picker.value(g).toObject();
      p.insert("count", std::clamp(p.value("count").toInt(), 0, 999998) + 1);
      // Relative order only; do not log timestamps.
      qint64 last = 0;
      for (auto it = draft_.picker.constBegin(); it != draft_.picker.constEnd(); ++it) {
        last = std::max(last, it.value().toObject().value("last").toInteger());
      }
      p.insert("last", std::clamp<qint64>(last, 0, 1000000000) + 1);
      draft_.picker.insert(g, p);
      refresh(g);
    };
    connect(list, &QListWidget::itemDoubleClicked, this, select);
    auto* copy = Action(actions, QStringLiteral("コピー"), select);
    auto* star = Action(actions, QStringLiteral("お気に入り"), [this, glyph, refresh] {
      auto g = glyph();
      if (g.isEmpty()) return;
      auto p = draft_.picker.value(g).toObject();
      p.insert("star", !p.value("star").toBool());
      draft_.picker.insert(g, p);
      refresh(g);
    });
    Action(actions, QStringLiteral("使用履歴を消去"), [this, refresh] {
      for (const auto& s : rekey_tools::kSymbols) {
        const auto g = Str(s.glyph);
        if (draft_.picker.value(g).toObject().value("star").toBool()) {
          draft_.picker.insert(g, QJsonObject{{"star", true}});
        } else draft_.picker.remove(g);
      }
      refresh({});
    });
    connect(list, &QListWidget::currentRowChanged, this, [this, copy, star, glyph] {
      copy->setEnabled(!glyph().isEmpty());
      star->setEnabled(!glyph().isEmpty());
      star->setText(!glyph().isEmpty() && draft_.picker.value(glyph()).toObject().value("star").toBool()
                      ? QStringLiteral("★ 解除") : QStringLiteral("☆ お気に入り"));
    });
    auto* opt = new QCheckBox(QStringLiteral("「ありがとう」などの変換時に絵文字付きの候補を追加"));
    opt->setChecked(draft_.context_symbols);
    connect(opt, &QCheckBox::toggled, this, [this](bool on) { draft_.context_symbols = on; });
    v->addWidget(opt);
    v->addWidget(Hint(QStringLiteral(
        "絵文字・顔文字の変換設定に従います。業務・文書・開発・端末プロフィールでは追加しません。"
        "最近の順と回数はこのパネルのコピーのみを対象とします。")));
    refresh({});
  }

  void BuildClipboard(QVBoxLayout* v) {
#ifndef _WIN32
    v->addWidget(Hint(QStringLiteral(
        "Windows のユーザー別暗号化が必要です。この環境では履歴の読み書きを行いません。")));
    v->addStretch(1);
#else
    if (Private()) {
      v->addWidget(Hint(QStringLiteral(
          "設定を確認できないかシークレットモード中のため、履歴は開きません。")));
      v->addStretch(1);
      return;
    }
    const auto path = edit_->property("rekeyClipPath").toString();
    if (path.isEmpty()) {
      v->addWidget(Hint(QStringLiteral("ユーザー別保存先が見つかりません。")));
      return;
    }
    clip_lock_ = std::make_unique<QLockFile>(path + ".lock");
    clip_lock_->setStaleLockTime(0);
    if (!clip_lock_->tryLock()) {
      v->addWidget(Hint(QStringLiteral("履歴を開けません。別の設定画面を閉じてから再度お試しください。")));
      return;
    }
    auto save = [this, path](const Clips& next) {
      if (Private() || !WriteFile(path, Seal(next.Encode(), true))) {
        Notify(QStringLiteral("暗号化して保存できませんでした。変更は反映していません。"));
        return false;
      }
      clips_ = next;
      return true;
    };
    auto* info = Hint(QStringLiteral(
        "初期状態はオフ。履歴は自分で「今の内容を保存」を押した場合のみ、"
        "Windows ユーザー別に暗号化して保持。別のアプリからも同じアカウントなら復号可能です。"
        "設定変更・削除はこのタブで即時反映されます。"));
    v->addWidget(info);
    QFile file(path);
    if (file.exists()) {
      if (!file.open(QIODevice::ReadOnly) ||
          !clips_.Decode(Seal(file.read(2 * 1024 * 1024 + 1), false))) {
        file.close();
        info->setText(QStringLiteral(
            "履歴を復号・検証できません。既存ファイルを上書きせず停止しました。"));
        Action(v, QStringLiteral("破損した履歴を削除"), [this, path] {
          if (Confirm(QStringLiteral("暗号化した履歴ファイルを削除します。元には戻せません。"))) {
            Notify(QFile::remove(path) ? QStringLiteral("削除しました。パネルを開き直してください。")
                                       : QStringLiteral("削除に失敗しました。"));
          }
        });
        return;
      }
      file.close();
      if (clips_.Prune(QDateTime::currentMSecsSinceEpoch()) &&
          !WriteFile(path, Seal(clips_.Encode(), true))) {
        v->addWidget(Hint(QStringLiteral("期限切れの履歴を削除できません。履歴を開かず停止しました。")));
        return;
      }
    }
    auto* enabled = new QCheckBox(QStringLiteral("手動保存を有効にする"));
    enabled->setChecked(clips_.enabled);
    auto* limit = new QSpinBox;
    limit->setRange(1, 100);
    limit->setValue(clips_.limit);
    limit->setSuffix(QStringLiteral(" 件"));
    auto* days = new QSpinBox;
    days->setRange(1, 30);
    days->setValue(clips_.days);
    days->setSuffix(QStringLiteral(" 日"));
    auto* options = new QHBoxLayout;
    options->addWidget(enabled, 1);
    options->addWidget(limit);
    options->addWidget(days);
    v->addLayout(options);
    auto* excluded = new QLineEdit(clips_.excluded.join(","));
    excluded->setPlaceholderText(QStringLiteral("除外するコピー元（例：excel.exe,winword.exe）"));
    excluded->setMaxLength(512);
    auto* source_options = new QHBoxLayout;
    source_options->addWidget(excluded, 1);
    v->addLayout(source_options);
    auto* filter = new QLineEdit;
    filter->setPlaceholderText(QStringLiteral("履歴を検索"));
    auto* stars = new QCheckBox(QStringLiteral("お気に入りのみ"));
    auto* capture = new QHBoxLayout;
    capture->addWidget(filter, 1);
    capture->addWidget(stars);
    v->addLayout(capture);
    auto* list = new QListWidget;
    list->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    list->setMinimumHeight(90);
    list->setAlternatingRowColors(true);
    v->addWidget(list, 1);
    auto index = [list] {
      return list->currentItem() ? list->currentItem()->data(Qt::UserRole).toInt() : -1;
    };
    auto refresh = [this, list, filter, stars](int selected) {
      list->clear();
      for (int i = 0; i < clips_.entries.size(); ++i) {
        const auto& c = clips_.entries[i];
        if ((stars->isChecked() && !c.favorite) ||
            !c.text.contains(filter->text(), Qt::CaseInsensitive)) continue;
        const auto date = QDateTime::fromMSecsSinceEpoch(c.created).toString("MM/dd HH:mm");
        auto* item = new QListWidgetItem(date + (c.pinned ? "  [固定] " : "  ") +
                                         (c.favorite ? "★ " : "") + Summary(c.text), list);
        item->setData(Qt::UserRole, i);
        if (selected == i) list->setCurrentItem(item);
      }
      if (!list->currentItem() && list->count()) list->setCurrentRow(0);
    };
    auto* take = Action(capture, QStringLiteral("今の内容を保存"), [this, save, refresh] {
      const DWORD sequence = GetClipboardSequenceNumber();
      if (!clips_.enabled || !sequence || Private() ||
          !Confirm(QStringLiteral("直前に自分がコピーした、秘密ではないテキストですか？\n"
              "パスワードやプライベートな内容は保存しないでください。自動判定には限界があります。"))) return;
      auto next = clips_;
      const auto text = ReadClip(this, next, Private(), sequence);
      if (!next.Add(text, QDateTime::currentMSecsSinceEpoch())) {
        Notify(QStringLiteral("保存しませんでした。コピー元・機密指定・長さ・固定件数をご確認ください。"));
      } else if (save(next)) {
        refresh(0);
        Notify(QStringLiteral("このユーザーの履歴に保存しました。"));
      }
    });
    take->setEnabled(clips_.enabled);
    connect(enabled, &QCheckBox::clicked, this, [this, enabled, take, save](bool on) {
      auto next = clips_;
      next.enabled = on;
      if (on && !Confirm(QStringLiteral(
              "保存した内容は次回起動後も残ります。機密情報の判別は万全ではありません。"
              "同じ Windows ユーザーで動く別のアプリも復号できることを理解し、手動保存を有効にしますか？"))) {
        enabled->setChecked(false);
        return;
      }
      save(next);
      enabled->setChecked(clips_.enabled);
      take->setEnabled(clips_.enabled);
    });
    Action(source_options, QStringLiteral("保存条件を反映"),
           [this, save, limit, days, excluded, refresh] {
      auto next = clips_;
      next.limit = limit->value();
      next.days = days->value();
      next.excluded.clear();
      for (const auto& piece : excluded->text().split(',', Qt::SkipEmptyParts)) {
        const auto app = piece.trimmed().toLower();
        if (app != "notepad.exe" && app != "winword.exe" && app != "excel.exe") {
          Notify(QStringLiteral("除外できるコピー元：notepad.exe、winword.exe、excel.exe"));
          return;
        }
        if (!next.excluded.contains(app)) next.excluded.append(app);
      }
      if (next.Prune(QDateTime::currentMSecsSinceEpoch()) &&
          !Confirm(QStringLiteral("新しい上限で固定分を含む履歴が削除されます。続けますか？"))) return;
      if (save(next)) {
        refresh(0);
        Notify(QStringLiteral("新しい保存条件を反映しました。"));
      }
    });
    connect(filter, &QLineEdit::textChanged, this, [refresh] { refresh(-1); });
    connect(stars, &QCheckBox::toggled, this, [refresh] { refresh(-1); });
    auto* actions = new QHBoxLayout;
    v->addLayout(actions);
    auto* copy = Action(actions, QStringLiteral("コピー"), [this, index, save, refresh] {
      auto next = clips_;
      if (Private() || index() < 0) return;
      if (next.Prune(QDateTime::currentMSecsSinceEpoch())) {
        if (save(next)) refresh(0);
        return;
      }
      CopyText(clips_.entries[index()].text);
    });
    auto mutate = [this, index, save, refresh](int op) {
      auto next = clips_;
      const int i = index();
      if (i < 0) return;
      if (op == 0) next.entries[i].pinned = !next.entries[i].pinned;
      else if (op == 1) next.entries[i].favorite = !next.entries[i].favorite;
      else next.entries.removeAt(i);
      if (save(next)) refresh(i);
    };
    auto* pin = Action(actions, QStringLiteral("固定"), [mutate] { mutate(0); });
    auto* star = Action(actions, QStringLiteral("お気に入り"), [mutate] { mutate(1); });
    auto* del = Action(actions, QStringLiteral("削除"), [mutate] { mutate(2); });
    auto* clear = Action(actions, QStringLiteral("全件消去"), [this, save, refresh] {
      if (!Confirm(QStringLiteral("ピン留めとお気に入りを含むすべての履歴を削除しますか？"))) return;
      auto next = clips_;
      next.entries.clear();
      if (save(next)) refresh(0);
    });
    for (auto* b : {copy, pin, star, del, clear}) b->setEnabled(false);
    connect(list, &QListWidget::currentRowChanged, this,
            [this, copy, pin, star, del, clear, index] {
      const int i = index();
      for (auto* b : {copy, pin, star, del}) b->setEnabled(i >= 0);
      clear->setEnabled(!clips_.entries.isEmpty());
      if (i >= 0 && i < clips_.entries.size()) {
        pin->setText(clips_.entries[i].pinned ? QStringLiteral("固定解除") : QStringLiteral("固定"));
        star->setText(clips_.entries[i].favorite ? QStringLiteral("★ 解除") : QStringLiteral("☆ お気に入り"));
      }
    });
    v->addWidget(Hint(QStringLiteral(
        "メモ帳・Word・Excel からのテキスト（最大2,048文字）のみ。"
        "ピン留めも保存期限と件数上限の対象。オフは新規保存を停止します。")));
    refresh(0);
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this, save, refresh, v, timer] {
      if (Private()) {
        clips_ = Clips{};
        refresh(-1);
        v->parentWidget()->setEnabled(false);
        timer->stop();
        Notify(QStringLiteral("設定を確認できないかシークレットモード中のため履歴を閉じました。"));
        return;
      }
      auto next = clips_;
      if (next.Prune(QDateTime::currentMSecsSinceEpoch())) {
        if (!save(next)) clips_ = Clips{};
        refresh(-1);
      }
    });
    timer->start(30000);
#endif
  }

  void BuildStats(QVBoxLayout* v) {
    auto* opt = new QCheckBox(QStringLiteral("変換の確定回数・文字数をこの端末で集計する"));
    opt->setObjectName("rekeyStatsEnabled");
    opt->setChecked(draft_.typing_stats);
    connect(opt, &QCheckBox::toggled, this, [this](bool on) { draft_.typing_stats = on; });
    v->addWidget(opt);
    v->addWidget(Hint(QStringLiteral(
        "初期状態はオフ。入力した文章・アプリ名・キー操作は記録しません。"
        "変換の確定だけが対象です。シークレット・保護入力・学習停止中は集計しません。")));
    auto* report = new QPlainTextEdit;
    report->setReadOnly(true);
    report->setObjectName("rekeyStatsReport");
    report->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    report->setMinimumHeight(115);
    v->addWidget(report, 1);
    const QString path = edit_->property("rekeyStatsPath").toString();
    auto refresh = [this, report, path] {
      if (Private() || path.isEmpty()) {
        report->setPlainText(QStringLiteral("シークレットモードまたは保存先の確認が必要なため表示しません。"));
        return;
      }
      rekey_tools::Ledger ledger;
      QFile file(path);
      if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly) || file.size() > 128 * 1024) {
          report->setPlainText(QStringLiteral("集計ファイルを読み込めませんでした。"));
          return;
        }
        std::istringstream in(file.readAll().toStdString());
        if (!rekey_tools::Ledger::Decode(in, &ledger)) {
          report->setPlainText(QStringLiteral("集計データの形式を確認できませんでした。"));
          return;
        }
      }
      if (ledger.days.empty()) {
        report->setPlainText(QStringLiteral("まだ集計がありません。同期後に更新してください。"));
        return;
      }
      auto format = [](const QString& label, const rekey_tools::Counts& c) {
        return QStringLiteral("%1   %2文字   %3回確定   定型文 %4回\n"
                              "速度 %5   読み・表現補正 %6 / %7（%8）\n")
            .arg(label).arg(c.chars).arg(c.conversions).arg(c.templates)
            .arg(c.active_ms ? QString::number(60000.0 * c.timed_chars / c.active_ms, 'f', 1) +
                                QStringLiteral(" 文字/分") : QStringLiteral("未計測"))
            .arg(c.accepted).arg(c.offered)
            .arg(c.offered ? QString::number(100.0 * c.accepted / c.offered, 'f', 1) + "%"
                           : QStringLiteral("対象なし"));
      };
      QString text;
      std::map<int, rekey_tools::Counts> months;
      for (const auto& [day, c] : ledger.days) months[day / 100].Add(c);
      for (auto it = months.rbegin(); it != months.rend(); ++it) {
        text += format(QDate::fromString(QString::number(it->first) + "01", "yyyyMMdd")
                           .toString(QStringLiteral("yyyy年M月")), it->second) + "\n";
      }
      for (auto it = ledger.days.rbegin(); it != ledger.days.rend(); ++it) {
        text += format(QDate::fromString(QString::number(it->first), "yyyyMMdd")
                           .toString("yyyy/MM/dd"), it->second);
      }
      report->setPlainText(text);
    };
    auto* buttons = new QHBoxLayout;
    v->addLayout(buttons);
    Action(buttons, QStringLiteral("集計を更新"), refresh);
    Action(buttons, QStringLiteral("統計だけを消去"), [this, refresh] {
      if (!Confirm(QStringLiteral("集計された数値を今すぐ消去します。設定を破棄しても元には戻せません。"))) return;
      const auto clear = edit_->property("rekeyClearStats").value<std::function<bool()>>();
      if (!clear || !clear()) {
        Notify(QStringLiteral("集計を消去できませんでした。しばらくしてから再度お試しください。"));
        return;
      }
      Notify(QStringLiteral("統計を消去しました。"));
      refresh();
    });
    v->addWidget(Hint(QStringLiteral(
        "最大366日分。速度は直前確定から30秒以内の文字数と経過時間による概算。"
        "補正は確定時の候補に残る「読み補正」「表現」の採用数／対象数で、Zenz の利用率ではありません。")));
    refresh();
  }
  QPlainTextEdit* edit_;
  RekeyToolsDraft draft_;
  Clips clips_;
  std::unique_ptr<QLockFile> clip_lock_;
  QLabel* info_ = nullptr;
  QPlainTextEdit* typo_editor_ = nullptr;
};
}  // namespace
}  // namespace tools_panel

void OpenRekeyTools(QPlainTextEdit* edit, int initial_tab) {
  if (!edit) return;
  tools_panel::Tools dialog(edit, initial_tab);
  dialog.exec();
}
}  // namespace mozc::gui
