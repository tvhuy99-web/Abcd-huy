"""Keep upstream treatment counts and old Android save compatibility."""

from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class WoundBatchCompatibility(unittest.TestCase):
    def test_old_save_defaults_to_one_and_new_save_retains_amount(self):
        header = (ROOT / "src/activity_actor_definitions.h").read_text("utf-8")
        actor = (ROOT / "src/activity_actor.cpp").read_text("utf-8")
        definition = header.split("class fix_wound_activity_actor :", 1)[1].split(
            "class gunmod_add_activity_actor", 1)[0]
        self.assertIn("int amount = 1;", definition)
        body = actor.split("void fix_wound_activity_actor::finish(", 1)[1].split(
            "void gunmod_add_activity_actor::start(", 1)[0]
        self.assertIn('jsout.member( "amount", amount );', body)
        self.assertIn('data.read( "amount", actor.amount );', body)

    def test_finish_charges_only_for_existing_wounds(self):
        actor = (ROOT / "src/activity_actor.cpp").read_text("utf-8")
        body = actor.split("void fix_wound_activity_actor::finish(", 1)[1].split(
            "void fix_wound_activity_actor::serialize(", 1)[0]
        self.assertIn("wd.type == mended_wound", body)
        self.assertIn("treated_damage.push_back( wd.get_hp_damage() )", body)
        self.assertIn("is_crafting_component, treated )", body)
        self.assertIn("who.consume_items( e, treated );", body)
        self.assertIn("who.consume_tools( e, treated );", body)
        self.assertIn("fix.mod_hp * treated", body)

    def test_semantic_requirements_show_the_actual_treatment_quantity(self):
        ui = (ROOT / "src/medical_ui.cpp").read_text("utf-8")
        self.assertIn("stored.wd == opt.wd && stored.fix == opt.fix", ui)
        self.assertIn("existing->amount + opt.amount", ui)
        self.assertIn('is_crafting_component, opt.amount );', ui)
        self.assertIn('a11y::append_requirements( requirements, "treatment"', ui)
        self.assertIn('string_format( "%s (x%d)", fix.get_name(), opt.amount )', ui)

    def test_wound_armor_penalty_handles_missing_damage_type(self):
        wound = (ROOT / "src/wound.cpp").read_text("utf-8")
        begin = wound.index("float wound::get_armor_penalty(")
        end = wound.index("\n}\n", begin)
        getter = wound[begin:end]
        lookup = "type->armor_penalty.find( dt )"
        guard = "penalty == type->armor_penalty.end()"
        value = "penalty->second * ( 1.f - healing_percentage() )"
        self.assertIn('optional( jo, was_loaded, "armor_penalty", armor_penalty );', wound)
        self.assertLess(getter.index(lookup), getter.index(guard))
        self.assertLess(getter.index(guard), getter.index("return 0.f;"))
        self.assertLess(getter.index("return 0.f;"), getter.index(value))
        self.assertNotIn("find( dt )->second", getter)

    def test_damage_and_armor_estimates_use_wound_adjusted_resistance(self):
        part = (ROOT / "src/bodypart.cpp").read_text("utf-8")
        character = (ROOT / "src/character.cpp").read_text("utf-8")
        armor = (ROOT / "src/character_armor.cpp").read_text("utf-8")
        self.assertIn("ret -= wd.get_armor_penalty( du.type );", part)
        self.assertIn("ret -= wd.get_armor_penalty( dt );", part)
        self.assertIn("du.amount -= get_part( bp )->get_damage_resistance( du );", character)
        self.assertIn("get_part( bp )->get_damage_resistance( dt )", armor)

    def test_debug_wound_armor_details_are_also_readable(self):
        ui = (ROOT / "src/medical_ui.cpp").read_text("utf-8")
        begin = ui.index("std::string medical_ui::get_limb_wounds(")
        end = ui.index("\n}\n", begin)
        details = ui[begin:end]
        self.assertIn("if( !debug_mode ) {", details)
        self.assertIn('detail_str += "armor penalty applied:\\n";', details)
        self.assertIn("wd.get_armor_penalty( res.first )", details)
        self.assertIn("medical_ui::get_limb_wounds( *you, part )", ui)


if __name__ == "__main__":
    unittest.main()
