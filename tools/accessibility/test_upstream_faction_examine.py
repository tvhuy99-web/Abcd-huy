"""Protect faction confirmation ordering and accessible cancellation."""
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2] / "src"


def section(text, start, end):
    return text.split(start, 1)[1].split(end, 1)[0]


class FactionExamineContracts(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.game = (ROOT / "game.cpp").read_text("utf-8")
        cls.examine = (ROOT / "iexamine.cpp").read_text("utf-8")
        cls.actors = (ROOT / "iexamine_actors.cpp").read_text("utf-8")

    def test_permissions_are_checked_at_the_action(self):
        helper = section(self.game, "bool game::examine_ter_furn_faction_anger_check(",
                         "bool game::warn_player_maybe_anger_local_faction(")
        self.assertIn('here.has_flag( "FREE_TO_EXAMINE", examp )', helper)
        self.assertIn('here.has_flag( "FACTION_SECURITY", examp )', helper)
        self.assertIn("public_goods.value_or( false )", helper)
        examine = section(self.game, "void game::examine( const tripoint_bub_ms",
                          "bool game::examine_ter_furn_faction_anger_check(")
        self.assertNotIn("warn_player_maybe_anger_local_faction(", examine)
        self.assertIn("xfurn_t.examine( u, examp );", examine)
        self.assertIn("xter_t.examine( u, examp );", examine)

    def test_reader_no_returns_actual_no_action(self):
        popup = (ROOT / "popup.cpp").read_text("utf-8")
        self.assertIn('category == "YESNO" || category == "YESNOQUIT"', popup)
        self.assertIn("return options[i].action;", popup)
        self.assertIn("node.detail = reader_snapshot.summary;", popup)
        warn = section(self.game, "bool game::warn_player_maybe_anger_local_faction(",
                       "void game::")
        self.assertLess(warn.index("if( !query_yn("), warn.index("owner_fac_pointer->likes_u -="))
        self.assertIn("return false;", warn)

    def test_vending_and_hacking_check_before_side_effects(self):
        vend = section(self.examine, "void iexamine::vending(", "namespace\n{")
        self.assertIn('a11y::screen_scope vend_reader', vend)
        self.assertLess(vend.index("examine_ter_furn_faction_anger_check"),
                        vend.index("money -= iprice;"))
        hack = section(self.examine, "bool iexamine::try_start_hacking(",
                       "void iexamine::cardreader_robofac(")
        self.assertLess(hack.index("examine_ter_furn_faction_anger_check"),
                        hack.index("consume_tool_uses("))
        self.assertIn("examine_ter_furn_faction_anger_check", self.actors)

    def test_keg_checks_once_before_writing(self):
        pour = section(self.examine, "bool iexamine::pour_into_keg(", "static bool pick_plant(")
        self.assertEqual(pour.count("examine_ter_furn_faction_anger_check"), 1)
        self.assertLess(pour.index("examine_ter_furn_faction_anger_check"),
                        pour.index("here.add_item( pos, liquid );"))
        self.assertLess(pour.index("examine_ter_furn_faction_anger_check"),
                        pour.index("liquid.charges--;"))

    def test_cancelled_sign_and_smoker_do_not_trigger_extra_warning(self):
        sign = section(self.examine, "void iexamine::sign(", "void iexamine::ledge(")
        self.assertLess(sign.index("if( signage.empty() )"),
                        sign.index("examine_ter_furn_faction_anger_check"))
        smoker = section(self.examine, "static void smoker_load_food(", "static void mill_load_food(")
        self.assertIn("locs.empty() || !g->examine_ter_furn_faction_anger_check", smoker)
        smoker = section(self.examine, "void iexamine::smoker_options(", "void iexamine::open_safe(")
        disassemble = smoker.split("case 8:", 1)[1]
        self.assertIn("deployed_furniture( you, examp );", disassemble)
        self.assertNotIn("examine_ter_furn_faction_anger_check", disassemble)
        self.assertNotIn("here.furn_set(", disassemble)


if __name__ == "__main__":
    unittest.main()
