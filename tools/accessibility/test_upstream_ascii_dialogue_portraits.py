"""Regression contracts for upstream ASCII portraits and dialogue narration."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def section(text, start, end):
    return text.split(start, 1)[1].split(end, 1)[0]


class AsciiDialoguePortraitTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dialogue = read("src/dialogue.cpp")
        cls.imgui = read("src/dialogue_imgui.cpp")
        cls.npc = read("src/npc.cpp")

    def test_topic_portrait_precedes_npc_portrait_and_invalid_id_falls_back(self):
        select = section(self.dialogue, "ascii_art_id dialogue::ascii_portrait_id() const",
                         "talk_response &dialogue::add_response(")
        self.assertLess(select.index("get_portrait_override()"), select.index("partner->portrait_filename"))
        self.assertEqual(select.count("if( art_id.is_valid() )"), 2)
        self.assertIn("return ascii_art_id();", select)

    def test_ascii_portrait_id_survives_tileset_changes(self):
        ensure = section(self.npc, "void npc::ensure_portrait_valid()", "#else")
        self.assertNotIn("USE_TILES", ensure)
        self.assertLess(ensure.index("ascii_art_id( portrait_filename.str() ).is_valid()"),
                        ensure.index("if( !portrait_filename.is_valid() )"))
        self.assertLess(ensure.index("ascii_art_id( idz->unique_portrait_filename.str() ).is_valid()"),
                        ensure.index("pick_random_portrait( this )"))
        save = read("src/savegame_json.cpp")
        self.assertIn('data.read( "portrait_filename", portrait_filename );', save)
        self.assertIn('json.member( "portrait_filename", portrait_filename );', save)

    def test_portrait_drawing_uses_unicode_width_and_graphical_precedence(self):
        self.assertIn("constexpr int ascii_portrait_max_width = 28;", read("src/dialogue_imgui.h"))
        art = section(self.imgui, "static void print_ASCII_portrait(", "float dialogue_imgui_impl::sidebar_width()")
        self.assertIn("utf8_width( remove_color_tags( picture[i] ) )", art)
        self.assertIn("trim_by_length( picture[i],", art)
        self.assertIn("cataimgui::draw_colored_text( art );", art)
        sidebar = section(self.imgui, "void dialogue_imgui_impl::draw_dialogue_sidebar()",
                          "void dialogue_imgui_impl::draw_dialogue_history()")
        self.assertIn('get_option<bool>( "USE_TILES" ) && portrait.has_value()', sidebar)
        self.assertLess(sidebar.index("cataimgui::draw_texture("), sidebar.index("print_ASCII_portrait("))
        self.assertEqual(sidebar.count("print_ASCII_portrait( conversation->ascii_portrait_id() );"), 2)

    def test_portraits_do_not_enter_spoken_dialogue(self):
        reader = self.dialogue.split("talk_topic dialogue::opt_imgui(", 1)[1]
        self.assertNotIn("ascii_portrait_id()", reader)
        for marker in (
            "const std::string spoken_reply",
            "const std::string speaker = speaker_name( d_img );",
            "snapshot.summary = remove_color_tags( challenge );",
            '"dialogue:history"',
            '"dialogue:about"',
            '"dialogue:response:"',
            "a11y::android::announce( remove_color_tags( spoken_reply ), 1 );",
        ):
            self.assertIn(marker, reader)
        self.assertIn("a11y::announce_game_message( bye, false );", self.imgui)

    def test_native_fixture_has_distinct_npc_and_topic_art(self):
        definitions = json.loads(read("data/mods/TEST_DATA/dialogue_ascii_portrait_test.json"))
        art_ids = {entry["id"] for entry in definitions if entry["type"] == "ascii_art"}
        topics = {entry["id"]: entry for entry in definitions if entry["type"] == "talk_topic"}
        self.assertEqual(len(art_ids), 2)
        self.assertIn(topics["TALK_TEST_ASCII_PORTRAIT_OVERRIDE"]["portrait_override"], art_ids)
        self.assertNotIn(topics["TALK_TEST_ASCII_PORTRAIT_MISSING"]["portrait_override"], art_ids)


if __name__ == "__main__":
    unittest.main()
