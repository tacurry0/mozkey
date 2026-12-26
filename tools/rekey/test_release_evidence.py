import copy
import pathlib
import tempfile
import unittest

from check_release_evidence import MSI_PREFIX, OTHER, WINDOWS, check, sha256_file


class ReleaseEvidenceTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = pathlib.Path(self.tmp.name).resolve()
        self.msi = self.root / "Rekey-test.msi"
        self.msi.write_bytes(MSI_PREFIX + b"not a real installer, tests only")
        self.source = "1" * 40
        self.baseline = "2" * 64
        evidence = self.root / "synthetic.log"
        evidence.write_text("fixture-only proof record\n", encoding="utf-8")
        artifact_hash = sha256_file(self.msi)
        self.manifest = {
            "schema_version": 1,
            "source_sha": self.source,
            "candidate": {
                "version": "1.0.0", "sha256": artifact_hash,
                "architecture": "x64", "signature": "explicitly_unsigned",
            },
            "baseline": {
                "product": "Rekey", "version": "0.1.0", "sha256": self.baseline,
                "provenance": "synthetic unit fixture",
            },
            "checks": [
                {
                    "id": name, "result": "pass", "source_sha": self.source,
                    "candidate_sha256": artifact_hash, "baseline_sha256": self.baseline,
                    "environment": "isolated_windows_11_x64", "windows_build": 22631,
                    "evidence": {"path": evidence.name, "sha256": sha256_file(evidence)},
                }
                for name in sorted(WINDOWS | OTHER)
            ],
        }

    def verify(self, manifest=None):
        return check(self.manifest if manifest is None else manifest, self.root, self.msi, self.source)

    def row(self, name):
        return next(row for row in self.manifest["checks"] if row["id"] == name)

    def test_complete_schema_fixture_is_accepted(self):
        self.assertEqual([], self.verify())

    def test_no_cloud_linux_substitution_for_upgrade(self):
        self.row("v01_upgrade_and_data")["environment"] = "linux"
        self.assertIn("v01_upgrade_and_data: needs isolated Windows 11 x64 runtime evidence", self.verify())

    def test_missing_and_failed_records_hold(self):
        self.manifest["checks"].remove(self.row("mozkey_coexistence_both_orders"))
        self.row("private_input")["result"] = "unexecuted"
        self.assertIn("mozkey_coexistence_both_orders: missing", self.verify())
        self.assertIn("private_input: not passed", self.verify())

    def test_wrong_source_or_baseline_holds(self):
        self.row("msi_identity")["source_sha"] = "3" * 40
        self.row("rollback_to_known_good")["baseline_sha256"] = "9" * 64
        self.assertIn("msi_identity: results do not identify this exact candidate", self.verify())
        self.assertIn("rollback_to_known_good: results do not identify the known v0.1 installer", self.verify())

    def test_msi_sha_and_signature_are_mandatory(self):
        self.msi.write_bytes(MSI_PREFIX + b"different artifact")
        with self.assertRaisesRegex(ValueError, "MSI SHA-256 differs"):
            self.verify()
        self.manifest["candidate"]["signature"] = "unknown"
        with self.assertRaisesRegex(ValueError, "signature"):
            self.verify()

    def test_evidence_is_bound_and_confined(self):
        evidence = self.row("native_regression")["evidence"]
        evidence["sha256"] = "5" * 64
        self.assertIn("native_regression: recorded artifact hash differs", self.verify())
        evidence["path"] = "../sensitive.txt"
        self.assertIn("native_regression: evidence must stay in the evidence directory", self.verify())

    def test_duplicate_cannot_fulfil_a_gate(self):
        self.manifest["checks"].append(copy.deepcopy(self.row("native_regression")))
        self.assertIn("native_regression: duplicate record", self.verify())


if __name__ == "__main__":
    unittest.main()
