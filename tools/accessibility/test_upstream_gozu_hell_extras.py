"""Regression contracts for upstream Gozu Hell map extras."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def load(path):
    return json.loads((ROOT / path).read_text(encoding="utf-8"))


class GozuHellExtrasTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.maps = load("data/json/mapgen/map_extras/gozu_hell.json")
        cls.specials = load("data/json/overmap/overmap_special/gozu_hell.json")

    def test_new_mapgen_rows_and_legend(self):
        for entry in self.maps:
            obj = entry["object"]
            if "rows" in obj:
                self.assertEqual(len(obj["rows"]), 24)
                self.assertTrue(all(len(row) == 24 for row in obj["rows"]))
        fractal = next(e for e in self.specials if "gozu_hell_large_fractal_w" in str(e.get("om_terrain")))
        obj = fractal["object"]
        self.assertEqual(len(obj["rows"]), 24)
        self.assertTrue(all(len(row) == 72 and set(row) <= set(obj["terrain"]) for row in obj["rows"]))

    def test_upper_sand_does_not_recurse(self):
        upper = next(e for e in self.maps if e.get("nested_mapgen_id") == "mx_gozu_hell_floating_sand_z1")
        self.assertNotIn("place_nested", upper["object"])
        lower = next(e for e in self.maps if e.get("update_mapgen_id") == "mx_gozu_hell_floating_sand")
        self.assertNotIn("mx_gozu_hell_floating_sand_z1", json.dumps(lower))

    def test_extras_registered_and_linked(self):
        extras = load("data/json/overmap/map_extras_dimensions.json")
        region = load("data/json/region_settings/region_settings/dimensions/gozu_hell.json")
        weights = next(e["extras"] for e in region if e.get("id") == "default_gozu_hell_map_extras")
        for key in ("mx_gozu_hell_floating_sand", "mx_gozu_hell_wanderer_corpse"):
            self.assertTrue(any(e.get("update_mapgen_id") == key for e in self.maps))
            self.assertTrue(any(e["id"] == key and e["generator"]["generator_id"] == key for e in extras))
            self.assertIn(key, dict(weights))

    def test_skulls_have_exact_subtype_tokens(self):
        bones = load("data/json/items/resources/bone.json")
        for key in ("skull_humanoid", "skull_inhuman"):
            obj = next(e for e in bones if e.get("id") == key)
            self.assertEqual(obj["subtypes"], ["MILLING", "COMESTIBLE"])
            self.assertEqual(obj["copy-from"], "skull_human")

    def test_new_map_and_item_names_have_vietnamese_entries(self):
        po = (ROOT / "lang/po/accessibility/vi.po").read_text(encoding="utf-8")
        for key in ("floating sand", "fractal sand", "fractal sandstone half-wall",
                    "fractal sandstone", "sand fractal", "futuristic rifle", "insignia",
                    "humanoid skull", "inhuman skull"):
            self.assertIn('msgid "' + key + '"\n', po)


if __name__ == "__main__":
    unittest.main()
