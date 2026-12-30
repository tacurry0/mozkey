"""Source-level contract for the direct Windows IME input-tools route.

No installed Windows typing or UI is claimed. Keep the existing singleton,
ordinary settings Apply/CAS, and live privacy probe; no app-text argument.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]

def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")

def body(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i + len(start))]

def direct_route_is_safe(config):
    method = body(config, "bool ConfigDialog::OpenInputToolsFromMenu()",
                  "bool ConfigDialog::GetConfig(")
    before, after = method.split("OpenRekeyTools(rekeyPhrasesEdit);")
    return all(s in before for s in (
        "incognitoModeCheckBox->isChecked()", "!server_config_snapshot_",
        "!GetConfig(&live)", "live.incognito_mode()", "return false;")) and (
        "return true;" in after and
        all(s not in method for s in ("SetConfig(", "Update();", "clipboard(",
                                      "GetSelection", "GetSurroundingText",
                                      "SetPlainText", "setPlainText")))

class InputToolsLaunchTest(unittest.TestCase):
    def test_fixed_menu_command_and_localized_resources(self):
        callback=read("src/win32/tip/tip_lang_bar_callback.h")
        bar=read("src/win32/tip/tip_lang_bar.cc")
        service=read("src/win32/tip/tip_text_service.cc")
        rc=read("src/win32/tip/tip_resource.rc")
        h=read("src/win32/tip/tip_resource.h")
        self.assertIn("kRekeyInputTools = 24",callback)
        self.assertEqual(bar.count("TipLangBarCallback::kRekeyInputTools,"),2)
        self.assertIn('case TipLangBarCallback::kRekeyInputTools:\n      return "rekey_input_tools";',service)
        self.assertIn("case TipLangBarCallback::kRekeyInputTools:\n      case TipLangBarCallback::kAbout:\n        return SpawnTool(GetMozcToolCommand(menu_id));", service)
        self.assertIn('#define IDS_REKEY_INPUT_TOOLS 135',h)
        self.assertEqual(rc.count("IDS_REKEY_INPUT_TOOLS"),2)
        self.assertIn('"入力ツール"',rc)
        self.assertIn('"Input Tools"',rc)

    def test_shared_singleton_and_no_new_config_writer(self):
        tool=read("src/gui/tool/mozc_tool_libmain.cc")
        entry=read("src/gui/config_dialog/config_dialog_libmain.cc")
        config=read("src/gui/config_dialog/config_dialog.cc")
        self.assertIn('} else if (absl::GetFlag(FLAGS_mode) == "rekey_input_tools") {\n    return RunRekeyInputTools(argc,argv);',tool)
        impl=body(entry,"static int RunConfigDialogImpl(", "\nint RunConfigDialog(")
        self.assertNotIn("namespace {\nstatic int RunConfigDialogImpl", entry)
        for x in ("config_dialog.", "SingletonWindowHelper window_helper(name)",
                  "window_helper.FindPreviousWindow()", "window_helper.ActivatePreviousWindow()",
                  "if (open_tools)", "QTimer::singleShot(0, &mozc_config",
                  "if (!mozc_config.OpenInputToolsFromMenu()) mozc_config.reject()"):
            self.assertIn(x,impl)
        self.assertIn("return RunConfigDialogImpl(argc, argv, false);",entry)
        self.assertIn("return RunConfigDialogImpl(argc, argv, true);",entry)
        self.assertIn("client_->CompareAndSetConfig(*server_config_snapshot_, config,",config)
        self.assertTrue(direct_route_is_safe(config))

    def test_mutations_of_privacy_or_automatic_apply_fail(self):
        config=read("src/gui/config_dialog/config_dialog.cc")
        start=config.index("bool ConfigDialog::OpenInputToolsFromMenu()")
        end=config.index("bool ConfigDialog::GetConfig(",start+1)
        method=config[start:end]
        for mutation in (
            method.replace("!GetConfig(&live)", "false"),
            method.replace("live.incognito_mode()", "false"),
            method.replace("!server_config_snapshot_", "false"),
            method.replace("OpenRekeyTools(rekeyPhrasesEdit);",
                           "OpenRekeyTools(rekeyPhrasesEdit); Update();"),
            method.replace("incognitoModeCheckBox->isChecked()", "false")):
            with self.subTest(mutation=mutation):
                self.assertFalse(direct_route_is_safe(config[:start]+mutation+config[end:]))

if __name__ == "__main__":
    unittest.main()
