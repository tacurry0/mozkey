"""Reject weakened Windows preview evidence without running a Windows host."""
import hashlib
from pathlib import Path
import tempfile
import unittest
from unittest import mock

import check_windows_typing_preview as gate

PASS_SCOPE = (
    '<testsuites><testsuite><testcase classname="TipSurroundingTextUtilTest" '
    'name="RekeyPreviewNeedsExplicitOrdinaryScope" status="run" '
    'result="completed"/></testsuite></testsuites>'
)


def sample(enabled):
    mode = 'max' if enabled else 'standard'
    rows = [f'rekey-session-v1\t{mode}']

    def event(case, stage, before='', result=''):
        rows.append('\t'.join(('preview', case, stage, before, result, '', '0',
                               '0', '0', '0')))

    for case, expected in gate.POSITIVES.items():
        value = expected if enabled else '通常候補'
        event(case, 'ready', before=value)
        event(case, 'enter', result=value)
    for i, (case, expected) in enumerate(gate.MIXED_POSITIVES.items()):
        # The mixed route requires at least one genuinely witnessed
        # eligible correction, not manufactured success for all examples.
        value = expected if enabled and i == 0 else '通常候補'
        event(case, 'ready', before=value)
        event(case, 'enter', result=value)
    for case in gate.DIGRAPH_POSITIVES:
        event(case, 'ready', before='通常候補')
        event(case, 'enter', result='通常候補')
    for case in gate.HONORIFIC_POSITIVES:
        event(case, 'ready', before='通常候補')
        event(case, 'enter', result='通常候補')
    event('mixed_honorific_identifier_guard', 'enter', result='ご確認くdさいIT')
    for case in gate.PRODUCTIVE_POSITIVES:
        event(case, 'ready', before='通常候補')
        event(case, 'enter', result='通常候補')
    event('mixed_productive_identifier_guard', 'enter', result='検索してくdさいIT')

    event('mixed_digraph_identifier_guard', 'enter', result='確認shてくださいIT')
    event('mixed_suffix_identifier_guard', 'enter', result='設定内容を確認shてくdさいIT')
    event('mixed_raw_identifier_guard', 'enter', result='確認してくdさいIT')
    event('mixed_raw_exact_guard', 'enter', result='確認してください')
    rows.extend(['raw-space\tmixed_space_request\tabsent\t','raw-space\tmixed_space_suffix\tabsent\t',
                 'raw-space\tmixed_space_honorific\tabsent\t','raw-space\tmixed_space_honorific_object\tabsent\t',
                 'raw-space\tmixed_space_productive\tabsent\t'])
    for i in range(144):
        event(f'other{i}', 'after-typing', before='仮')
    if enabled:
        for case in gate.BLOCKED_ENTER:
            event(case, 'action', result='通常候補')
        event('undo', 'action', before='よおしくおねがいします')
        event('test_enter', 'action', result=gate.GREETING)
        event('space_then_enter', 'explicit-space', before=gate.GREETING)
        event('space_then_enter', 'action', result=gate.GREETING)
        event('meeting_heard', 'ready', before='会議で聞きました')
        rows.extend(f'timer-protected\t{x}' for x in sorted(gate.TIMER_CASES))
        rows.extend(f'anchor-protected\t{x}\t{y}' for x, y in gate.ANCHORS.items())
    return '\n'.join(rows)


class WindowsPreviewGateTest(unittest.TestCase):
    def test_honorific_physical_trace_requires_scope_and_explicit_commit(self):
        base=sample(True)
        good=base.replace('preview\tmixed_honorific_request\tready\t通常候補',
                          'preview\tmixed_honorific_request\tready\tご確認ください').replace(
                          'preview\tmixed_honorific_request\tenter\t\t通常候補',
                          'preview\tmixed_honorific_request\tenter\t\tご確認ください')
        gate.verify_trace(good,'max',228,live=True,zenz=False)
        for bad in [
            good.replace('preview\tmixed_honorific_request\tenter\t\tご確認ください',
                         'preview\tmixed_honorific_request\tenter\t\t通常候補'),
            base.replace('preview\tmixed_honorific_identifier_guard\tenter\t\tご確認くdさいIT',
                         'preview\tmixed_honorific_identifier_guard\tenter\t\tご確認ください'),
            base.replace('raw-space\tmixed_space_honorific\tabsent\t\n','')
        ]:
            with self.assertRaises(ValueError):
                gate.verify_trace(bad,'max',228,live=True,zenz=False)
    def test_scope_must_be_present_executed_and_passed(self):
        gate.verify_scope_xml(PASS_SCOPE)
        for xml in (
            '<testsuites/>', PASS_SCOPE.replace('status="run"', 'status="notrun"'),
            PASS_SCOPE.replace('result="completed"', 'result="suppressed"'),
            PASS_SCOPE.replace('/></testsuite>', '><failure/></testcase></testsuite>'),
            PASS_SCOPE.replace('/></testsuite>', '><skipped/></testcase></testsuite>'),
        ):
            with self.subTest(xml=xml), self.assertRaises(ValueError):
                gate.verify_scope_xml(xml)

    def test_exact_data_pin_never_falls_back(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d, 'sample.data')
            with self.assertRaises(ValueError):
                gate.verify_dataset(path)
            path.write_bytes(b'bad')
            with self.assertRaises(ValueError):
                gate.verify_dataset(path)
            with mock.patch.object(gate, 'DAILY_SIZE', 3):
                with self.assertRaises(ValueError):
                    gate.verify_dataset(path)
                digest = hashlib.sha256(b'bad').hexdigest()
                with mock.patch.object(gate, 'DAILY_SHA', digest):
                    self.assertEqual(gate.verify_dataset(path), digest)

    def test_replay_rejects_missing_or_unsafe_events(self):
        good = sample(True)
        gate.verify_trace(good, 'max', 228, live=True, zenz=False)
        for damaged in (
            good.replace('timer-protected\ttimer_background_same_revision\n', ''),
            good.replace('anchor-protected\tdeleted_left_with_echo\tnative',
                         'anchor-protected\tdeleted_left_with_echo\tcorrected'),
            good.replace('preview\tother0\tafter-typing\t仮\t\t',
                         'preview\tother0\tafter-typing\t仮\t早期確定\t'),
            good.replace('preview\tlate_other_owner\taction\t\t通常候補',
                         f'preview\tlate_other_owner\taction\t\t{gate.GREETING}'),
            good.replace('preview\tother1\t', 'preview\tother0\t'),
            'rekey-session-v1\tmax',
        ):
            with self.subTest(damaged_marked=(damaged != good)), self.assertRaises(ValueError):
                gate.verify_trace(damaged, 'max', 228, live=True, zenz=False)

    def test_object_request_must_keep_native_object(self):
        good = sample(True)
        self.assertIn('機能の設定を確認してください', good)
        for wrong in ('昨日の設定を確認してください', '機能の設定を確認してくたさい'):
            with self.subTest(wrong=wrong), self.assertRaisesRegex(
                ValueError, 'object_request_missing_dakuten'
            ):
                gate.verify_trace(
                    good.replace('機能の設定を確認してください', wrong),
                    'max', 228, live=True, zenz=False
                )

    def test_mixed_route_requires_real_preview_and_exact_manual_commit(self):
        good=sample(True)
        first=next(iter(gate.MIXED_POSITIVES))
        expected=gate.MIXED_POSITIVES[first]
        gate.verify_trace(good, 'max', 228, live=True, zenz=False)
        for damaged in (
            good.replace(f'preview\t{first}\tready\t{expected}',
                         f'preview\t{first}\tready\t通常候補'),
            good.replace(f'preview\t{first}\tenter\t\t{expected}',
                         f'preview\t{first}\tenter\t\t通常候補'),
            '\n'.join(row for row in good.splitlines()
                       if not row.startswith(f'preview\t{first}\t')),
            good.replace(f'preview\t{first}\tready\t{expected}\t\t',
                         f'preview\t{first}\tready\t通常候補\t\t').replace(
                f'preview\t{first}\tenter\t\t{expected}',
                f'preview\t{first}\tenter\t\t通常候補'),
            good.replace('確認してくdさいIT','確認してください'),
            good.replace('preview\tmixed_raw_exact_guard\tenter\t\t確認してください',
                         'preview\tmixed_raw_exact_guard\tenter\t\t'),
        ):
            with self.subTest(damaged=damaged!=good), self.assertRaises(ValueError):
                gate.verify_trace(damaged, 'max', 228, live=True, zenz=False)
        disabled=sample(False).replace(
            f'preview\t{first}\tready\t通常候補',
            f'preview\t{first}\tready\t{expected}')
        with self.assertRaises(ValueError):
            gate.verify_trace(disabled, 'standard', 228, live=True, zenz=False)

    def test_digraph_scope_and_real_commit(self):
        case = 'mixed_digraph_request'
        expected = gate.DIGRAPH_POSITIVES[case]
        good = sample(True).replace(f'preview\t{case}\tready\t通常候補',
                                    f'preview\t{case}\tready\t{expected}').replace(
            f'preview\t{case}\tenter\t\t通常候補',
            f'preview\t{case}\tenter\t\t{expected}')
        gate.verify_trace(good, 'max', 228, live=True, zenz=False)
        for damaged in (
            good.replace(f'preview\t{case}\tenter\t\t{expected}',f'preview\t{case}\tenter\t\t通常候補'),
            good.replace('確認shてくださいIT',expected),
            good.replace('設定内容を確認shてくdさいIT',gate.DIGRAPH_POSITIVES['mixed_suffix_two_onsets']),
            '\n'.join(row for row in good.splitlines() if not row.startswith(f'preview\t{case}\t')),
        ):
            with self.assertRaises(ValueError):
                gate.verify_trace(damaged, 'max', 228, live=True, zenz=False)

    def test_explicit_raw_space_requires_eligible_manual_selection(self):
        good=sample(True).replace('raw-space\tmixed_space_request\tabsent\t',
                                  'raw-space\tmixed_space_request\tselected\t確認してください')
        gate.verify_trace(good,'max',228,live=True,zenz=False)
        for damaged in (
            good.replace('raw-space\tmixed_space_request\tselected\t確認してください',
                         'raw-space\tmixed_space_request\tselected\t確認してくたさい'),
            good.replace('raw-space\tmixed_space_suffix\tabsent\t\n',''),
            good.replace('raw-space\tmixed_space_request\tselected\t確認してください',
                         'raw-space\tmixed_space_request\tabsent\t確認してください'),
        ):
            with self.assertRaises(ValueError):
                gate.verify_trace(damaged,'max',228,live=True,zenz=False)
        disabled=sample(False).replace('raw-space\tmixed_space_request\tabsent\t',
                                       'raw-space\tmixed_space_request\tselected\t確認してください')
        with self.assertRaises(ValueError):
            gate.verify_trace(disabled,'standard',228,live=True,zenz=False)

    def test_standard_mode_cannot_enable_preview(self):
        good = sample(False)
        gate.verify_trace(good, 'standard', 228, live=True, zenz=False)
        bad = good.replace('greeting_si\tready\t通常候補', f'greeting_si\tready\t{gate.GREETING}')
        with self.assertRaises(ValueError):
            gate.verify_trace(bad, 'standard', 228, live=True, zenz=False)


if __name__ == '__main__':
    unittest.main()
