// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#include "gui/rekey_assist/local_job.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <optional>
#include <algorithm>
#include "gui/rekey_assist/draft_diff.h"
#include "gui/rekey_assist/draft.h"
#include <QProcess>
#include <QProcessEnvironment>
#include <utility>

#ifdef _WIN32
#include <windows.h>

#include <shlobj.h>
#endif

namespace mozc::gui::assist {
namespace {
bool Regular(const QString& path, bool folder = false) {
#ifdef _WIN32
  auto attributes = GetFileAttributesW(
      reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(path).utf16()));
  if (attributes == INVALID_FILE_ATTRIBUTES ||
      (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
    return false;
#endif
  const QFileInfo info(path);
  return !info.isSymLink() && (folder ? info.isDir() : info.isFile());
}

bool Verify(const QString& path, const QByteArray& expected, QThread& thread,
            const QElapsedTimer& timer) {
  QFile f(path);
  if (expected.size() != 64 || !f.open(QIODevice::ReadOnly)) return false;
  QCryptographicHash hash(QCryptographicHash::Sha256);
  while (!f.atEnd()) {
    if (thread.isInterruptionRequested() || timer.elapsed() >= 90000)
      return false;
    auto block = f.read(1024 * 1024);
    if (block.isEmpty()) return false;
    hash.addData(block);
  }
  return f.error() == QFileDevice::NoError && hash.result().toHex() == expected;
}
}  // namespace

Addon InstalledAddon(bool speech) {
#ifdef _WIN32
  const QString app = QCoreApplication::applicationDirPath();
  for (int folder : {CSIDL_PROGRAM_FILES, CSIDL_PROGRAM_FILESX86}) {
    wchar_t root[MAX_PATH] = {};
    if (SHGetFolderPathW(nullptr, folder, nullptr, SHGFP_TYPE_CURRENT, root) !=
        S_OK)
      continue;
    const auto dir = QDir::fromNativeSeparators(QString::fromWCharArray(root));
    if (dir.size() >= 3 && dir[1] == ':' && dir[2] == '/' &&
        GetDriveTypeW(
            QDir::toNativeSeparators(dir.left(3)).toStdWString().c_str()) ==
            DRIVE_FIXED &&
        app.compare(dir + "/Rekey", Qt::CaseInsensitive) == 0 &&
        Regular(dir, true) && Regular(app, true)) {
      return {app + "/Assist", speech};
    }
  }
#endif
  return {QString(), speech};
}

QString Addon::executable() const {
  return directory + (speech ? "/rekey-speech.exe" : "/rekey-writer.exe");
}

QString Addon::model() const {
  return directory + (speech ? "/ggml-small-q5_1.bin" : "/q3.gguf");
}

QByteArray Addon::digest() const {
  return speech ? "ae85e4a935d7a567bd102fe55afc16bb595bdb618e11b2fc7591bc08120411bb"
                : "7485fe6f11af29433bc51cab58009521f205840f5b4ae3a32fa7f92e8534fdf5";
}

bool Addon::present() const {
  return !directory.isEmpty() && Regular(directory, true) &&
         Regular(executable()) && Regular(executable() + ".sha256") &&
         Regular(model()) &&
         QFileInfo(model()).size() == (speech ? 190085487LL : 2497280256LL);
}

LocalJob::LocalJob(Addon addon, QByteArray data)
    : addon_(std::move(addon)), data_(std::move(data)) {}

#ifdef _WIN32
namespace {
// Use Windows' installed System32 curl directly, not a shell or PATH lookup.
// -q disables user curl config. No proxies, redirects, arbitrary URLs or
// model downloads. JSON is stdin, never an argument or a temporary file.
std::optional<QByteArray> OllamaHttp(const QString& path,const QByteArray* body,
                                     int limit,QThread& owner,const QElapsedTimer& timer,int timeout_ms) {
  if(path!="/api/status"&&path!="/api/tags"&&path!="/api/chat")return std::nullopt;
  if((path=="/api/chat")!=(body!=nullptr))return std::nullopt;
  const int remaining=timeout_ms-static_cast<int>(timer.elapsed());
  if(remaining<=0||owner.isInterruptionRequested())return std::nullopt;
  wchar_t system_dir[MAX_PATH]={};
  const UINT length=GetSystemDirectoryW(system_dir,MAX_PATH);
  if(!length||length>=MAX_PATH)return std::nullopt;
  const QString system=QDir::fromNativeSeparators(QString::fromWCharArray(system_dir));
  const QString executable=system+"/curl.exe";
  if(!Regular(system,true)||!Regular(executable))return std::nullopt;
  QProcess child;
  child.setStandardErrorFile(QProcess::nullDevice());
  QProcessEnvironment env;
  env.insert("PATH",system);
  env.insert("SystemRoot",QFileInfo(system).absolutePath());
  child.setProcessEnvironment(env);
  child.setWorkingDirectory(system);
  child.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
    args->flags|=CREATE_NO_WINDOW|BELOW_NORMAL_PRIORITY_CLASS;
  });
  QStringList args={"-q","--silent","--fail","--noproxy","*","--proxy","",
      "--proto","=http","--max-redirs","0","--connect-timeout","2",
      "--max-time",QString::number(std::max(1,(remaining+999)/1000)),
      "--max-filesize",QString::number(limit),"--write-out","\n%{http_code}"};
  if(body)args<<QStringLiteral("--header")<<QStringLiteral("Content-Type: application/json; charset=utf-8")
      <<QStringLiteral("--data-binary")<<QStringLiteral("@-");
  args<<QStringLiteral("http://127.0.0.1:11434")+path;
  child.start(executable,args);
  if(!child.waitForStarted(2000)||owner.isInterruptionRequested()||
      (body&&child.write(*body)!=body->size())){
    child.kill();child.waitForFinished(1000);return std::nullopt;
  }
  child.closeWriteChannel();
  QByteArray response;
  while(child.state()!=QProcess::NotRunning){
    if(owner.isInterruptionRequested()||timer.elapsed()>=timeout_ms){
      child.kill();child.waitForFinished(1000);response.fill(0);return std::nullopt;
    }
    child.waitForReadyRead(30);
    response+=child.readAllStandardOutput();
    if(response.size()>limit+4){child.kill();child.waitForFinished(1000);response.fill(0);return std::nullopt;}
  }
  response+=child.readAllStandardOutput();
  if(owner.isInterruptionRequested()||child.exitStatus()!=QProcess::NormalExit||
     child.exitCode()!=0||response.size()>limit+4||!response.endsWith("\n200")){
    response.fill(0);return std::nullopt;
  }
  response.chop(4);
  return response;
}
std::optional<QJsonObject> JsonObject(const std::optional<QByteArray>& bytes){
  if(!bytes)return std::nullopt;
  QJsonParseError error;
  const auto doc=QJsonDocument::fromJson(*bytes,&error);
  if(error.error!=QJsonParseError::NoError||!doc.isObject())return std::nullopt;
  return doc.object();
}
bool CloudDisabled(const std::optional<QJsonObject>& data) {
  if(!data||!data->value("cloud").isObject())return false;
  const auto v=data->value("cloud").toObject().value("disabled");
  return v.isBool()&&v.toBool();
}
QStringList LocalModels(const std::optional<QJsonObject>& data) {
  QStringList result;
  if(!data||!data->value("models").isArray())return result;
  const auto models=data->value("models").toArray();
  if(models.size()>512)return {};
  auto str=[](const QJsonValue& v){return v.toString().toUtf8();};
  for(const auto row:models){
    if(!row.isObject())continue;
    const auto o=row.toObject();
    // A malformed non-string field is not proof that the model is local.
    bool valid=true;
    for(const auto* field:{"remote_model","remote_host"})
      if(o.contains(field)&&!o.value(field).isString())valid=false;
    if(!valid||!o.value("size").isDouble())continue;
    const auto name=str(o.value("name")),model=str(o.value("model"));
    const auto remote=str(o.value("remote_model")),host=str(o.value("remote_host"));
    const auto format=str(o.value("details").toObject().value("format"));
    const auto digest=str(o.value("digest"));
    if(ValidLocalModelRecord(true,name.toStdString(),model.toStdString(),
        remote.toStdString(),host.toStdString(),format.toStdString(),
        digest.toStdString(),o.value("size").toDouble())){
      const auto value=QString::fromUtf8(name);
      if(!result.contains(value))result<<value;
    }
  }
  result.sort();return result;
}
}  // namespace
#endif

LocalJob::LocalJob(QString model,QString task,QByteArray data,QString preset,QByteArray private_terms)
    : addon_{QString(),false},ollama_(true),model_(std::move(model)),
      task_(std::move(task)),preset_(std::move(preset)),data_(std::move(data)),
      private_terms_(std::move(private_terms)) {}

void LocalJob::RunOllama() {
#ifdef _WIN32
  QElapsedTimer timer;timer.start();
  const auto* preset=FindOllamaRuntimePreset(preset_.toStdString());
  if(!preset){data_.fill(0);return;}
  const int timeout_ms=model_.isEmpty()?90000:preset->timeout_ms;
  if(!model_.isEmpty()&&!ValidOllamaInputSize(*preset,static_cast<size_t>(data_.size()))){
    error_=QStringLiteral("選んだ設定の入力上限を超えました。文章は送信していません。");data_.fill(0);return;
  }
  // No draft is sent until every preflight gate succeeds. Status is an
  // experimental Ollama endpoint: older versions fail closed.
  if(!CloudDisabled(JsonObject(OllamaHttp("/api/status",nullptr,65536,*this,timer,timeout_ms)))){
    error_=QStringLiteral("Ollamaのクラウド無効状態を確認できません。OLLAMA_NO_CLOUD=1で再起動し、対応版のローカルサーバーを起動してください。文章は送信していません。");
    data_.fill(0);return;
  }
  models_=LocalModels(JsonObject(OllamaHttp("/api/tags",nullptr,1048576,*this,timer,timeout_ms)));
  if(model_.isEmpty()){
    if(models_.isEmpty())error_=QStringLiteral("確認できるGGUFのローカルモデルがありません。モデルの一覧を確認してください。");
    return;
  }
  const auto name=model_.toUtf8();
  if(!ValidLocalModelName(name.toStdString())||!models_.contains(model_)||
     isInterruptionRequested()||data_.isEmpty()||data_.size()>4096){
    error_=QStringLiteral("選んだモデルが現在のローカル一覧にありません。文章は送信していません。");
    data_.fill(0);return;
  }
  const auto spec=OllamaInstruction(task_.toStdString());
  if(spec.empty()){data_.fill(0);return;}
  const auto instruction=QString::fromUtf8(spec.data(),static_cast<qsizetype>(spec.size()));
  const auto original=QString::fromUtf8(data_);
  // Defense in depth: the worker enforces the same task-specific guard
  // even when invoked independently of the dialog.
  const auto private_terms=QString::fromUtf8(private_terms_);
  if(original.toUtf8()!=data_||private_terms.toUtf8()!=private_terms_||
     !SafeRuleSelection(task_,original,private_terms)){data_.fill(0);private_terms_.fill(0);return;}
  std::optional<OllamaProtectedDraft> protected_plan;
  QString text=original;
  if(OllamaTaskProtectsValues(task_.toStdString())){
    protected_plan=MaskOllamaTaskValues(task_.toStdString(),std::string_view(data_.constData(),data_.size()),
                                       std::string_view(private_terms_.constData(),private_terms_.size()));
    private_terms_.fill(0);
    if(!protected_plan){data_.fill(0);return;}
    text=QString::fromUtf8(protected_plan->masked.data(),static_cast<qsizetype>(protected_plan->masked.size()));
    if(!SafeSelection(text)||!ValidOllamaInputSize(*preset,static_cast<size_t>(text.toUtf8().size()))){
      error_=QStringLiteral("保護後の文章が設定の上限を超えたか、条件を満たしません。文章は送信していません。");data_.fill(0);return;
    }
  }
  QByteArray body=QJsonDocument(QJsonObject{
    {"model",model_},{"stream",false},{"think",false},
    {"options",QJsonObject{{"num_ctx",preset->context},{"num_predict",preset->predict},{"temperature",0.1}}},
    {"messages",QJsonArray{QJsonObject{{"role","system"},{"content",instruction}},
                            QJsonObject{{"role","user"},{"content",text}}}}
  }).toJson(QJsonDocument::Compact);
  data_.fill(0);
  // Recheck immediately before POST, even after local model discovery.
  if(!CloudDisabled(JsonObject(OllamaHttp("/api/status",nullptr,65536,*this,timer,timeout_ms)))){
    body.fill(0);error_=QStringLiteral("ローカル専用状態が変わったため、文章は送信していません。");return;
  }
  const auto reply=JsonObject(OllamaHttp("/api/chat",&body,65536,*this,timer,timeout_ms));
  body.fill(0);
  if(!reply||reply->value("model").toString()!=model_||
     !reply->value("done").isBool()||!reply->value("done").toBool()||
     reply->value("done_reason").toString()!="stop"||isInterruptionRequested()){
    error_=reply&&reply->value("done_reason").toString()=="length"?
      QStringLiteral("生成上限に達したため、途中の文章は破棄しました。短い範囲を選ぶか、長文設定を使用してください。"):
      QStringLiteral("ローカルモデルの応答が完了しませんでした。途中の文章は候補にしません。");return;
  }
  const auto message=reply->value("message").toObject();
  if(message.value("role").toString()!="assistant"||
     !message.value("content").isString()||message.contains("tool_calls"))return;
  const auto content=message.value("content").toString().trimmed();
  // Only returned content, never message.thinking, is displayed.
  if(protected_plan){
    // The candidate must be complete and retain every marker; the model
    // never receives the mapping. The strict text gate also rejects any
    // invented digits outside the ASCII/fullwidth token parser.
    const auto bytes=content.toUtf8();
    if(!SafeSelection(content)){
      error_=QStringLiteral("保護した項目または入力条件を維持できない候補は破棄しました。");return;
    }
    const auto output=std::string_view(bytes.constData(),bytes.size());
    if(OllamaTaskIsProtectedTranslation(task_.toStdString())&&!protected_plan->literal_terms.empty()){
      const auto prose=OllamaMarkerProse(*protected_plan,output);
      if(!prose||!SafePreview(task_,QString::fromUtf8(prose->data(),static_cast<qsizetype>(prose->size())))){
        error_=QStringLiteral("保護語句を除いた翻訳本文が指定言語に合わないため候補を破棄しました。");return;
      }
    }
    const auto restored=OllamaProtectedAllowsEnglish(task_.toStdString())?
      RestoreOllamaEnglishValues(*protected_plan,output):RestoreOllamaValues(*protected_plan,output);
    if(!restored){
      error_=QStringLiteral("保護マーカーまたは指定語句を維持できなかったため、候補を破棄しました。原文は変更していません。");return;
    }
    const auto candidate=QString::fromUtf8(restored->data(),static_cast<qsizetype>(restored->size()));
    if(SafeResultPreview(task_,candidate,original,private_terms))result_=candidate;
  }else if(!content.isEmpty()&&content.toUtf8().size()<=16384)result_=content;
  if(!result_.isEmpty()){
    const auto count=reply->value("eval_count"),duration=reply->value("eval_duration");
    const auto rate=count.isDouble()&&duration.isDouble()?
      OllamaMeasuredTokensPerSecond(*preset,count.toDouble(),duration.toDouble()):std::nullopt;
    performance_=QStringLiteral("処理時間 %1秒").arg(timer.elapsed()/1000.0,0,'f',1);
    if(rate)performance_+=QStringLiteral(" / 生成 %1 tokens/s").arg(*rate,0,'f',2);
  }
#else
  error_=QStringLiteral("Ollama連携はWindows用です。");
  data_.fill(0);
#endif
}

void LocalJob::run() {
  if(ollama_){RunOllama();private_terms_.fill(0);return;}
  QElapsedTimer timer;
  timer.start();
  if (!addon_.present()) return;
  // The executable and its digest must be provisioned together by the admin
  // under the protected install directory. Model hashes are pinned in Rekey.
  QFile manifest(addon_.executable() + ".sha256");
  if (!manifest.open(QIODevice::ReadOnly) || manifest.size() > 66 ||
      !Verify(addon_.executable(), manifest.readAll().trimmed().toLower(),
              *this, timer) ||
      !Verify(addon_.model(), addon_.digest(), *this, timer) ||
      isInterruptionRequested())
    return;

  QProcess child;
  child.setStandardErrorFile(QProcess::nullDevice());
  QProcessEnvironment env;
#ifdef _WIN32
  wchar_t system_dir[MAX_PATH] = {};
  const UINT length = GetSystemDirectoryW(system_dir, MAX_PATH);
  if (length == 0 || length >= MAX_PATH) return;
  const QString system = QString::fromWCharArray(system_dir);
  child.setCreateProcessArgumentsModifier(
      [](QProcess::CreateProcessArguments* args) {
        args->flags |= CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS;
      });
  env.insert("PATH", system);
  env.insert("SystemRoot", QFileInfo(system).absolutePath());
#endif
  child.setProcessEnvironment(env);
  child.setWorkingDirectory(addon_.directory);
  child.start(addon_.executable(), QStringList());
  if (!child.waitForStarted(5000) || isInterruptionRequested() ||
      child.write(data_) != data_.size()) {
    child.kill();
    child.waitForFinished(1000);
    return;
  }
  data_.fill(0);
  child.closeWriteChannel();
  while (child.state() != QProcess::NotRunning) {
    if (isInterruptionRequested() || timer.elapsed() >= 90000 ||
        child.bytesAvailable() > 16384) {
      child.kill();
      child.waitForFinished(1000);
      return;
    }
    child.waitForFinished(30);
  }
  if (child.exitStatus() != QProcess::NormalExit || child.exitCode() != 0 ||
      isInterruptionRequested() || child.bytesAvailable() > 16384)
    return;
  const QByteArray bytes = child.readAllStandardOutput();
  const QString decoded = QString::fromUtf8(bytes);
  if (decoded.toUtf8() == bytes) result_ = decoded.trimmed();
}
}  // namespace mozc::gui::assist
