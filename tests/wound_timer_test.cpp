#include <optional>
#include <string>
#include <vector>

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_catch.h"
#include "damage.h"
#include "flexbuffer_json.h"
#include "item.h"
#include "json_loader.h"
#include "player_helpers.h"
#include "type_id.h"
#include "wound.h"

static const bodypart_str_id body_part_eyes_bionic_basic( "eyes_bionic_basic" );
static const bodypart_str_id body_part_head_bionic_basic( "head_bionic_basic" );

static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );

static const flag_id json_flag_MAIN_TIMER( "MAIN_TIMER" );
static const flag_id json_flag_NO_PASSIVE_PROGRESS( "NO_PASSIVE_PROGRESS" );

static const itype_id itype_tourniquet( "tourniquet" );

static const wound_type_id wound_bionic_wound_broken_base_frame( "bionic_wound_broken_base_frame" );
static const wound_type_id wound_bionic_wound_broken_circuit( "bionic_wound_broken_circuit" );
static const wound_type_id wound_bionic_wound_broken_hydraulics( "bionic_wound_broken_hydraulics" );
static const wound_type_id wound_bionic_wound_damaged_plate_bad( "bionic_wound_damaged_plate_bad" );
static const wound_type_id wound_cut_medium( "cut_medium" );
static const wound_type_id wound_emergency_cut_medium( "emergency_cut_medium" );
static const wound_type_id
wound_partial_bionic_wound_broken_cyberframe( "partial_bionic_wound_broken_cyberframe" );
static const wound_type_id
wound_partial_bionic_wound_damaged_plate_bad( "partial_bionic_wound_damaged_plate_bad" );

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
    // Mean duration: medium 2.75 days, small 3 days.
    CHECK( medium.get_hp_damage() == Approx( 20.f * 12.f / 23.f ) );
}

TEST_CASE( "explicit_wound_timer_changes_preserve_fractional_hp_and_filter", "[wound]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    wound injury;
    injury.deserialize( json_loader::from_string(
                            R"({"type":"bruise_small","healing_time":600,"healing_progress":240,"pain":5,"hp_damage":20.5})" ) );
    CHECK( injury.get_hp_damage() == Approx( 12.3f ) );
    wound_timer_filter filter;
    filter.whitelist_timer_flags = { json_flag_NO_PASSIVE_PROGRESS };
    CHECK( injury.advance_timers( &you, 60.f, filter, false ).seconds_used == Approx( 0.f ) );
    CHECK( injury.get_healing_progress() == Approx( 240.f ) );
    filter.whitelist_timer_flags = { json_flag_MAIN_TIMER };
    CHECK( injury.advance_timers( &you, 60.f, filter, false ).seconds_used == Approx( 60.f ) );
    CHECK( injury.get_healing_progress() == Approx( 300.f ) );
    CHECK( injury.get_hp_damage() == Approx( 10.25f ) );
    CHECK( injury.advance_timers( &you, -500.f, filter, false ).seconds_used == Approx( 300.f ) );
    CHECK( injury.get_healing_progress() == Approx( 0.f ) );
    CHECK( injury.get_hp_damage() == Approx( 20.5f ) );
}

TEST_CASE( "wound_timer_target_limit_prioritizes_damage_and_respects_bodypart", "[wound]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    you.remove_all_wounds();
    bodypart *arm = you.get_part( body_part_arm_l.id() );
    REQUIRE( arm != nullptr );
    wound small;
    small.deserialize( json_loader::from_string(
                           R"({"type":"bruise_small","healing_time":600,"healing_progress":0,"pain":5,"hp_damage":10})" ) );
    wound medium;
    medium.deserialize( json_loader::from_string(
                            R"({"type":"bruise_medium","healing_time":"infinite","healing_progress":0,"wound_progress_timer":["bruise_small",600],"pain":10,"hp_damage":30})" ) );
    arm->add_wound( small );
    arm->add_wound( medium );
    wound_timer_filter filter;
    filter.whitelist_timer_flags = { json_flag_MAIN_TIMER };
    const std::optional<std::vector<bodypart_id>> other = std::vector<bodypart_id> { body_part_arm_r.id() };
    CHECK( you.mod_wounds( 60.f, filter, 1, other ) == Approx( 0.f ) );
    const std::optional<std::vector<bodypart_id>> target = std::vector<bodypart_id> { body_part_arm_l.id() };
    CHECK( you.mod_wounds( 60.f, filter, 1, target ) == Approx( 60.f ) );
    REQUIRE( arm->get_wounds().size() == 2 );
    CHECK( arm->get_wounds()[0].get_healing_progress() == Approx( 0.f ) );
    CHECK( arm->get_wounds()[1].get_healing_progress() == Approx( 60.f ) );
}

TEST_CASE( "wound_timer_lookup_is_scoped_to_its_owning_type", "[wound]" )
{
    wound_type first;
    first.progress_timer.emplace_back();
    first.progress_timer.back().id = "shared_timer";
    first.progress_timer.back().chance = 25;

    wound_type second;
    second.progress_timer.emplace_back();
    second.progress_timer.back().id = "shared_timer";
    second.progress_timer.back().chance = 75;

    const wound_type_progress_timer *first_timer = first.find_progress_timer( "shared_timer" );
    const wound_type_progress_timer *second_timer = second.find_progress_timer( "shared_timer" );
    REQUIRE( first_timer != nullptr );
    REQUIRE( second_timer != nullptr );
    CHECK( first_timer == &first.progress_timer.front() );
    CHECK( second_timer == &second.progress_timer.front() );
    CHECK( first_timer->chance == 25 );
    CHECK( second_timer->chance == 75 );
    CHECK( first.find_progress_timer( "missing_timer" ) == nullptr );
}

TEST_CASE( "wound_save_discards_stale_timers_without_resetting_valid_progress", "[wound][save]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    wound injury;
    injury.deserialize( json_loader::from_string(
                            R"({"type":"bruise_small","pain":5,"hp_damage":20,"progress_timer":[)"
                            R"({"id":"missing_timer","duration":100,"progress":90},)"
                            R"({"id":"bruise_small_to_none_0","duration":600,"progress":240}]})" ) );
    REQUIRE( injury.progress_timer.size() == 1 );
    REQUIRE( injury.get_main_timer() != nullptr );
    CHECK( injury.get_healing_time() == 600_seconds );
    CHECK( injury.get_healing_progress() == Approx( 240.f ) );
    CHECK( injury.get_hp_damage() == Approx( 12.f ) );

    injury.progress_timer.front().id = "missing_timer";
    wound_timer_filter filter;
    filter.whitelist_timer_flags = { json_flag_MAIN_TIMER };
    CHECK( injury.get_main_timer() == nullptr );
    CHECK_FALSE( injury.matches_filter( filter ) );
    CHECK( injury.advance_timers( &you, 60.f, filter, false ).seconds_used == Approx( 0.f ) );

    injury.deserialize( json_loader::from_string(
                            R"({"type":"bruise_small","pain":5,"hp_damage":20,"progress_timer":[)"
                            R"({"id":"missing_timer","duration":100,"progress":90}]})" ) );
    REQUIRE( injury.progress_timer.size() == 1 );
    REQUIRE( injury.get_main_timer() != nullptr );
    CHECK( injury.get_healing_progress() == Approx( 0.f ) );

    injury.deserialize( json_loader::from_string(
                            R"({"type":"missing_test_wound_type","pain":5,"hp_damage":20,"progress_timer":[)"
                            R"({"id":"missing_timer","duration":100,"progress":90}]})" ) );
    CHECK_FALSE( injury.type.is_valid() );
    CHECK( injury.progress_timer.empty() );
    CHECK( injury.get_main_timer() == nullptr );
    CHECK_FALSE( injury.matches_filter( filter ) );
    CHECK( injury.advance_timers( &you, 60.f, filter, false ).seconds_used == Approx( 0.f ) );
}

TEST_CASE( "tourniquet_pseudo_cover_only_applies_to_selected_limb", "[wound][item]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    item tq( itype_tourniquet );
    CHECK_FALSE( tq.get_pseudo_cover_location().has_value() );
    tq.set_var( "location", "arm_l" );
    REQUIRE( tq.get_pseudo_cover_location().has_value() );
    CHECK( *tq.get_pseudo_cover_location() == body_part_arm_l );
    CHECK( tq.covers( body_part_arm_l.id() ) );
    CHECK_FALSE( tq.covers( body_part_arm_r.id() ) );
    CHECK( tq.get_encumber( you, body_part_arm_l.id() ) == 70 );
    CHECK( tq.get_encumber( you, body_part_arm_r.id() ) == 0 );
    tq.set_var( "location", "missing_test_bodypart" );
    CHECK_FALSE( tq.get_pseudo_cover_location().has_value() );
    tq.erase_var( "location" );
    CHECK_FALSE( tq.get_pseudo_cover_location().has_value() );
}

TEST_CASE( "branching_bionic_wounds_replace_at_most_one_injury", "[wound][bionic]" )
{
    dealt_damage_instance hit;
    hit.set_damage( damage_bash, 25 );
    bool progressed = false;
    for( int i = 0; i < 128; ++i ) {
        bodypart limb( body_part_eyes_bionic_basic );
        const wound plate( wound_bionic_wound_damaged_plate_bad, nullptr, body_part_eyes_bionic_basic,
                           20.f );
        limb.add_wound( plate );
        limb.add_or_worsen_wound( plate, nullptr, hit );
        const std::vector<wound> result = limb.get_wounds();
        REQUIRE_FALSE( result.empty() );
        CHECK( result.size() <= 2 );
        CHECK_FALSE( limb.has_wound( wound_bionic_wound_broken_hydraulics ) );
        if( !limb.has_wound( plate.type ) ) {
            progressed = true;
            REQUIRE( result.size() == 1 );
            CHECK( result.front().get_hp_damage() == Approx( 45.f ) );
            CHECK( result.front().type->severity == wound_severity::MAJOR );
        }
    }
    CHECK( progressed );
}

TEST_CASE( "acid_cannot_progress_bionic_plating_to_critical_frame_damage", "[wound][bionic]" )
{
    dealt_damage_instance hit;
    hit.set_damage( damage_acid, 25 );
    for( int i = 0; i < 64; ++i ) {
        bodypart full( body_part_eyes_bionic_basic );
        const wound circuit( wound_bionic_wound_broken_circuit, nullptr, body_part_eyes_bionic_basic,
                             25.f );
        full.add_wound( circuit );
        full.add_or_worsen_wound( circuit, nullptr, hit );
        CHECK_FALSE( full.has_wound( wound_bionic_wound_broken_base_frame ) );

        bodypart partial( body_part_head_bionic_basic );
        const wound plate( wound_partial_bionic_wound_damaged_plate_bad, nullptr,
                           body_part_head_bionic_basic, 20.f );
        partial.add_wound( plate );
        partial.add_or_worsen_wound( plate, nullptr, hit );
        CHECK_FALSE( partial.has_wound( wound_partial_bionic_wound_broken_cyberframe ) );
    }
}
