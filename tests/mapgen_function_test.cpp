#include <string>

#include "cata_catch.h"
#include "mapgen.h"
#include "type_id.h"

static const oter_str_id oter_sewer_es( "sewer_es" );
static const oter_str_id oter_sewer_esw( "sewer_esw" );
static const oter_str_id oter_sewer_ew( "sewer_ew" );
static const oter_str_id oter_sewer_ne( "sewer_ne" );
static const oter_str_id oter_sewer_nes( "sewer_nes" );
static const oter_str_id oter_sewer_nesw( "sewer_nesw" );
static const oter_str_id oter_sewer_new( "sewer_new" );
static const oter_str_id oter_sewer_ns( "sewer_ns" );
static const oter_str_id oter_sewer_nsw( "sewer_nsw" );
static const oter_str_id oter_sewer_sw( "sewer_sw" );
static const oter_str_id oter_sewer_wn( "sewer_wn" );

static bool sewer_connects_to( const oter_id &there, int dir )
{
    switch( dir ) {
        // South
        case 2:
            if( there == oter_sewer_ns || there == oter_sewer_es || there == oter_sewer_sw ||
                there == oter_sewer_nes || there == oter_sewer_nsw || there == oter_sewer_esw ||
                there == oter_sewer_nesw ) {
                return true;
            }
            return false;
        // West
        case 3:
            if( there == oter_sewer_ew || there == oter_sewer_sw || there == oter_sewer_wn ||
                there == oter_sewer_new || there == oter_sewer_nsw || there == oter_sewer_esw ||
                there == oter_sewer_nesw ) {
                return true;
            }
            return false;
        // North
        case 0:
            if( there == oter_sewer_ns || there == oter_sewer_ne || there == oter_sewer_wn ||
                there == oter_sewer_nes || there == oter_sewer_new || there == oter_sewer_nsw ||
                there == oter_sewer_nesw ) {
                return true;
            }
            return false;
        // East
        case 1:
            if( there == oter_sewer_ew || there == oter_sewer_ne || there == oter_sewer_es ||
                there == oter_sewer_nes || there == oter_sewer_new || there == oter_sewer_esw ||
                there == oter_sewer_nesw ) {
                return true;
            }
            return false;
        default:
            return false;
    }
}

TEST_CASE( "connects_to", "[mapgen][connects]" )
{
    // sewer_connects_to returns true if a given oter connects to a given cardinal
    // compass direction, identified by an integer, clockwise from 0:North

    int north = 0;
    int east = 1;
    int south = 2;
    int west = 3;

    // oter suffixes must be one of the following (order matters):
    // ne, ns, es, nes, wn, ew, new, sw, nsw, esw, nesw

    SECTION( "two-way connections" ) {
        // North/South
        CHECK( sewer_connects_to( oter_id( "sewer_ns" ), north ) );
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_ns" ), east ) );
        CHECK( sewer_connects_to( oter_id( "sewer_ns" ), south ) );
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_ns" ), west ) );

        // East/West
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_ew" ), north ) );
        CHECK( sewer_connects_to( oter_id( "sewer_ew" ), east ) );
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_ew" ), south ) );
        CHECK( sewer_connects_to( oter_id( "sewer_ew" ), west ) );

        // North/East
        CHECK( sewer_connects_to( oter_id( "sewer_ne" ), north ) );
        CHECK( sewer_connects_to( oter_id( "sewer_ne" ), east ) );
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_ne" ), south ) );
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_ne" ), west ) );

        // East/South
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_es" ), north ) );
        CHECK( sewer_connects_to( oter_id( "sewer_es" ), east ) );
        CHECK( sewer_connects_to( oter_id( "sewer_es" ), south ) );
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_es" ), west ) );

        // South/West
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_sw" ), north ) );
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_sw" ), east ) );
        CHECK( sewer_connects_to( oter_id( "sewer_sw" ), south ) );
        CHECK( sewer_connects_to( oter_id( "sewer_sw" ), west ) );

        // West/North
        CHECK( sewer_connects_to( oter_id( "sewer_wn" ), north ) );
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_wn" ), east ) );
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_wn" ), south ) );
        CHECK( sewer_connects_to( oter_id( "sewer_wn" ), west ) );
    }

    SECTION( "three-way connections" ) {
        // North/East/South
        CHECK( sewer_connects_to( oter_id( "sewer_nes" ), north ) );
        CHECK( sewer_connects_to( oter_id( "sewer_nes" ), east ) );
        CHECK( sewer_connects_to( oter_id( "sewer_nes" ), south ) );
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_nes" ), west ) );

        // East/South/West
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_esw" ), north ) );
        CHECK( sewer_connects_to( oter_id( "sewer_esw" ), east ) );
        CHECK( sewer_connects_to( oter_id( "sewer_esw" ), south ) );
        CHECK( sewer_connects_to( oter_id( "sewer_esw" ), west ) );

        // South/West/North
        CHECK( sewer_connects_to( oter_id( "sewer_nsw" ), north ) );
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_nsw" ), east ) );
        CHECK( sewer_connects_to( oter_id( "sewer_nsw" ), south ) );
        CHECK( sewer_connects_to( oter_id( "sewer_nsw" ), west ) );

        // West/North/East
        CHECK( sewer_connects_to( oter_id( "sewer_new" ), north ) );
        CHECK( sewer_connects_to( oter_id( "sewer_new" ), east ) );
        CHECK_FALSE( sewer_connects_to( oter_id( "sewer_new" ), south ) );
        CHECK( sewer_connects_to( oter_id( "sewer_new" ), west ) );
    }

    SECTION( "four-way connections" ) {
        // North/East/South/West
        CHECK( sewer_connects_to( oter_id( "sewer_nesw" ), north ) );
        CHECK( sewer_connects_to( oter_id( "sewer_nesw" ), east ) );
        CHECK( sewer_connects_to( oter_id( "sewer_nesw" ), south ) );
        CHECK( sewer_connects_to( oter_id( "sewer_nesw" ), west ) );
    }
}

TEST_CASE( "mapgen_omt_alias_registration", "[mapgen]" )
{
    // These OMTs are loaded from TEST_DATA via the normal JSON loader.
    CHECK( has_mapgen_for( "test_pp_riot_building" ) );
    CHECK( has_mapgen_for( "test_pp_field_building" ) );
    CHECK( has_mapgen_for( "test_pp_field_and_flag_building" ) );
    CHECK( has_mapgen_for( "test_pp_field_inherit_child" ) );
    CHECK( has_mapgen_for( "test_pp_field_building_upper" ) );
    CHECK( has_mapgen_for( "test_mapgen_legacy_primary" ) );
    CHECK( has_mapgen_for( "test_mapgen_legacy_alias" ) );
}
