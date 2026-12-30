// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#ifndef MOZC_GUI_REKEY_ASSIST_LOCAL_JOB_H_
#define MOZC_GUI_REKEY_ASSIST_LOCAL_JOB_H_

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QThread>

namespace mozc::gui::assist {
struct Addon {
  QString directory;
  bool speech;
  QString executable() const;
  QString model() const;
  QByteArray digest() const;
  bool present() const;
};

// Only nonempty in the installed Windows tool under Program Files.
Addon InstalledAddon(bool speech);

// Single-shot; the owner must interrupt on close. Never touches the IME thread.
class LocalJob final : public QThread {
 public:
  LocalJob(Addon addon, QByteArray data);
  // Empty model means explicit discovery only, never a draft request.
  LocalJob(QString model, QString task, QByteArray data, QString preset = QStringLiteral("standard"), QByteArray private_terms = {});
  const QStringList& models() const { return models_; }
  const QString& error() const { return error_; }
  const QString& result() const { return result_; }
  const QString& performance() const { return performance_; }

 protected:
  void run() override;

 private:
  void RunOllama();
  Addon addon_;
  bool ollama_ = false;
  QString model_;
  QString task_;
  QString preset_;
  QString performance_;
  QStringList models_;
  QString error_;
  QByteArray data_;
  QByteArray private_terms_;
  QString result_;
};
}  // namespace mozc::gui::assist
#endif
