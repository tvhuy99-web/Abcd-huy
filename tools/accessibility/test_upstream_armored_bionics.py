"""Validate armored bionic data links and legacy-save migration contracts."""
import json
import re
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data/json"


def read_json(name):
    return json.loads((DATA / name).read_text(encoding="utf-8"))


class ArmoredBionicsTest(unittest.TestCase):
    def test_heavy_parts_and_subparts_are_linked(self):
        parts = {row["id"]: row for row in read_json("mutations/limbs_bionic.json")}
        subparts = {row["id"]: row for row in read_json("mutations/limbs_bionic_sublimbs.json")}
        heavy = [row for key, row in parts.items() if "_heavy" in key]
        self.assertEqual(len(heavy), 12)
        self.assertEqual(sum("_heavy" in key for key in subparts), 54)
        for part in heavy:
            with self.subTest(part=part["id"]):
                old = parts[part["id"].replace("_heavy", "")]
                self.assertEqual(part["base_hp"], old["base_hp"])
                self.assertEqual(part["flags"], old["flags"])
                self.assertEqual(part["name"], old["name"])
                self.assertEqual(part["armor"]["bash"], 30)
                self.assertEqual(part["armor"]["bullet"], 25)
                self.assertEqual(old["armor"]["bash"], 5)
                self.assertIn(part["main_part"], parts)
                self.assertIn(part["opposite_part"], parts)
                for sub in part["sub_parts"]:
                    self.assertEqual(subparts[sub]["parent"], part["id"])

    def test_only_installed_armored_implants_can_migrate_saved_parts(self):
        source = (ROOT / "src/savegame_json.cpp").read_text(encoding="utf-8")
        begin = source.index("void Character::migrate_legacy_armored_bionics()")
        end = source.index("void Character::load(", begin)
        migration = source[begin:end]
        expected = []
        for implant in read_json("bionics.json"):
            for ench in implant.get("enchantments", []):
                if isinstance(ench, str):
                    # Named enchantments are references, not inline bodypart changes.
                    continue
                for change in ench.get("modified_bodyparts", []):
                    target = change.get("gain", "")
                    if "_heavy" in target:
                        expected.append((implant["id"], target.replace("_heavy", ""), target))
        actual = re.findall(r'\{\s*"([^"]+)",\s*"([^"]+)",\s*"([^"]+)"\s*\}', migration)
        self.assertEqual(len(expected), 12)
        self.assertEqual(len({target for _, _, target in expected}), 12)
        self.assertCountEqual(actual, expected)
        self.assertIn("has_bionic( bionic_id( migration.implant ) )", migration)
        self.assertIn("body.count( replacement ) != 0", migration)
        self.assertIn("body.extract( legacy )", migration)
        self.assertIn("saved.mapped().migrate_id( replacement )", migration)
        self.assertIn("saved_effect.mapped().set_bp( replacement )", migration)
        self.assertIn("std::replace( dot.bps.begin()", migration)
        load = source[end:]
        self.assertLess(load.index('data.read( "my_bionics"'),
                        load.index("migrate_legacy_armored_bionics();"))
        self.assertLess(load.index("migrate_legacy_armored_bionics();"),
                        load.index("recalculate_enchantment_cache();"))

    def test_medical_reader_uses_dynamic_bodypart_ids(self):
        source = (ROOT / "src/medical_ui.cpp").read_text(encoding="utf-8")
        self.assertIn("get_all_body_parts( get_body_part_flags::sorted )", source)
        self.assertIn('node.id = "medical:limb:" + part.id().str();', source)
        self.assertIn('intent.node == "medical:limb:" + part.id().str()', source)
