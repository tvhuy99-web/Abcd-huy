"""Keep retired fuel payment separate from working pumps and saved hacking actors."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class LegacyGasPaymentRemoval(unittest.TestCase):
    def test_console_is_inert_but_keeps_its_id_and_bash_result(self):
        path = ROOT / "data/json/furniture_and_terrain/furniture-tools.json"
        entries = {entry.get("id"): entry for entry in json.loads(path.read_text("utf-8"))}
        console = entries["f_aut_gas_console"]
        self.assertNotIn("examine_action", console)
        self.assertNotIn("ALARMED", console["flags"])
        self.assertEqual(console["bash"]["furn_set"], "f_aut_gas_console_o")
        self.assertIn("f_aut_gas_console_o", entries)
        self.assertIn("Inoperable due to loss of power", console["description"])
        terrain = ROOT / "data/json/furniture_and_terrain/terrain-manufactured.json"
        pumps = json.loads(terrain.read_text("utf-8"))
        for pump_id in ("t_gas_pump", "t_diesel_pump"):
            pump = next(entry for entry in pumps if entry.get("id") == pump_id)
            self.assertEqual(pump["examine_action"], "gaspump")

    def test_no_payment_entrypoints_or_persisted_pump_selection(self):
        for file in ("iexamine.cpp", "iexamine.h", "activity_actor.cpp", "inventory_ui.cpp", "uistate.h"):
            source = (ROOT / "src" / file).read_text("utf-8")
            for obsolete in ("pay_gas", "ags_pay_gas_selected_pump", "getGasPumpByNumber",
                             "getNearFilledGasTank", "toPumpFuel", "hack_type::GAS"):
                self.assertNotIn(obsolete, source, file)
        ui = (ROOT / "src/inventory_ui.cpp").read_text("utf-8")
        self.assertIn("jo.allow_omitted_members();", ui)
        examine = (ROOT / "src/iexamine.cpp").read_text("utf-8")
        self.assertIn("void iexamine::gaspump(", examine)
        self.assertIn("liquid_handler::handle_liquid( loc, nullptr, 1 );", examine)

    def test_hacking_old_activity_cancels_before_tool_or_alarm(self):
        source = (ROOT / "src/activity_actor.cpp").read_text("utf-8")
        actor = source.split("void hacking_activity_actor::finish(", 1)[1].split(
            "void bookbinder_copy_activity_actor::start(", 1)[0]
        guard = actor.split("switch( hack_attempt( who, tool ) )", 1)[0]
        self.assertIn("type == hack_type::NONE || !tool", guard)
        self.assertIn("act.set_to_null();", guard)
        self.assertIn("return;", guard)
        self.assertIn('jsout.member( "tool", tool );', actor)
        self.assertIn("if( !jsin.test_null() )", actor)
        self.assertIn('data.read( "tool", actor.tool );', actor)
        self.assertIn("hack_type::SAFE", actor)
        self.assertIn("hack_type::DOOR", actor)


if __name__ == "__main__":
    unittest.main()
