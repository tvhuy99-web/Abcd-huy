#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_catch.h"
#include "json_loader.h"
#include "player_helpers.h"
#include "type_id.h"
#include "wound.h"

static const bodypart_str_id body_part_arm_l( "arm_l" );
static const wound_type_id wound_cut_medium( "cut_medium" );
static const wound_type_id wound_emergency_cut_medium( "emergency_cut_medium" );

TEST_CASE( "legacy_wound_timers_preserve_elapsed_progress", "[wound][save]" )
{
    wound healed;
    healed.deserialize( json_loader::from_string(
                            R"({"type":"bruise_small","healing_time":600,"healing_progress":240,"wound_progress_timer":null,"pain":5,"hp_damage":20})" ) );
    REQUIRE( healed.progress_timer.size() == 1 );
    CHECK( healed.get_healing_time() == 600_seconds );
    CHECK( healed.get_healing_progress() == Approx( 240.f ) );
    CHECK( healed.healing_percentage() == Approx( 0.4f ) );

    wound clotting;
    clotting.deserialize( json_loader::from_string(
                              R"({"type":"emergency_cut_medium","healing_time":"infinite","healing_progress":30,"wound_progress_timer":["cut_medium",120],"pain":10,"hp_damage":20})" ) );
    REQUIRE( clotting.progress_timer.size() == 1 );
    CHECK( clotting.progress_timer.front().duration == 120_seconds );
    CHECK( clotting.progress_timer.front().progress == Approx( 30.f ) );
    CHECK( clotting.get_main_timer() == nullptr );
    CHECK( clotting.get_hp_damage() == 20 );
}

TEST_CASE( "wound_timer_update_handles_adjacent_erasures_and_replacements", "[wound]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    bodypart limb( body_part_arm_l );
    wound clotting( wound_emergency_cut_medium, &you, body_part_arm_l, 20 );
    REQUIRE( clotting.progress_timer.size() == 1 );
    clotting.progress_timer.front().duration = 1_seconds;
    limb.add_wound( clotting );
    limb.add_wound( clotting );
    limb.update_wounds( you, 1_seconds );
    REQUIRE( limb.get_wounds().size() == 2 );
    for( const wound &wd : limb.get_wounds() ) {
        CHECK( wd.type == wound_cut_medium );
        CHECK( wd.get_hp_damage() == 20 );
    }
}

TEST_CASE( "wounds_without_main_timers_are_safe_to_compare", "[wound]" )
{
    wound first;
    first.deserialize( json_loader::from_string(
                           R"({"type":"cut_medium","progress_timer":[],"pain":10,"hp_damage":20})" ) );
    REQUIRE( first.get_main_timer() == nullptr );
    CHECK( first.healing_percentage() == Approx( 0.f ) );
    CHECK( first == first );
    CHECK( first.get_hp_damage() == 20 );
}

TEST_CASE( "intermediate_healing_stage_does_not_erase_reserved_damage", "[wound]" )
{
    wound medium;
    medium.deserialize( json_loader::from_string(
                            R"({"type":"bruise_medium","healing_time":"infinite","healing_progress":600,"wound_progress_timer":["bruise_small",600],"pain":10,"hp_damage":20})" ) );
    REQUIRE( medium.get_main_timer() != nullptr );
    CHECK( medium.healing_percentage() == Approx( 1.f ) );
    CHECK( medium.get_hp_damage() == 20 );
}
