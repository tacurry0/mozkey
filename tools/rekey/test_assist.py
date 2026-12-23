"""Source invariants complement the native Qt and real-model tests."""
import importlib.util
from pathlib import Path
import tempfile
import unittest

HERE = Path(__file__).resolve().parent / "assist"
GUI = HERE.parents[2] / "src" / "gui" / "rekey_assist"
SPEC = importlib.util.spec_from_file_location("check_workers", HERE / "check_workers.py")
check = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(check)


class AssistantContractTest(unittest.TestCase):
    def test_model_pins_and_corrupt_input(self):
        source = (GUI / "local_job.cc").read_text(encoding="utf-8")
        for digest in (check.WRITER, check.SPEECH):
            self.assertEqual(len(digest), 64)
            self.assertIn(digest, source)
            with tempfile.TemporaryDirectory() as scratch:
                model = Path(scratch) / "bad"
                model.write_bytes(b"not a model")
                with self.assertRaises(RuntimeError):
                    check.verify(model, digest)

    def test_native_optional_tasks_correspond_to_actions(self):
        worker = (HERE / "writer.cc").read_text(encoding="utf-8")
        dialog = (GUI / "assistant_dialog.cc").read_text(encoding="utf-8")
        for code in check.CASES:
            self.assertIn(f'id == "{code}"', worker)
            self.assertIn(f'add("{code}"', dialog)

    def test_no_remote_runtime_or_uncontrolled_actions(self):
        cmake = (HERE / "CMakeLists.txt").read_text(encoding="utf-8")
        for forbidden in ["FetchContent", "ExternalProject", "file(DOWNLOAD"]:
            self.assertNotIn(forbidden, cmake)
        for option in ["GGML_RPC", "LLAMA_CURL", "WHISPER_CURL", "GGML_BACKEND_DL"]:
            self.assertIn(option, cmake)
        source = "\n".join(p.read_text(encoding="utf-8") for root in (GUI, HERE)
                           for p in root.glob("*.cc") if not p.name.endswith("test.cc"))
        # Explicit, user-clicked copy of a valid preview is the sole clipboard
        # exception. No clipboard reads, background writes or stale output.
        copy_callback = (
            'connect(copy_, &QPushButton::clicked, this, [this] {\n'
            '      const QString result = target_->toPlainText();\n'
            '      if (!Matches() || !SafePreview(task_, result)) return;\n'
            '      QApplication::clipboard()->setText(result, QClipboard::Clipboard);'
        )
        self.assertEqual(source.count(copy_callback), 1)
        self.assertEqual(source.count('#include <QClipboard>'), 1)
        source = source.replace(copy_callback, '').replace('#include <QClipboard>', '')
        for forbidden in ["QClipboard", "clipboard()", "SendInput(", "ShellExecute", "startDetached",
                          "QTemporaryFile", "QSettings", "qDebug(", "qWarning(",
                          "http://", "https://", "WinHttp", "WSAStartup", "curl_easy_"]:
            self.assertNotIn(forbidden, source)
        self.assertIn("FILE_ATTRIBUTE_REPARSE_POINT", source)
        self.assertIn("QProcess::nullDevice()", source)


if __name__ == "__main__":
    unittest.main()
