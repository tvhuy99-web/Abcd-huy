"""Regression contracts for live pocket settings and native speech outcomes."""

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
CPP = (ROOT / "src/item_contents.cpp").read_text(encoding="utf-8")
UILIST = (ROOT / "src/uilist.cpp").read_text(encoding="utf-8")
VI = (ROOT / "lang/po/accessibility/vi.po").read_text(encoding="utf-8")
JAVA = (ROOT / "android/app/src/main/java/com/cleverraven/cataclysmdda/"
        "GameReaderController.java").read_text(encoding="utf-8")


def section(start, end):
    return CPP.split(start, 1)[1].split(end, 1)[0]


class PocketSettingsSpeech(unittest.TestCase):
    def test_two_settings_have_correct_polarity(self):
        self.assertIn('enabled ? _( "Currently on" ) : _( "Currently off" )', CPP)
        for action, expression in (
            ("FAV_AUTO_PICKUP", "!settings.is_disabled()"),
            ("FAV_AUTO_UNLOAD", "settings.is_unloadable()"),
        ):
            value = section('if( action == "' + action + '" ) {', "\n    }")
            self.assertIn("return pocket_toggle_value( " + expression + " );", value)
        self.assertIn("pocket_toggle_value( !settings.is_disabled() )", CPP)
        self.assertIn("pocket_toggle_value( settings.is_unloadable() )", CPP)

    def test_each_toggle_speaks_the_actual_result_after_mutation(self):
        handle = section("bool pocket_favorite_callback::handle_action(",
                         "item_contents::item_contents(")
        for action, setter, speech in (
            ("FAV_AUTO_PICKUP", "set_disabled", "pocket_pickup_feedback"),
            ("FAV_AUTO_UNLOAD", "set_unloadable", "pocket_unload_feedback"),
        ):
            body = handle.split('action == "' + action + '"', 1)[1].split("return true;", 1)[0]
            self.assertLess(body.index("settings." + setter), body.index("set_was_edited"))
            self.assertLess(body.index("set_was_edited"), body.index("speak_pocket_change"))
            self.assertIn("speak_pocket_change( " + speech + "( selected_pocket->settings ) );", body)
        self.assertIn("a11y::android::announce( message, 1 );", CPP)

    def test_command_and_context_menu_share_live_state_and_handler(self):
        self.assertIn("callback->describe_accessibility_action( action, selected, node );", UILIST)
        self.assertIn("node.value = action_value( action, pocket->settings );", CPP)
        self.assertIn("cmenu.entries.back().a11y_value = action_value( entry_action", CPP)
        self.assertIn("return handle_action( ctxt, actions[cmenu.ret], menu );", CPP)
        self.assertIn("handle_action( ctxt, ctxt.input_to_action( event ), menu )", CPP)
        self.assertNotIn("return key( ctxt, evlist.front()", CPP)
        self.assertIn('text.append(". ").append(node.value);', JAVA)

    def test_pocket_rows_refresh_and_headers_do_not_toggle(self):
        self.assertIn("refresh_reader_values( menu );", CPP)
        self.assertIn("menu->entries[i].a11y_value = pocket_state_summary( pocket->settings );", CPP)
        self.assertIn("pocket_selector.entries.back().a11y_value = pocket_state_summary", CPP)
        describe = section("void pocket_favorite_callback::describe_accessibility_action(",
                           "void pocket_favorite_callback::refresh_reader_values(")
        self.assertIn("const item_pocket *pocket = pocket_at( selected );", describe)
        self.assertIn("node.enabled = false;", describe)
        self.assertIn('node.actions = { "focus" };', describe)
        self.assertIn("item_pocket *selected_pocket = pocket_at( menu->selected );", CPP)

    def test_related_settings_report_results_and_keep_clear_semantics(self):
        for message in ("Editing pocket allow list", "Editing pocket block list",
                        "Pocket preset applied.", "Pocket filters and priority cleared.",
                        "Pocket contents added to the allow list.",
                        "No new pocket contents to add to the allow list."):
            self.assertIn('_("' + message + '"', CPP.replace('_( "', '_("'))
            self.assertIn('msgid "' + message + '"', VI)
        self.assertIn("listed_itypes.count( selected_id ) != 0", CPP)
        self.assertIn("listed_cat.count( id ) != 0", CPP)
        self.assertIn("clear() resets filters, preset name and priority, not the toggles.", CPP)

    def test_vietnamese_toggle_values_and_outcomes(self):
        for msgid, msgstr in (
            ("Currently on", "Đang bật"), ("Currently off", "Đang tắt"),
            ("Pocket auto pickup: %s.", "Tự động nhặt đồ vào túi này: %s."),
            ("Pocket auto unload: %s.", "Tự động dỡ đồ khỏi túi này: %s."),
        ):
            self.assertIn('msgid "' + msgid + '"\nmsgstr "' + msgstr + '"', VI)


if __name__ == "__main__":
    unittest.main()
