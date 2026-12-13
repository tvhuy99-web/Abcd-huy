"""Regression contracts for Crowned Ones data and spoken field names."""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data/json"


def read_json(path):
    return json.loads((DATA / path).read_text(encoding="utf-8"))


def by_id(path, identifier):
    return next(row for row in read_json(path) if row.get("id") == identifier)


class CrownedOnesTest(unittest.TestCase):
    def test_effect_and_harvest_links(self):
        monster = by_id("monsters/nether.json", "mon_nether_crowned")
        emitter = by_id("emit.json", monster["emit_fields"][0]["emit_id"])
        field = by_id("field_type.json", emitter["field"])
        self.assertEqual(field["id"], "fd_crowned_pain")
        effect = by_id("effects.json", field["intensity_levels"][0]["effects"][0]["effect_id"])
        self.assertEqual(effect["id"], "crowned_speaking")
        self.assertTrue(effect["apply_message"])
        harvest = by_id("harvest.json", monster["harvest"])
        drops = by_id("monsterdrops/nether.json", monster["death_drops"])
        self.assertTrue(drops["entries"])
        for item_id in ("crowned_monolith", "crowned_organ", "crowned_orifice", "crowned_spine"):
            by_id("items/resources/alien.json", item_id)
            self.assertIn(item_id, [row["drop"] for row in harvest["entries"]])

    def test_spawn_links(self):
        extra = by_id("overmap/map_extras.json", "mx_crownedones")
        generators = read_json("mapgen/map_extras/crowned_one_pack.json")
        self.assertTrue(generators)
        for gen in generators:
            self.assertEqual(gen["update_mapgen_id"], extra["generator"]["generator_id"])
            for placement in gen["object"]["place_monsters"]:
                group = by_id("monstergroups/nether.json", placement["monster"])
                self.assertIn("mon_nether_crowned", [row["monster"] for row in group["monsters"]])
        regions = read_json("region_settings/region_settings/regional_map_settings.json")
        self.assertIn('"mx_crownedones"', json.dumps(regions))

    def test_unnamed_fields_do_not_create_empty_speech_entries(self):
        field = by_id("field_type.json", "fd_crowned_pain")
        self.assertFalse(field["intensity_levels"][0]["name"].strip())
        for path, label, output in (
            ("a11y_radar.cpp", "label", 'add( contacts, radar_hazards, "field:'),
            ("a11y_perception.cpp", "field_name", "result.fields.push_back( field_name );"),
            ("a11y_world.cpp", "label", "tile.fields.push_back( label );"),
            ("a11y_scene.cpp", "label", "result.dangers.push_back( { label, world } );"),
        ):
            with self.subTest(path=path):
                source = (ROOT / "src" / path).read_text(encoding="utf-8")
                guard = f'if( {label}.find_first_not_of( " \\t\\r\\n" ) == std::string::npos )'
                start = source.index(guard)
                end = source.index(output, start)
                self.assertIn("continue;", source[start:end])

    def test_vietnamese_name_plural_forms(self):
        po = (ROOT / "lang/po/accessibility/vi.po").read_text(encoding="utf-8")
        for singular, plural in (
            ("crowned one", "crowned ones"),
            ("crowned one's head", "crowned one heads"),
            ("wiry peritoneum", "wiry peritoneums"),
            ("metallic stoma", "metallic stomata"),
            ("nerve thing", "nerve things"),
        ):
            self.assertIn(f'msgid "{singular}"\nmsgid_plural "{plural}"\nmsgstr[0] "', po)
