// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
// Standalone, real Qt widget smoke test. Does not access the user's IME.
#include <QApplication>
#include <QComboBox>
#include <QClipboard>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFont>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <cstdio>

#include "gui/rekey_assist/assistant_dialog.h"
#include "gui/rekey_assist/draft.h"
#include "gui/rekey_assist/local_job.h"

#define CHECK(test)                                                           \
  do {                                                                        \
    if (!(test)) {                                                            \
      std::fprintf(stderr, "check failed at line %d: %s\n", __LINE__, #test); \
      std::abort();                                                           \
    }                                                                         \
  } while (false)

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  using namespace mozc::gui::assist;
  QApplication::setFont(QFont("Noto Sans CJK JP", 10));
  if (app.arguments().contains("--dark")) {
    auto palette = app.palette();
    palette.setColor(QPalette::Window, QColor(32, 34, 38));
    palette.setColor(QPalette::Base, QColor(22, 24, 28));
    palette.setColor(QPalette::Button, QColor(51, 54, 60));
    for (auto role :
         {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
      palette.setColor(role, QColor(239, 240, 243));
    app.setPalette(palette);
  }

  QTimer initial;
  QElapsedTimer startup;
  startup.start();
  QObject::connect(&initial, &QTimer::timeout, [&] {
    auto* dialog = qobject_cast<QDialog*>(app.activeModalWidget());
    if (!dialog || !dialog->isActiveWindow()) {
      CHECK(startup.elapsed() < 5000);
      return;
    }
    initial.stop();
    auto* original = dialog->findChild<QPlainTextEdit*>("assistSource");
    auto* result = dialog->findChild<QPlainTextEdit*>("assistTarget");
    auto* action = dialog->findChild<QComboBox*>("assistAction");
    auto* run = dialog->findChild<QPushButton*>("assistPreview");
    auto* apply = dialog->findChild<QPushButton*>("assistApply");
    auto* undo = dialog->findChild<QPushButton*>("assistUndo");
    CHECK(original && result && action && run && apply && undo);
    CHECK(!dialog->findChild<QPushButton*>("assistRecord"));
    CHECK(action->count() == 9 && original->toPlainText().isEmpty());
    const QString message =
        "お疲れさまです。\n確認お願いします。\nよろしくお願いします。";
    original->setPlainText(message);
    auto cursor =
        original->document()->find(QStringLiteral("確認お願いします。"));
    original->setTextCursor(cursor);
    action->setCurrentIndex(action->findData("request"));
    run->click();
    CHECK(result->toPlainText() ==
          QStringLiteral("ご確認をお願いいたします。"));
    CHECK(original->toPlainText() == message);
    CHECK(apply->isEnabled());
    app.processEvents();
    CHECK(dialog->grab().save(
        app.arguments().contains("--dark") ? "assist-dark.png" : "assist.png"));
    apply->click();
    CHECK(original->toPlainText() ==
          QStringLiteral("お疲れさまです。\nご確認をお願いいたします。\nよろし"
                         "くお願いします。"));
    CHECK(!apply->isEnabled() && undo->isEnabled());
    undo->click();
    CHECK(original->toPlainText() == message);
    original->setPlainText("確認お願いします。");
    run->click();
    CHECK(apply->isEnabled());
    original->moveCursor(QTextCursor::End);
    CHECK(!apply->isEnabled() && result->toPlainText().isEmpty());
    run->click();
    QEvent deactivate(QEvent::WindowDeactivate);
    app.sendEvent(dialog, &deactivate);
    CHECK(!apply->isEnabled() && result->toPlainText().isEmpty());
    run->click();
    original->insertPlainText("別の文章");
    CHECK(!apply->isEnabled() && result->toPlainText().isEmpty());
    original->setPlainText("確認お願いします。https://example.invalid");
    run->click();
    CHECK(!apply->isEnabled() && result->toPlainText().isEmpty());
    auto* copy = dialog->findChild<QPushButton*>("assistCopy");
    CHECK(copy);
    const QString work = QStringLiteral("FW 7.6.9\n192.0.2.1:443");
    original->setPlainText(work);
    action->setCurrentIndex(action->findData("numbered"));
    run->click();
    CHECK(result->toPlainText() == QStringLiteral("1. FW 7.6.9\n2. 192.0.2.1:443"));
    CHECK(copy->isEnabled() && original->toPlainText() == work);
    copy->click();
    CHECK(QApplication::clipboard()->text() == result->toPlainText());
    CHECK(original->toPlainText() == work);
    QApplication::clipboard()->clear();
    original->moveCursor(QTextCursor::End);
    CHECK(!copy->isEnabled());
    dialog->reject();
  });
  initial.start(50);
  mozc::gui::ShowRekeyAssistant(nullptr);
  if (app.arguments().contains("--addons")) {
    Addon speech{QDir::currentPath(), true};
    Addon writer{QDir::currentPath(), false};
    CHECK(speech.present() && writer.present());
    LocalJob stale(writer, "en\n明日の会議は午後三時からです。");
    stale.start();
    QThread::msleep(50);
    stale.requestInterruption();
    CHECK(stale.wait(3000) && stale.result().isEmpty());
    LocalJob job(writer, "en\n明日の会議は午後三時からです。");
    job.start();
    CHECK(job.wait(95000) && SafePreview("en", job.result()));
    QFile pcm("test.pcm");
    CHECK(pcm.open(QIODevice::ReadOnly));
    LocalJob audio(speech, pcm.readAll());
    audio.start();
    CHECK(audio.wait(95000) && audio.result().contains("会議"));
    std::puts(
        "Qt worker pipes, model verification, cancellation and inference OK");
  }
  std::puts("Qt dialog checks OK");
}
