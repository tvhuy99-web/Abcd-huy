"""Check emergency wound proficiency integration and accessible translations."""

import json
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data/json"
BASIC = "prof_emergency_wound_care"
EXPERT = BASIC + "_expert"


def load(path):
    return json.loads((DATA / path).read_text("utf-8"))


class EmergencyWoundCare(unittest.TestCase):
    def test_proficiencies_and_practice(self):
        profs = {obj["id"]: obj for obj in load("proficiencies/health_care.json")}
        self.assertEqual(profs[BASIC]["time_to_learn"], "2 h")
        self.assertEqual(profs[EXPERT]["required_proficiencies"], [BASIC])
        self.assertEqual(profs[EXPERT]["time_to_learn"], "14 h")
        recipes = {obj["id"]: obj for obj in load("recipes/practice/health.json")}
        basic = recipes["prac_wound_care_beg"]
        expert = recipes["prac_wound_care_int"]
        self.assertEqual(basic["proficiencies"][0]["proficiency"], BASIC)
        self.assertIn({"proficiency": BASIC, "required": True}, expert["proficiencies"])
        self.assertIn(EXPERT, [entry["proficiency"] for entry in expert["proficiencies"]])
        self.assertEqual(basic["tools"], expert["tools"])
        self.assertEqual(len(basic["tools"][0]), 7)
        self.assertIn("prac_health_care_beg", recipes)
        self.assertIn("prac_health_care_int", recipes)

    def test_bleeding_treatments_use_emergency_training(self):
        fixes = load("wounds/generic_wounds_fix.json")
        bleeding = [obj for obj in fixes if obj.get("abstract", obj.get("id", "")).startswith("bleed_wound_")]
        self.assertEqual(len(bleeding), 25)
        for fix in bleeding:
            self.assertEqual(fix["proficiencies"], [
                {"proficiency": BASIC, "time_save": 0.5},
                {"proficiency": EXPERT, "time_save": 0.3},
            ])
        ordinary = next(obj for obj in fixes if obj.get("abstract") == "clean_wound_small")
        self.assertEqual(ordinary["proficiencies"][0]["proficiency"], "prof_wound_care")

    def test_starting_professions_and_hobby(self):
        professions = {obj["id"]: obj for obj in load("professions.json") if "id" in obj}
        for profession in ("emt", "paramedic", "mili_medic", "emt_firefighter"):
            self.assertIn(BASIC, professions[profession]["proficiencies"])
            self.assertIn(EXPERT, professions[profession]["proficiencies"])
        firstaid = next(obj for obj in load("hobbies.json") if obj.get("id") == "redcross")
        self.assertIn(BASIC, firstaid["proficiencies"])
        self.assertIn("prof_wound_care", firstaid["proficiencies"])

    def test_reader_uses_localized_proficiency_names(self):
        reader = (ROOT / "src/medical_ui.cpp").read_text("utf-8")
        self.assertIn('_( "Missing optional proficiency: %s" ), prof.prof->name()', reader)
        catalog = (ROOT / "lang/po/accessibility/vi.po").read_text("utf-8")
        profs = {obj["id"]: obj for obj in load("proficiencies/health_care.json")}
        recipes = {obj["id"]: obj for obj in load("recipes/practice/health.json")}
        for obj in (profs[BASIC], profs[EXPERT], recipes["prac_wound_care_beg"], recipes["prac_wound_care_int"]):
            name = obj["name"]
            if isinstance(name, dict):
                name = name["str"]
            for value in (name, obj["description"]):
                self.assertEqual(catalog.count("msgid " + json.dumps(value, ensure_ascii=False) + "\n"), 1)


if __name__ == "__main__":
    unittest.main()
