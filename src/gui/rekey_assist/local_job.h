// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#ifndef MOZC_GUI_REKEY_ASSIST_LOCAL_JOB_H_
#define MOZC_GUI_REKEY_ASSIST_LOCAL_JOB_H_

#include <QByteArray>
#include <QString>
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
  const QString& result() const { return result_; }

 protected:
  void run() override;

 private:
  Addon addon_;
  QByteArray data_;
  QString result_;
};
}  // namespace mozc::gui::assist
#endif
