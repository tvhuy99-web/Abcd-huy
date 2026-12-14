#include "do_turn.h"

#if defined(EMSCRIPTEN)
#include <emscripten.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <ratio>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "a11y_android.h"
#include "a11y_runtime.h"
#include "a11y_semantics.h"
#include "a11y_world.h"
#include "action.h"
#include "activity_type.h"
#include "avatar.h"
#include "bionics.h"
#include "cached_options.h"
#include "calendar.h"
#ifdef TILES
#include "cata_imgui.h"
#endif
#include "cata_variant.h"
#include "clzones.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "debug.h"
#include "debug_capture.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field.h"
#include "game.h"
#include "game_constants.h"
#include "gamemode.h"
#include "help.h"
#include "input.h"
#include "input_context.h"
#include "item_wakeup.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "memorial_logger.h"
#include "messages.h"
#include "mission.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "popup.h"
#include "rng.h"
#include "scent_map.h"
#include "sdlsound.h"
#include "simple_pathfinding.h"
#include "sounds.h"
#include "stats_tracker.h"
#include "string_formatter.h"
#include "timed_event.h"
#include "translations.h"
#include "type_id.h"
#include "ui_manager.h"
#include "uilist.h"
#include "units.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "weather.h"
#include "worldfactory.h"

static const activity_id ACT_AUTODRIVE( "ACT_AUTODRIVE" );
static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );
static const activity_id ACT_MIGRATION_CANCEL( "ACT_MIGRATION_CANCEL" );
static const activity_id ACT_OPERATION( "ACT_OPERATION" );

static const bionic_id bio_alarm( "bio_alarm" );

static const efftype_id effect_controlled( "controlled" );
static const efftype_id effect_npc_suspend( "npc_suspend" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_sleep( "sleep" );

static const event_statistic_id event_statistic_last_words( "last_words" );

static const json_character_flag json_flag_NO_SCENT( "NO_SCENT" );

static const trait_id trait_HAS_NEMESIS( "HAS_NEMESIS" );

#if defined(__ANDROID__)
extern std::map<std::string, std::list<input_event>> quick_shortcuts_map;
extern bool add_best_key_for_action_to_quick_shortcuts( action_id action,
        const std::string &category, bool back );
#endif

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

namespace turn_handler
{
bool cleanup_at_end()
{
    avatar &u = get_avatar();
    if( g->uquit == QUIT_DIED || g->uquit == QUIT_SUICIDE ) {
        // Put (non-hallucinations) into the overmap so they are not lost.
        for( monster &critter : g->all_monsters() ) {
            g->despawn_monster( critter );
        }
        // if player has "hunted" trait, remove their nemesis monster on death
        if( u.has_trait( trait_HAS_NEMESIS ) ) {
            overmap_buffer.remove_nemesis();
        }
        // Reset NPC factions and disposition
        g->reset_npc_dispositions();
        // Save the factions', missions and set the NPC's overmap coordinates
        // Npcs are saved in the overmap.
        g->save_factions_missions_npcs(); //missions need to be saved as they are global for all saves.

        // and the overmap, and the local map.
        g->save_maps(); //Omap also contains the npcs who need to be saved.

        //save achievements entry
        g->save_achievements();

        g->death_screen();
        std::chrono::seconds time_since_load =
            std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - g->time_of_last_load );
        std::chrono::seconds total_time_played = g->time_played_at_last_load + time_since_load;
        get_event_bus().send<event_type::game_over>( total_time_played );
        // Struck the save_player_data here to forestall Weirdness
        g->move_save_to_graveyard();
        g->write_memorial_file( g->stats().value_of( event_statistic_last_words )
                                .get<cata_variant_type::string>() );
        get_memorial().clear();
        if( a11y::enabled() ) {
            // R20.4: exporting and removing the dead character's save is
            // entirely automatic and was silent: the memorial file was
            // written and the save moved to the graveyard folder with
            // no spoken trace either happened.
            a11y::announce_game_message(
                _( "Your character's memorial file was written, and the character's save was moved to the graveyard folder." ),
                false );
        }
        std::vector<std::string> characters = g->list_active_saves();
        // remove current player from the active characters list, as they are dead
        std::vector<std::string>::iterator curchar = std::find( characters.begin(),
                characters.end(), u.get_save_id() );
        if( curchar != characters.end() ) {
            characters.erase( curchar );
        }

        if( characters.empty() ) {
            bool queryDelete = false;
            bool queryReset = false;

            if( get_option<std::string>( "WORLD_END" ) == "query" ) {
                bool decided = false;
                std::string buffer = _( "Warning: NPC interactions and some other global flags "
                                        "will not all reset when starting a new character in an "
                                        "already-played world.  This can lead to some strange "
                                        "behavior.\n\n"
                                        "Are you sure you wish to keep this world?"
                                      );

                while( !decided ) {
                    uilist smenu;
                    smenu.allow_cancel = false;
                    smenu.addentry( 0, true, 'r', "%s", _( "Reset world" ) );
                    smenu.addentry( 1, true, 'd', "%s", _( "Delete world" ) );
                    smenu.addentry( 2, true, 'k', "%s", _( "Keep world" ) );
                    smenu.query();

                    switch( smenu.ret ) {
                        case 0:
                            queryReset = true;
                            decided = true;
                            break;
                        case 1:
                            queryDelete = true;
                            decided = true;
                            break;
                        case 2:
                            decided = query_yn( buffer );
                            break;
                    }
                }
            }

            if( queryDelete || get_option<std::string>( "WORLD_END" ) == "delete" ) {
                const std::string ended_world_name = world_generator->active_world->world_name;
                world_generator->delete_world( ended_world_name, true );
                if( a11y::enabled() ) {
                    // R20.4: when the WORLD_END option deletes the world
                    // automatically there was no spoken result at all;
                    // name the outcome like the main-menu deletion does.
                    popup( _( "World \"%s\" deleted." ), ended_world_name );
                }
            } else if( queryReset || get_option<std::string>( "WORLD_END" ) == "reset" ) {
                const std::string ended_world_name = world_generator->active_world->world_name;
                world_generator->delete_world( ended_world_name, false );
                if( a11y::enabled() ) {
                    popup( _( "World \"%s\" reset. All of its saves were removed." ),
                           ended_world_name );
                }
            }
        } else if( get_option<std::string>( "WORLD_END" ) != "keep" ) {
            std::string tmpmessage;
            for( auto &character : characters ) {
                tmpmessage += "\n  ";
                tmpmessage += character;
            }
            popup( _( "World retained.  Characters remaining:%s" ), tmpmessage );
        }
        if( g->gamemode ) {
            g->gamemode = std::make_unique<special_game>(); // null gamemode or something..
        }
    }

    //Reset any offset due to driving
    g->set_driving_view_offset( point_rel_ms::zero );

    //clear all sound channels
    sfx::fade_audio_channel( sfx::channel::any, 300 );
    sfx::fade_audio_group( sfx::group::weather, 300 );
    sfx::fade_audio_group( sfx::group::time_of_day, 300 );
    sfx::fade_audio_group( sfx::group::context_themes, 300 );
    sfx::fade_audio_group( sfx::group::low_stamina, 300 );

    zone_manager::get_manager().clear();

    MAPBUFFER.clear();
    overmap_buffer.clear();

#if defined(__ANDROID__)
    quick_shortcuts_map.clear();
#endif
    return true;
}

} // namespace turn_handler

namespace
{
struct blocking_activity_reader_state {
    std::unique_ptr<input_context> context;
    std::unique_ptr<a11y::screen_scope> reader;
    bool reader_is_autodrive = false;
};

blocking_activity_reader_state &blocking_activity_reader()
{
    static blocking_activity_reader_state state;
    return state;
}
} // namespace

void close_blocking_activity_reader()
{
    blocking_activity_reader_state &state = blocking_activity_reader();
    state.reader.reset();
    state.context.reset();
    state.reader_is_autodrive = false;
}

void handle_key_blocking_activity()
{
    if( test_mode ) {
        close_blocking_activity_reader();
        return;
    }
    avatar &u = get_avatar();
    // ACT_AUTODRIVE's blocked/paused branch deliberately sets moves to 0.
    // Character::process_activity() only calls its actor while moves > 0;
    // without this explicit game-thread pump, Android Resume/Cancel can
    // remain in the JNI mailbox forever while the activity input UI waits.
    // Only service a pending explicit request and never add a movement turn.
    if( a11y::enabled() && u.get_moves() <= 0 && u.activity &&
        u.activity.id() == ACT_AUTODRIVE && a11y::android::travel_control_pending() ) {
        u.activity.do_turn( u );
    }
    // If an interrupted activity vanished without the usual finish/cancel
    // callback, do not leave a stale full-screen blocked-route panel.
    if( !u.activity && !u.has_destination() &&
        a11y::android::travel_state() != 0 ) {
        a11y::android::reset_travel_control();
    }
    const bool has_unfinished_activity = u.activity && (
            u.activity.id()->based_on() == based_on_type::NEITHER
            || u.activity.moves_left > 0 );
    if( has_unfinished_activity || u.has_destination() ) {
        blocking_activity_reader_state &state = blocking_activity_reader();
        if( !state.context ) {
            state.context = std::make_unique<input_context>( get_default_mode_input_context() );
        }
        input_context &ctxt = *state.context;
        // ACT_AUTODRIVE is gameplay ownership, not an activity *screen*.
        // Keep the car in the ordinary Drive reader so native blocked-input
        // handling cannot replace it with "Activity in progress".
        const bool drive_reader = u.activity && u.activity.id() == ACT_AUTODRIVE &&
                                  u.in_vehicle && u.controlling_vehicle;
        if( a11y::enabled() ) {
            if( state.reader && drive_reader != state.reader_is_autodrive ) {
                state.reader.reset();
            }
            if( !state.reader ) {
                state.reader_is_autodrive = drive_reader;
                state.reader = std::make_unique<a11y::screen_scope>(
                                   &ctxt, drive_reader ? "DEFAULTMODE" : "activity",
                []( const a11y::semantic_intent & intent ) -> std::optional<std::string> {
                    if( intent.action == "cancel" )
                    {
                        const avatar &player = get_avatar();
                        if( player.activity.is_interruptible_with_kb() || player.has_destination() ) {
                            return "pause";
                        }
                    } else if( intent.action == "activate" )
                    {
                        const avatar &driver = get_avatar();
                        if( driver.activity && driver.activity.id() == ACT_AUTODRIVE &&
                            intent.node == "control_vehicle" ) {
                            // Holding a finger continues to open the native
                            // vehicle menu, including its final Gesture Guide.
                            g->control_vehicle( std::nullopt );
                            return std::string( "TIMEOUT" );
                        }
                        if( driver.activity &&
                            driver.activity.id() == ACT_AUTODRIVE &&
                            intent.node.rfind( "reader:", 0 ) == 0 ) {
                            // The activity owns the game-thread vehicle.
                            // Allow only read-only scans/coordinates and the
                            // original horn. No steering, throttle or engine
                            // actions can interfere with autonomous routing.
                            if( intent.node.rfind( "reader:scan:vehicle:", 0 ) == 0 ) {
                                a11y::announce_vehicle_relative_scan( intent.node.substr(
                                        std::string( "reader:scan:vehicle:" ).size() ) );
                                return std::string( "TIMEOUT" );
                            }
                            if( intent.node == "reader:coordinates" ) {
                                a11y::announce_player_coordinates();
                                return std::string( "TIMEOUT" );
                            }
                            if( intent.node == "reader:vehicle:horn" ) {
                                map &here = get_map();
                                const optional_vpart_position seat =
                                    here.veh_at( driver.pos_bub( here ) );
                                if( seat && seat->vehicle().player_in_control( here, driver ) &&
                                    seat->vehicle().has_part( "HORN" ) ) {
                                    seat->vehicle().honk_horn( here, true );
                                }
                                return std::string( "TIMEOUT" );
                            }
                            return std::nullopt;
                        }
                        return intent.node;
                    }
                    return std::nullopt;
                } );
            }
            if( drive_reader ) {
                // Reuse the already restricted ACT_AUTODRIVE documents and
                // real world:here row, but expose them as the normal World
                // screen. The activity remains alive ONLY on the game thread.
                a11y::semantic_snapshot drive = a11y::activity_snapshot( ctxt );
                drive.title = _( "World" );
                drive.summary.clear();
                drive.focus = "world:here";
                drive.nodes.erase( std::remove_if( drive.nodes.begin(), drive.nodes.end(),
                []( const a11y::semantic_node & node ) {
                    return node.id != "world:here" &&
                           node.id != "activity:autodrive" &&
                           node.id != "world:status" &&
                           node.id != "world:messages" &&
                           node.id != "world:character_detail" &&
                           node.id != "control_vehicle" &&
                           node.id != "reader:coordinates" &&
                           node.id.rfind( "reader:vehicle:", 0 ) != 0 &&
                           node.id.rfind( "reader:scan:vehicle:", 0 ) != 0;
                } ), drive.nodes.end() );
                for( std::size_t i = 0; i < drive.nodes.size(); ++i ) {
                    drive.nodes[i].position = i + 1;
                    drive.nodes[i].total = drive.nodes.size();
                }
                state.reader->update( std::move( drive ) );
            } else {
                state.reader->update( a11y::activity_snapshot( ctxt ) );
            }
        } else {
            state.reader.reset();
            state.reader_is_autodrive = false;
        }
        const std::string action = ctxt.handle_input( 0 );
        bool refresh = true;
        if( action == "pause" ) {
            if( u.activity.is_interruptible_with_kb() || u.has_destination() ) {
                const bool canceled = g->cancel_activity_query( _( "Confirm:" ) );
                if( canceled && a11y::enabled() ) {
                    // Report the engine's actual result, not the request:
                    // cancel_activity_query only returns true after it has
                    // canceled the activity (and possibly resumed a backlog
                    // one, which the next activity snapshot will describe).
                    // Declining the query announces nothing here -- the
                    // activity simply continues and its snapshot is
                    // unchanged. This announcement is the completion of
                    // the reader's separate cancel intent; merely stopping
                    // speech never reaches this code path.
                    a11y::announce_game_message( _( "The activity was canceled." ), false );
                }
            }
        } else if( action == "zoom_in" ) {
            g->zoom_in();
            g->mark_main_ui_adaptor_resize();
        } else if( action == "zoom_out" ) {
            g->zoom_out();
            g->mark_main_ui_adaptor_resize();
        } else if( action == "player_data" ) {
            u.disp_info( true );
        } else if( action == "messages" ) {
            Messages::display_messages();
        } else if( action == "help" || action == "DISPLAY_HELP" ) {
            help_window hw;
            hw.show();
        } else if( action != "HELP_KEYBINDINGS" ) {
            refresh = false;
        }
        if( refresh ) {
            ui_manager::redraw();
            refresh_display();
        }
    } else {
        close_blocking_activity_reader();
        refresh_display();
        inp_mngr.pump_events();
    }
}

npc_turn_result process_npc_turn( map &m, npc &guy )
{
    npc_turn_result result;
    int turns = 0;
    int real_count = 0;
    const int count_limit = std::max( 10, guy.get_moves() / 64 );
    if( guy.is_mounted() ) {
        guy.check_mount_is_spooked();
    }
    m.creature_in_field( guy );
    if( !guy.has_effect( effect_npc_suspend ) ) {
        guy.process_turn();
    }
    while( !guy.is_dead() && ( !guy.in_sleep_state() ||
                               guy.activity.id() == ACT_OPERATION || guy.activity.id() == ACT_MIGRATION_CANCEL ) &&
           guy.get_moves() > 0 && turns < 10 ) {
        const int moves = guy.get_moves();
        const bool has_destination = guy.has_destination_activity();
        guy.move();
        if( moves == guy.get_moves() ) {
            // Count every time we exit npc::move() without spending any moves.
            real_count++;
            if( has_destination == guy.has_destination_activity() || real_count > count_limit ) {
                turns++;
            }
        }
        // Turn on debug mode when in infinite loop
        // It has to be done before the last turn, otherwise
        // there will be no meaningful debug output.
        if( turns == 9 ) {
            debugmsg( "NPC '%s' entered infinite loop, npc activity id: '%s'",
                      guy.get_name(), guy.activity.id().str() );
        }
    }

    // If we spun too long trying to decide what to do (without spending moves),
    // Invoke cognitive suspension to prevent an infinite loop.
    if( turns == 10 ) {
        add_msg( _( "%s faints!" ), guy.get_name() );
        guy.reboot();
        result.spun_out = true;
    }

    if( !guy.is_dead() ) {
        guy.npc_update_body();
        guy.review_rest();
    }
    return result;
}

namespace
{
void monmove()
{
    g->cleanup_dead();
    map &m = get_map();
    avatar &u = get_avatar();
    const bool moving_vehicles = m.has_moving_vehicles();
#if defined(__ANDROID__)
    const bool profile_ai = a11y::android::performance_profiling_enabled();
    unsigned int active_monsters = 0;
    unsigned int active_npcs = 0;
#endif
    for( monster &critter : g->all_monsters() ) {
#if defined(__ANDROID__)
        const auto monster_started = profile_ai ? std::chrono::steady_clock::now() :
                                     std::chrono::steady_clock::time_point{};
#endif
        if( !m.inbounds( critter.pos_abs() ) ) {
            continue;
        }
        const tripoint_bub_ms critter_pos = critter.pos_bub( m );

        // Critters in impassable tiles get pushed away, unless it's not impassable for them
        if( !critter.is_dead() && ( m.impassable( critter_pos ) &&
                                    !m.get_impassable_field_at( critter_pos ).has_value() ) &&
            !critter.can_move_to( critter_pos ) ) {
            dbg( D_ERROR ) << "game:monmove: " << critter.name()
                           << " can't move to its location!  (" << critter_pos.x()
                           << ":" << critter_pos.y() << ":" << critter_pos.z() << "), "
                           << m.tername( critter_pos );
            add_msg_debug( debugmode::DF_MONSTER, "%s can't move to its location!  (%d,%d,%d), %s",
                           critter.name(),
                           critter_pos.x(), critter_pos.y(), critter_pos.z(), m.tername( critter_pos ) );
            bool okay = false;
            for( const tripoint_bub_ms &dest : m.points_in_radius( critter_pos, 3 ) ) {
                if( critter.can_move_to( dest ) && g->is_empty( dest ) ) {
                    critter.setpos( m, dest );
                    okay = true;
                    break;
                }
            }
            if( !okay ) {
                // die of "natural" cause (overpopulation is natural)
                critter.die( &m, nullptr );
            }
        }

        if( !critter.is_dead() ) {
            critter.process_turn();
        }

        m.creature_in_field( critter );
        if( calendar::once_every( 1_days ) ) {
            if( critter.has_flag( mon_flag_MILKABLE ) ) {
                critter.refill_udders();
            }
            critter.try_biosignature();
            critter.try_reproduce();
        }
        while( critter.get_moves() > 0 && !critter.is_dead() && !critter.has_effect( effect_ridden ) ) {
            critter.made_footstep = false;
            // Controlled critters don't make their own plans
            if( !critter.has_effect( effect_controlled ) ) {
                // Formulate a path to follow
                critter.plan( moving_vehicles );
            } else {
                critter.set_moves( 0 );
                break;
            }
            critter.move(); // Move one square, possibly hit u
            critter.process_triggers();
            m.creature_in_field( critter );
        }

        if( !critter.is_dead() && !critter.is_hallucination() &&
            rl_dist( u.pos_abs(), critter.pos_abs() ) < u.enchantment_cache->modify_value(
                enchant_vals::mod::MOTION_ALARM, 0 ) ) {
            if( u.has_active_bionic( bio_alarm ) ) {
                u.mod_power_level( -bio_alarm->power_trigger );
                add_msg( m_warning, _( "Your motion alarm goes off!" ) );
                g->cancel_activity_or_ignore_query( distraction_type::motion_alarm,
                                                    _( "Your motion alarm goes off!" ) );
            } else {
                add_msg( m_warning, _( "You suddenly feel alerted!" ) );
                g->cancel_activity_or_ignore_query( distraction_type::motion_alarm,
                                                    _( "Your instincts warn you for danger!" ) );
            }
            if( u.has_effect( effect_sleep ) ) {
                u.wake_up();
            }
        }
#if defined(__ANDROID__)
        if( profile_ai ) {
            ++active_monsters;
            const auto monster_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::steady_clock::now() - monster_started ).count();
            if( monster_ms >= 40 ) {
                a11y::android::diagnostic_event( "WORLD_AI_HOTSPOT",
                                                 "kind=monster name=" + critter.name() +
                                                 " elapsed_ms=" + std::to_string( monster_ms ) +
                                                 " x=" + std::to_string( critter.pos_abs().x() ) +
                                                 " y=" + std::to_string( critter.pos_abs().y() ) );
            }
        }
#endif
    }

    g->cleanup_dead();

    // The remaining monsters are all alive, but may be outside of the reality bubble.
    // If so, despawn them. This is not the same as dying, they will be stored for later and the
    // monster::die function is not called.
    g->despawn_nonlocal_monsters();

    // Now, do active NPCs.
    for( npc &guy : g->all_npcs() ) {
#if defined(__ANDROID__)
        const auto npc_started = profile_ai ? std::chrono::steady_clock::now() :
                                 std::chrono::steady_clock::time_point{};
#endif
        process_npc_turn( m, guy );
#if defined(__ANDROID__)
        if( profile_ai ) {
            ++active_npcs;
            const auto npc_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                    std::chrono::steady_clock::now() - npc_started ).count();
            if( npc_ms >= 40 ) {
                a11y::android::diagnostic_event( "WORLD_AI_HOTSPOT",
                                                 "kind=npc elapsed_ms=" + std::to_string( npc_ms ) +
                                                 " x=" + std::to_string( guy.pos_abs().x() ) +
                                                 " y=" + std::to_string( guy.pos_abs().y() ) );
            }
        }
#endif
    }
    g->cleanup_dead();
#if defined(__ANDROID__)
    if( profile_ai ) {
        a11y::android::diagnostic_event( "WORLD_AI_COUNTS",
                                         "monsters=" + std::to_string( active_monsters ) +
                                         " npcs=" + std::to_string( active_npcs ) );
    }
#endif
}

void overmap_npc_move()
{
    avatar &u = get_avatar();
    std::vector<npc *> travelling_npcs;
    static constexpr int move_search_radius = 600;
    for( auto &elem : overmap_buffer.get_npcs_near_player( move_search_radius ) ) {
        if( !elem ) {
            continue;
        }
        npc *npc_to_add = elem.get();
        if( ( !npc_to_add->is_active() || rl_dist( u.pos_bub(), npc_to_add->pos_bub() ) > SEEX * 2 ) &&
            npc_to_add->mission == NPC_MISSION_TRAVELLING ) {
            travelling_npcs.push_back( npc_to_add );
        }
    }
    bool npcs_need_reload = false;
    for( npc *&elem : travelling_npcs ) {
        if( elem->has_omt_destination() ) {
            if( !elem->omt_path.empty() ) {
                if( rl_dist( elem->omt_path.back(), elem->pos_abs_omt() ) > 2 ) {
                    // recalculate path, we got distracted doing something else probably
                    elem->omt_path.clear();
                } else if( elem->omt_path.back() == elem->pos_abs_omt() ) {
                    elem->omt_path.pop_back();
                }
            }
            if( elem->omt_path.empty() ) {
                elem->omt_path = overmap_buffer.get_travel_path( elem->pos_abs_omt(), elem->goal,
                                 overmap_path_params::for_npc() ).points;
                if( elem->omt_path.empty() ) { // goal is unreachable, or already reached goal, reset it
                    elem->goal = npc::no_goal_point;
                }
            } else {
                elem->travel_overmap( elem->omt_path.back() );
                npcs_need_reload = true;
            }
        }
        if( !elem->has_omt_destination() && calendar::once_every( 1_hours ) && one_in( 3 ) ) {
            // travelling destination is reached/not set, try different one
            elem->set_omt_destination();
        }
    }
    if( npcs_need_reload ) {
        g->reload_npcs();
    }
}

} // namespace

void game::handle_progress_ui()
{
    avatar &u = get_avatar();

    // handle activity/progress/waiting UI
    const bool player_is_sleeping = u.has_effect( effect_sleep );
    bool wait_redraw = false;
    std::string wait_message;
    time_duration wait_refresh_rate;
    if( player_is_sleeping ) {
        wait_redraw = true;
        wait_message = _( "Wait till you wake up…" );
        wait_refresh_rate = 30_minutes;
    } else if( const std::optional<std::string> progress = u.activity.get_progress_message( u ) ) {
        wait_redraw = true;
        wait_message = *progress;
        if( u.activity.is_interruptible() && u.activity.interruptable_with_kb ) {
            wait_message += string_format( _( "\n%s to interrupt" ), press_x( ACTION_PAUSE ) );
        }
        if( u.activity.id() == ACT_AUTODRIVE ) {
            wait_refresh_rate = 1_turns;
        } else if( u.activity.id() == ACT_FIRSTAID ) {
            wait_refresh_rate = 5_turns;
        } else {
            wait_refresh_rate = 5_minutes;
        }
    }
    if( wait_redraw ) {
        if( first_redraw_since_waiting_started ||
            calendar::once_every( std::min( 1_minutes, wait_refresh_rate ) ) ) {
            if( first_redraw_since_waiting_started || calendar::once_every( wait_refresh_rate ) ) {
                ui_manager::redraw();
            }

            // Avoid redrawing the main UI every time due to invalidation
#ifdef TILES
            // If an ImGui window just closed and cleared the buffer, do a full
            // redraw now before blocking UIs below.
            if( cataimgui::clear_pending() ) {
                ui_manager::redraw();
            }
#endif
            ui_adaptor dummy( ui_adaptor::disable_uis_below {} );
            if( !wait_popup ) {
                wait_popup = std::make_unique<static_popup>();
            }
            wait_popup->on_top( true ).wait_message( "%s", wait_message );
            ui_manager::redraw();
            refresh_display();
            first_redraw_since_waiting_started = false;
        }
    } else {
        // Nothing to wait for now
        wait_popup_reset();
        first_redraw_since_waiting_started = true;
    }
}

bool game::do_turn()
{
    if( is_game_over() ) {
        return turn_handler::cleanup_at_end();
    }

    drain_renderer_recovery();

    weather_manager &weather = get_weather();

    // Increment game turn
    if( new_game ) {
        new_game = false;
        weather.on_game_start();
    } else {
        gamemode->per_turn();
        calendar::turn += 1_turns;
    }
    //used for dimension swapping
    if( swapping_dimensions ) {
        swapping_dimensions = false;
    }
    play_music( music::get_music_id_string() );

    // starting a new turn, clear out temperature cache
    weather.temperature_cache.clear();

    if( npcs_dirty ) {
        load_npcs();
    }

    timed_event_manager &timed_events = get_timed_events();
    timed_events.process();
    get_item_wakeups().process( calendar::turn );
    if( calendar::once_every( 1_hours ) ) {
        get_craft_reservations().sweep_expired_records();
    }
    mission::process_all();
    avatar &u = get_avatar();
    map &m = get_map();
    // If controlling a vehicle that is owned by someone else
    if( u.in_vehicle && u.controlling_vehicle ) {
        vehicle *veh = veh_pointer_or_null( m.veh_at( u.pos_bub() ) );
        if( veh && !veh->handle_potential_theft( u, true ) ) {
            veh->handle_potential_theft( u, false, false );
        }
    }

    // If you're inside a wall or something and haven't been telefragged, let's get you out.
    if( ( m.impassable( u.pos_bub() ) && !m.impassable_field_at( u.pos_bub() ) ) &&
        !m.has_flag( ter_furn_flag::TFLAG_CLIMBABLE, u.pos_bub() ) ) {
        u.stagger();
    }

    // If riding a horse - chance to spook
    if( u.is_mounted() ) {
        u.check_mount_is_spooked();
    }
    if( calendar::once_every( 1_days ) ) {
        overmap_buffer.process_mongroups();
    }

    // Move hordes every turn, move_hordes has its own rate limiting
    overmap_buffer.move_hordes();
    if( calendar::once_every( time_duration::from_minutes( 2.5 ) ) ) {
        if( u.has_trait( trait_HAS_NEMESIS ) ) {
            overmap_buffer.move_nemesis();
        }
    }

    debug_hour_timer.print_time();

    u.update_body();

    // Auto-save if autosave is enabled
    if( get_option<bool>( "AUTOSAVE" ) &&
        calendar::once_every( 1_turns * get_option<int>( "AUTOSAVE_TURNS" ) ) &&
        !u.is_dead_state() ) {
        autosave();
    }

    weather.update_weather();

    reset_light_level();
    m.mark_turn_light_dirty();

    perhaps_add_random_npc( /* ignore_spawn_timers_and_rates = */ false );

    // process avatar activities (ignoring user input)
    u.process_activity();

    // Continue the user's selected Explore Places → Drive journey after
    // native walking to the driver's seat and engine ignition. Keep this
    // entirely on the game thread, never in Android's snapshot callback.
    if( a11y::enabled() && ui::omap::accessible_drive_to_place_pending() ) {
        ui::omap::update_accessible_drive_to_place();
    }

    // Process NPC sound events before they move or they hear themselves talking
    for( npc &guy : all_npcs() ) {
        if( rl_dist( guy.pos_bub(), u.pos_bub() ) < MAX_VIEW_DISTANCE ) {
            sounds::process_sound_markers( &guy );
        }
    }

    music::deactivate_music_id( music::music_id::sound );

    // Process sound events into sound markers for display to the player.
    sounds::process_sound_markers( &u );

    if( u.is_deaf() ) {
        sfx::do_hearing_loss();
    }

    // avatar processes human input through handle_action()
    if( !u.has_effect( effect_sleep ) || uquit == QUIT_WATCH ) {
        if( u.get_moves() > 0 || uquit == QUIT_WATCH ) {
            while( u.get_moves() > 0 || uquit == QUIT_WATCH ) {

                // handle_action() may cause map updates, creatures to die
                m.process_falling();
                cleanup_dead();

                mon_info_update();
                // Process any new sounds the player caused during their turn.
                for( npc &guy : all_npcs() ) {
                    if( rl_dist( guy.pos_bub(), u.pos_bub() ) < MAX_VIEW_DISTANCE ) {
                        sounds::process_sound_markers( &guy );
                    }
                }
                explosion_handler::process_explosions();
                sounds::process_sound_markers( &u );
                if( !u.activity && uquit != QUIT_WATCH
                    && ( !u.has_distant_destination() || calendar::once_every( 10_seconds ) ) ) {
                    wait_popup_reset();
#if defined(__ANDROID__)
                    const bool headless = a11y::android::suppress_world_visuals();
                    const bool profile = a11y::android::performance_profiling_enabled();
                    const auto draw_started = profile ? std::chrono::steady_clock::now() :
                                              std::chrono::steady_clock::time_point{};
                    if( !headless ) {
                        // Menus and the ordinary renderer still redraw normally.
                        // The spoken-only world does not need an ImGui/SDL frame
                        // before every walking input: snapshot and input are
                        // maintained independently.
                        if( a11y::enabled() ) {
                            ui_manager::redraw_invalidated();
                        } else {
                            ui_manager::redraw();
                        }
                    }
                    if( profile ) {
                        const auto draw_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                                 std::chrono::steady_clock::now() - draw_started ).count();
                        a11y::android::performance_draw_sample( draw_ms );
                        a11y::android::diagnostic_event( "WORLD_DRAW_TIMING",
                                                         "draw_ms=" + std::to_string( draw_ms ) +
                                                         ( headless ? " mode=headless_skip" : " mode=invalidated_only" ) );
                    }
#else
                    ui_manager::redraw();
#endif
                }

                if( queue_screenshot ) {
                    take_screenshot();
                    queue_screenshot = false;
                }

                if( handle_action() ) {
                    ++moves_since_last_save;
                    u.action_taken();
                }

                if( is_game_over() ) {
                    return turn_handler::cleanup_at_end();
                }

                if( uquit == QUIT_WATCH ) {
                    break;
                }

                // avatar processes moves for activities started by handle_action()
                u.process_activity();
            }
            // Reset displayed sound markers now that the turn is over.
            // We only want this to happen if the player had a chance to examine the sounds.
            sounds::reset_markers();
        } else {
            // Rate limit key polling to 10 times a second.
            static auto start = std::chrono::time_point_cast<std::chrono::milliseconds>(
                                    std::chrono::steady_clock::now() );
            const auto now = std::chrono::time_point_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() );
            if( ( now - start ).count() > 100 ) {
                handle_key_blocking_activity();
                start = now;
            }

            mon_info_update();

            // If player is performing a task, a monster is dangerously close,
            // and monster can reach to the player or it has some sort of a ranged attack,
            // warn them regardless of previous safemode warnings
            if( u.activity ) {
                for( std::pair<const distraction_type, std::string> &dist : u.activity.get_distractions() ) {
                    if( cancel_activity_or_ignore_query( dist.first, dist.second ) ) {
                        break;
                    }
                }
            }
        }
    }

    if( driving_view_offset.x() != 0 || driving_view_offset.y() != 0 ) {
        // Still have a view offset, but might not be driving anymore,
        // or the option has been deactivated,
        // might also happen when someone dives from a moving car.
        // or when using the handbrake.
        vehicle *veh = veh_pointer_or_null( m.veh_at( u.pos_bub() ) );
        calc_driving_offset( veh );
    }

#if defined(__ANDROID__)
    const bool world_profile = a11y::android::performance_profiling_enabled();
    const auto world_sim_started = world_profile ? std::chrono::steady_clock::now() :
                                   std::chrono::steady_clock::time_point{};
#endif
    scent_map &scent = get_scent();
    // No-scent debug mutation has to be processed here or else it takes time to start working
    if( !u.has_flag( json_flag_NO_SCENT ) ) {
        scent.set( u.pos_bub(), u.scent, u.get_type_of_scent() );
        overmap_buffer.set_scent( u.pos_abs_omt(),  u.scent );
    }
    scent.update( u.pos_bub(), m );

    // We need floor cache before checking falling 'n stuff
    m.build_floor_caches();

    m.process_falling();
    m.vehmove();
    m.process_fields();
    m.process_items();
    explosion_handler::process_explosions();
    m.creature_in_field( u );

    // Apply sounds from previous turn to monster and NPC AI.
    sounds::process_sounds();
    const int levz = m.get_abs_sub().z();
    // Update vision caches for monsters. If this turns out to be expensive,
    // consider a stripped down cache just for monsters.
#if defined(__ANDROID__)
    const auto before_monster_cache = world_profile ? std::chrono::steady_clock::now() :
                                      std::chrono::steady_clock::time_point{};
#endif
    m.build_map_cache( levz, true );
#if defined(__ANDROID__)
    const auto after_monster_cache = world_profile ? std::chrono::steady_clock::now() :
                                     std::chrono::steady_clock::time_point{};
#endif

    // process monster and npc turn
    monmove();
#if defined(__ANDROID__)
    const auto after_monster_turn = world_profile ? std::chrono::steady_clock::now() :
                                    std::chrono::steady_clock::time_point{};
#endif

    if( calendar::once_every( time_between_npc_OM_moves ) ) {
        overmap_npc_move();
    }
    m.furniture_terrain_emit_fields();
    // required after monsters move and fields emit
    mon_info_update();

    // replenish avatar moves
    u.process_turn();

    // Status changes (worsening bleeding, new infection, hunger/thirst/
    // pain crossing a threshold) were only announced from the input-wait
    // path in handle_action.cpp, so nothing was spoken while a long
    // activity ran -- sleeping, waiting or treatment -- and a player who
    // died in their sleep heard no warning at all. The monitor itself
    // guards on the reader being enabled and rate-limits repeats, so
    // this is a no-op for sighted play and for the walking loop, which
    // already calls it. Waking the player on worsening bleeding is a
    // separate, larger change (interrupting the sleep activity) and is
    // deliberately not done here.
    a11y::announce_status_changes();
#if defined(__ANDROID__)
    if( world_profile ) {
        const auto now = std::chrono::steady_clock::now();
        const auto ms = []( const auto start, const auto end ) {
            return std::chrono::duration_cast<std::chrono::milliseconds>( end - start ).count();
        };
        const auto total_ms = ms( world_sim_started, now );
        a11y::android::performance_sim_sample( total_ms );
        a11y::android::diagnostic_event( "WORLD_SIM_TIMING",
                                         "total_ms=" + std::to_string( total_ms ) +
                                         " before_cache_ms=" + std::to_string(
                                             ms( world_sim_started, before_monster_cache ) ) +
                                         " cache_ms=" + std::to_string(
                                             ms( before_monster_cache, after_monster_cache ) ) +
                                         " monsters_ms=" + std::to_string(
                                             ms( after_monster_cache, after_monster_turn ) ) +
                                         " player_turn_ms=" + std::to_string( ms( after_monster_turn, now ) ) );
    }
#endif

    if( u.get_moves() < 0 && get_option<bool>( "FORCE_REDRAW" )
        && !a11y::android::suppress_world_visuals() ) {
        // FORCE_REDRAW is visual-only. Spoken-only walking must not incur
        // a full SDL present after every simulated world turn.
        ui_manager::redraw();
        refresh_display();
    }

    if( levz >= 0 && !u.is_underwater() ) {
        handle_weather_effects( weather.weather_id );
    }

    handle_progress_ui();

    u.update_bodytemp();
    u.update_body_wetness( *weather.weather_precise );
    u.apply_wetness_morale( weather.temperature );

    if( calendar::once_every( 1_minutes ) ) {
        u.update_morale();
        for( npc &guy : all_npcs() ) {
            guy.update_morale();
            guy.check_and_recover_morale();
        }
    }

    if( calendar::once_every( 9_turns ) ) {
        u.check_and_recover_morale();
    }

    if( calendar::once_every( 1_days ) ) {
        u.mod_trauma( -1 );
        for( npc &guy : all_npcs() ) {
            guy.mod_trauma( -1 );
        }
    }

    if( !u.is_deaf() ) {
        sfx::remove_hearing_loss();
    }
    sfx::do_danger_music();
    sfx::do_vehicle_engine_sfx();
    sfx::do_vehicle_exterior_engine_sfx();
    sfx::do_low_stamina_sfx();

    // reset player noise
    u.volume = 0;

    // Calculate bionic power balance
    u.power_balance = u.get_power_level() - u.power_prev_turn;
    u.power_prev_turn = u.get_power_level();

#if defined(EMSCRIPTEN)
    // This will cause a prompt to be shown if the window is closed, until the
    // game is saved.
    EM_ASM( window.game_unsaved = true; );
#endif

    debug_menu::debug_capture::tick_if_active();
    return false;
}
