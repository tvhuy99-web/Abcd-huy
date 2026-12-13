#include "avatar.h"
#include "bodypart.h"
#include "cata_catch.h"
#include "enums.h"
#include "item.h"
#include "player_helpers.h"
#include "type_id.h"

static const bodypart_str_id body_part_head( "head" );

static const itype_id itype_test_eoc_armor_suit( "test_eoc_armor_suit" );
static const itype_id itype_test_hazmat_hat( "test_hazmat_hat" );

TEST_CASE( "limb_type_coverage_respects_existing_body_parts", "[armor][bodypart]" )
{
    clear_avatar();
    avatar &who = get_avatar();
    const item hat( itype_test_hazmat_hat );
    const item suit( itype_test_eoc_armor_suit );

    REQUIRE( who.get_all_body_parts_of_type( bp_type::head ).size() == 1 );
    REQUIRE( who.get_all_body_parts_of_type( bp_type::arm ).size() == 2 );
    REQUIRE( who.get_all_body_parts_of_type( bp_type::tail ).empty() );

    CHECK( who.get_only_body_part_of_type( bp_type::head ) == body_part_head );
    CHECK( hat.covers( who, bp_type::head ) );
    CHECK_FALSE( hat.covers( who, bp_type::arm ) );
    CHECK_FALSE( hat.covers( who, bp_type::tail ) );
    CHECK( suit.covers( who, bp_type::arm ) );
    CHECK_FALSE( suit.covers( who, bp_type::head ) );
    CHECK_FALSE( suit.covers( who, bp_type::tail ) );
}
