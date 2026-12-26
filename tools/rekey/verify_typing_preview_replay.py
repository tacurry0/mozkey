#!/usr/bin/env python3
"""Compare exact shipping/native key traces, not GUI or app-level timings."""
import argparse
import collections
import json
import math
import pathlib
import statistics

p = argparse.ArgumentParser()
p.add_argument("evidence", type=pathlib.Path)
p.add_argument("--check", action="store_true")
ns = p.parse_args()

def parse(path):
    out = {}
    for line in path.read_text().splitlines():
        if not line.startswith("preview\t"):
            continue
        _, name, stage, preedit, result, key, cursor, live, cb, wall = line.split("\t")
        assert (name,stage) not in out, (path,name,stage)
        out[(name,stage)] = (preedit,result,key,int(cursor),int(live),int(cb),int(wall))
    assert len(out) >= 140,(path,len(out))
    return out

positives = {
    "greeting_si":"よろしくお願いします",
    "greeting_shi":"よろしくお願いします",
    "konnichiwa_omission_si":"こんにちは",
    "konnichiwa_omission_shi":"こんにちは",
    "omitted_office_greeting":"いつもお世話になっております",
    "omitted_polite_i":"ご対応ありがとうございます",
    "heldout_good_morning":"おはようございます",
    "heldout_apology":"申し訳ございません",
    "dup_report":"報告しました",
    "object_analysis":"原因を分析しました",
    "object_export":"資料を出力しました",
    "object_contact":"担当者に依頼しました",
    "duplicate_verified_action":"作業を確認しました",
    "subject_confirm":"確認ができました",
    "subject_participation":"参加ができました",
    "subject_measure":"測定ができました",
    "subject_reconnect":"再接続ができました",
}
context_cases = {
    "moved_focus", "late_private", "escape", "backspace", "cursor", "next_key",
    "ime_off", "submit_command", "space_then_enter", "undo", "test_enter",
}
stats = {}
fail = []
for basepath in sorted(ns.evidence.glob("baseline-*.tsv")):
    name = basepath.name.removeprefix("baseline-").removesuffix(".tsv")
    candpath = ns.evidence/f"candidate-{name}.tsv"
    if not candpath.is_file():
        continue
    a = parse(basepath)
    b = parse(candpath)
    assert a.keys() <= b.keys(),name
    n = len(a)
    diffs = {(case,stage):[a[(case,stage)][0:3], b[(case,stage)][0:3]]
             for case,stage in a if a[(case,stage)][:-1] != b[(case,stage)][:-1]}
    allowed = name in ("max-0","max-228")
    useful = {case for case,value in positives.items()
              if (case,"ready") in a and b[(case,"ready")][0] == value
              and a[(case,"ready")][0] != value}
    if allowed:
        for case in useful:
            if b[(case,"ready")][1] or b[(case,"enter")][1] != positives[case]:
                fail.append([name,case,"bad commit or spontaneous result"])
        required = {"greeting_si","greeting_shi","konnichiwa_omission_si",
                    "konnichiwa_omission_shi","omitted_office_greeting",
                    "subject_reconnect"}
        for case in required - useful:
            fail.append([name,case,"required native improvement not observed"])
    for case,stage in diffs:
        if not allowed or (case not in positives and case not in context_cases):
            fail.append([name,case,stage,"unexpected change"])
        if stage in ("ready","after-typing") and b[(case,stage)][1]:
            fail.append([name,case,stage,"automatic commit"])
    for case in ("moved_focus","late_private","escape","backspace","cursor",
                 "next_key","ime_off","submit_command"):
        if a[(case,"action")][1] != b[(case,"action")][1]:
            fail.append([name,case,"new result on a protected/non-Enter action"])
    if allowed:
        if b[("test_enter","test")][1] or b[("test_enter","action")][1] != positives["greeting_si"]:
            fail.append([name,"test_enter","probe consumed/committed incorrectly"])
        if b[("undo","action")][0] != "よおしくおねがいします":
            fail.append([name,"undo","original input not restored"])
        if b[("same_focus_doc_edit","action")][1] != a[("moved_focus","action")][1]:
            fail.append([name,"same_focus_doc_edit","changed document received the preview"])
        if b[("tsf_preedit_in_left_context","action")][1] != positives["greeting_si"]:
            fail.append([name,"tsf_preedit_in_left_context","untouched Windows composition not accepted"])
        if name == "max-228":
            log = candpath.read_text()
            for case in ("timer_stale_generation", "timer_changed_focus",
                         "timer_no_focus", "timer_background_same_revision",
                         "timer_regained_same_revision", "timer_other_owner_same_revision",
                         "timer_scope_became_private"):
                if f"timer-protected\t{case}" not in log:
                    fail.append([name,case,"timer negative was not actually executed"])
    if allowed:
        expected_anchors = {
            "empty_without_echo": "corrected",
            "empty_with_echo": "corrected",
            "exact_left_without_echo": "corrected",
            "exact_left_with_echo": "corrected",
            "unchanged_right_space": "corrected",
            "deleted_left_with_echo": "native",
            "shortened_left_with_echo": "native",
            "long_anchor_truncated_with_echo": "native",
            "replaced_left_with_echo": "native",
            "shortened_left_without_echo": "native",
            "changed_right_space": "native",
            "removed_right_space": "native",
        }
        anchor_rows = [line.split("\t")[1:] for line in
                       candpath.read_text().splitlines()
                       if line.startswith("anchor-protected\t")]
        if len(anchor_rows) != len(expected_anchors) or dict(anchor_rows) != expected_anchors:
            fail.append([name, "anchor controls were not all exercised and verified"])
        for case in ("missing_scope", "late_missing_scope", "late_other_owner"):
            value = b.get((case, "action"))
            if value is None or value[1] == positives["greeting_si"]:
                fail.append([name,case,"corrected without verified native scope/owner"])
        for case in ("heard_actual_meeting_negation","heard_actual_counter",
                     "heard_actual_object_in_meeting"):
            preedit, result, *_ = b[(case,"ready")]
            if "で聞き" not in preedit or result:
                fail.append([name,case,"intentional hearing expression did not stay native"])
    def timings(rows):
        seq = sorted(v[-1] / 1e6 for k,v in rows.items()
                     if k[1] == "ready" and k[0] not in context_cases)
        return dict(n=len(seq), p50_ms=statistics.median(seq),
                    p95_ms=seq[math.ceil(.95*len(seq))-1], max_ms=seq[-1])
    stats[name] = dict(events=n, improvements=sorted(useful),
                       changes={f"{k[0]}/{k[1]}":v for k,v in diffs.items()},
                       timings={"baseline":timings(a),"candidate":timings(b)})
print(json.dumps(dict(results=stats,failures=fail),ensure_ascii=False,indent=2))
if ns.check and (len(stats) != 20 or fail):
    raise SystemExit(1)
