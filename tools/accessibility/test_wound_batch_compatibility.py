"""Keep upstream treatment counts and old Android save compatibility."""

import json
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

    def test_emergency_bandage_links_and_progression(self):
        wounds = ROOT / "data/json/wounds"
        definitions = {}
        for filename in ("cut_wounds.json", "stab_wounds.json", "cut_wounds_fix.json",
                         "stab_wounds_fix.json", "generic_wounds_fix.json"):
            for obj in json.loads((wounds / filename).read_text("utf-8")):
                definitions[obj.get("id", obj.get("abstract"))] = obj
        suffixes = ("scratch_bad", "cut_medium", "cut_bad", "cut_terrible",
                    "stab_small", "stab_medium", "stab_bad", "stab_terrible")
        for suffix in suffixes:
            with self.subTest(wound=suffix):
                original = "bleeding_" + suffix
                emergency = "emergency_" + suffix
                wound = definitions[emergency]
                fix = definitions["bleed_" + suffix + "_emergency_fix"]
                pressure = definitions["bleed_" + suffix + "_pressure_fix"]
                self.assertEqual(wound["copy-from"], original)
                self.assertEqual(wound["weight"], 0)
                self.assertEqual(len(wound["progress_timer"]), 1)
                self.assertEqual(wound["progress_timer"][0]["to_wound"], suffix)
                self.assertIn(suffix, definitions)
                self.assertEqual(fix["wounds_removed"], [original])
                self.assertEqual(fix["wounds_added"], [emergency])
                self.assertEqual(pressure["wounds_removed"], [original])
                self.assertEqual(pressure["wounds_added"], [suffix])
                template = definitions[pressure["copy-from"]]
                self.assertFalse(template.get("requirements", []))
                self.assertTrue(all(not skill.get("is_mandatory", True) for skill in template["skills"]))

    def test_emergency_bandage_requires_one_item(self):
        data = ROOT / "data/json"
        requirements = json.loads((data / "requirements/wounds.json").read_text("utf-8"))
        requirement = next(obj for obj in requirements if obj.get("id") == "wound_emergency")
        self.assertEqual(requirement["components"], [[["emergency_bandage", 1]]])
        items = json.loads((data / "items/tool/med.json").read_text("utf-8"))
        item = next(obj for obj in items if obj.get("id") == "emergency_bandage")
        self.assertIn("SINGLE_USE", item["flags"])

    def test_reader_distinguishes_optional_treatment_skills(self):
        ui = (ROOT / "src/medical_ui.cpp").read_text("utf-8")
        self.assertIn("for( const wound_skill &sk : fix.skills )", ui)
        self.assertIn("string_format( sk.is_mandatory ?", ui)
        self.assertIn("Required skill: %1$s, level %2$d; you have %3$d.", ui)
        self.assertIn("Optional skill: %1$s, level %2$d; you have %3$d.", ui)
        translations = (ROOT / "lang/po/accessibility/vi.po").read_text("utf-8")
        self.assertIn('msgid "Optional skill: %1$s, level %2$d; you have %3$d."', translations)


    def test_tourniquet_ids_and_wound_options_migrate(self):
        data = ROOT / "data"
        items = json.loads((data / "json/items/tool_armor.json").read_text("utf-8"))
        tourniquets = [obj for obj in items if obj.get("id", "").startswith("tourniquet")]
        self.assertEqual([obj["id"] for obj in tourniquets], ["tourniquet"])
        self.assertIn("TOURNIQUET", tourniquets[0]["flags"])
        self.assertEqual(tourniquets[0]["armor"], [])
        migrations = json.loads(
            (data / "json/obsoletion_and_migration_0.K/migration_items.json").read_text("utf-8")
        )
        ids = {"tourniquet_" + limb + size for limb in ("upper", "lower")
               for size in ("", "_XL", "_XS")}
        self.assertEqual({obj["id"] for obj in migrations
                          if obj.get("replace") == "tourniquet"}, ids)
        for filename, disabled in (
            ("core/external_options.json", False),
            ("mods/Isolation-Protocol/game_balance.json", True),
            ("mods/aftershock_exoplanet/options.json", True),
        ):
            options = json.loads((data / filename).read_text("utf-8"))
            self.assertFalse(any(obj.get("name") == "WOUND_CHANCE" for obj in options))
            option = next(obj for obj in options if obj.get("name") == "DISABLE_WOUNDS")
            self.assertEqual(option["stype"], "bool")
            self.assertIs(option["value"], disabled)
        save = (ROOT / "src/savegame_json.cpp").read_text("utf-8")
        for old_id in ids:
            self.assertIn('"' + old_id + '"', save)
        self.assertIn('erase_var( "lateral" );', save)

    def test_tourniquet_location_and_reader_contract(self):
        actor = (ROOT / "src/activity_actor.cpp").read_text("utf-8")
        finish = actor.split("void fix_wound_activity_actor::finish(", 1)[1].split(
            "void fix_wound_activity_actor::serialize(", 1)[0]
        self.assertIn("part->main_part == location", finish)
        self.assertIn("who.has_bleeding_wound( part.id() )", finish)
        self.assertIn("t_loc && who.takeoff( t_loc )", finish)
        self.assertNotIn("pick_wound_fix", finish)
        ui = (ROOT / "src/medical_ui.cpp").read_text("utf-8")
        self.assertIn('append_flag( _( "TOURNIQUET" ) );', ui)
        self.assertIn('snapshot.summary += " " + std::string( _( "TOURNIQUET" ) )', ui)
        armor = (ROOT / "src/item_armor.cpp").read_text("utf-8")
        self.assertIn("if( location && location->id() == bodypart )", armor)
        self.assertIn("if( bp.is_valid() )", armor)
        self.assertIn('erase_var( "location" );', armor)
        translations = (ROOT / "lang/po/accessibility/vi.po").read_text("utf-8")
        self.assertIn('msgid "TOURNIQUET"', translations)


if __name__ == "__main__":
    unittest.main()
