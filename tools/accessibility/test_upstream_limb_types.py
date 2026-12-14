"""Guard variable anatomy and dangerous terrain warnings after upstream #89893."""

from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2] / "src"


def section(filename, start, end):
    text = (ROOT / filename).read_text("utf-8")
    return text.split(start, 1)[1].split(end, 1)[0]


class UpstreamLimbTypes(unittest.TestCase):
    def test_single_part_lookup_never_uses_empty_list(self):
        body = section("creature.cpp", "bodypart_id Creature::get_only_body_part_of_type(",
                       "bodypart_id Creature::get_random_body_part_of_type(")
        self.assertLess(body.index("if( all_parts.size() != 1 )"),
                        body.index("return bodypart_str_id::NULL_ID();"))
        self.assertLess(body.index("return bodypart_str_id::NULL_ID();"),
                        body.index("return all_parts.front();"))

    def test_type_coverage_checks_all_existing_parts_independently(self):
        body = section("item_armor.cpp", "bool item::covers( const Character &p,",
                       "std::optional<side> item::covers_overlaps(")
        self.assertIn("!parts.empty() && std::all_of( parts.begin(), parts.end()", body)
        self.assertIn("return covers( bp, check_ablative_armor );", body)

    def test_hood_and_collar_handle_absent_or_multiple_parts(self):
        for name, part in (("hood", "head"), ("collar", "mouth")):
            body = section("character_inventory.cpp", "bool Character::can_use_" + name + "(",
                           "\n}\n")
            self.assertIn("get_all_body_parts_of_type( bp_type::" + part + " )", body)
            self.assertIn("!parts.empty() && std::all_of", body)
            self.assertIn("return encumb( bp ) < 10;", body)

    def test_adrenaline_uses_actual_vital_parts(self):
        body = section("character_health.cpp", "void Character::on_hurt(", "void Character::spores(")
        self.assertIn("std::any_of( heads.begin(), heads.end()", body)
        self.assertIn("std::any_of( torsos.begin(), torsos.end()", body)
        self.assertIn("return get_part_hp_cur( bp ) < 25;", body)
        self.assertIn("return get_part_hp_cur( bp ) < 15;", body)

    def test_dangerous_tile_warning_polarity(self):
        body = section("game.cpp", "std::vector<std::string> game::get_dangerous_tile(",
                       "bool game::walk_move(")
        for expression in (
            "current_is_rough = here.has_flag",
            "current_is_sharp = here.has_flag",
            "u_have_all_ter_nav = u.has_flag",
            "move_is_within_the_veh = u.in_vehicle || here.veh_at",
            "mount_protects_u = u.is_mounted()",
            "u_are_immune_to_damage = std::all_of",
            "!u_leg_armor_is_sufficient )",
            "!u_are_immune_to_damage )",
        ):
            self.assertIn(expression, body)


if __name__ == "__main__":
    unittest.main()
