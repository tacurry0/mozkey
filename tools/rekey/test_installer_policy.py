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

    def test_trial_matrix_pins_the_last_shipped_rekey(self):
        # These are the original x64 artifacts, not a later build with the
        # same display version. Keep this guard independent of PyYAML in CI.
        pins = json.loads((TOOLS / 'installer_history.json').read_text())
        workflow = (ROOT / '.github/workflows/rekey-windows-draft.yml').read_text(encoding='utf8')
        lifecycle = workflow.split('\n  lifecycle:\n', 1)[1]
        matrix = lifecycle.split('include:\n', 1)[1].split('    steps:\n', 1)[0]
        rows = re.findall(r"^          - scenario: (\w+)(?:\n            run: '(\d+)'"
                          r"\n            artifact: '(\d+)')?$", matrix, re.M)
        self.assertCountEqual(rows, [
            ('Clean', '', ''),
            ('UpgradeFrom0515', '51349195792', '17678022451'),
            ('UpgradeFrom0917', '52349632754', '18079403863'),
            ('UpgradeFrom0923', '52385930962', '18093839864'),
        ])
        for suffix in ('0515','0917','0923'):
            trial_pin = pins['Previous' + suffix]
            self.assertIn(('UpgradeFrom' + suffix, str(trial_pin['run']), str(trial_pin['artifact'])), rows)
        previous = pins['Previous051']
        self.assertEqual(previous['version'], '102.5.1')
        self.assertEqual(previous['name'], 'Rekey')
        self.assertEqual(previous['upgrade'], pins['First']['upgrade'])
        self.assertEqual(len({p['product'] for p in pins.values()}), 83)
        self.assertEqual(previous['sha256'],
                         'ad443b79857875678498d7c5fb85a691663433a2a19411314bda193062f4a45c')
        self.assertIn("history/Rekey-DRAFT-VM-only-x64-" + previous['commit'][:12] + ".msi", lifecycle)
        previous052 = pins['Previous052']
        self.assertEqual(previous052['commit'], '315deb93accaced9670c119ad745325b3cac8562')
        self.assertEqual(previous052['version'], '102.5.2')
        self.assertEqual(previous052['name'], 'Rekey')
        self.assertEqual(previous052['upgrade'], pins['First']['upgrade'])
        self.assertEqual(previous052['product'], '{1ACAE728-3C16-4B20-83FB-899F0694C090}')
        self.assertEqual(previous052['bytes'], 114987008)
        self.assertEqual(previous052['archive_sha256'],
                         '06b2e90c187dffff602c8be93a13f35426ad3fd30fdc14c07d5a1ef99cc8d3cc')
        self.assertEqual(previous052['sha256'],
                         'b843aa6de4f4b98afdb976e3a90a0591614553a28d550fdd0d432846c19f16c5')
        self.assertIn("history/Rekey-DRAFT-VM-only-x64-" + previous052['commit'][:12] + ".msi", lifecycle)
        previous053 = pins['Previous053']
        self.assertEqual(previous053['commit'], 'e734fef1e500b7128ccc6a2b9ec1b224e2c453ea')
        self.assertEqual(previous053['version'], '102.5.3')
        self.assertEqual(previous053['name'], 'Rekey')
        self.assertEqual(previous053['upgrade'], pins['First']['upgrade'])
        self.assertEqual(previous053['product'], '{65DFA387-9257-4029-B692-F35AD68D6841}')
        self.assertEqual(previous053['bytes'], 115011584)
        self.assertEqual(previous053['archive_sha256'],
                         'fca4724fbca674b3e2edbdfe04e9c28521d94712408037b6b0ea1938e5318c64')
        self.assertEqual(previous053['sha256'],
                         'a3d75eb8ea16bcb4057af7422f8155e12c23f85b3521f023f1b29cb2f2c94b7e')
        self.assertIn("history/Rekey-DRAFT-VM-only-x64-" + previous053['commit'][:12] + ".msi", lifecycle)
        previous054 = pins['Previous054']
        self.assertEqual(previous054['commit'], 'e05ee5af6d798dca93c74217b12b7ca1225754de')
        self.assertEqual(previous054['version'], '102.5.4')
        self.assertEqual(previous054['name'], 'Rekey')
        self.assertEqual(previous054['upgrade'], pins['First']['upgrade'])
        self.assertEqual(previous054['product'], '{2DEF48C9-F3C9-44DA-8E7A-272E30AADC31}')
        self.assertEqual(previous054['bytes'], 114974720)
        self.assertEqual(previous054['archive_sha256'],
                         '04192093ad1c544fb8d6ddde3e11a1014c76da2bc4416a1389cb0f01c927efc3')
        self.assertEqual(previous054['sha256'],
                         '9b475d5b90ab6b865c8a61c426fd69a0efd07c901708b75247855a5890cc31ba')
        self.assertIn("history/Rekey-DRAFT-VM-only-x64-" + previous054['commit'][:12] + ".msi", lifecycle)
        previous055 = pins['Previous055']
        self.assertEqual(previous055['commit'], '0c1d3739f15845f2c6ef95abe6b21e762116ca86')
        self.assertEqual(previous055['version'], '102.5.5')
        self.assertEqual(previous055['name'], 'Rekey')
        self.assertEqual(previous055['upgrade'], pins['First']['upgrade'])
        self.assertEqual(previous055['product'], '{B4624775-651C-4957-BE48-AE32C14FC7CC}')
        self.assertEqual(previous055['bytes'], 114991104)
        self.assertEqual(previous055['archive_bytes'], 115015433)
        self.assertEqual(previous055['archive_sha256'],
                         '84e4fc136baa966a0e080dee9fcf28f9dae626f1bfa939bffb2fff3e0cf7611e')
        self.assertEqual(previous055['sha256'],
                         '5ffcfdad2cd74da9e32baf4777c90050a8df40ffe7fe953904bbdc4dc2a87473')
        self.assertIn("history/Rekey-DRAFT-VM-only-x64-" + previous055['commit'][:12] + ".msi", lifecycle)
        previous057 = pins['Previous057']
        self.assertEqual(previous057['commit'], '1aa6f455d2f81a203a6bf62bddf0fc2431dabf0a')
        self.assertEqual(previous057['version'], '102.5.7')
        self.assertEqual(previous057['name'], 'Rekey')
        self.assertEqual(previous057['upgrade'], pins['First']['upgrade'])
        self.assertEqual(previous057['product'], '{C11C3EC5-9B6C-4FA8-A76C-E191A51AB021}')
        self.assertEqual(previous057['bytes'], 115007488)
        self.assertEqual(previous057['archive_bytes'], 115034197)
        self.assertEqual(previous057['archive_sha256'],
                         '5cffe1e5bcd8232981985cf031282a73e613921bc3fce262d42f36bf636ad34d')
        self.assertEqual(previous057['sha256'],
                         'bc280a40e7df3cf720cfa35ec679e917399c1d5ad30fb61e71c6e515dfbe6d6d')
        self.assertIn("history/Rekey-DRAFT-VM-only-x64-" + previous057['commit'][:12] + ".msi", lifecycle)
        previous058 = pins['Previous058']
        self.assertEqual(previous058['repository'], 'tacurry0/mozkey')
        self.assertEqual(previous058['commit'], 'bde6b2c517e1121f0e3a3a3e0c5ad46d64c154a7')
        self.assertEqual(previous058['archive_sha256'], 'a86d4549fd58474eaf93c968a852817d6b84703a7d9f084f3019b3ac976b78ab')
        self.assertEqual(previous058['archive_bytes'], 115034621)
        self.assertEqual(previous058['sha256'], 'de6a9deec1fd4e7d16e686e873d2ac317956a8133e11cb7d50242f0b00f96ba6')
        self.assertEqual(previous058['bytes'], 115007488)
        self.assertEqual(previous058['name'], 'Rekey')
        self.assertEqual(previous058['version'], '102.5.8')
        self.assertEqual(previous058['product'], '{55655E69-6D8B-4892-9E2B-840C963F2470}')
        self.assertEqual(previous058['upgrade'], '{C4E6D9B2-7A13-4F85-9D20-8B6A3C7E14F5}')
        self.assertIn("history/Rekey-DRAFT-VM-only-x64-" + previous058['commit'][:12] + ".msi", lifecycle)
        previous059 = pins['Previous059']
        self.assertEqual(previous059['repository'], 'tacurry0/mozkey')
        self.assertEqual(previous059['commit'], '9f33b23dda6a3b17d412beb9c84287948cf7b3cc')
        self.assertEqual(previous059['run'], 50560179020)
        self.assertEqual(previous059['artifact'], 17342676312)
        self.assertEqual(previous059['archive_sha256'], '77a215ef2220f91ca3a0050b90373ae422f8458eed08ace0b4cf901f8c250e48')
        self.assertEqual(previous059['archive_bytes'], 115030525)
        self.assertEqual(previous059['sha256'], '195c62b6ca0a94faff49fff09ea072307e22e3aad42921773ef8b1a302e894a6')
        self.assertEqual(previous059['bytes'], 115003392)
        self.assertEqual(previous059['name'], 'Rekey')
        self.assertEqual(previous059['version'], '102.5.9')
        self.assertEqual(previous059['product'], '{2962F97A-8962-48EC-9039-B5911C9A4A2F}')
        self.assertEqual(previous059['upgrade'], '{C4E6D9B2-7A13-4F85-9D20-8B6A3C7E14F5}')
        self.assertIn("history/Rekey-DRAFT-VM-only-x64-" + previous059['commit'][:12] + ".msi", lifecycle)
        previous0510 = pins['Previous0510']
        self.assertEqual(previous0510['repository'], 'tacurry0/mozkey')
        self.assertEqual(previous0510['commit'], '6e0d094588306fc7ba50f3f209f2150c5a7e1dec')
        self.assertEqual(previous0510['run'], 50712773762)
        self.assertEqual(previous0510['artifact'], 17404345909)
        self.assertEqual(previous0510['archive_sha256'], '880ecce6910af55cdf2eab509edd87bee49234c44e288593d1e91eef6fa4b51a')
        self.assertEqual(previous0510['archive_bytes'], 115038717)
        self.assertEqual(previous0510['sha256'], '5ff1e915bb92a6f4c1cc8f0bba8677390532fd8cfc46211e18851b8a1e5381ce')
        self.assertEqual(previous0510['bytes'], 115011584)
        self.assertEqual(previous0510['name'], 'Rekey')
        self.assertEqual(previous0510['version'], '102.5.10')
        self.assertEqual(previous0510['product'], '{D72AE53B-C1C1-4C73-9F9F-679E7C07F280}')
        self.assertEqual(previous0510['upgrade'], '{C4E6D9B2-7A13-4F85-9D20-8B6A3C7E14F5}')
        self.assertIn("history/Rekey-DRAFT-VM-only-x64-" + previous0510['commit'][:12] + ".msi", lifecycle)
        self.assertIn("history/Mozc64.msi", lifecycle)
        self.assertEqual(lifecycle.count("digest-mismatch: error"), 2)
        self.assertNotIn("continue-on-error: true", lifecycle)
        self.assertIn("REKEY_HISTORY_RUN: ${{ matrix.run }}", lifecycle)
        self.assertIn("REKEY_HISTORY_ARTIFACT: ${{ matrix.artifact }}", lifecycle)
        script = (TOOLS / 'Test-RekeyLifecycle.ps1').read_text(encoding='utf8')
        self.assertIn('Assert-MsiHash $msi[$kind] $digests[$kind]', script)
        self.assertIn('Assert-HistoricalIdentity $metadata[$kind] $pins.$kind', script)
        self.assertIn("if ($Scenario -cin @('UpgradeFrom052','UpgradeFrom053','UpgradeFrom054','UpgradeFrom055','UpgradeFrom057','UpgradeFrom058','UpgradeFrom059','UpgradeFrom0510','UpgradeFrom0511','UpgradeFrom0512','UpgradeFrom0513','UpgradeFrom0514','UpgradeFrom0515','UpgradeFrom0516','UpgradeFrom0517','UpgradeFrom0518','UpgradeFrom0519','UpgradeFrom0520','UpgradeFrom0521','UpgradeFrom0522','UpgradeFrom0523','UpgradeFrom0524','UpgradeFrom0525','UpgradeFrom0526','UpgradeFrom0531','UpgradeFrom0539','UpgradeFrom0544','UpgradeFrom0550','UpgradeFrom0556','UpgradeFrom0560','UpgradeFrom0565','UpgradeFrom0569','UpgradeFrom0583','UpgradeFrom0591','UpgradeFrom0601','UpgradeFrom0608','UpgradeFrom0612','UpgradeFrom0619','UpgradeFrom0627','UpgradeFrom0640','UpgradeFrom0650','UpgradeFrom0660','UpgradeFrom0678','UpgradeFrom0683','UpgradeFrom0687','UpgradeFrom0691','UpgradeFrom0696','UpgradeFrom0702','UpgradeFrom0706','UpgradeFrom0712','UpgradeFrom0723','UpgradeFrom0734','UpgradeFrom0741','UpgradeFrom0746','UpgradeFrom0752','UpgradeFrom0757','UpgradeFrom0764','UpgradeFrom0769','UpgradeFrom0773','UpgradeFrom0777','UpgradeFrom0784','UpgradeFrom0790','UpgradeFrom0796','UpgradeFrom0800','UpgradeFrom0805','UpgradeFrom0813','UpgradeFrom0820','UpgradeFrom0824','UpgradeFrom0828','UpgradeFrom0840','UpgradeFrom0850','UpgradeFrom0857','UpgradeFrom0876','UpgradeFrom0883','UpgradeFrom0891','UpgradeFrom0899','UpgradeFrom0901','UpgradeFrom0910','UpgradeFrom0917','UpgradeFrom0923')) { $fixtureArgs += '--rekey-spelling-off' }", script)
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
        spelling_off = fixtures.profile(True, spelling_off=True)
        self.assertEqual(set(first), {'config1.db', 'user_dictionary.db'})
        for name in first:
            self.assertNotEqual(first[name], peer[name])
        self.assertIn('確認用定型文'.encode(), first['config1.db'])
        self.assertNotIn('確認用定型文'.encode(), peer['config1.db'])
        self.assertIn(fixtures.field(11002, 4), first['config1.db'])
        self.assertNotIn(fixtures.field(11002, 4), peer['config1.db'])
        self.assertEqual(spelling_off['config1.db'], first['config1.db'] + fixtures.field(88, 0))
        self.assertEqual(spelling_off['user_dictionary.db'], first['user_dictionary.db'])
        self.assertNotIn(fixtures.field(88, 0), peer['config1.db'])
        with self.assertRaises(ValueError):
            fixtures.profile(False, spelling_off=True)
        self.assertIn(b'Mozkey', peer['user_dictionary.db'])
        self.assertIn(b'Rekey', first['user_dictionary.db'])
        source = (ROOT / 'src/protocol/config.proto').read_text(encoding='utf8')
        for key, number in [('session_keymap', 41), ('use_live_conversion', 69),
                            ('use_spelling_correction', 88),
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
