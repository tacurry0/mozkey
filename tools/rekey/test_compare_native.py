import unittest
from compare_native import key_changes, read_all


class ReadRealHarnessOutputTests(unittest.TestCase):
    good = ("#cohort\tnormal\tlevel_field=1\trows=1\tengine_init_ms=1.0\tmeasured_samples=8\n"
            "scenario\tpass\ttop_candidate\tfirst_ms\twarm_p50_ms\twarm_p95_ms\twarm_max_ms\n"
            "daily_01\tyes\t試験\t1.2\t0.8\t0.9\t1.1\n"
            "#aggregate\t0.8\t0.9\t1.1\n")

    def test_strict_parse(self):
        meta, data, agg = read_all(self.good)
        self.assertEqual(meta["cohort"], "normal")
        self.assertEqual(data["daily_01"]["top_candidate"], "試験")
        self.assertEqual(agg, [0.8, 0.9, 1.1])

    def test_missing_samples_or_invalid_time_are_not_passes(self):
        for bad in (self.good.replace("rows=1", "rows=2"), self.good.replace("0.9", "nan")):
            with self.assertRaises(ValueError):
                read_all(bad)

    def test_separates_candidate_presence_from_top_change(self):
        _, old, _ = read_all(self.good.replace("\tyes\t", "\tno\t"))
        _, new, _ = read_all(self.good)
        self.assertEqual(key_changes(old, new)["improved"], ["daily_01"])
        self.assertEqual(key_changes(old, new)["top_candidate_changed"], [])


if __name__ == "__main__":
    unittest.main()
