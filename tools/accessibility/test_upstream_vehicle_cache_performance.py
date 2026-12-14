"""Source contracts for the upstream vehicle cache optimization."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def source(path):
    return (ROOT / path).read_text(encoding="utf-8")


class VehicleCachePerformanceTest(unittest.TestCase):
    def test_monster_planning_checks_motion_once_per_turn(self):
        turn = source("src/do_turn.cpp").split("void monmove()", 1)[1]
        scan = "const bool moving_vehicles = m.has_moving_vehicles();"
        self.assertLess(turn.index(scan), turn.index("for( monster &critter"))
        self.assertEqual(turn.count(scan), 1)
        self.assertIn("critter.plan( moving_vehicles );", turn)
        plan = source("src/monmove.cpp")
        guard = "!mon_plan.target && check_moving_vehicles &&"
        self.assertLess(plan.index(guard), plan.index("here.get_moving_vehicle_targets("))
        self.assertIn("!get_pathfinding_settings().avoid_dangerous_fields", plan)
        self.assertIn("void plan( bool check_moving_vehicles = true );", source("src/monster.h"))

    def test_cache_filters_and_target_priority(self):
        native = source("src/map.cpp").split("void map::for_noisy_vehicle(", 1)[1]
        self.assertIn("get_cache_lazy( z )", native)
        self.assertIn("v != nullptr && v->vehicle_noise > 0", native)
        self.assertIn("v != nullptr && v->is_moving()", native)
        self.assertNotIn("get_vehicles()", native)
        target = source("src/map_vehicle.cpp").split("map::get_moving_vehicle_targets(", 1)[1]
        target = target.split("// 3D vehicle functions", 1)[0]
        self.assertIn("get_cache_lazy( zlev )", target)
        self.assertIn("z.attitude_to( *driver ) != Creature::Attitude::HOSTILE", target)
        self.assertIn("if( !z.sees( *this, vppos ) )", target)
        self.assertIn("return !priority.empty() ? priority : visible;", target)
        self.assertNotIn("get_vehicles()", target)

    def test_external_engine_sound_keeps_distance_volume_and_direction(self):
        sound = source("src/sounds.cpp").split("void sfx::do_vehicle_exterior_engine_sfx()", 1)[1]
        sound = sound.split("\nvoid sfx::", 1)[0]
        self.assertIn("here.for_noisy_vehicle(", sound)
        self.assertIn("sound_distance( player_pos, v.pos_bub( here ) )", sound)
        self.assertIn("128 * noise_factor / veh->vehicle_noise", sound)
        self.assertIn("get_heard_angle( veh->pos_bub( here ) )", sound)
        self.assertIn("fade_audio_channel( ch, 300 );", sound)
        self.assertIn("if( !MIX_TrackPlaying( track ) || MIX_GetTrackFadeFrames( track ) != 0 )",
                      source("src/sound_backend_sdl3.cpp"))


if __name__ == "__main__":
    unittest.main()
