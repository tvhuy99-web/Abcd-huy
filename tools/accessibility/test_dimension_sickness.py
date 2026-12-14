"""Data contracts for dimension sickness and guarded arrival effects."""

import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
NETHER = "data/json/effects_on_condition/nether_eocs/"
MOM = "data/mods/MindOverMatter/"
STRONG = "EOC_DIMENSION_TELE_SICKNESS"
WEAK = STRONG + "_WEAK"


def load(path):
    return json.loads((ROOT / path).read_text(encoding="utf-8"))


def walk(value):
    if isinstance(value, dict):
        yield value
        for child in value.values():
            yield from walk(child)
    elif isinstance(value, list):
        for child in value:
            yield from walk(child)


class DimensionSicknessTest(unittest.TestCase):
    def test_core_and_mod_definitions(self):
        core = {row["id"]: row for row in load(NETHER + "teleport_effect_on_condition.json")}
        mod = {row["id"]: row for row in load(MOM + "effectoncondition/eoc_dimension_teleport_effects.json")}
        self.assertEqual(set(core), {STRONG, WEAK})
        self.assertEqual(set(mod), set(core))
        for catalog in (core, mod):
            strong = catalog[STRONG]
            weak = catalog[WEAK]
            self.assertIn({"u_add_effect": "teleglow", "duration": {"context_val": "tele_sickness_dur"}},
                          strong["false_effect"])
            self.assertIn({"u_add_effect": "nausea", "duration": 60}, weak["false_effect"])
            self.assertNotIn("teleglow", json.dumps(weak))
            self.assertIn("PORTAL_DEPENDENT", json.dumps(strong["condition"]))
            self.assertIn("anti_shape", json.dumps(weak["condition"]))
        self.assertNotIn("TELEPORTER", json.dumps(core[STRONG]["condition"]))
        self.assertIn("TELEPORTER", json.dumps(mod[STRONG]["condition"]))
        self.assertIn("TELEPORTER", json.dumps(mod[WEAK]["condition"]))
        for key in (STRONG, WEAK):
            self.assertEqual(core[key]["false_effect"], mod[key]["false_effect"])

    def test_gozu_sickness_and_cleanup_inside_existing_guards(self):
        exit_eoc = next(row for row in load(NETHER + "dimensions.json") if row["id"] == "EOC_GOZU_HELL_EXIT")
        self.assertIn({"current_dimension": "gozu_hell"}, exit_eoc["condition"]["and"])
        arrival = exit_eoc["effect"][1]
        self.assertEqual(arrival["if"], {"current_dimension": "default"})
        self.assertIn({"clear_dimension": "gozu_hell"}, arrival["then"])
        self.assertEqual(arrival["then"][-1], {"run_eocs": STRONG})
        entry = next(row for row in load("data/json/monster_special_attacks/spells.json")
                     if row.get("id") == "EOC_GOZU_DRAG_TO_HELL")
        arrival = entry["effect"][0]["then"][3]
        self.assertEqual(arrival["if"], {"current_dimension": "gozu_hell"})
        self.assertEqual(arrival["then"][0], {"run_eocs": STRONG})
        self.assertIn("next_weather", arrival["then"])

    def test_mod_travel_and_delayed_returns_are_guarded(self):
        rows = load(MOM + "monsters/monster_eoc_spells.json")
        pick = next(row for row in rows if row.get("id") == "EOC_MOM_OUBLIETTE_MONSTER_PICK_DIMENSION")
        cases = pick["effect"][1]["cases"]
        self.assertEqual(len(cases), 5)
        for case in cases:
            travel, arrival = case["effect"]
            self.assertEqual(arrival["if"], {"current_dimension": travel["u_travel_to_dimension"]})
            self.assertEqual(arrival["then"][0], {"run_eocs": STRONG})
            self.assertIn("time_in_future", arrival["then"][1])
        return_eoc = next(row for row in rows if row.get("id") == "EOC_PORTAL_OUBLIETTE_RETURN")
        self.assertEqual(return_eoc["effect"][1]["if"], {"current_dimension": "default"})

    def test_labyrinth_and_portal_return_guard_contracts(self):
        paths = ("labyrinth_effect_on_condition.json", "portal_storm_effect_on_condition.json",
                 "reverberations.json", "string_dimension.json")
        count = 0
        for path in paths:
            for node in walk(load(NETHER + path)):
                then = node.get("then")
                if not isinstance(then, list):
                    continue
                if not any(isinstance(entry, dict) and entry.get("run_eocs") == WEAK for entry in then):
                    continue
                condition = node.get("if", {})
                if isinstance(condition, dict) and (
                    "current_dimension" in condition
                    or "current_dimension" in condition.get("not", {})
                ):
                    count += 1
        self.assertGreaterEqual(count, 35)
        rows = load(NETHER + "portal_storm_effect_on_condition.json")
        ret = next(row for row in rows if row.get("id") == "EOC_PORTAL_STORM_DUNGEON_DIMENSION_RETURN")
        guard = next(node for node in ret["effect"] if isinstance(node, dict)
                     and node.get("if") == {"not": {"current_dimension": "portal_storm_dungeon_dimension"}})
        self.assertIn({"clear_dimension": "portal_storm_dungeon_dimension"}, guard["then"])
        self.assertIn({"run_eocs": WEAK}, guard["then"])


if __name__ == "__main__":
    unittest.main()
