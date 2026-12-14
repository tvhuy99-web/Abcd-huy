"""Protect variable loading and existing reader-compatible EOC semantics."""

from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2] / "src"


class UpstreamVariableLoading(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.condition = (ROOT / "condition.cpp").read_text("utf-8")
        cls.header = (ROOT / "condition.h").read_text("utf-8")
        cls.talk = (ROOT / "npctalk.cpp").read_text("utf-8")

    def test_deprecated_loader_removed(self):
        for source in (self.condition, self.header, self.talk):
            self.assertNotIn("read_var_info(", source)

    def test_required_location_reports_member_name(self):
        for field in ("loc_1", "loc_2", "loc"):
            self.assertIn('mandatory( jo, false, "' + field + '",', self.condition)
        self.assertIn('mandatory( jo, false, "target_var", target_var );', self.talk)

    def test_query_tile_retains_translatable_prompt(self):
        query = self.talk.split("talk_effect_fun_t::func f_query_tile(", 1)[1].split(
            "talk_effect_fun_t::func f_query_omt(", 1)[0]
        self.assertIn('mandatory( jo, false, "target_var", target_var );', query)
        self.assertIn("translation_or_var message;", query)
        self.assertIn('optional( jo, false, "message", message );', query)
        self.assertIn("message.evaluate( d ).translated()", query)

    def test_run_eocs_location_selector_precedes_talker(self):
        body = self.talk.split("talk_effect_fun_t::func f_run_eocs(", 1)[1].split(
            "talk_effect_fun_t::func f_run_eoc_selector(", 1)[0]
        for actor in ("alpha", "beta"):
            loc = 'optional( jo, false, "' + actor + '_loc", ' + actor + '_loc );'
            guard = "if( !" + actor + "_loc ) {"
            talker = 'optional( jo, false, "' + actor + '_talker", ' + actor + '_var );'
            self.assertLess(body.index(loc), body.index(guard))
            self.assertLess(body.index(guard), body.index(talker))
            self.assertIn(guard + "\n        " + talker + "\n    }", body)


if __name__ == "__main__":
    unittest.main()
