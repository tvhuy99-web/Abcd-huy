"""Source and schema contracts for the wound timer array migration."""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class WoundTimerMigrationTests(unittest.TestCase):
    def test_wound_schema_links(self):
        definitions = {}
        paths = list((ROOT / "data/json/wounds").glob("*.json"))
        paths.append(ROOT / "data/mods/MindOverMatter/wounds/telepathic.json")
        for path in paths:
            for obj in json.loads(path.read_text(encoding="utf-8")):
                if obj.get("type") == "wound":
                    definitions[obj.get("id", obj.get("abstract"))] = obj
        count = 0
        for obj in definitions.values():
            self.assertNotIn("healing_time", obj)
            timers = obj.get("progress_timer", [])
            self.assertIsInstance(timers, list)
            for timer in timers:
                count += 1
                self.assertEqual(len(timer["time"]), 2)
                if "to_wound" in timer:
                    self.assertIn(timer["to_wound"], definitions)
        self.assertGreater(count, 30)

    def test_old_save_migration_and_probability_guards(self):
        source = (ROOT / "src/wound.cpp").read_text(encoding="utf-8")
        self.assertIn('jsin.read( "healing_progress", legacy_progress )', source)
        self.assertIn('jsin.read( "wound_progress_timer", legacy_transition )', source)
        self.assertIn("timer.duration = legacy_transition.second", source)
        self.assertIn("timer.progress = legacy_progress", source)
        self.assertIn("x_in_y( timer_type.chance, 100 )", source)
        self.assertIn("wound_timer_storage.clear()", source)
        self.assertIn("it != progress_timer.end() ? &*it : nullptr", source)

    def test_updates_do_not_invalidate_iterators_or_speak_empty_messages(self):
        source = (ROOT / "src/bodypart.cpp").read_text(encoding="utf-8")
        update = source.split("void bodypart::update_wounds(", 1)[1].split(
            "bool bodypart::is_within_wound_limit_for_bp(", 1)[0]
        self.assertIn("new_wounds.emplace_back", update)
        self.assertIn("if( !ret.message.empty() )", update)
        self.assertIn("it = wounds.erase( it );", update)
        self.assertLess(update.index("it = wounds.erase( it );"), update.index("add_wound( new_wd );"))

    def test_both_medical_debug_views_use_array_without_exposing_debug_to_normal_play(self):
        ui = (ROOT / "src/medical_ui.cpp").read_text(encoding="utf-8")
        self.assertEqual(ui.count("for( const wound_progress_timer &wpt : wd.progress_timer )"), 2)
        self.assertNotIn("wd.wound_progress_timer", ui)
        self.assertIn("if( !debug_mode ) {", ui)
