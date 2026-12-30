"""Portable catalog/visibility contracts; native behavior is covered separately."""

import collections
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2] / "src"


def src(relative):
    return (ROOT / relative).read_text(encoding="utf-8")


class LexiconTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        raw = src("rewriter/rekey_lexicon.cc")
        cls.entries = re.findall(
            r'^\s*\{(\d+), (k\w+), "([^"]+)", "([^"]+)"\},$', raw, re.M
        )
        cls.pairs = {(key, value) for _, _, key, value in cls.entries}

    def test_catalog_bounds(self):
        self.assertGreaterEqual(len(self.entries), 225)
        ids = [int(row[0]) for row in self.entries]
        self.assertEqual(len(set(ids)), len(ids))
        self.assertTrue(all(1 <= n <= 9999 for n in ids))
        self.assertEqual(len(self.pairs), len(ids))
        keys = [entry[2] for entry in self.entries]
        self.assertEqual(keys, sorted(keys))
        self.assertLessEqual(max(collections.Counter(keys).values()), 4)
        for key in keys:
            self.assertLessEqual(len(key.encode()), 96)
            self.assertRegex(key, r"^[ぁ-ゖー]+$")

    def test_requested_spellings(self):
        for term in (
            "Active Directory", "Microsoft 365", "Google Workspace",
            "FortiGate", "Windows Server", "Hyper-V", "VMware", "WSUS",
            "Intune", "LAPS", "PowerShell", "GitHub", "ChatGPT", "SNMP",
            "VLAN", "IPsec", "DNS", "DHCP", "NAS", "Synology", "Hyper Backup",
            "AppLocker", "Microsoft Store", "SKYSEA Client View", "HENNGE One", "Nutanix AHV",
            "File Station", "Snapshot Replication", "Synology Drive", "Active Backup for Business",
            "FortiClient", "FortiManager", "FortiAnalyzer", "Robocopy", "Btrfs", "LDAP", "RADIUS",
        ):
            self.assertIn(term, {v for _, v in self.pairs})
        self.assertEqual({d for _, d, _, _ in self.entries}, {
            "kIT", "kBusiness", "kChat", "kNames", "kWeb", "kSports", "kGeneral"
        })

    def test_scope_and_privacy_defaults(self):
        config = src("protocol/config.proto")
        self.assertIn("learn_rekey_lexicon = 11022 [default = false]", config)
        client = src("client/client.cc")
        self.assertNotIn("query_of_death.log", client)
        self.assertNotIn("DumpHistorySnapshot", client)
        self.assertNotIn("GetForegroundWindow(", client)
        handler = src("session/session_handler.cc")
        self.assertIn("request->clear_rekey_app_scope()", handler)
        self.assertIn("request->clear_rekey_app_style()", handler)
        self.assertIn("RequestWithAppStyle(", handler)
        self.assertIn("REKEY_LEXICON_HISTORY", handler)

    def test_profile_and_dictionary_wiring(self):
        self.assertIn("RekeyLexiconRewriter", src("rewriter/rewriter.cc"))
        self.assertIn("rekey_lexicon_rewriter_test", src("rewriter/BUILD.bazel"))
        gui = src("gui/config_dialog/rekey_lexicon_settings.cc")
        self.assertIn("client.RekeyLexiconHistory(&snapshot, &bytes)", gui)
        self.assertIn("setDirectWriteFallback(false)", gui)
        self.assertNotIn("GetUserProfileDirectory", gui)


if __name__ == "__main__":
    unittest.main()
