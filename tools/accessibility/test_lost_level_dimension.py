"""Lost Level dimension migration and save-safety EOC contracts."""

import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GLASS = "data/json/effects_on_condition/nether_eocs/nether_glass_effect_on_condition.json"
SPIDER = "data/json/monster_special_attacks/void_spider_mechanics.json"


def load(path):
    return json.loads((ROOT / path).read_text(encoding="utf-8"))


def by_id(path, eoc_id):
    return next(entry for entry in load(path) if entry.get("id") == eoc_id)


class LostLevelDimensionTests(unittest.TestCase):
    def test_entry_and_spider_only_adjust_z_in_abyss(self):
        entry = by_id(GLASS, "EOC_nether_glass_event_om")["effect"][0]
        spider = by_id(SPIDER, "EOC_DISSOLVE_VOID_SPIDER_LAIR")["effect"]
        for effects in (entry["then"], spider[1:]):
            self.assertEqual(effects[0]["u_travel_to_dimension"], "abyss")
            self.assertEqual(effects[1]["if"], {"current_dimension": "abyss"})
            self.assertEqual(effects[1]["then"][0]["z_adjust"], -10)

    def test_abyss_encounters_and_exit_mission_are_dimension_and_target_guarded(self):
        entry = by_id(GLASS, "EOC_nether_glass_event_om")["effect"][0]
        encounter, reveal = entry["else"][0]["run_eocs"]
        for eoc in (encounter, reveal):
            self.assertIn({"current_dimension": "abyss"}, eoc["condition"]["and"])
        target = reveal["effect"][1]
        self.assertEqual(target["if"]["overmap_at_point"], "nether_glass_exit")
        self.assertEqual(target["if"]["point"], {"global_val": "glass_breach"})
        self.assertEqual(target["then"][1]["assign_mission"], "MISSION_REACH_GLASS_EXIT")
        mission = by_id(GLASS, "MISSION_REACH_GLASS_EXIT")
        self.assertEqual(mission["start"]["assign_mission_target"]["var"], {"global_val": "glass_breach"})

    def test_return_cleanup_requires_actual_default_dimension_and_matching_elevators(self):
        eoc = by_id(GLASS, "EOC_EXIT_nether_glass_into_lab")
        self.assertEqual(eoc["condition"], {"current_dimension": "abyss"})
        guard = eoc["effect"][1]
        self.assertEqual(guard["if"], {"current_dimension": "default"})
        bottom = guard["then"][1]
        self.assertEqual(bottom["if"]["overmap_at_point"], "microlab_portal_elevator_nether_glass")
        arrived = bottom["then"][1]
        self.assertEqual(arrived["if"]["u_at_om_location"], "microlab_portal_elevator_nether_glass")
        self.assertEqual(arrived["then"][0]["z_adjust"], 6)
        above = arrived["then"][1]
        self.assertEqual(above["if"]["overmap_at_point"], "microlab_portal_elevator_physics_glass")
        self.assertEqual(above["then"][0]["target_var"], {"context_val": "glass_return_elevator_above"})
        self.assertEqual(above["then"][1]["clear_dimension"], "abyss")

    def test_entry_exit_terrain_and_legacy_eoc_links(self):
        terrain = load("data/json/overmap/overmap_terrain/overmap_terrain_nether.json")
        exit_tile = next(entry for entry in terrain if "nether_glass_exit" in entry["id"])
        self.assertEqual(exit_tile["entry_eoc"], "EOC_EXIT_nether_glass_into_lab")
        for entry in terrain:
            if isinstance(entry["id"], list) and "nether_glass_deep" in entry["id"]:
                self.assertEqual(entry["entry_eoc"], "EOC_nether_glass_event_om")
        self.assertEqual(by_id(GLASS, "EOC_nether_glass_event")["effect"], [])
