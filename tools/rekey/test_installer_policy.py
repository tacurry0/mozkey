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

    def test_upgrade_matrix_preserves_both_rekey_baselines(self):
        # These are the original x64 artifacts, not a later build with the
        # same display version. Keep this guard independent of PyYAML in CI.
        pins = json.loads((TOOLS / 'installer_history.json').read_text())
        workflow = (ROOT / '.github/workflows/rekey-windows-draft.yml').read_text(encoding='utf8')
        lifecycle = workflow.split('\n  lifecycle:\n', 1)[1]
        matrix = lifecycle.split('include:\n', 1)[1].split('    steps:\n', 1)[0]
        rows = re.findall(r"^          - scenario: (\w+)(?:\n            run: '(\d+)'"
                          r"\n            artifact: '(\d+)')?$", matrix, re.M)
        self.assertCountEqual(rows, [
            ('Clean', '', ''), ('Upgrade', '46383430527', '15365051323'),
            ('UpgradeFrom051', '49473172299', '16852034523'),
            ('RemoveRekey', '46375074180', '15360092509'),
            ('RemoveMozkey', '46375074180', '15360092509'),
        ])
        for scenario, run, artifact in rows:
            if scenario == 'Clean':
                continue
            key = {'Upgrade': 'First', 'UpgradeFrom051': 'Previous051'}.get(scenario, 'Peer')
            self.assertEqual((int(run), int(artifact)), (pins[key]['run'], pins[key]['artifact']))
        previous = pins['Previous051']
        self.assertEqual(previous['version'], '102.5.1')
        self.assertEqual(previous['name'], 'Rekey')
        self.assertEqual(previous['upgrade'], pins['First']['upgrade'])
        self.assertEqual(len({p['product'] for p in pins.values()}), 3)
        self.assertEqual(previous['sha256'],
                         'ad443b79857875678498d7c5fb85a691663433a2a19411314bda193062f4a45c')
        self.assertIn("history/Rekey-DRAFT-VM-only-x64-" + previous['commit'][:12] + ".msi", lifecycle)
        self.assertIn("history/Mozc64.msi", lifecycle)
        self.assertEqual(lifecycle.count("digest-mismatch: error"), 2)
        self.assertNotIn("continue-on-error: true", lifecycle)
        self.assertIn("REKEY_HISTORY_RUN: ${{ matrix.run }}", lifecycle)
        self.assertIn("REKEY_HISTORY_ARTIFACT: ${{ matrix.artifact }}", lifecycle)
        script = (TOOLS / 'Test-RekeyLifecycle.ps1').read_text(encoding='utf8')
        self.assertIn('Assert-MsiHash $msi[$kind] $digests[$kind]', script)
        self.assertIn('Assert-HistoricalIdentity $metadata[$kind] $pins.$kind', script)
        self.assertIn("$code -ne 1603", script)
        self.assertIn("-SimpleMatch 'NewerVersionError'", script)
        self.assertIn("Assert-UpgradeLineage", (TOOLS / 'Verify-RekeyDraft.ps1').read_text())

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
        self.assertIn(fixtures.field(11002, 4), first['config1.db'])
        self.assertNotIn(fixtures.field(11002, 4), peer['config1.db'])
        self.assertIn(b'Mozkey', peer['user_dictionary.db'])
        self.assertIn(b'Rekey', first['user_dictionary.db'])
        source = (ROOT / 'src/protocol/config.proto').read_text(encoding='utf8')
        for key, number in [('session_keymap', 41), ('use_live_conversion', 69),
                            ('candidate_window_color_theme', 136),
                            ('use_zenz_live_correction', 1003),
                            ('zenz_live_correction_delay_msec', 1004),
                            ('rekey_phrases', 11001), ('rekey_correction_level', 11002)]:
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
