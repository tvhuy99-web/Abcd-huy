"""Regression contracts for Scarlet exposure wounds and Vietnamese medical output."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def objects(value):
    if isinstance(value, dict):
        yield value
        for child in value.values():
            yield from objects(child)
    elif isinstance(value, list):
        for child in value:
            yield from objects(child)


class ScarletWoundsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.wounds = {w["id"]: w for w in json.loads(read("data/json/wounds/scarlet_sea_wounds.json"))}
        cls.eocs = {e["id"]: e for e in json.loads(read("data/json/effects_on_condition/effects_eocs.json"))}
        cls.effects = {e["id"]: e for e in json.loads(read("data/json/effects.json"))}

    def test_healing_paths_are_complete_and_acyclic(self):
        self.assertEqual(len(self.wounds), 10)
        for wound_id in self.wounds:
            seen = set()
            current = wound_id
            while current is not None:
                self.assertNotIn(current, seen)
                seen.add(current)
                timers = self.wounds[current]["progress_timer"]
                self.assertEqual(len(timers), 1)
                self.assertIn("MAIN_TIMER", timers[0]["flags"])
                self.assertIn("NATURAL_HEALING", timers[0]["flags"])
                current = timers[0].get("to_wound")

    def test_exposure_checks_are_per_character_and_resume_old_saves(self):
        resume = self.eocs["EOC_SCARLET_POISON_RESUME_EXISTING"]
        self.assertEqual(resume["recurrence"], "1 minutes")
        self.assertFalse(resume.get("global", False))
        for prefix, effect, guard in (
            ("EOC_SCARLET_POISON", "effect_scarlet_atmopshere", "u_checking_scarlet_poison"),
            ("EOC_SCARLET_STORM_POISON", "scarlet_storm_lungs", "u_checking_scarlet_storm_poison"),
        ):
            init = self.eocs[prefix + "_INIT"]
            check = self.eocs[prefix + "_CHECK"]
            self.assertEqual(init["required_event"], "character_gains_effect")
            self.assertIn({"math": [guard + " != 1"]}, init["condition"]["and"])
            self.assertEqual(check["effect"][0], {"math": [guard + " = 1"]})
            self.assertEqual(check["false_effect"], {"math": [guard + " = 0"]})
            self.assertEqual(check["effect"][-1], {"run_eocs": prefix + "_CHECK", "time_in_future": "1 seconds"})
            self.assertFalse(check.get("global", False))
            self.assertTrue(any(e.get("then", {}).get("run_eocs") == prefix + "_CHECK"
                                and {"math": [guard + " != 1"]} in e["if"]["and"]
                                and {"math": ["u_effect_intensity('" + effect + "') >= 1"]} in e["if"]["and"]
                                for e in resume["effect"]))
        self.assertIn("void effect_on_conditions::load_existing_character(", read("src/effect_on_condition.cpp"))
        self.assertIn('json.member( "queued_effect_on_conditions" );', read("src/savegame_json.cpp"))

    def test_wound_and_eoc_references_exist(self):
        for eoc_id, eoc in self.eocs.items():
            if not eoc_id.startswith("EOC_SCARLET_"):
                continue
            for obj in objects(eoc):
                if "wound_id" in obj:
                    self.assertIn(obj["wound_id"], self.wounds)
                for wound_id in obj.get("u_has_any_wound", []):
                    self.assertIn(wound_id, self.wounds)
                if "run_eocs" in obj:
                    self.assertIn(obj["run_eocs"], self.eocs)

    def test_critical_lung_and_legacy_effect_ids(self):
        for effect in ("effect_scarlet_atmopshere", "scarlet_storm_lungs", "effect_scarlet_water"):
            for field in ("base_mods", "scaling_mods"):
                self.assertFalse(any(k.startswith("hurt_") for k in self.effects[effect].get(field, {})))
        critical = self.wounds["scarlet_atmo_4a"]
        self.assertEqual(critical["severity"], "CRITICAL")
        self.assertEqual({v["vitamin_id"] for v in critical["mod_values"]}, {"blood", "redcells"})

    def test_localized_names_descriptions_and_alerts(self):
        po = read("lang/po/accessibility/vi.po")
        for wound in self.wounds.values():
            name = json.dumps(wound["name"]["str_sp"], ensure_ascii=False)
            self.assertIn("msgid " + name + "\nmsgid_plural " + name + "\nmsgstr[0]", po)
            self.assertIn("msgid " + json.dumps(wound["description"], ensure_ascii=False) + "\nmsgstr ", po)
        for stage in range(1, 5):
            eoc = self.eocs["EOC_SCARLET_POISON_APPLY_WOUND_" + str(stage)]
            messages = [x["u_message"] for x in objects(eoc) if "u_message" in x]
            self.assertEqual(len(messages), 1)
            self.assertIn("msgid " + json.dumps(messages[0], ensure_ascii=False) + "\nmsgstr ", po)
        medical = read("src/medical_ui.cpp")
        self.assertIn("wd.type->get_name()", medical)
        self.assertIn("wd.type->get_description()", medical)
        self.assertIn("reader_wound_severity(", medical)
        self.assertIn("medical_ui::get_limb_wounds( *you, part )", medical)
        self.assertIn("a11y::announce_game_message(", read("src/messages.cpp"))


if __name__ == "__main__":
    unittest.main()
