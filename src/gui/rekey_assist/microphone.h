// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#ifndef MOZC_GUI_REKEY_ASSIST_MICROPHONE_H_
#define MOZC_GUI_REKEY_ASSIST_MICROPHONE_H_
#include <QByteArray>
#include <memory>

namespace mozc::gui::assist {
// One memory buffer, no callbacks, file writes, or device enumeration.
class Microphone {
 public:
  Microphone();
  ~Microphone();
  bool Start();
  bool recording() const;
  QByteArray Stop(bool keep);

 private:
  struct Capture;
  std::unique_ptr<Capture> capture_;
};
}  // namespace mozc::gui::assist
#endif
