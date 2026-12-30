// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#include "gui/rekey_assist/microphone.h"

#ifdef _WIN32
#include <windows.h>

#include <mmsystem.h>
#endif

namespace mozc::gui::assist {
struct Microphone::Capture {
#ifdef _WIN32
  HWAVEIN handle = nullptr;
  WAVEHDR header = {};
  QByteArray buffer = QByteArray(30 * 16000 * 2, 0);
  bool prepared = false;
#endif
};

Microphone::Microphone() = default;
Microphone::~Microphone() { Stop(false); }
bool Microphone::recording() const { return capture_ != nullptr; }

bool Microphone::Start() {
#ifdef _WIN32
  if (capture_) return false;
  capture_ = std::make_unique<Capture>();
  auto& c = *capture_;
  WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, 16000, 32000, 2, 16, 0};
  c.header.lpData = c.buffer.data();
  c.header.dwBufferLength = static_cast<DWORD>(c.buffer.size());
  if (waveInOpen(&c.handle, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) !=
      MMSYSERR_NOERROR) {
    capture_.reset();
    return false;
  }
  c.prepared = waveInPrepareHeader(c.handle, &c.header, sizeof(c.header)) ==
               MMSYSERR_NOERROR;
  if (!c.prepared ||
      waveInAddBuffer(c.handle, &c.header, sizeof(c.header)) !=
          MMSYSERR_NOERROR ||
      waveInStart(c.handle) != MMSYSERR_NOERROR) {
    Stop(false);
    return false;
  }
  return true;
#else
  return false;
#endif
}

QByteArray Microphone::Stop(bool keep) {
  QByteArray pcm;
#ifdef _WIN32
  if (!capture_) return {};
  auto& c = *capture_;
  // Stop/reset returns all queued buffers before their memory can be freed.
  waveInStop(c.handle);
  const auto stopped = waveInReset(c.handle);
  if (c.prepared &&
      waveInUnprepareHeader(c.handle, &c.header, sizeof(c.header)) !=
          MMSYSERR_NOERROR) {
    // In case of a broken driver, never free a buffer it might still hold.
    waveInClose(c.handle);
    capture_.release();
    return {};
  }
  const auto closed = waveInClose(c.handle);
  if (keep && stopped == MMSYSERR_NOERROR && closed == MMSYSERR_NOERROR &&
      c.header.dwBytesRecorded <= c.header.dwBufferLength) {
    pcm = QByteArray(c.header.lpData, c.header.dwBytesRecorded);
  }
  c.buffer.fill(0);
  capture_.reset();
#else
  (void)keep;
#endif
  return pcm;
}
}  // namespace mozc::gui::assist
