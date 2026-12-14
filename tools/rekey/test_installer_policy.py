"""No credentials, Windows VM, external dependencies or user profile needed."""
import json
from pathlib import Path
import re
import unittest

import installer_fixtures as fixtures

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / 'tools' / 'rekey'


class InstallerPolicyTest(unittest.TestCase):
    def test_fixture_provenance(self):
        history = json.loads((TOOLS / 'installer_history.json').read_text())
        for item in history.values():
            self.assertEqual(item['repository'], 'tacurry0/mozkey')
            self.assertRegex(item['commit'], '^[a-f0-9]{40}$')
            for digest in ('archive_sha256', 'sha256'):
                self.assertRegex(item[digest], '^[a-f0-9]{64}$')
            self.assertGreater(item['bytes'], 0)
            self.assertNotEqual(item['upgrade'], item['product'])
        for key in ('commit', 'artifact', 'product', 'upgrade', 'sha256'):
            self.assertNotEqual(history['First'][key], history['Peer'][key])
        self.assertEqual(history['First']['version'], '101.1.0')
        self.assertEqual(history['First']['name'], 'Rekey')
        self.assertEqual(history['Peer']['name'], 'Mozkey')
        builder = (ROOT / 'src/win32/installer/build_installer.py').read_text(encoding='utf8')
        self.assertIn(history['First']['upgrade'].strip('{}'), builder)
        self.assertNotIn(history['Peer']['upgrade'].strip('{}'), builder)

    def test_wire_boundaries(self):
        self.assertEqual(fixtures.varint(0), b'\x00')
        self.assertEqual(fixtures.varint(127), b'\x7f')
        self.assertEqual(fixtures.varint(128), b'\x80\x01')
        self.assertEqual(fixtures.field(1, '文'), b'\x0a\x03\xe6\x96\x87')
        with self.assertRaises(ValueError):
            fixtures.varint(-1)

    def test_profile_isolation_and_config_contract(self):
        first, peer = fixtures.profile(True), fixtures.profile(False)
        self.assertEqual(set(first), {'config1.db', 'user_dictionary.db'})
        for name in first:
            self.assertNotEqual(first[name], peer[name])
        self.assertIn('確認用定型文'.encode(), first['config1.db'])
        self.assertNotIn('確認用定型文'.encode(), peer['config1.db'])
        self.assertIn(b'Mozkey', peer['user_dictionary.db'])
        self.assertIn(b'Rekey', first['user_dictionary.db'])
        source = (ROOT / 'src/protocol/config.proto').read_text(encoding='utf8')
        for key, number in [('session_keymap', 41), ('use_live_conversion', 69),
                            ('candidate_window_color_theme', 136),
                            ('use_zenz_live_correction', 1003),
                            ('zenz_live_correction_delay_msec', 1004),
                            ('rekey_phrases', 11001)]:
            self.assertRegex(source, rf'\b{key}\s*=\s*{number}\b')

    def test_profile_and_registrations_match_runtime(self):
        runtime = (ROOT / 'src/base/system_util.cc').read_text(encoding='utf8')
        self.assertIn('FOLDERID_LocalAppDataLow', runtime)
        smoke = (TOOLS / 'Test-RekeyLifecycle.ps1').read_text(encoding='utf8')
        self.assertIn('A520A1A4-1780-4FF6-BD18-167343C5AF16', smoke)
        self.assertIn('CreateNew', smoke)
        tsf = (ROOT / 'src/win32/base/tsf_profile.cc').read_text(encoding='utf8')
        guids = re.findall(r'// (\{[0-9A-F-]{36}\})', tsf.split('#else')[1])
        self.assertEqual(len(guids), 2)
        for guid in guids:
            self.assertIn(guid, smoke)
        self.assertNotIn('Remove-Item', smoke)
        self.assertLess(smoke.index('Assert-DisposableDraftHost'), smoke.index('Start-Process'))


if __name__ == '__main__':
    unittest.main()
