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

    def test_bionic_wounds_and_repair_ids_remain_valid(self):
        wounds = {row["id"]: row for row in read_json("wounds/bionic_wounds.json")}
        fixes = {row["id"]: row for row in read_json("wounds/bionic_wounds_fix.json")}
        damage_types = {row["id"] for row in read_json("damage_types.json")}
        scores = {row["id"] for row in read_json("limb_scores.json")}
        covered = set()
        for wound in wounds.values():
            covered.update(wound.get("damage_types", []))
            self.assertTrue(set(wound.get("damage_types", [])) <= damage_types)
            self.assertTrue(set(wound.get("armor_penalty", {})) <= damage_types)
            for score in wound.get("limb_scores", []):
                self.assertIn(score["score"], scores)
            for progression in wound.get("wound_progression", []):
                self.assertIn(progression["id"], wounds)
            for timer in wound.get("progress_timer", []):
                self.assertEqual(len(timer["time"]), 2)
                if "to_wound" in timer:
                    self.assertIn(timer["to_wound"], wounds)
        self.assertTrue({"bash", "cut", "stab", "bullet", "pure", "acid",
                         "heat", "cold", "electric"} <= covered)
        for fix in fixes.values():
            self.assertTrue(set(fix["wounds_removed"]) <= wounds.keys())
            self.assertTrue(set(fix.get("wounds_added", [])) <= wounds.keys())
        # Keep old saved wound IDs and in-progress repair methods valid.
        legacy = ["damaged_plate_small", "damaged_plate_medium", "damaged_plate_bad",
                  "circuit", "circuit_bad", "actuator", "actuator_bad", "sensor",
                  "sensor_bad", "wire", "wire_bad", "hydraulics", "hydraulics_bad"]
        self.assertTrue({"bionic_wound_" + name for name in legacy} <= wounds.keys())
        for suffix in ("small", "small_epoxy", "medium"):
            normal = fixes["fix_bionic_wound_damaged_plate_" + suffix]
            partial = fixes["fix_partial_bionic_wound_damaged_plate_" + suffix]
            self.assertEqual(partial["wounds_removed"],
                             ["partial_" + name for name in normal["wounds_removed"]])
            for key in ("time", "requirements", "skills", "proficiencies", "mod_hp"):
                self.assertEqual(partial[key], normal[key])

    def test_critical_bionic_wounds_have_accessible_severity(self):
        wounds = {row["id"]: row for row in read_json("wounds/bionic_wounds.json")}
        broken = wounds["bionic_wound_broken_base_frame"]
        core = wounds["partial_bionic_wound_broken_cyberframe"]
        breach = wounds["partial_bionic_wound_core_breach"]
        for wound in (broken, core, breach):
            self.assertEqual(wound["severity"], "CRITICAL")
        self.assertEqual(core["wound_progression"][0]["id"], breach["id"])
        self.assertEqual(breach["weight"], 0)
        self.assertEqual(set(core["damage_types"]), {"cut", "bash", "stab", "bullet", "pure"})
        self.assertIn("BLEED", {value["type"] for value in breach["mod_values"]})
        source = (ROOT / "src/medical_ui.cpp").read_text(encoding="utf-8")
        status = source.split("static std::string reader_wound_status(", 1)[1].split(
            "a11y::semantic_snapshot accessible_medical_ui::reader_snapshot()", 1)[0]
        self.assertIn('_( "Critical wound" )', status)
        self.assertIn('_( "Major wound" )', status)
        self.assertIn('_( "Wound has a treatment option" )', status)
        self.assertIn("reader_wound_severity( *you, part )", source)
        self.assertIn("const std::string wound_status = reader_wound_status( *you, part );", source)
        self.assertIn("node.detail = remove_color_tags(", source)
        vi = (ROOT / "lang/po/accessibility/vi.po").read_text(encoding="utf-8")
        self.assertIn('msgid "Critical wound"', vi)
        self.assertIn('msgid "Major wound"', vi)

    def test_transient_bionic_wounds_have_valid_natural_healing_timers(self):
        wounds = {row["id"]: row for row in read_json("wounds/bionic_wounds.json")}
        for prefix, components in (("zapped", ("wire", "circuit", "actuator", "sensor", "hydraulics")),
                                   ("overheat", ("wire", "circuit", "actuator", "sensor", "hydraulics")),
                                   ("cold", ("hydraulics", "actuator"))):
            for component in components:
                wound = wounds["bionic_wound_" + prefix + "_" + component]
                timers = wound["progress_timer"]
                self.assertTrue(any({"MAIN_TIMER", "NATURAL_HEALING"} <= set(t.get("flags", []))
                                    and not t.get("to_wound") for t in timers))
                self.assertEqual(wound["wound_progression"][0]["id"], "bionic_wound_" + component)

    def test_environmental_and_physical_bionic_damage_paths(self):
        wounds = {row["id"]: row for row in read_json("wounds/bionic_wounds.json")}
        prefix = "bionic_wound_"
        parts = ("circuit", "actuator", "sensor", "wire", "hydraulics")
        plate = wounds[prefix + "damaged_plate_bad"]
        self.assertEqual(plate["damage_required"], [20, 25])
        self.assertEqual({p["id"]: p["chance"] for p in plate["wound_progression"]},
                         {prefix + "broken_" + part: 20 for part in parts})
        physical = {"cut", "stab", "bash", "bullet", "acid", "pure"}
        for part in parts:
            with self.subTest(part=part):
                environmental = {"electric", "heat", "pure"}
                if part == "hydraulics":
                    environmental.add("cold")
                for suffix, limits in (("", [10, 25]), ("_bad", [25, 9999])):
                    wound = wounds[prefix + part + suffix]
                    self.assertEqual(set(wound["damage_types"]), environmental)
                    self.assertEqual(wound["damage_required"], limits)
                broken = wounds[prefix + "broken_" + part]
                self.assertEqual(set(broken["damage_types"]), physical)
                self.assertEqual(broken["damage_required"], [25, 30])
                self.assertEqual(broken["severity"], "MAJOR")
                self.assertEqual(broken["wound_progression"],
                                 [{"id": prefix + "broken_base_frame", "chance": 100}])
        self.assertNotIn("acid", wounds[prefix + "broken_base_frame"]["damage_types"])
        self.assertNotIn("acid", wounds["partial_bionic_wound_broken_cyberframe"]["damage_types"])

    def test_damage_progression_selects_one_valid_replacement(self):
        source = (ROOT / "src/bodypart.cpp").read_text(encoding="utf-8")
        body = source.split("void bodypart::add_or_worsen_wound( const wound &wd", 1)[1].split(
            "void bodypart::add_wound(", 1)[0]
        self.assertIn("weighted_int_list<std::optional<wound_type_id>> choices;", body)
        self.assertIn("choices.add( std::nullopt,", body)
        self.assertNotIn("wound_type_id::NULL_ID()", body)
        self.assertIn("wdp.id->allowed_on_bodypart( id )", body)
        self.assertEqual(body.count("choices.pick()"), 1)
        self.assertEqual(body.count("remove_wound( *old_wound );"), 1)
        self.assertLess(body.index("choices.pick()"), body.index("get_wound( wd.type )"))
        self.assertLess(body.index("old_wound == nullptr"), body.index("new_wound += *old_wound"))
        self.assertIn("if( !matching_damage )", body)
        self.assertNotIn("x_in_y( wdp.chance", body)
