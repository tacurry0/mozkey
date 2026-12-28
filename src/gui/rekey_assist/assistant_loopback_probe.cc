// Disposable Windows CI fixture. Never run against a real Ollama service.
#include "gui/rekey_assist/assistant_dialog.h"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <iostream>
#include <cstdlib>
int main(int argc,char** argv){
  QApplication app(argc,argv);
  const QString source=QStringLiteral("東日本テスト拠点の機器 DEV-0017 を3台確認しました");
  const QString expected=source+QStringLiteral("。");
  int phase=0,exit_code=1;
  QElapsedTimer clock;clock.start();
  QTimer poll;poll.setInterval(50);
  QObject::connect(&poll,&QTimer::timeout,[&]{
    auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
    if(!dialog){
      if(clock.elapsed()>60000){std::cerr<<"FAIL no dialog\n";std::_Exit(1);}
      return;
    }
    auto fail=[&](const char* msg){std::cerr<<"FAIL "<<msg<<" phase="<<phase<<std::endl;poll.stop();dialog->reject();};
    if(clock.elapsed()>60000){fail("timeout");return;}
    auto* action=dialog->findChild<QComboBox*>("assistAction");
    auto* models=dialog->findChild<QComboBox*>("assistOllamaModel");
    auto* discover=dialog->findChild<QPushButton*>("assistOllamaDiscover");
    auto* terms=dialog->findChild<QPlainTextEdit*>("assistProtectedNames");
    auto* original=dialog->findChild<QPlainTextEdit*>("assistSource");
    auto* result=dialog->findChild<QPlainTextEdit*>("assistTarget");
    auto* preview=dialog->findChild<QPushButton*>("assistPreview");
    auto* copy=dialog->findChild<QPushButton*>("assistCopy");
    auto* apply=dialog->findChild<QPushButton*>("assistApply");
    if(!action||!models||!discover||!terms||!original||!result||!preview||!copy||!apply){fail("widgets");return;}
    if(phase==0){
      dialog->activateWindow();
      if(!dialog->isActiveWindow())return;
      if(!original->toPlainText().isEmpty()||!result->toPlainText().isEmpty()){fail("nonempty draft");return;}
      const int index=action->findData("ollama-protected");
      if(index<0){fail("task missing");return;}
      action->setCurrentIndex(index);discover->click();phase=1;return;
    }
    if(phase==1){
      const int index=models->findText("rekey-synthetic:fixture");
      if(index<0||!discover->isEnabled())return;
      models->setCurrentIndex(index);original->setPlainText(source);
      terms->setPlainText(QStringLiteral("東日本テスト拠点"));
      if(!preview->isEnabled()){fail("preview disabled");return;}
      preview->click();phase=2;return;
    }
    if(phase==2){
      if(!preview->isEnabled()||result->toPlainText().isEmpty())return;
      if(result->toPlainText()!=expected||original->toPlainText()!=source||!copy->isEnabled()||!apply->isEnabled()){fail("valid result");return;}
      copy->click();
      if(QApplication::clipboard()->text()!=expected){fail("restored copy");return;}
      // Candidate remains an ephemeral preview; explicitly request again.
      QApplication::clipboard()->setText(QStringLiteral("SYNTHETIC CLIPBOARD SENTINEL"));
      preview->click();phase=3;return;
    }
    if(phase==3){
      if(!preview->isEnabled())return;
      if(!result->toPlainText().isEmpty()||copy->isEnabled()||apply->isEnabled()||original->toPlainText()!=source||
        QApplication::clipboard()->text()!="SYNTHETIC CLIPBOARD SENTINEL"){fail("duplicate marker accepted");return;}
      std::cout<<"PASS actual Windows Qt dialog protected loopback, exact restoration and rejected duplicate marker\n";
      exit_code=0;poll.stop();dialog->reject();
    }
  });
  poll.start();
  mozc::gui::ShowRekeyAssistant(nullptr,[]{return true;});
  return exit_code;
}
