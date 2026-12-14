"""Guard upstream mapgen aliases and compatibility with imported legacy mods."""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data/mods/TEST_DATA"


class MapgenOmtCompatibility(unittest.TestCase):
    def test_copied_terrain_registers_the_same_function(self):
        source = (ROOT / "src/mapgen.cpp").read_text("utf-8")
        header = (ROOT / "src/mapgen.h").read_text("utf-8")
        signature = "std::shared_ptr<mapgen_function> load_and_add_mapgen_function("
        self.assertIn(signature, source)
        self.assertIn(signature, header)
        body = source.split("void load_mapgen( const JsonObject &jo )", 1)[1]
        body = body.split("void reset_mapgens()", 1)[0]
        self.assertIn('single_mapgen_func = load_and_add_mapgen_function( jo, jo.get_string( "om_terrain" )', body)
        self.assertIn('if( jo.has_array( "copy_to_om_terrain" ) )', body)
        self.assertIn("oter_mapgen.add( omt_entry.get_string(), single_mapgen_func );", body)

    def test_legacy_and_grid_loaders_remain_available(self):
        source = (ROOT / "src/mapgen.cpp").read_text("utf-8")
        body = source.split("void load_mapgen( const JsonObject &jo )", 1)[1]
        body = body.split("void reset_mapgens()", 1)[0]
        self.assertIn("if( ja.test_array() )", body)
        self.assertIn("load_and_add_mapgen_function( jo, mapgenid, offset, total );", body)
        self.assertIn("mapgenid_list.push_back( line );", body)
        self.assertIn("oter_mapgen.add( i, mgfunc );", body)

    def test_new_and_legacy_fixtures_register_defined_terrains(self):
        for filename in ("mapgen-post-process-test.json", "mapgen-legacy-omt-test.json"):
            with self.subTest(filename=filename):
                objects = json.loads((DATA / filename).read_text("utf-8"))
                terrain_ids = {x["id"] for x in objects if x["type"] == "overmap_terrain" and "id" in x}
                maps = [x for x in objects if x["type"] == "mapgen" and "om_terrain" in x]
                self.assertTrue(maps)
                for obj in maps:
                    primary = obj["om_terrain"]
                    if filename == "mapgen-legacy-omt-test.json":
                        self.assertIsInstance(primary, list)
                        ids = primary
                    else:
                        self.assertIsInstance(primary, str)
                        ids = [primary] + obj.get("copy_to_om_terrain", [])
                    self.assertTrue(set(ids).issubset(terrain_ids))

    def test_android_deferred_setup_is_preserved(self):
        source = (ROOT / "src/mapgen.cpp").read_text("utf-8")
        self.assertIn("std::call_once( first_use", source)
        self.assertIn("it->second.ensure_prepared();", source)
        self.assertIn("value.finalize_parameters();", source)


if __name__ == "__main__":
    unittest.main()
