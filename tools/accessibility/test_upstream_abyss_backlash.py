"""Validate the upstream Abyss teleport backlash and dimension guard."""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
EVENTS = (ROOT / "data/mods/MindOverMatter/effectoncondition"
          / "eoc_nether_attunement_events.json")


class AbyssBacklashTest(unittest.TestCase):
    def test_backlash_is_registered_and_keeps_upstream_chance(self):
        entries = json.loads(EVENTS.read_text(encoding="utf-8"))
        event_id = "EOC_NETHER_EFFECT_CHECK_TELEPORT_ABYSS"
        event = next(row for row in entries if row["id"] == event_id)
        self.assertIn(json.dumps([event_id, 3]), json.dumps(entries))
        condition = json.dumps(event["condition"])
        self.assertIn("teleport_loci_technique", condition)
        self.assertIn("teleport_gateway", condition)
        self.assertIn("teleport_dilated_gateway", condition)
        self.assertIn(">= 175", condition)
        self.assertIn("PSI_TORRENTIAL_CHANNELING_active", condition)
        self.assertEqual(event["effect"][2]["if"]["x_in_y_chance"]["y"], 1000)

    def test_only_successful_dimension_change_allows_depth_teleport(self):
        entries = json.loads(EVENTS.read_text(encoding="utf-8"))
        event = next(row for row in entries
                     if row["id"] == "EOC_NETHER_EFFECT_CHECK_TELEPORT_ABYSS")
        guard, = event["effect"][2]["then"]
        self.assertEqual(guard["if"], {"current_dimension": "abyss"})
        travel, depth = guard["else"]
        self.assertEqual(travel["u_travel_to_dimension"], "abyss")
        self.assertEqual(guard["then"], {"u_message": travel["fail_message"]})
        self.assertEqual(depth["if"], {"current_dimension": "abyss"})
        location, teleport = depth["then"]
        self.assertEqual(location["z_adjust"], -10)
        self.assertTrue(location["z_override"])
        self.assertEqual(location["u_location_variable"], teleport["u_teleport"])
        self.assertNotIn("u_teleport", json.dumps(guard["then"]))
