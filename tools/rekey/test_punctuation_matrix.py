import unittest
import check_punctuation_matrix as gate


def sample():
    rows = ["rekey-session-v1\tmax"]
    for name, mark in gate.MARKS.items():
        for scenario, (direct, auto, live) in gate.SCENARIOS.items():
            case = f"{scenario}_{name}"
            rows.append("\t".join(("punctuation-config", case, str(int(direct)), str(int(auto)), str(int(live)), "1")))
            def event(stage, value="", result="", lv=0, conv=0, repair=0, consumed=1):
                rows.append("\t".join(("punctuation", case, stage, value, result, "",str(lv),str(conv),str(repair),str(consumed))))
            event("before", gate.GREETING if scenario == "direct_after_preview" else "よんでいたたけますか")
            if direct:
                event("mark", result="よんでいたたけますか"+mark)
                event("after", consumed=0)
            else:
                value=("読んでいたたけますか" if auto or name=="question" else gate.CORRECTED)+mark
                event("mark", value, lv=int(live), conv=int(auto))
                event("ready", value, lv=int(live), conv=int(auto), repair=int(auto))
                event("action", value=value if scenario.endswith("escape") else "",result="" if scenario.endswith("escape") else value)
    return "\n".join(rows)


class PunctuationMatrixTest(unittest.TestCase):
    def test_both_paths_and_fallback_distinct(self):
        result=gate.verify_punctuation_trace(sample())
        self.assertEqual(result, dict(retained_corrected=2, retained_native=2,direct=4,auto=4,auto_repair_candidate=4))

    def test_unsafe_or_incomplete_rejected(self):
        good=sample()
        for bad in (
            good.replace("punctuation-config\tretained_enter_period\t0\t0\t1","punctuation-config\tretained_enter_period\t1\t0\t1"),
            good.replace("punctuation-config\tauto_enter_question\t0\t1\t0","punctuation-config\tauto_enter_question\t0\t1\t1"),
            good.replace("punctuation-config\tdirect_immediate_period\t1\t0\t1\t1","punctuation-config\tdirect_immediate_period\t1\t0\t1\t0"),
            good.replace("punctuation\tdirect_immediate_period\tmark\t\tよんでいたたけますか。","punctuation\tdirect_immediate_period\tmark\t\tよんでいたたけますか。。"),
            good.replace("punctuation\tdirect_after_preview_period\tbefore\tよろしくお願いします","punctuation\tdirect_after_preview_period\tbefore\tよおしくお願いします"),
            good.replace("punctuation\tdirect_immediate_period\tafter\t\t\t","punctuation\tdirect_immediate_period\tafter\t\t勝手確定\t"),
            good.replace("punctuation\tretained_enter_period\tmark\t読んでいただけますか。\t\t","punctuation\tretained_enter_period\tmark\t読んでいただけますか。\t早期確定\t"),
            good.replace("punctuation\tretained_enter_period\taction\t\t読んでいただけますか。","punctuation\tretained_enter_period\taction\t\t読んでいたたけますか。"),
            good.replace("punctuation\tretained_enter_question\taction\t\t読んでいたたけますか？","punctuation\tretained_enter_question\taction\t\t読んでいただけますか？"),
            good.replace("punctuation\tretained_escape_period\taction\t読んでいただけますか。\t\t","punctuation\tretained_escape_period\taction\t\t読んでいただけますか。\t"),
            good.replace("punctuation\tauto_enter_question\tmark\t読んでいたたけますか？\t\t\t0\t1","punctuation\tauto_enter_question\tmark\t読んでいたたけますか？\t\t\t1\t0"),
            "\n".join(x for x in good.splitlines() if not x.startswith("punctuation\tauto_escape_question\taction")),
            good+"\n"+good.splitlines()[1],
        ):
            with self.subTest(bad=bad!=good), self.assertRaises(ValueError):
                gate.verify_punctuation_trace(bad)


if __name__ == "__main__":
    unittest.main()
