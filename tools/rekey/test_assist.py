"""Source invariants complement the native Qt and real-model tests."""
import importlib.util
import re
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

    def assert_explicit_ollama_loopback_only(self, local):
        # The new explicit user-selected Ollama action is limited to the
        # machine's own daemon, not general HTTP or an external provider.
        # Preserve the existing prohibition outside this exact callsite.
        target = 'args<<QStringLiteral("http://127.0.0.1:11434")+path;'
        self.assertEqual(local.count(target), 1)
        urls = re.findall(r'https?://[^"\s]+', local)
        self.assertEqual(urls, ["http://127.0.0.1:11434"])
        # The URL has no user-controlled components. Only the allowlisted
        # fixed API paths may be concatenated, and the POST body is stdin.
        self.assertIn('if(path!="/api/status"&&path!="/api/tags"&&path!="/api/chat")return std::nullopt;', local)
        self.assertIn('if((path=="/api/chat")!=(body!=nullptr))return std::nullopt;', local)
        self.assertEqual(set(re.findall(r'"/api/[^"]+"', local)),
                         {'"/api/status"', '"/api/tags"', '"/api/chat"'})
        for required in (
            'GetSystemDirectoryW(system_dir,MAX_PATH)',
            'const QString executable=system+"/curl.exe";',
            'if(!Regular(system,true)||!Regular(executable))return std::nullopt;',
            'QStringList args={"-q","--silent","--fail","--noproxy","*","--proxy","",',
            '"--proto","=http","--max-redirs","0","--connect-timeout","2"',
            '<<QStringLiteral("--data-binary")<<QStringLiteral("@-");',
            'child.start(executable,args);',
            'body&&child.write(*body)!=body->size()',
            '!response.endsWith("\\n200")',
            'return v.isBool()&&v.toBool();',
            'ValidLocalModelRecord(true,',
            '!models_.contains(model_)',
            'const auto* preset=FindOllamaRuntimePreset(preset_.toStdString());',
            'ValidOllamaInputSize(*preset,static_cast<size_t>(data_.size()))',
            'if(OllamaTaskProtectsValues(task_.toStdString())){',
            'protected_plan=MaskOllamaValues(std::string_view(data_.constData(),data_.size()));',
            'RestoreOllamaValues(*protected_plan',
            '{"num_ctx",preset->context},{"num_predict",preset->predict}',
            'const int timeout_ms=model_.isEmpty()?90000:preset->timeout_ms;',
            'const auto reply=JsonObject(OllamaHttp("/api/chat",&body,65536,*this,timer,timeout_ms));',
        ):
            self.assertIn(required, local)
        self.assertEqual(local.count('child.start(executable,args);'), 1)
        self.assertEqual(local.count('OllamaHttp("/api/chat",&body'), 1)
        self.assertEqual(local.count('CloudDisabled(JsonObject(OllamaHttp("/api/status",nullptr'), 2)
        guard = 'CloudDisabled(JsonObject(OllamaHttp("/api/status",nullptr'
        self.assertLess(local.rindex(guard), local.index('OllamaHttp("/api/chat",&body'))
        self.assertLess(local.index('!models_.contains(model_)'), local.index('OllamaHttp("/api/chat",&body'))
        for forbidden in ('--location', '--location-trusted', '--connect-to',
                          '--resolve', '--config', '--proxy-user', '--user',
                          '--oauth2-bearer', '--url', '"/api/pull"', '"/api/create"'):
            self.assertNotIn(forbidden, local)
        # No exception for HTTP literals in any other callsite or path.
        return target

    def test_ollama_contract_rejects_remote_and_unbounded_variants(self):
        local = (GUI / "local_job.cc").read_text(encoding="utf-8")
        self.assert_explicit_ollama_loopback_only(local)
        for altered in (
            local.replace("127.0.0.1:11434", "example.invalid:11434"),
            local + '\nconst char* external = "https://example.invalid";',
            local.replace('"/api/chat"', '"/api/pull"'),
            local.replace('"--max-redirs","0"', '"--location"'),
            local.replace('"--noproxy","*"', '"--noproxy",""'),
            local.replace('!models_.contains(model_)', 'false'),
            local.replace('CloudDisabled(JsonObject(OllamaHttp("/api/status",nullptr', 'OtherGate(JsonObject(OllamaHttp("/api/status",nullptr', 1),
            local.replace('child.start(executable,args);', 'child.start(userExecutable,args);'),
        ):
            with self.assertRaises(AssertionError):
                self.assert_explicit_ollama_loopback_only(altered)

    def test_no_remote_runtime_or_uncontrolled_actions(self):
        cmake = (HERE / "CMakeLists.txt").read_text(encoding="utf-8")
        for forbidden in ["FetchContent", "ExternalProject", "file(DOWNLOAD"]:
            self.assertNotIn(forbidden, cmake)
        for option in ["GGML_RPC", "LLAMA_CURL", "WHISPER_CURL", "GGML_BACKEND_DL"]:
            self.assertIn(option, cmake)
        local = (GUI / "local_job.cc").read_text(encoding="utf-8")
        approved_callsite = self.assert_explicit_ollama_loopback_only(local)
        source = "\n".join(
            (local.replace(approved_callsite, "", 1) if p == GUI / "local_job.cc"
             else p.read_text(encoding="utf-8"))
            for root in (GUI, HERE) for p in root.glob("*.cc")
            if not p.name.endswith("test.cc"))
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
