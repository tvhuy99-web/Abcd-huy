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
        self.assertNotIn("wound_timer_storage", source)
        self.assertIn("wt.find_progress_timer( timer.id ) == nullptr", source)
        self.assertEqual(source.count('jsin.read( "progress_timer", progress_timer )'), 1)
        self.assertIn("it != progress_timer.end() ? &*it : nullptr", source)

    def test_updates_do_not_invalidate_iterators_or_speak_empty_messages(self):
        source = (ROOT / "src/bodypart.cpp").read_text(encoding="utf-8")
        update = source.split("void bodypart::update_wounds(", 1)[1].split(
            "bool bodypart::is_within_wound_limit_for_bp(", 1)[0]
        self.assertIn("for( size_t i = last; i > first; )", update)
        self.assertIn("to_add.emplace_back", update)
        self.assertIn("if( !res.update.message.empty() )", update)
        self.assertIn("wounds.erase( wounds.begin() + i );", update)
        self.assertLess(update.index("wounds.erase("), update.index("add_wound( new_wound );"))

    def test_both_medical_debug_views_use_array_without_exposing_debug_to_normal_play(self):
        ui = (ROOT / "src/medical_ui.cpp").read_text(encoding="utf-8")
        self.assertEqual(ui.count("for( const wound_progress_timer &wpt : wd.progress_timer )"), 2)
        self.assertNotIn("wd.wound_progress_timer", ui)
        self.assertIn("if( !debug_mode ) {", ui)

    def test_fractional_hp_is_preserved_in_regen_treatment_and_reader(self):
        source = (ROOT / "src/wound.cpp").read_text("utf-8")
        self.assertIn("float wound::get_hp_damage() const", source)
        self.assertIn("hp_damage * ( 1.f - ( 1.f - retained ) * fract )", source)
        regen = (ROOT / "src/character_health.cpp").read_text("utf-8")
        self.assertEqual(regen.count("->get_wound_hp_damage()"), 2)
        bodypart = (ROOT / "src/bodypart.cpp").read_text("utf-8")
        total = bodypart.split("int bodypart::get_wound_hp_damage() const", 1)[1].split("\n}", 1)[0]
        self.assertIn("float total = 0.f;", total)
        self.assertIn("total += wd.get_hp_damage();", total)
        self.assertIn("std::lround( total )", total)
        actor = (ROOT / "src/activity_actor.cpp").read_text("utf-8")
        self.assertIn("std::vector<float> treated_damage;", actor)
        self.assertIn("for( const float damage : treated_damage )", actor)
        ui = (ROOT / "src/medical_ui.cpp").read_text("utf-8")
        self.assertIn('string_format( "hp damage: %.1f\\n", wd.get_hp_damage() )', ui)
        self.assertIn('string_format( "%.1f (raw %.1f)"', ui)

    def test_active_wound_healing_restores_only_unlocked_hp(self):
        source = (ROOT / "src/bodypart.cpp").read_text("utf-8")
        body = source.split("float bodypart::advance_wounds(", 1)[1].split("\n}", 1)[0]
        self.assertIn("!is_passive && dt_seconds > 0.f", body)
        self.assertIn("total_used > 0.f && get_hp_cur() > 0", body)
        self.assertIn("dmg_before - dmg_after", body)
        self.assertIn("get_hp_max() - dmg_after", body)
        self.assertIn("set_hp_cur( std::min( cap, get_hp_cur() + unlocked ) )", body)

    def test_nanobot_and_ra21e_wound_effects(self):
        data = ROOT / "data/json"
        implants = json.loads((data / "bionics.json").read_text("utf-8"))
        nanobots = next(row for row in implants if row["id"] == "bio_nanobots")
        self.assertEqual(nanobots["processed_eocs"], ["EOC_bio_nanobots"])
        effects = json.loads((data / "effects.json").read_text("utf-8"))
        self.assertTrue({"ra21e_healing", "ra21e_overdose"} <= {row["id"] for row in effects})
        wounds = json.loads((data / "wounds/bash_wounds.json").read_text("utf-8"))
        self.assertEqual(sum("BONE_WOUND" in row.get("flags", []) for row in wounds), 2)
        med = json.loads((data / "effects_on_condition/medicine_eocs/regen_serum_eoc.json").read_text("utf-8"))
        tick = next(row for row in med if row["id"] == "EOC_ra21e_healing_tick")
        self.assertIn("BONE_WOUND", tick["effect"][0]["excluded_wound_flags"])
        iuse = (ROOT / "src/iuse.cpp").read_text("utf-8")
        body = iuse.split("std::optional<int> iuse::jet_injector(", 1)[1].split("\n}", 1)[0]
        self.assertIn("effect_on_condition_EOC_jet_injector_use->activate( d );", body)
        self.assertNotIn("healall(", body)

    def test_eoc_wound_timer_registration_and_stale_timer_guard(self):
        npc = (ROOT / "src/npctalk.cpp").read_text("utf-8")
        self.assertIn('"u_mod_wounds", "npc_mod_wounds"', npc)
        self.assertIn('"u_remove_all_wounds", "npc_remove_all_wounds"', npc)
        self.assertIn("bp->get_wounds().clear();", npc)
        source = (ROOT / "src/wound.cpp").read_text("utf-8")
        advance = source.split("wound_advance_result wound::advance_timers(", 1)[1].split(
            "bool wound::treatable_by(", 1)[0]
        self.assertIn("wt.find_progress_timer( timer.id )", advance)
        self.assertIn("def == nullptr", advance)
        self.assertIn("timer.duration <= 0_seconds", advance)
        self.assertIn("is_passive && timer_type.has_flag( json_flag_NO_PASSIVE_PROGRESS )", advance)
        self.assertIn("std::min( -step_dt, timer.progress )", advance)
        self.assertIn("filter.matches_timer( timer_type )", advance)

    def test_timer_definitions_are_scoped_to_the_owning_wound(self):
        source = (ROOT / "src/wound.cpp").read_text("utf-8")
        header = (ROOT / "src/wound.h").read_text("utf-8")
        lookup = source.split("wound_type::find_progress_timer(", 1)[1].split(
            "void wound_progress_timer::serialize(", 1)[0]
        self.assertIn("for( const wound_type_progress_timer &wtpt : progress_timer )", lookup)
        self.assertIn("wtpt.id == timer_id", lookup)
        self.assertIn("return &wtpt;", lookup)
        self.assertIn("return nullptr;", lookup)
        self.assertIn("const wound_type_progress_timer *find_progress_timer(", header)
        self.assertNotIn("wound_type_progress_timer get_type() const", header)
        self.assertNotIn("wound_progress_timer::get_type()", source)
        for start, end in (
            ("void wound::deserialize(", "float wound::healing_percentage("),
            ("const wound_progress_timer *wound::get_main_timer(", "float wound::get_hp_damage("),
            ("wound_advance_result wound::advance_timers(", "bool wound::treatable_by("),
            ("bool wound::matches_filter(", None),
        ):
            body = source.split(start, 1)[1]
            if end is not None:
                body = body.split(end, 1)[0]
            self.assertIn("type.is_valid()", body)
            self.assertIn("wt.find_progress_timer( timer.id )", body)
