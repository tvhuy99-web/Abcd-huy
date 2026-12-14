"""Contracts for Aftershock's unified tail mutations."""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
MOD = ROOT / "data/mods/aftershock_exoplanet"


def load(path):
    return json.loads((MOD / path).read_text("utf-8"))


class AftershockTailTests(unittest.TestCase):
    def test_tail_variants_and_prerequisites(self):
        rows = {row["id"]: row for row in load("mutations/theriiform/tails.json")}
        base = rows["AFS_TAIL_ABSTRACT"]
        self.assertFalse(base["valid"])
        variants = [row for row in rows.values() if row.get("copy-from") == base["id"]]
        self.assertEqual(len(variants), 5)
        for row in variants:
            self.assertTrue(row["valid"])
        for row in rows.values():
            for key in ("prereqs", "changes_to"):
                self.assertTrue(set(row.get(key, [])) <= rows.keys())

    def test_tail_techniques_use_mod_trait_and_bodypart(self):
        tails = {row["id"]: row for row in load("mutations/theriiform/tails.json")}
        techniques = {row["id"]: row for row in load("techniques/tail_techniques.json")}
        body = tails["afs_tail"]
        self.assertEqual(len(body["techniques"]), 4)
        for tid in body["techniques"]:
            technique = techniques[tid]
            self.assertEqual(technique["condition"], {"and": [{"u_has_trait": "AFS_TAIL_STING"}]})
            self.assertTrue(set(technique["attack_vectors"]) <= techniques.keys())
        vector = techniques["tail_long_tip"]
        self.assertEqual(vector["limbs"], ["afs_tail"])
        self.assertTrue(set(vector["contact_area"]) <= set(body["sub_parts"]))
