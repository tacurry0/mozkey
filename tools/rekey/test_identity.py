"""Rekey source-identity regression checks. Not an installation test."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]

def source(path):
    return (ROOT / path).read_text(encoding="utf-8-sig")


class RekeyIdentityTest(unittest.TestCase):
    def test_msi_and_tsf_ids(self):
        wxs = source("src/win32/installer/installer_oss_64bit.wxs")
        self.assertIn('<Package Name="Rekey"', wxs)
        self.assertIn('Manufacturer="Rekey Project"', wxs)
        self.assertIn('Name="RekeyCacheService"', wxs)
        self.assertIn('Name="Rekey Prelauncher"', wxs)
        self.assertIn('OS_BUILD_NUMBER &gt;= 22000', wxs)
        self.assertIn('C4E6D9B2-7A13-4F85-9D20-8B6A3C7E14F5',
                      source("src/win32/installer/build_installer.py"))
        clsid = "A7B6E142-5F83-4A9D-B721-0F8E4C6D239A"
        self.assertIn(clsid, source("src/base/system_util.cc"))
        self.assertIn(clsid, source("src/win32/base/tsf_profile.cc"))
        self.assertIn("DA4C7E19-8B25-4F63-A9D0-5E217BC846F2",
                      source("src/win32/base/tsf_profile.cc"))

    def test_process_names_and_registry(self):
        constants = source("src/base/const.h")
        wxs = source("src/win32/installer/installer_oss_64bit.wxs")
        firewall = source("src/win32/custom_action/custom_action.cc")
        for component, build in (
            ("server", "src/server/BUILD.bazel"),
            ("renderer", "src/renderer/win32/BUILD.bazel"),
        ):
            exe = f"rekey_{component}.exe"
            with self.subTest(exe=exe):
                self.assertIn(f'"{exe}"', constants)
                self.assertIn(f'"Mozc": "{exe}"', source(build))
                self.assertEqual(wxs.count(f'Name="{exe}"'), 2)
                self.assertNotIn(f'Name="mozc_{component}.exe"', wxs)
                self.assertIn(f'"{exe}"', firewall)

    def test_offline_firewall_rules(self):
        firewall = source("src/win32/custom_action/custom_action.cc")
        self.assertEqual(firewall.count('L"Rekey Offline - Block '), 7)
        self.assertNotIn('L"Mozc Offline - Block ', firewall)
        self.assertIn('L"action=block"', firewall)
        self.assertIn('L"dir=out"', firewall)
        for path in ("tools/check_no_network_imports.py",
                     "tools/check_no_network_strings.py"):
            self.assertIn("^(?:mozc|rekey)", source(path))

    def test_config_dialog_targets_rekey(self):
        gui = source("src/gui/config_dialog/config_dialog.cc")
        self.assertIn("ImeUtil::GetTsfProfileSubKey()", gui)
        self.assertIn("TsfProfile::GetTextServiceGuid()", gui)
        self.assertIn("TsfProfile::GetProfileGuid()", gui)
        self.assertNotIn("10A67BC8-22FA-4A59-90DC-2546652C56BF", gui)
        self.assertIn(r"Software\\Rekey\\DefaultImeOverrideBackup", gui)
        self.assertIn('QObject::tr("Rekey")', source("src/gui/base/util.cc"))
        self.assertIn("MOZKEY_RELEASE_VERSION_MAJOR = 0", source("src/version.bzl"))

    def test_elevated_icon_writer_only_changes_own_index(self):
        tool = source("src/gui/tool/mozc_tool_libmain.cc")
        helper = source("src/win32/base/imm_util.cc")
        key = helper.split("ImeUtil::GetTsfProfileSubKey() {")[1].split("\n}")[0]
        self.assertIn("TsfProfile::GetTextServiceGuid()", key)
        self.assertIn("TsfProfile::GetProfileGuid()", key)
        self.assertIn(r"LanguageProfile\\0x00000411", key)
        for old in ("10A67BC8-22FA-4A59-90DC-2546652C56BF",
                    "186F700C-71CF-43FE-A00E-AACB1D9E6D3D"):
            self.assertNotIn(old, tool + helper)
        self.assertIn("ImeUtil::GetTsfProfileSubKey()", tool)
        self.assertIn("KEY_SET_VALUE | KEY_WOW64_64KEY", tool)
        self.assertIn('L"IconIndex"', tool)
        self.assertNotIn('L"IconFile"', tool)
        self.assertNotIn(r"\\Mozc\\mozc_tip32.dll", tool)

    def test_zenz_pipe(self):
        for path in ("src/zenz_scorer/main.cc", "src/protocol/config.proto"):
            self.assertIn(r"pipe\\rekey_zenz_scorer", source(path))
            self.assertNotIn(r"pipe\\mozc_zenz_scorer", source(path))
        self.assertIn("RekeyZenzScorerSingleInstance",
                      source("src/zenz_scorer/main.cc"))


if __name__ == "__main__":
    unittest.main()
