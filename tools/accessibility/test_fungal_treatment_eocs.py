"""Regression contracts for fungal infection treatment data."""

import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def load_eoc(path, eoc_id):
    data = json.loads((ROOT / path).read_text(encoding="utf-8"))
    return next(entry for entry in data if entry.get("id") == eoc_id)


class FungalTreatmentEocTests(unittest.TestCase):
    def test_periodic_treatment_requires_infection_and_no_false_message(self):
        eoc = load_eoc("data/json/effects_on_condition/effects_eocs.json", "EOC_FUNGUS_LESSEN")
        self.assertIn({"math": ["u_effect_intensity('fungus') > 0"]}, eoc["condition"]["and"])
        self.assertIn({"u_has_effect": "antifungal"}, eoc["condition"]["and"])
        self.assertNotIn("false_effect", eoc)

    def test_periodic_treatment_reduces_stage_two_to_one(self):
        eoc = load_eoc("data/json/effects_on_condition/effects_eocs.json", "EOC_FUNGUS_LESSEN")
        branch = eoc["effect"][0]
        self.assertEqual(branch["if"]["math"], ["u_effect_intensity('fungus') == 1"])
        self.assertEqual(branch["then"][0]["u_lose_effect"], "fungus")
        self.assertEqual(branch["else"]["if"]["math"], ["u_effect_intensity('fungus') == 2"])
        self.assertEqual(branch["else"]["then"][0],
                         {"u_add_effect": "fungus", "intensity": 1, "duration": "PERMANENT"})

    def test_initial_treatment_reduces_stage_two_without_curing_stage_three(self):
        eoc = load_eoc("data/json/effects_on_condition/medicine_eocs/antifungals_eocs.json",
                       "EOC_ANTIFUNGAL_CHANCE")
        branch = eoc["effect"][0]
        self.assertEqual(branch["if"]["math"], ["u_effect_intensity('fungus') >= 3"])
        self.assertEqual(branch["then"][1]["intensity"], 3)
        self.assertEqual(branch["else"]["if"]["math"], ["u_effect_intensity('fungus') == 1"])
        self.assertEqual(branch["else"]["then"][0]["u_lose_effect"], "fungus")
        self.assertEqual(branch["else"]["else"]["if"]["math"], ["u_effect_intensity('fungus') == 2"])
        self.assertEqual(branch["else"]["else"]["then"][0],
                         {"u_add_effect": "fungus", "intensity": 1, "duration": "PERMANENT"})
