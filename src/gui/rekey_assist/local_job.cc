// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#include "gui/rekey_assist/local_job.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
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

void LocalJob::run() {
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
