#include <string>
#include <vector>

#include "bodypart.h"
#include "cata_catch.h"
#include "flexbuffer_json.h"
#include "json_loader.h"
#include "type_id.h"
#include "wound.h"

static const bodypart_str_id body_part_torso_bionic_basic( "torso_bionic_basic" );
static const bodypart_str_id body_part_torso_bionic_basic_heavy( "torso_bionic_basic_heavy" );

TEST_CASE( "armored_bodypart_id_migration_preserves_saved_state", "[bionics][wound][save]" )
{
    bodypart part( body_part_torso_bionic_basic );
    part.set_hp_max( 150 );
    part.set_hp_cur( 81 );
    part.set_damage_bandaged( 7 );
    part.set_damage_disinfected( 3 );
    wound injury;
    injury.deserialize( json_loader::from_string(
                            R"({"type":"bruise_small","healing_time":600,"healing_progress":240,"wound_progress_timer":null,"pain":5,"hp_damage":20})" ) );
    part.add_wound( injury );
    REQUIRE( part.get_wounds().size() == 1 );
    part.migrate_id( body_part_torso_bionic_basic_heavy );
    CHECK( part.get_id() == body_part_torso_bionic_basic_heavy.id() );
    CHECK( part.get_hp_max() == 150 );
    CHECK( part.get_hp_cur() == 81 );
    CHECK( part.get_damage_bandaged() == 7 );
    CHECK( part.get_damage_disinfected() == 3 );
    REQUIRE( part.get_wounds().size() == 1 );
    CHECK( part.get_wounds().front().get_healing_progress() == Approx( 240.f ) );
    CHECK( part.get_wounds().front().healing_percentage() == Approx( 0.4f ) );
}
