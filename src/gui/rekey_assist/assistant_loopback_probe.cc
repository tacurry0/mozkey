// Disposable Windows CI fixture. Never run against a real Ollama service.
#include "gui/rekey_assist/assistant_dialog.h"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <QTextCursor>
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
      auto* protect=dialog->findChild<QPushButton*>("assistProtectSelected");
      auto cursor=original->textCursor();cursor.setPosition(0);
      cursor.setPosition(QStringLiteral("東日本テスト拠点").size(),QTextCursor::KeepAnchor);
      original->setTextCursor(cursor);
      if(!protect||!protect->isEnabled()){fail("selected protection unavailable");return;}
      protect->click();
      if(terms->toPlainText()!=QStringLiteral("東日本テスト拠点")||original->toPlainText()!=source||
         original->textCursor().hasSelection()||!result->toPlainText().isEmpty()){fail("selected protection exact");return;}
      if(!preview->isEnabled()){fail("preview disabled");return;}
      preview->click();phase=2;return;
    }
    if(phase==2){
      if(!preview->isEnabled()||result->toPlainText().isEmpty())return;
      if(result->toPlainText()!=expected||original->toPlainText()!=source||!copy->isEnabled()||!apply->isEnabled()){fail("valid result");return;}
      auto* protection=dialog->findChild<QLabel*>("assistProtectedEditStatus");
      if(!protection||!protection->isVisible()||!protection->text().contains(QStringLiteral("一致"))){fail("protection status");return;}
      // Actual editable preview: changing a witnessed value blocks copy
      // and apply. Restore the original candidate, then the same controls
      // should be enabled without another model request.
      auto changed=expected;changed.replace(QStringLiteral("3台"),QStringLiteral("4台"));
      result->setPlainText(changed);
      if(copy->isEnabled()||apply->isEnabled()||!protection->text().contains(QStringLiteral("コピー・反映できません"))||
         original->toPlainText()!=source){fail("changed protected value");return;}
      result->setPlainText(expected);
      if(!copy->isEnabled()||!apply->isEnabled()||!protection->text().contains(QStringLiteral("一致"))){fail("restore preview");return;}
      copy->click();
      if(QApplication::clipboard()->text()!=expected){fail("restored copy");return;}
      // Explicitly retain a valid candidate across a failed second
      // request. Never hold a value-mismatched result.
      auto* hold=dialog->findChild<QPushButton*>("assistHoldCurrent");
      auto* held=dialog->findChild<QPlainTextEdit*>("assistHeldCandidate");
      if(!hold||!held||!hold->isEnabled()){fail("hold unavailable");return;}
      hold->click();
      if(held->toPlainText()!=expected){fail("held exact");return;}
      result->setPlainText(changed);
      if(hold->isEnabled()){fail("held invalid value allowed");return;}
      result->setPlainText(expected);
      // Candidate remains an ephemeral preview; explicitly request again.
      QApplication::clipboard()->setText(QStringLiteral("SYNTHETIC CLIPBOARD SENTINEL"));
      preview->click();phase=3;return;
    }
    if(phase==3){
      if(!preview->isEnabled())return;
      if(!result->toPlainText().isEmpty()||copy->isEnabled()||apply->isEnabled()||original->toPlainText()!=source||
        QApplication::clipboard()->text()!="SYNTHETIC CLIPBOARD SENTINEL"){fail("duplicate marker accepted");return;}
      auto* restore=dialog->findChild<QPushButton*>("assistHoldSwap");
      if(!restore||!restore->isEnabled()){fail("held candidate lost after rejection");return;}
      restore->click();
      if(result->toPlainText()!=expected||original->toPlainText()!=source||!copy->isEnabled()||!apply->isEnabled()||
        QApplication::clipboard()->text()!="SYNTHETIC CLIPBOARD SENTINEL"){fail("held candidate restoration");return;}
      std::cout<<"PASS actual Windows Qt dialog protected loopback, exact restoration and rejected duplicate marker; retained valid candidate\n";
      exit_code=0;poll.stop();dialog->reject();
    }
  });
  poll.start();
  mozc::gui::ShowRekeyAssistant(nullptr,[]{return true;});
  return exit_code;
}
