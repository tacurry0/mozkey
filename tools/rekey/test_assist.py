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
            'protected_plan=MaskOllamaTaskValues(task_.toStdString(),std::string_view(data_.constData(),data_.size()),',
            'std::string_view(private_terms_.constData(),private_terms_.size()));',
            '!SafeRuleSelection(task_,original,private_terms)',
            'if(!protected_plan){data_.fill(0);return;}',
            'text=QString::fromUtf8(protected_plan->masked.data(),static_cast<qsizetype>(protected_plan->masked.size()));',
            'if(!SafeSelection(text)||!ValidOllamaInputSize(*preset,static_cast<size_t>(text.toUtf8().size())))',
            'QJsonObject{{"role","user"},{"content",text}}',
            'RestoreOllamaEnglishValues(*protected_plan,output):RestoreOllamaValues(*protected_plan,output)',
            'if(OllamaTaskIsProtectedTranslation(task_.toStdString())&&!protected_plan->literal_terms.empty()){',
            'const auto prose=OllamaMarkerProse(*protected_plan,output);',
            'if(!prose||!SafePreview(task_,QString::fromUtf8(prose->data(),static_cast<qsizetype>(prose->size()))))',
            'if(SafeResultPreview(task_,candidate,original,private_terms))result_=candidate;',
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
        # Both the worker's source gate and masked-input gate must occur
        # before serializing the only model-bound text. The explicit name
        # mapping is never included in the JSON request or copied to disk.
        before = local.index('QByteArray body=QJsonDocument')
        post = local.index('OllamaHttp("/api/chat",&body')
        self.assertLess(local.index('!SafeRuleSelection(task_,original,private_terms)'), before)
        self.assertLess(local.index('protected_plan=MaskOllamaTaskValues'), local.index('if(!SafeSelection(text)'))
        self.assertLess(local.index('text=QString::fromUtf8(protected_plan->masked.data()'), before)
        self.assertLess(before, post)
        body = local[before:local.index('data_.fill(0);', before)]
        for forbidden in ('private_terms', 'protected_plan', 'original', 'data_.'):
            self.assertNotIn(forbidden, body)
        self.assertLess(post, local.index('RestoreOllamaEnglishValues(*protected_plan,output)'))
        self.assertLess(local.index('RestoreOllamaValues(*protected_plan,output)'), local.index('if(SafeResultPreview(task_,candidate,original,private_terms))result_=candidate;'))

        for forbidden in ('--location', '--location-trusted', '--connect-to',
                          '--resolve', '--config', '--proxy-user', '--user',
                          '--oauth2-bearer', '--url', '"/api/pull"', '"/api/create"'):
            self.assertNotIn(forbidden, local)
        # No exception for HTTP literals in any other callsite or path.
        return target

    def test_protected_dispatch_retains_both_strict_paths(self):
        mask = (GUI / "draft_diff.h").read_text(encoding="utf-8")
        self.assertIn('if(OllamaTaskEnglishSource(id))return MaskOllamaEnglishSource(source,private_terms);', mask)
        self.assertIn('if(OllamaTaskCjkLiteralTerms(id)&&!private_terms.empty()){', mask)
        self.assertIn('const auto terms=ParseOllamaCjkTerms(private_terms);if(!terms)return std::nullopt;', mask)
        self.assertIn('return MaskOllamaCjkTerms(source,*terms);', mask)
        self.assertIn('if(!private_terms.empty())return std::nullopt;', mask)
        self.assertIn('return MaskOllamaValues(source);', mask)
        self.assertIn('if(words<3||out.values.empty()||out.masked.size()>4096)return std::nullopt;', mask)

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
            local.replace('!SafeRuleSelection(task_,original,private_terms)', 'false'),
            local.replace('protected_plan=MaskOllamaTaskValues', 'protected_plan=UnmaskedValues'),
            local.replace('std::string_view(private_terms_.constData(),private_terms_.size()));', '{});'),
            local.replace('if(!protected_plan){data_.fill(0);return;}', ''),
            local.replace('if(!SafeSelection(text)||!ValidOllamaInputSize', 'if(false||!ValidOllamaInputSize'),
            local.replace('QJsonObject{{"role","user"},{"content",text}}', 'QJsonObject{{"role","user"},{"content",original}}'),
            local.replace('RestoreOllamaEnglishValues(*protected_plan,output):RestoreOllamaValues(*protected_plan,output)', 'output'),
            local.replace('if(SafeResultPreview(task_,candidate,original,private_terms))result_=candidate;', 'result_=candidate;'),
            local.replace('if(SafeResultPreview(task_,candidate,original,private_terms))result_=candidate;', 'if(SafePreview(task_,candidate))result_=candidate;'),
            local.replace('const auto prose=OllamaMarkerProse(*protected_plan,output);', 'const auto prose=output;'),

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
            if not p.name.endswith("test.cc") and p != GUI / "assistant_loopback_probe.cc")
        # Explicit, user-clicked copy of a valid preview is the sole clipboard
        # exception. No clipboard reads, background writes or stale output.
        copy_callback = (
            'connect(copy_, &QPushButton::clicked, this, [this] {\n'
            '      const QString result = target_->toPlainText();\n'
            '      if (!Matches() || !ValidResult(result)||!CheckPrivacy()) return;\n'
            '      QApplication::clipboard()->setText(result, QClipboard::Clipboard);'
        )
        # The test-only fixture is excluded by exact path, not a broad name
        # convention. It must have a separate target and never be included
        # in the production assistant library.
        build = (GUI / "BUILD.bazel").read_text(encoding="utf-8")
        self.assertEqual(build.count('"assistant_loopback_probe.cc"'), 1)
        self.assertIn('name = "assistant_loopback_probe",\n    srcs = ["assistant_loopback_probe.cc"],', build)
        self.assertIn('return SafeResultPreview(task_,text,original_,terms);', source)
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
