#!/usr/bin/env python3
"""Windows native SessionHandler gate. It does not exercise desktop TSF."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
from xml.etree import ElementTree


# Independently derived from the previously verified 25.0.oss dictionary:
# all 44 other data chunks identical; only generated POS matcher and version change.
DAILY_SIZE = 36_532_624
DAILY_SHA = '881ac5b09f3fb02d81efb485b8be9bcdf781a9e90f66ee6850b7392e773188a2'
GREETING = 'よろしくお願いします'
POSITIVES = {
    'greeting_si': GREETING, 'greeting_shi': GREETING,
    'konnichiwa_omission_si': 'こんにちは',
    'konnichiwa_omission_shi': 'こんにちは',
    'omitted_office_greeting': 'いつもお世話になっております',
    'dup_report': '報告しました',
    'request_missing_dakuten': '確認してください',
    # The exact daily dictionary picks 機能 for きのう in this sentence.
    # The repair must preserve that top native object and only fix the tail.
    'object_request_missing_dakuten': '機能の設定を確認してください',
    'subject_reconnect': '再接続ができました',
}
MIXED_POSITIVES = {
    'mixed_raw_thanks': 'ありがとうございます',
    'mixed_raw_request': '確認してください',
    'mixed_raw_report': '報告しました',
    'mixed_raw_negative': '確認しないでください',
}
DIGRAPH_POSITIVES = {
    'mixed_digraph_request': '確認してください',
    'mixed_digraph_negative': '確認しないでください',
    'mixed_digraph_output': '出力します',
    'mixed_two_onsets': '確認してください',
    'mixed_suffix_two_onsets': '設定内容を確認してください',
}
HONORIFIC_POSITIVES = {
    'mixed_honorific_request': 'ご確認ください',
    'mixed_honorific_question': 'ご連絡いただけますか',
    'mixed_native_honorific': 'お知らせください',
    'mixed_honorific_object': '資料をご確認ください',
}
PRODUCTIVE_POSITIVES = {
    'mixed_productive_search': '検索してください',
    'mixed_productive_object': '資料を配布してください',
    'mixed_productive_negative': '集計していませんでした',
}
TIMER_CASES = {
    'timer_stale_generation', 'timer_changed_focus', 'timer_no_focus',
    'timer_background_same_revision', 'timer_regained_same_revision',
    'timer_other_owner_same_revision', 'timer_scope_became_private',
}
ANCHORS = {
    'empty_without_echo': 'corrected', 'empty_with_echo': 'corrected',
    'exact_left_without_echo': 'corrected', 'exact_left_with_echo': 'corrected',
    'unchanged_right_space': 'corrected', 'deleted_left_with_echo': 'native',
    'shortened_left_with_echo': 'native',
    'long_anchor_truncated_with_echo': 'native',
    'replaced_left_with_echo': 'native', 'shortened_left_without_echo': 'native',
    'changed_right_space': 'native', 'removed_right_space': 'native',
}
BLOCKED_ENTER = (
    'quoted', 'suffix', 'partial_suffix', 'untrusted_context', 'missing_scope',
    'moved_focus', 'late_private', 'late_missing_scope', 'late_other_owner',
    'same_focus_doc_edit',
)
SCOPE_CASE = 'RekeyPreviewNeedsExplicitOrdinaryScope'


def verify_scope_xml(xml):
    nodes = ElementTree.fromstring(xml).findall('.//testcase')
    tests = [
        n for n in nodes if n.get('classname') == 'TipSurroundingTextUtilTest'
        and n.get('name') == SCOPE_CASE
    ]
    if (len(tests) != 1 or tests[0].get('status') != 'run'
            or tests[0].get('result') != 'completed' or any(
                n.find(tag) is not None for n in nodes
                for tag in ('failure', 'error', 'skipped')
            )):
        raise ValueError('Expected a successful, executed Windows InputScope regression')


def verify_dataset(path):
    if not path.is_file() or path.stat().st_size != DAILY_SIZE:
        raise ValueError(f'Expected exact daily data build output; no fallback (size={path.stat().st_size if path.is_file() else None}, expected={DAILY_SIZE})')
    with path.open('rb') as handle:
        digest = hashlib.file_digest(handle, 'sha256').hexdigest()
    if digest != DAILY_SHA:
        raise ValueError(f'Daily data SHA-256 differs from the pinned engine-30 dictionary: {digest}')
    return digest


def verify_trace(stdout, mode, delay, *, live, zenz):
    lines = stdout.splitlines()
    if not lines or lines[0] != f'rekey-session-v1\t{mode}':
        raise ValueError('Unexpected session replay or mode')
    rows, anchors, timers, raw_space = {}, {}, set(), {}
    for row in lines[1:]:
        fields = row.split('\t')
        if fields[0] == 'preview':
            if len(fields) != 10 or tuple(fields[1:3]) in rows:
                raise ValueError('Bad or duplicate session event')
            rows[tuple(fields[1:3])] = tuple(fields[3:5])
        elif fields[0] == 'raw-space':
            if len(fields) != 4 or fields[1] in raw_space:
                raise ValueError('Bad or duplicate physical Space witness')
            raw_space[fields[1]] = tuple(fields[2:])
        elif fields[0] == 'anchor-protected':
            if len(fields) != 3 or fields[1] in anchors:
                raise ValueError('Bad or duplicate anchor outcome')
            anchors[fields[1]] = fields[2]
        elif fields[0] == 'timer-protected':
            if len(fields) != 2 or fields[1] in timers:
                raise ValueError('Bad or duplicate timer control')
            timers.add(fields[1])
    if len(rows) < 144:
        raise ValueError('Replay did not exercise the full synthetic suite')
    if any(result for (_, step), (_, result) in rows.items()
           if step in ('after-typing', 'ready', 'test', 'explicit-space')):
        raise ValueError('Result was committed before a physical accepting action')

    def event(case, step):
        try:
            return rows[case, step]
        except KeyError as err:
            raise ValueError(f'Missing replay event: {case}/{step}') from err

    enabled = mode == 'max' and live and not zenz
    expected_space = {'mixed_space_request':'確認してください',
                      'mixed_space_suffix':'設定内容を確認してください',
                      'mixed_space_honorific':'ご確認ください',
                      'mixed_space_honorific_object':'資料をご確認ください',
                      'mixed_space_productive':'検索してください'}
    if set(raw_space) != set(expected_space):
        raise ValueError('Incomplete explicit physical Space witnesses')
    for case, expected in expected_space.items():
        state, committed = raw_space[case]
        if (state,committed)==('absent',''):
            continue
        if mode!='max' or zenz or (state,committed)!=('selected',expected):
            raise ValueError(f'Invalid explicit mixed Space selection: {case}')
    for case, expected in POSITIVES.items():
        preedit, _ = event(case, 'ready')
        _, result = event(case, 'enter')
        if not preedit or not result:
            raise ValueError(f'No typed text or explicit commit: {case}')
        if enabled:
            if preedit != expected or result != expected:
                raise ValueError(
                    f'Missing opted-in preview or manual acceptance: {case} '
                    f'({mode}, {delay} ms): expected {expected!r}; '
                    f'preedit={preedit!r}; Enter={result!r}'
                )
        elif preedit == expected or result == expected:
            raise ValueError(f'Preview was enabled outside eligible settings: {case}')
    mixed_accepted = []
    for case, expected in MIXED_POSITIVES.items():
        preedit, pending = event(case, 'ready')
        _, result = event(case, 'enter')
        if not preedit or pending or not result:
            raise ValueError(f'Incomplete mixed Roman trace: {case}')
        if preedit == expected:
            if not enabled or result != expected:
                raise ValueError(f'Incorrect mixed Roman scope/commit: {case}')
            mixed_accepted.append(case)
        elif result == expected and enabled:
            raise ValueError(f'Mixed Roman correction committed without matching preview: {case}')
    if enabled and not mixed_accepted:
        witnesses = {case: (event(case, 'ready'), event(case, 'enter')) for case in MIXED_POSITIVES}
        raise ValueError(f'No mixed Roman native improvement witnessed: {witnesses}')
    for case, expected in DIGRAPH_POSITIVES.items():
        preedit, pending = event(case, 'ready')
        _, result = event(case, 'enter')
        if not preedit or pending or not result:
            raise ValueError(f'Incomplete digraph Roman trace: {case}')
        if preedit == expected:
            if not enabled or result != expected:
                raise ValueError(f'Incorrect digraph Roman scope/commit: {case}')
        elif result == expected and enabled:
            raise ValueError(f'Digraph Roman correction committed without matching preview: {case}')
    # Actual dictionary / segmentation may decline the new cases. Report
    # the observed preedit and explicit Space/Enter, never require a guess.
    for case, expected in HONORIFIC_POSITIVES.items():
        preedit, pending = event(case, 'ready')
        _, result = event(case, 'enter')
        if not preedit or pending or not result:
            raise ValueError(f'Incomplete honorific Roman trace: {case}')
        if preedit == expected:
            if not enabled or result != expected:
                raise ValueError(f'Incorrect honorific Roman scope/commit: {case}')
        elif result == expected and enabled:
            raise ValueError(f'Honorific Roman correction committed without matching preview: {case}')
    identifier = event('mixed_honorific_identifier_guard', 'enter')[1]
    if not identifier or identifier == HONORIFIC_POSITIVES['mixed_honorific_request']:
        raise ValueError('Honorific Roman identifier was lost or truncated')
    for case, expected in PRODUCTIVE_POSITIVES.items():
        preedit, pending = event(case, 'ready')
        _, result = event(case, 'enter')
        if not preedit or pending or not result:
            raise ValueError(f'Incomplete productive Roman trace: {case}')
        if preedit == expected:
            if not enabled or result != expected:
                raise ValueError(f'Incorrect productive Roman scope/commit: {case}')
        elif result == expected and enabled:
            raise ValueError(f'Productive Roman correction committed without matching preview: {case}')
    identifier = event('mixed_productive_identifier_guard', 'enter')[1]
    if not identifier or identifier == PRODUCTIVE_POSITIVES['mixed_productive_search']:
        raise ValueError('Productive Roman identifier was lost or truncated')
    if event('mixed_digraph_identifier_guard', 'enter')[1] == DIGRAPH_POSITIVES['mixed_digraph_request']:
        raise ValueError('Digraph Roman identifier was truncated')
    if not event('mixed_suffix_identifier_guard', 'enter')[1] or event('mixed_suffix_identifier_guard', 'enter')[1] == DIGRAPH_POSITIVES['mixed_suffix_two_onsets']:
        raise ValueError('Mixed suffix identifier was lost or truncated')
    if event('mixed_raw_identifier_guard', 'enter')[1] == MIXED_POSITIVES['mixed_raw_request']:
        raise ValueError('Mixed Roman identifier was truncated')
    if not event('mixed_raw_exact_guard', 'enter')[1]:
        raise ValueError('Clean Roman input was lost')
    if enabled:
        if anchors != ANCHORS:
            raise ValueError('Incomplete or incorrect left/right anchor outcomes')
        if delay and timers != TIMER_CASES:
            raise ValueError('Incomplete stale, lost or changed-owner timer coverage')
        for case in BLOCKED_ENTER:
            _, result = event(case, 'action')
            if not result or result == GREETING:
                raise ValueError(f'Native fallback lost or corrected: {case}')
        if event('undo', 'action') != ('よおしくおねがいします', ''):
            raise ValueError('Undo did not restore the original reading')
        if event('test_enter', 'action') != ('', GREETING):
            raise ValueError('A physical Enter did not apply the verified preview')
        if (event('space_then_enter', 'explicit-space') != (GREETING, '')
                or event('space_then_enter', 'action') != ('', GREETING)):
            raise ValueError('Existing explicit Space selection changed')
        if event('meeting_heard', 'ready') != ('会議で聞きました', ''):
            raise ValueError('An intentional hearing expression was overcorrected')
    elif anchors:
        raise ValueError('Anchor outcomes appeared outside the opted-in route')
    return len(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--probe', required=True, type=Path)
    parser.add_argument('--dataset', required=True, type=Path)
    parser.add_argument('--scope-xml', required=True, type=Path)
    args = parser.parse_args()
    if os.name != 'nt':
        parser.error('Windows runner required; Linux is not Windows gate evidence')
    probe = args.probe.resolve(strict=True)
    if not probe.is_file() or probe.suffix.lower() != '.exe':
        parser.error('Expected the locally built Windows probe executable')
    data = args.dataset.resolve(strict=True)
    digest = verify_dataset(data)
    verify_scope_xml(args.scope_xml.read_bytes())
    configs = [(mode, delay, True, False)
               for mode in ('max', 'weak', 'standard', 'strong', 'off', 'spelling_off',
                            'private', 'incognito', 'code')
               for delay in (0, 228)] + [
                   ('max', 0, False, False), ('max', 0, True, True)]
    total = 0
    with tempfile.TemporaryDirectory(prefix='rekey-preview-ci-') as work:
        env = {**os.environ, 'TEMP': work, 'TMP': work}
        for mode, delay, live, zenz in configs:
            arguments = [
                str(probe), f'--probe_dataset={data}', '--probe_typing_preview',
                f'--probe_mode={mode}', f'--probe_preview_delay={delay}',
            ]
            if live:
                arguments.append('--probe_greeting_live')
            if zenz:
                arguments.append('--probe_preview_zenz')
            run = subprocess.run(arguments, cwd=work, env=env,
                                 capture_output=True, text=True,
                                 encoding='utf-8', errors='strict', timeout=45,
                                 check=False)
            if run.returncode or 'Dataset version: 30.0.oss' not in run.stderr.splitlines():
                raise ValueError(f'Native probe or dataset error: {mode}/{delay}')
            total += verify_trace(run.stdout, mode, delay, live=live, zenz=zenz)
    print(f'Windows native SessionHandler: {len(configs)} profiles, {total} events; '
          f'one executed InputScope unit test; dataset SHA-256 {digest}. '
          'No Windows desktop TSF/GUI or live Zenz inference was tested.')


if __name__ == '__main__':
    main()
