// Copyright 2010-2021, Google Inc.
// All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

// The main function of configure dialog for Mozc.

#include <QApplication>
#include <QDialog>
#include <QMessageBox>
#include <QStringList>
#include <QTimer>
#include <QtGui>
#include <string>

#include "base/system_util.h"
#include "client/client.h"
#include "gui/rekey_assist/assistant_dialog.h"
#include "protocol/config.pb.h"
#include "gui/base/singleton_window_helper.h"
#include "gui/base/util.h"
#include "gui/config_dialog/config_dialog.h"

static int RunConfigDialogImpl(int argc, char *argv[], bool open_tools) {
  Q_INIT_RESOURCE(qrc_config_dialog);
  auto app = mozc::gui::GuiUtil::InitQt(argc, argv);

  std::string name = "config_dialog.";
  name += mozc::SystemUtil::GetDesktopNameAsString();
  mozc::gui::SingletonWindowHelper window_helper(name);
  if (window_helper.FindPreviousWindow()) {
    // already running
    window_helper.ActivatePreviousWindow();
    return -1;
  }

  mozc::gui::GuiUtil::InstallTranslator("config_dialog");
  mozc::gui::GuiUtil::InstallTranslator("keymap");
  mozc::gui::ConfigDialog mozc_config;

  mozc_config.show();
  mozc_config.raise();
  if (open_tools) {
    QTimer::singleShot(0, &mozc_config, [&mozc_config] {
      if (!mozc_config.OpenInputToolsFromMenu()) mozc_config.reject();
    });
  }
  return app->exec();
}

int RunConfigDialog(int argc, char *argv[]) {
  return RunConfigDialogImpl(argc, argv, false);
}

#ifdef _WIN32
int RunRekeyInputTools(int argc, char *argv[]) {
  // Share the existing per-desktop configuration singleton. Never open a
  // second editor that could race the user-config compare-and-set.
  return RunConfigDialogImpl(argc, argv, true);
}
#endif

#ifdef _WIN32
// An explicit IME menu action opens an empty draft directly. No active-app
// selection, window contents, clipboard contents or command argument is read.
int RunRekeyAssistant(int argc,char* argv[]) {
  Q_INIT_RESOURCE(qrc_config_dialog);
  auto app=mozc::gui::GuiUtil::InitQt(argc,argv);
  auto client=mozc::client::ClientFactory::NewClient();
  const bool ready=client&&client->CheckVersionOrRestartServer();
  const auto allowed=[&client,ready](){
    mozc::config::Config live;
    return ready&&client->GetConfig(&live)&&!live.incognito_mode();
  };
  if(!allowed()){
    QMessageBox::information(nullptr,QStringLiteral("Rekey"),
        QStringLiteral("シークレットモード中、または設定を確認できないときは文章アシスタントを開けません。"));
    return -1;
  }
  std::string name="rekey_assistant."+mozc::SystemUtil::GetDesktopNameAsString();
  mozc::gui::SingletonWindowHelper window_helper(name);
  if(window_helper.FindPreviousWindow()){
    window_helper.ActivatePreviousWindow();return 0;
  }
  mozc::gui::GuiUtil::InstallTranslator("config_dialog");
  mozc::gui::ShowRekeyAssistant(nullptr,allowed);
  return 0;
}
#endif
