"""Regression contracts for the Xedra Forest Offers Shelter integration."""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
ARVORE = ROOT / "data/mods/Xedra_Evolved/mutations/paraclesians"


class ForestShelterTest(unittest.TestCase):
    def setUp(self):
        rows = json.loads((ARVORE / "arvore_eocs.json").read_text("utf-8"))
        self.eocs = {row["id"]: row for row in rows}

    def test_cancelled_tile_query_cannot_change_terrain(self):
        effect = self.eocs["EOC_GROWING_WOOD_WALLS_SELECTOR"]["effect"]
        self.assertEqual(len(effect), 2)
        query, guarded = effect
        self.assertEqual(query["u_query_tile"], "line_of_sight")
        self.assertEqual(query["target_var"], {"context_val": "arvore_shelter_loc"})
        self.assertEqual(guarded["if"]["math"], ["has_var(_arvore_shelter_loc)"])
        self.assertNotIn("else", guarded)
        self.assertEqual(guarded["then"][0], {
            "copy_var": {"context_val": "arvore_shelter_loc"},
            "target_var": {"context_val": "loc"},
        })

    def test_menu_links_and_vietnamese_strings(self):
        def visit(value):
            if isinstance(value, list):
                for entry in value:
                    yield from visit(entry)
            elif isinstance(value, dict):
                yield value
                for entry in value.values():
                    yield from visit(entry)

        vi = (ROOT / "lang/po/accessibility/vi.po").read_text("utf-8")
        selectors = 0
        for name, eoc in self.eocs.items():
            if not name.startswith("EOC_GROWING_WOOD_WALL"):
                continue
            for node in visit(eoc):
                if "run_eoc_selector" in node:
                    selectors += 1
                    targets = node["run_eoc_selector"]
                    self.assertTrue(set(targets) <= self.eocs.keys())
                    self.assertTrue(node["allow_cancel"])
                    self.assertTrue(node["hide_failing"])
                    for key in ("names", "descriptions", "keys"):
                        self.assertEqual(len(node[key]), len(targets))
                    self.assertIn(len(node["variables"]), (1, len(targets)))
                for key in ("names", "descriptions"):
                    for label in node.get(key, []):
                        self.assertIn("msgid " + json.dumps(label), vi)
                for key in ("message", "u_message"):
                    if key in node and node.get("type") != "debug":
                        self.assertIn("msgid " + json.dumps(node[key]), vi)
        self.assertEqual(selectors, 3)

    def test_spell_keeps_its_public_id_and_tile_prompt_is_translated(self):
        spells = json.loads((ARVORE / "arvore_mutation_spells.json").read_text("utf-8"))
        public = next(row for row in spells if row["id"] == "arvore_growing_wood_walls")
        self.assertEqual(public["effect_str"], "EOC_GROWING_WOOD_WALLS_SELECTOR")
        cpp = (ROOT / "src/npctalk.cpp").read_text("utf-8")
        query = cpp.split("talk_effect_fun_t::func f_query_tile(", 1)[1].split(
            "talk_effect_fun_t::func f_query_omt(", 1)[0]
        self.assertIn("translation_or_var message;", query)
        self.assertIn("message.evaluate( d ).translated()", query)
        self.assertEqual(query.count('popup.message( "%s", prompt );'), 2)


if __name__ == "__main__":
    unittest.main()
