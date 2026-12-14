#include "main_menu.h"
#include "a11y_semantics.h"
#include <system_error>
#include "a11y_runtime.h"
#include "a11y_android.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <istream>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include <char8_t-remediation/char8_t-remediation.h>

#if defined(EMSCRIPTEN)
#include <emscripten.h>
#endif

#include "auto_pickup.h"
#include "avatar.h"
#if defined(__ANDROID__)
#include "blueprint_cache.h"
#endif
#include "cata_path.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_id.h"
#include "color.h"
#include "debug.h"
#include "enums.h"
#include "filesystem.h"
#include "game.h"
#include "gamemode.h"
#include "get_version.h"
#include "help.h"
#include "imgui_demo.h"
#include "localized_comparator.h"
#include "mapbuffer.h"
#include "mapsharing.h"
#include "messages.h"
#include "music.h"
#include "options.h"
#include "output.h"
#include "overmapbuffer.h"
#include "path_info.h"
#include "popup.h"
#include "safemode_ui.h"
#include "scenario.h"
#include "sdlsound.h"
#include "sounds.h"
#include "string_formatter.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "uilist.h"
#include "ui_manager.h"
#include "ui_style_picker.h"
#include "wcwidth.h"
#include "worldfactory.h"

static const mod_id MOD_INFORMATION_dda( "dda" );
static const mod_id MOD_INFORMATION_dda_tutorial( "dda_tutorial" );

namespace
{
enum class main_menu_opts : int {
    MOTD = 0,
    NEWCHAR,
    LOADCHAR,
    WORLD,
    TUTORIAL,
    SETTINGS,
    HELP,
    CREDITS,
    QUIT,
#if defined(__ANDROID__)
    DEBUG_LOG,
#endif
    NUM_MENU_OPTS,
};

bool confirm_realtime_progression_for_accessibility()
{
    if( !a11y::enabled() || get_option<float>( "TURN_DURATION" ) <= 0.005f ) {
        return true;
    }

    const std::string action = query_popup()
                               .context( "YESNOQUIT" )
                               .message( "%s", _( "Real-time turns are enabled.  Monsters may act periodically while you listen, "
                                         "read menus, or prepare an action.  Yes keeps them enabled, No turns them "
                                         "off and saves the setting, and Quit returns to the main menu." ) )
                               .option( "YES" ).option( "NO" ).option( "QUIT" )
                               .cursor( 2 )
                               .query().action;
    if( action == "YES" ) {
        return true;
    }
    if( action != "NO" ) {
        return false;
    }

    get_options().get_option( "TURN_DURATION" ).setValue( 0.0f );
    if( !get_options().save() ) {
        popup( _( "Real-time turns are off for this session, but the setting could not be saved.  "
                  "They may be enabled again next time." ) );
    }
    return true;
}

// The generic Delete/Reset prompts in world_tab name neither the world nor
// what is lost. When the reader is on, state the consequences in full
// (R07.1); query_yn already defaults its cursor to No.
bool confirm_world_removal_for_reader( const std::string &worldname, size_t save_count,
                                       bool delete_world )
{
    const std::string saves = string_format( n_gettext( "%lu save", "%lu saves", save_count ),
                              save_count );
    if( delete_world ) {
        return query_yn( string_format(
                             _( "Delete the world \"%1$s\" permanently?  This deletes the world folder and all %2$s inside it. This cannot be undone." ),
                             worldname, saves ) );
    }
    return query_yn( string_format(
                         _( "Reset the world \"%1$s\"? This removes all %2$s inside it and regenerates the world.  Its settings and mod list are kept.  This cannot be undone." ),
                         worldname, saves ) );
}
} // namespace

std::string main_menu::queued_world_to_load;
std::string main_menu::queued_save_id_to_load;

static int getopt( main_menu_opts o )
{
    return static_cast<int>( o );
}

static std::vector<std::string> game_settings_items()
{
    std::vector<std::string> items;
    items.emplace_back( pgettext( "Main Menu|Settings", "<O|o>ptions" ) );
    items.emplace_back( pgettext( "Main Menu|Settings", "Ke<y|Y>bindings" ) );
    items.emplace_back( pgettext( "Main Menu|Settings", "A<u|U>topickup" ) );
    items.emplace_back( pgettext( "Main Menu|Settings", "Sa<f|F>emode" ) );
    items.emplace_back( pgettext( "Main Menu|Settings", "Colo<r|R>s" ) );
    items.emplace_back( pgettext( "Main Menu|Settings", "ImGui <S|s>tyles" ) );
    items.emplace_back( pgettext( "Main Menu|Settings", "<I|i>mGui Demo Screen" ) );
#if defined(__ANDROID__)
    items.emplace_back( pgettext( "Main Menu|Settings", "TTS Settings" ) );
    items.emplace_back( pgettext( "Main Menu|Settings", "Sound Settings" ) );
    items.emplace_back( pgettext( "Main Menu|Settings", "Accessibility Settings" ) );
    items.emplace_back( pgettext( "Main Menu|Settings", "Backup and Restore" ) );
#endif

    return items;
}

static void activate_game_settings_choice( const int choice, const bool in_game )
{
    if( choice == 0 ) {        /// Options
        get_options().show( in_game );
    } else if( choice == 1 ) { /// Keybindings
        input_context ctxt_default = get_default_mode_input_context();
        ctxt_default.display_menu();
    } else if( choice == 2 ) { /// Autopickup
        get_auto_pickup().show();
    } else if( choice == 3 ) { /// Safemode
        get_safemode().show();
    } else if( choice == 4 ) { /// Colors
        all_colors.show_gui();
    } else if( choice == 5 ) {
        style_picker picker;
        picker.show();
    } else if( choice == 6 ) { /// ImGui demo
        if( a11y::enabled() ) {
            // This developer-only visual demonstration has
            // no semantic controls. Do not strand readers on
            // a silent ImGui canvas. The explanatory text
            // below has no Vietnamese translation yet (STT
            // 174: both catalogs lack these strings), so at
            // least the only action reads in Vietnamese.
            uilist accessible_demo( _( "ImGui demonstration" ), {} );
            accessible_demo.text = _(
                                       "This developer demonstration does not provide accessible game controls.  "
                                       "Choose Back to return to Settings." );
            accessible_demo.addentry( 0, true, 'q', _( "Back" ) );
            accessible_demo.query();
        } else {
            imgui_demo_ui demo;
            demo.run();
        }
#if defined(__ANDROID__)
    } else if( choice == 7 ) { // Native Android TTS settings
        a11y::android::open_tts_settings();
    } else if( choice == 8 ) { // Native game sound settings
        a11y::android::open_sound_settings(
            get_option<int>( "MUSIC_VOLUME" ),
            get_option<int>( "SOUND_EFFECT_VOLUME" ),
            get_option<bool>( "SOUND_ENABLED" ) );
    } else if( choice == 9 ) { // Native accessibility preferences
        a11y::android::open_accessibility_settings();
    } else if( choice == 10 ) { // Native backup and restore controls
        a11y::android::open_backup_restore();
#endif
    }
}

void show_game_settings_menu()
{
    const std::vector<std::string> items = game_settings_items();
    uilist menu( _( "Settings" ), {} );
    for( size_t i = 0; i < items.size(); ++i ) {
        menu.addentry( static_cast<int>( i ), true, 0,
                       remove_color_tags( shortcut_text( c_white, items[i] ) ) );
    }
    menu.query();
    if( menu.ret >= 0 && static_cast<size_t>( menu.ret ) < items.size() ) {
        activate_game_settings_choice( menu.ret, true );
    }
}

void main_menu::on_move() const
{
    sfx::play_variant_sound( "menu_move", "default", 100 );
}

void main_menu::on_error()
{
    sfx::play_variant_sound( "menu_error", "default", 100 );
}

//CJK characters have a width of 2, etc
static int utf8_width_notags( const char *s )
{
    int len = strlen( s );
    const char *ptr = s;
    int w = 0;
    bool inside_tag = false;
    while( len > 0 ) {
        uint32_t ch = UTF8_getch( &ptr, &len );
        if( ch == UNKNOWN_UNICODE ) {
            continue;
        }
        if( ch == '<' ) {
            inside_tag = true;
        } else if( ch == '>' ) {
            inside_tag = false;
            continue;
        }
        if( inside_tag ) {
            continue;
        }
        w += mk_wcwidth( ch );
    }
    return w;
}

std::vector<int> main_menu::print_menu_items( const catacurses::window &w_in,
        const std::vector<std::string> &vItems,
        size_t iSel, point offset, int spacing, bool main )
{
    const point win_offset( getbegx( w_in ), getbegy( w_in ) );
    std::vector<int> ret;
    std::string text;
    for( size_t i = 0; i < vItems.size(); ++i ) {
        if( i > 0 ) {
            text += std::string( spacing, ' ' );
        }
        ret.push_back( utf8_width_notags( text.c_str() ) );

        std::string temp = shortcut_text( iSel == i ? hilite( c_yellow ) : c_yellow, vItems[i] );
        text += string_format( "[%s]", colorize( temp, iSel == i ? hilite( c_white ) : c_white ) );
    }

    int text_width = utf8_width_notags( text.c_str() );
    if( text_width > getmaxx( w_in ) ) {
        offset.y -= std::ceil( text_width / getmaxx( w_in ) );
    }

    std::vector<std::string> menu_txt = foldstring( text, getmaxx( w_in ), ']' );

    int y_off = 0;
    int sel_opt = 0;
    for( const std::string &txt : menu_txt ) {
        trim_and_print( w_in, offset + point( 0, y_off ), getmaxx( w_in ), c_white, txt );
        if( !main ) {
            y_off++;
            continue;
        }
        std::vector<std::string> tmp_chars = utf8_display_split( remove_color_tags( txt ) );
        for( int x = 0; static_cast<size_t>( x ) < tmp_chars.size(); x++ ) {
            if( tmp_chars[x] == "[" ) {
                for( int x2 = x; static_cast<size_t>( x2 ) < tmp_chars.size(); x2++ ) {
                    if( tmp_chars[x2] == "]" ) {
                        inclusive_rectangle<point> rec( win_offset + offset + point( x, y_off ),
                                                        win_offset + offset + point( x2, y_off ) );
                        main_menu_button_map.emplace_back( rec, sel_opt++ );
                        break;
                    }
                }
            }
        }
        y_off++;
    }

    return ret;
}

void main_menu::display_sub_menu( int sel, const point &bottom_left, int sel_line )
{
    main_menu_sub_button_map.clear();
    std::vector<std::string> sub_opts;
    int xlen = 0;
    main_menu_opts sel_o = static_cast<main_menu_opts>( sel );
    switch( sel_o ) {
        case main_menu_opts::CREDITS:
            display_text( mmenu_credits, _( "Credits" ), sel_line );
            return;
        case main_menu_opts::MOTD:
            //~ Message Of The Day
            display_text( mmenu_motd, _( "MOTD" ), sel_line );
            return;
        case main_menu_opts::SETTINGS:
            for( int i = 0; static_cast<size_t>( i ) < vSettingsSubItems.size(); ++i ) {
                nc_color clr = i == sel2 ? hilite( c_yellow ) : c_yellow;
                sub_opts.push_back( shortcut_text( clr, vSettingsSubItems[i] ) );
                int len = utf8_width( shortcut_text( clr, vSettingsSubItems[i] ), true );
                if( len > xlen ) {
                    xlen = len;
                }
            }
            break;
        case main_menu_opts::NEWCHAR:
            for( int i = 0; static_cast<size_t>( i ) < vNewGameSubItems.size(); i++ ) {
                nc_color clr = i == sel2 ? hilite( c_yellow ) : c_yellow;
                sub_opts.push_back( shortcut_text( clr, vNewGameSubItems[i] ) );
                int len = utf8_width( shortcut_text( clr, vNewGameSubItems[i] ), true );
                if( len > xlen ) {
                    xlen = len;
                }
            }
            break;
        case main_menu_opts::LOADCHAR:
        case main_menu_opts::WORLD: {
            const bool extra_opt = sel == getopt( main_menu_opts::WORLD );
            if( extra_opt ) {
                sub_opts.emplace_back( colorize( _( "Create World" ), sel2 == 0 ? hilite( c_yellow ) : c_yellow ) );
                xlen = utf8_width( sub_opts.back(), true );
            }
            int i = 0;
            for( const auto& [name, world] : world_generator->get_all_worlds() ) {
                int savegames_count = world->world_saves.size();
                nc_color clr = c_white;
                if( name == "TUTORIAL" || name == "DEFENSE" ) {
                    clr = c_light_cyan;
                }
                sub_opts.push_back( colorize( string_format( "%s (%d)", name, savegames_count ),
                                              ( sel2 == i + ( extra_opt ? 1 : 0 ) ) ? hilite( clr ) : clr ) );
                int len = utf8_width( sub_opts.back(), true );
                if( len > xlen ) {
                    xlen = len;
                }
                i++;
            }
        }
        break;
        case main_menu_opts::HELP:
        case main_menu_opts::QUIT:
#if defined(__ANDROID__)
        case main_menu_opts::DEBUG_LOG:
#endif
        default:
            return;
    }

    if( sub_opts.empty() ) {
        return;
    }

    point top_left( bottom_left + point( 0, -( sub_opts.size() + 1 ) ) );

    // If sel2 somehow outgrew the options vector, clamp it back.
    sel2 = std::min<int>( sel2, sub_opts.size() );

    int height = sub_opts.size();
    if( top_left.y < 0 ) {
        // Options don't fit screen. Decrease height till they do.
        height += top_left.y;
        top_left.y = 0;

        // Calculate an offset from which to draw the options
        if( sel2 - 1 < sub_opt_off ) {
            // Trying to go below the showed options, decrease our offset
            sub_opt_off = sel2;
        } else if( sel2 + 1 > sub_opt_off + height ) {
            // We are going over the list the other way around - increase offset
            sub_opt_off = sel2 - height + 1;
        }
    } else {
        // Options fit the screen, no offset required.
        sub_opt_off = 0;
    }

    catacurses::window w_sub = catacurses::newwin( height + 2, xlen + 4, top_left );
    werase( w_sub );
    draw_border( w_sub, c_white );

    // Print as many options as decided previously, starting from the index sub_opt_offset
    for( int y = 0; y < height; y++ ) {
        int opt_index = sub_opt_off + y;
        bool is_selection = sel2 == opt_index;
        std::string opt = ( is_selection ? "» " : "  " ) + sub_opts[opt_index];
        int padding = ( xlen + 2 ) - utf8_width( opt, true );
        opt.append( padding, ' ' );
        nc_color clr = is_selection ? hilite( c_white ) : c_white;
        trim_and_print( w_sub, point( 1, y + 1 ), xlen + 2, clr, opt );
        inclusive_rectangle<point> rec( top_left + point( 1, y  + 1 ),
                                        top_left + point( xlen + 2, y + 1 ) );
        main_menu_sub_button_map.emplace_back( rec, std::pair<int, int> { sel, y } );
    }
    if( static_cast<size_t>( height ) != sub_opts.size() ) {
        draw_scrollbar( w_sub, sel2, height, sub_opts.size(), point::south, c_white,
                        false );
    }
    wnoutrefresh( w_sub );
}

void main_menu::print_menu( const catacurses::window &w_open, int iSel, const point &offset,
                            int sel_line )
{
    main_menu_button_map.clear();

    // Clear Lines
    werase( w_open );

    // Define window size
    int window_width = getmaxx( w_open );
    int window_height = getmaxy( w_open );

    // Draw horizontal line
    mvwhline( w_open, point( 1, window_height - 4 ), c_white, LINE_OXOX, window_width - 2 );

    if( iSel == getopt( main_menu_opts::NEWCHAR ) ) {
        center_print( w_open, window_height - 2, c_yellow, vNewGameHints[sel2] );
    } else {
        center_print( w_open, window_height - 2, c_red,
                      _( "Bugs?  Suggestions?  Use links in MOTD to report them." ) );
    }

    center_print( w_open, window_height - 1, c_light_cyan, string_format( _( "Tip of the day: %s" ),
                  vdaytip ) );

    int iLine = 0;
    const int iOffsetX = ( window_width - FULL_SCREEN_WIDTH ) / 2;

    if( get_option<bool>( "SEASONAL_TITLE" ) ) {
        switch( current_holiday ) {
            case holiday::new_year:
            case holiday::easter:
                break;
            case holiday::halloween:
                fold_and_print_from( w_open, point::zero, 30, 0, c_white, halloween_spider() );
                fold_and_print_from( w_open, point( getmaxx( w_open ) - 25, offset.y - 8 ),
                                     25, 0, c_white, halloween_graves() );
                break;
            case holiday::thanksgiving:
            case holiday::christmas:
            case holiday::none:
            case holiday::num_holiday:
            default:
                break;
        }
    }

    if( mmenu_title.size() > 1 ) {
        for( const std::string &i_title : mmenu_title ) {
            nc_color cur_color = c_white;
            nc_color base_color = c_white;
            print_colored_text( w_open, point( iOffsetX, iLine++ ), cur_color, base_color, i_title );
        }
    } else {
        center_print( w_open, iLine++, c_light_cyan, mmenu_title[0] );
    }

    iLine++;
    center_print( w_open, iLine, c_light_blue, string_format( _( "Version: %s" ),
                  getVersionString() ) );

    int menu_length = 0;
    for( size_t i = 0; i < vMenuItems.size(); ++i ) {
        menu_length += utf8_width_notags( vMenuItems[i].c_str() ) + 2;
        if( !vMenuHotkeys[i].empty() ) {
            menu_length += utf8_width( vMenuHotkeys[i][0] );
        }
    }
    const int free_space = std::max( 0, window_width - menu_length - offset.x );
    const int spacing = free_space / ( static_cast<int>( vMenuItems.size() ) + 1 );
    const int width_of_spacing = spacing * ( vMenuItems.size() + 1 );
    const int adj_offset = std::max( 0, ( free_space - width_of_spacing ) / 2 );
    const int final_offset = offset.x + adj_offset + spacing;

    std::vector<int> offsets =
        print_menu_items( w_open, vMenuItems, iSel, point( final_offset, offset.y ), spacing, true );

    wnoutrefresh( w_open );

    const point p_offset( catacurses::getbegx( w_open ), catacurses::getbegy( w_open ) );

    display_sub_menu( iSel, p_offset + point( offsets[iSel], offset.y - 2 ), sel_line );
}

std::vector<std::string> main_menu::load_file( const std::string &path,
        const std::string &alt_text ) const
{
    std::vector<std::string> result;
    read_from_file_optional( path, [&result]( std::istream & fin ) {
        std::string line;
        while( std::getline( fin, line ) ) {
            if( !line.empty() && line[0] == '#' ) {
                continue;
            }
            result.push_back( line );
        }
    } );
    if( result.empty() ) {
        result.push_back( alt_text );
    }
    return result;
}

holiday main_menu::get_holiday_from_time()
{
    return ::get_holiday_from_time( 0, true );
}

void main_menu::init_windows()
{
    if( LAST_TERM == point( TERMX, TERMY ) ) {
        return;
    }

    // main window should also expand to use available display space.
    // expanding to evenly use up half of extra space, for now.
    extra_w = ( ( TERMX - FULL_SCREEN_WIDTH ) / 2 ) - 1;
    int extra_h = ( ( TERMY - FULL_SCREEN_HEIGHT ) / 2 ) - 1;
    extra_w = ( extra_w > 0 ? extra_w : 0 );
    extra_h = ( extra_h > 0 ? extra_h : 0 );
    const int total_w = FULL_SCREEN_WIDTH + extra_w;
    const int total_h = FULL_SCREEN_HEIGHT + extra_h;

    // position of window within main display
    const point p0( ( TERMX - total_w ) / 2, ( TERMY - total_h ) / 2 );

    w_open = catacurses::newwin( total_h, total_w, p0 );

    menu_offset.y = total_h - 3;
    // note: if iMenuOffset is changed,
    // please update MOTD and credits to indicate how long they can be.

    LAST_TERM = point( TERMX, TERMY );
}

void main_menu::init_strings()
{
    // ASCII Art
    mmenu_title = load_file( PATH_INFO::title( current_holiday ), _( "Cataclysm: Dark Days Ahead" ) );
    // MOTD
    auto motd = load_file( PATH_INFO::motd(), _( "No message today." ) );

    mmenu_motd.clear();
    for( const std::string &line : motd ) {
        mmenu_motd += ( line.empty() ? " " : line ) + "\n";
    }
    mmenu_motd = colorize( mmenu_motd, c_light_red );
    mmenu_motd_len = foldstring( mmenu_motd, FULL_SCREEN_WIDTH - 2 ).size();

    // Credits
    mmenu_credits.clear();
    read_from_file_optional( PATH_INFO::credits(), [&]( std::istream & stream ) {
        std::string line;
        while( std::getline( stream, line ) ) {
            if( line[0] != '#' ) {
                mmenu_credits += ( line.empty() ? " " : line ) + "\n";
            }
        }
    } );

    if( mmenu_credits.empty() ) {
        mmenu_credits = _( "No credits information found." );
    }
    mmenu_credits_len = foldstring( mmenu_credits, FULL_SCREEN_WIDTH - 2 ).size();

    // fill menu with translated menu items
    vMenuItems.clear();
    vMenuItems.emplace_back( pgettext( "Main Menu", "<M|m>OTD" ) );
    vMenuItems.emplace_back( pgettext( "Main Menu", "<N|n>ew Game" ) );
    vMenuItems.emplace_back( pgettext( "Main Menu", "Lo<a|A>d" ) );
    vMenuItems.emplace_back( pgettext( "Main Menu", "<W|w>orld" ) );
    vMenuItems.emplace_back( pgettext( "Main Menu", "T<u|U>torial Game" ) );
    vMenuItems.emplace_back( pgettext( "Main Menu", "Se<t|T>tings" ) );
    vMenuItems.emplace_back( pgettext( "Main Menu", "H<e|E|?>lp" ) );
    vMenuItems.emplace_back( pgettext( "Main Menu", "<C|c>redits" ) );
#if !defined(EMSCRIPTEN)
    vMenuItems.emplace_back( pgettext( "Main Menu", "<Q|q>uit" ) );
#endif
#if defined(__ANDROID__)
    vMenuItems.emplace_back( pgettext( "Main Menu", "<D|d>ebug Log" ) );
#endif

    // new game menu items
    vNewGameSubItems.clear();
    vNewGameSubItems.emplace_back( pgettext( "Main Menu|New Game", "C<u|U>stom Character" ) );
    vNewGameSubItems.emplace_back( pgettext( "Main Menu|New Game", "<P|p>reset Character" ) );
    vNewGameSubItems.emplace_back( pgettext( "Main Menu|New Game", "<R|r>andom Character" ) );
    if( !MAP_SHARING::isSharing() ) { // "Play Now" function doesn't play well together with shared maps
        vNewGameSubItems.emplace_back( pgettext( "Main Menu|New Game",
                                       "Play Now!  (<D|d>efault Scenario)" ) );
        vNewGameSubItems.emplace_back( pgettext( "Main Menu|New Game", "Play N<o|O>w!" ) );
    }
    vNewGameHints.clear();
    vNewGameHints.emplace_back(
        _( "Allows you to fully customize scenario, character's profession, stats, traits, skills and other parameters." ) );
    vNewGameHints.emplace_back( _( "Select from one of previously created character templates." ) );
    vNewGameHints.emplace_back(
        _( "Creates random character, but lets you preview the generated character and the scenario and change character and/or scenario if needed." ) );
    vNewGameHints.emplace_back(
        _( "Puts you right in the game, randomly choosing character's traits, profession, skills and other parameters.  Scenario is fixed to Evacuee." ) );
    vNewGameHints.emplace_back(
        _( "Puts you right in the game, randomly choosing scenario and character's traits, profession, skills and other parameters." ) );
    vNewGameHotkeys.clear();
    vNewGameHotkeys.reserve( vNewGameSubItems.size() );
    for( const std::string &item : vNewGameSubItems ) {
        vNewGameHotkeys.push_back( get_hotkeys( item ) );
    }

    // determine hotkeys from translated menu item text
    vMenuHotkeys.clear();
    for( const std::string &item : vMenuItems ) {
        vMenuHotkeys.push_back( get_hotkeys( item ) );
    }

    vWorldSubItems.clear();
    vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "Sh<o|O>w World Mods" ) );
    vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "Copy World Sett<i|I>ngs" ) );
    vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "Character to Tem<p|P>late" ) );
    vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "Toggle World <C|c>ompression" ) );
    vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "<D|d>elete World" ) );
    vWorldSubItems.emplace_back( pgettext( "Main Menu|World", "<R|r>eset World" ) );

    vWorldHotkeys.clear();
    for( const std::string &item : vWorldSubItems ) {
        vWorldHotkeys.push_back( get_hotkeys( item ) );
    }

    vSettingsSubItems = game_settings_items();

    vSettingsHotkeys.clear();
    for( const std::string &item : vSettingsSubItems ) {
        vSettingsHotkeys.push_back( get_hotkeys( item ) );
    }

    try {
        g->load_core_data();
    } catch( const std::exception &err ) {
        debugmsg( err.what() );
        std::exit( 1 );
    }
    vdaytip = SNIPPET.random_from_category( "tip" ).value_or( translation() ).translated();
}

void main_menu::display_text( const std::string &text, const std::string &title, int &selected )
{
    const int w_open_height = getmaxy( w_open );
    const int b_height = FULL_SCREEN_HEIGHT - clamp( ( FULL_SCREEN_HEIGHT - w_open_height ) + 4, 0, 4 );
    const int vert_off = clamp( ( w_open_height - FULL_SCREEN_HEIGHT ) / 2, getbegy( w_open ), TERMY );

    catacurses::window w_border = catacurses::newwin( b_height, FULL_SCREEN_WIDTH,
                                  point( clamp( ( TERMX - FULL_SCREEN_WIDTH ) / 2, 0, TERMX ), vert_off ) );

    catacurses::window w_text = catacurses::newwin( b_height - 2, FULL_SCREEN_WIDTH - 2,
                                point( 1 + clamp( ( TERMX - FULL_SCREEN_WIDTH ) / 2, 0, TERMX ), 1 + vert_off ) );

    draw_border( w_border, BORDER_COLOR, title );

    int width = FULL_SCREEN_WIDTH - 2;
    int height = b_height - 2;
    const auto vFolded = foldstring( text, width );
    int iLines = vFolded.size();

    fold_and_print_from( w_text, point::zero, width, selected, c_light_gray, text );

    draw_scrollbar( w_border, selected, height, iLines, point::south, BORDER_COLOR, true );
    wnoutrefresh( w_border );
    wnoutrefresh( w_text );
}

void main_menu::load_char_templates()
{
    templates.clear();

    for( const cata_path &path : get_files_from_path( ".template", PATH_INFO::templatedir_path(),
            false, true ) ) {
        const std::filesystem::path &file = path.get_relative_path();
        // An unnamed preset is stored as ".template", which has no filesystem extension.
        templates.emplace_back( file.has_extension() ? from_u8string( file.stem().u8string() ) : "" );
    }
    std::sort( templates.begin(), templates.end(), localized_compare );
}

bool main_menu::opening_screen()
{
    // set holiday based on local system time
    current_holiday = get_holiday_from_time();

    if( music::get_music_id() != music::music_id::title ) {
        music::deactivate_music_id_all();
    } else {
        play_music( music::get_music_id_string() );
    }

    world_generator->set_active_world( nullptr );
    world_generator->init();

    init_strings();

    load_char_templates();

    ctxt.register_cardinal();
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "PREV_TAB" );
    ctxt.register_action( "PAGE_UP" );
    ctxt.register_action( "PAGE_DOWN" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );

    // for mouse selection
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "SCROLL_UP" );
    ctxt.register_action( "SCROLL_DOWN" );

    // for the menu shortcuts
    ctxt.register_action( "ANY_INPUT" );
    bool start = false;
    bool load_game = false;

    avatar &player_character = get_avatar();
    player_character = avatar();

    int sel_line = 0;

    // Make [Load Game] the default cursor position if there's game save available
    if( !world_generator->get_all_worlds().empty() ) {
        std::vector<std::string> worlds = world_generator->all_worldnames();
        last_world_pos = world_generator->get_world_index( world_generator->last_world_name );
        if( last_world_pos >= worlds.size() ) {
            last_world_pos = 0;
        }
        sel1 = getopt( main_menu_opts::LOADCHAR );
        sel2 = last_world_pos;
    }

    background_pane background;

    ui_adaptor ui;
    ui.on_redraw( [&]( const ui_adaptor & ) {
        print_menu( w_open, sel1, menu_offset, sel_line );
    } );
    ui.on_screen_resize( [this]( ui_adaptor & ui ) {
        init_windows();
        ui.position_from_window( w_open );
    } );
    ui.mark_resize();

    if( !queued_world_to_load.empty() ) {
        WORLD *world_to_load{};
        try {
            save_t const &save_to_load = [&]() {
                if( queued_save_id_to_load.empty() ) {
                    world_to_load = world_generator->get_world( queued_world_to_load );
                    const std::vector<save_t> &world_saves = world_to_load->world_saves;
                    if( world_saves.empty() ) {
                        throw false;
                    }
                    return world_saves.front();
                }
                return save_t::from_save_id( queued_save_id_to_load );
            }
            ();
            start = main_menu::load_game( queued_world_to_load, save_to_load );
            queued_world_to_load.clear();
            queued_save_id_to_load.clear();
            if( start ) {
                load_game = true;
            }
        } catch( bool has_save ) {
            load_game = has_save;
            if( world_to_load ) {
                popup( _( "%s has no characters to load!" ), world_to_load->world_name );
            }
        }
    }

#if defined(EMSCRIPTEN)
    EM_ASM( window.dispatchEvent( new Event( 'menuready' ) ); );
#endif

    // The visual menu overlays a submenu under nine persistent top-level
    // tabs. For the screen reader, these are *separate navigation levels*:
    // publishing both at once makes the five New Game modes unreachable.
    bool reader_submenu_open = false;
    a11y::screen_scope reader( &ctxt, "MAIN_MENU",
    [&]( const a11y::semantic_intent & intent ) -> std::optional<std::string> {
        if( intent.action == "cancel" )
        {
            if( reader_submenu_open ) {
                reader_submenu_open = false;
                return "TIMEOUT";
            }
            return "QUIT";
        }
        for( std::size_t i = 0; i < vMenuItems.size(); ++i )
        {
            if( intent.node == "tab:" + std::to_string( i ) ) {
                if( sel1 != static_cast<int>( i ) ) {
                    reader_submenu_open = false;
                    sel1 = i;
                    sel2 = i == static_cast<std::size_t>( getopt( main_menu_opts::LOADCHAR ) ) ? last_world_pos : 0;
                    sel_line = 0;
                }
                if( intent.action == "activate" ) {
                    if( sel1 == getopt( main_menu_opts::QUIT ) ) {
                        return "QUIT";
                    }
                    if( sel1 == getopt( main_menu_opts::HELP ) || sel1 == getopt( main_menu_opts::TUTORIAL )
#if defined(__ANDROID__)
                        || sel1 == getopt( main_menu_opts::DEBUG_LOG )
#endif
                      ) {
                        return "CONFIRM";
                    }
                    // Selecting a category enters its own accessible page;
                    // don't implicitly execute the highlighted sub-choice.
                    const bool has_children = sel1 == getopt( main_menu_opts::NEWCHAR ) ||
                                              sel1 == getopt( main_menu_opts::SETTINGS ) ||
                                              sel1 == getopt( main_menu_opts::WORLD ) ||
                                              sel1 == getopt( main_menu_opts::MOTD ) ||
                                              sel1 == getopt( main_menu_opts::CREDITS ) ||
                                              ( sel1 == getopt( main_menu_opts::LOADCHAR ) &&
                                                !world_generator->get_all_worlds().empty() );
                    if( has_children ) {
                        reader_submenu_open = true;
                        sel2 = 0;
                        sel_line = 0;
                    }
                }
                return "TIMEOUT";
            }
        }
        if( !reader_submenu_open )
        {
            return std::nullopt;
        }
        const std::string prefix = "item:" + std::to_string( sel1 ) + ':';
        int count = 0;
        if( sel1 == getopt( main_menu_opts::NEWCHAR ) )
        {
            count = vNewGameSubItems.size();
        }
        if( sel1 == getopt( main_menu_opts::SETTINGS ) )
        {
            count = vSettingsSubItems.size();
        }
        if( sel1 == getopt( main_menu_opts::LOADCHAR ) )
        {
            count = world_generator->get_all_worlds().size();
        }
        if( sel1 == getopt( main_menu_opts::WORLD ) )
        {
            count = world_generator->get_all_worlds().size() + 1;
        }
        for( int i = 0; i < count; ++i )
        {
            if( intent.node == prefix + std::to_string( i ) ) {
                sel2 = i;
                sel_line = 0;
                return intent.action == "activate" ? "CONFIRM" : "TIMEOUT";
            }
        }
        return std::nullopt;
    } );
    while( !start ) {
#if defined(__ANDROID__)
        a11y::android::apply_pending_sound_settings();
        a11y::android::apply_pending_soundpack_selection();
#endif
        ui_manager::redraw();
        if( a11y::enabled() ) {
            a11y::semantic_snapshot snapshot;
            snapshot.title = reader_submenu_open ?
                             remove_color_tags( shortcut_text( c_white, vMenuItems[sel1] ) ) :
                             _( "Cataclysm: Dark Days Ahead - Main menu" );
            snapshot.focus = reader_submenu_open ?
                             ( ( sel1 == getopt( main_menu_opts::MOTD ) ||
                                 sel1 == getopt( main_menu_opts::CREDITS ) ) ?
                               "document:" + std::to_string( sel1 ) :
                               "item:" + std::to_string( sel1 ) + ':' + std::to_string( sel2 ) ) :
                             "tab:" + std::to_string( sel1 );
            if( !reader_submenu_open ) {
                for( std::size_t i = 0; i < vMenuItems.size(); ++i ) {
                    a11y::semantic_node node;
                    node.id = "tab:" + std::to_string( i );
                    node.role = "tab";
                    node.label = remove_color_tags( shortcut_text( c_white, vMenuItems[i] ) );
                    node.selected = sel1 == static_cast<int>( i );
                    node.position = i + 1;
                    node.total = vMenuItems.size();
                    snapshot.nodes.push_back( std::move( node ) );
                }
            }
            std::vector<std::string> items;
            if( reader_submenu_open && sel1 == getopt( main_menu_opts::NEWCHAR ) ) {
                items = vNewGameSubItems;
            }
            if( reader_submenu_open && sel1 == getopt( main_menu_opts::SETTINGS ) ) {
                items = vSettingsSubItems;
            }
            if( reader_submenu_open && sel1 == getopt( main_menu_opts::WORLD ) ) {
                items.emplace_back( _( "Create New World" ) );
            }
            if( reader_submenu_open && ( sel1 == getopt( main_menu_opts::WORLD ) ||
                                         sel1 == getopt( main_menu_opts::LOADCHAR ) ) ) {
                for( std::size_t i = 0; i < world_generator->get_all_worlds().size(); ++i ) {
                    items.push_back( world_generator->get_world_name( i ) );
                }
            }
            for( std::size_t i = 0; i < items.size(); ++i ) {
                a11y::semantic_node node;
                node.id = "item:" + std::to_string( sel1 ) + ':' + std::to_string( i );
                node.role = "listitem";
                node.label = remove_color_tags( shortcut_text( c_white, items[i] ) );
                node.selected = sel2 == static_cast<int>( i );
                node.position = i + 1;
                node.total = items.size();
                if( sel1 == getopt( main_menu_opts::NEWCHAR ) && i < vNewGameHints.size() ) {
                    node.detail = remove_color_tags( vNewGameHints[i] );
                    if( i == 3 || i == 4 ) {
                        node.detail += " " + std::string( _(
                                                              "Creates a NEW character.  To continue a saved character, choose Load Game." ) );
                    }
                }
                if( sel1 == getopt( main_menu_opts::WORLD ) && i == 0 ) {
                    node.detail = _( "Activate to choose a name and configure a new world." );
                } else if( sel1 == getopt( main_menu_opts::LOADCHAR ) ||
                           ( sel1 == getopt( main_menu_opts::WORLD ) && i > 0 ) ) {
                    const size_t world_index = i - ( sel1 == getopt( main_menu_opts::WORLD ) ? 1 : 0 );
                    const std::string world_name = world_generator->get_world_name( world_index );
                    const WORLD *world = world_generator->get_world( world_name );
                    size_t save_count = world->world_saves.size();
                    if( sel1 == getopt( main_menu_opts::LOADCHAR ) && MAP_SHARING::isSharing() ) {
                        save_count = std::count_if( world->world_saves.begin(), world->world_saves.end(),
                        []( const save_t &save ) {
                            return save.decoded_name() == MAP_SHARING::getUsername();
                        } );
                    }
                    node.value = string_format( n_gettext( "%lu save", "%lu saves", save_count ), save_count );
                    if( sel1 == getopt( main_menu_opts::WORLD ) ) {
                        node.detail = _( "Activate to manage this world's settings." );
                    } else if( save_count == 0 ) {
                        node.detail = _( "This world has no character available to load." );
                    }
                }
                snapshot.nodes.push_back( std::move( node ) );
            }
            if( reader_submenu_open &&
                ( sel1 == getopt( main_menu_opts::MOTD ) ||
                  sel1 == getopt( main_menu_opts::CREDITS ) ) ) {
                a11y::semantic_node body;
                body.id = "document:" + std::to_string( sel1 );
                body.role = "document";
                body.label = _( "Read this text" );
                body.detail = remove_color_tags( sel1 == getopt( main_menu_opts::MOTD ) ? mmenu_motd :
                                                 mmenu_credits );
                snapshot.nodes.push_back( std::move( body ) );
            }
            reader.update( std::move( snapshot ), true );
        }
        std::string action = ctxt.handle_input();
        input_event sInput = ctxt.get_raw_input();

        // check automatic menu shortcuts
        bool match = false;
        for( int i = 0; static_cast<size_t>( i ) < vMenuHotkeys.size() && !match; ++i ) {
            for( const std::string &hotkey : vMenuHotkeys[i] ) {
                if( sInput.text == hotkey && sel1 != i ) {
                    reader_submenu_open = false;
                    sel1 = i;
                    sel2 = i == getopt( main_menu_opts::LOADCHAR ) ? last_world_pos : 0;
                    sel_line = 0;
                    if( i == getopt( main_menu_opts::HELP ) ) {
                        action = "CONFIRM";
                    } else if( i == getopt( main_menu_opts::QUIT ) ) {
                        action = "QUIT";
                    }
                    match = true;
                    break;
                }
            }
        }
        if( sel1 == getopt( main_menu_opts::SETTINGS ) ) {
            for( int i = 0; !match && static_cast<size_t>( i ) < vSettingsSubItems.size(); ++i ) {
                for( const std::string &hotkey : vSettingsHotkeys[i] ) {
                    if( sInput.text == hotkey ) {
                        sel2 = i;
                        action = "CONFIRM";
                        match = true;
                        break;
                    }
                }
            }
        }
        if( sel1 == getopt( main_menu_opts::NEWCHAR ) ) {
            for( int i = 0; !match && static_cast<size_t>( i ) < vNewGameSubItems.size(); ++i ) {
                for( const std::string &hotkey : vNewGameHotkeys[i] ) {
                    if( sInput.text == hotkey ) {
                        sel2 = i;
                        action = "CONFIRM";
                        match = true;
                        break;
                    }
                }
            }
        }

        // handle mouse click
        if( action == "SELECT" || action == "MOUSE_MOVE" ) {
            std::optional<point> coord = ctxt.get_coordinates_text( catacurses::stdscr );
            for( const auto &it : main_menu_button_map ) {
                if( coord.has_value() && it.first.contains( coord.value() ) ) {
                    if( sel1 != it.second ) {
                        reader_submenu_open = false;
                        sel1 = it.second;
                        sel2 = sel1 == getopt( main_menu_opts::LOADCHAR ) ? last_world_pos : 0;
                        sel_line = 0;
                        on_move();
                    }
                    if( action == "SELECT" &&
                        ( sel1 == getopt( main_menu_opts::HELP ) || sel1 == getopt( main_menu_opts::QUIT ) ) ) {
                        action = "CONFIRM";
                    }
                    ui_manager::redraw();
                    match = true;
                    break;
                }
            }
            if( !match ) {
                for( const auto &it : main_menu_sub_button_map ) {
                    if( coord.has_value() && it.first.contains( coord.value() ) ) {
                        if( sel1 != it.second.first || sel2 != it.second.second ) {
                            on_move();
                        }
                        sel1 = it.second.first;
                        sel2 = it.second.second;
                        sel_line = 0;
                        if( action == "SELECT" ) {
                            action = "CONFIRM";
                        }
                        ui_manager::redraw();
                        break;
                    }
                }
            }
        }

        // also check special keys
        if( action == "QUIT" ) {
#if !defined(EMSCRIPTEN)
            if( query_yn( _( "Really quit?" ) ) ) {
#if defined(__ANDROID__)
                a11y::android::normal_exit();
#endif
                return false;
            }
#endif
        } else if( action == "LEFT" || action == "PREV_TAB" || action == "RIGHT" || action == "NEXT_TAB" ) {
            reader_submenu_open = false;
            sel_line = 0;
            sel1 = inc_clamp_wrap( sel1, action == "RIGHT" || action == "NEXT_TAB",
                                   static_cast<int>( main_menu_opts::NUM_MENU_OPTS ) );
            sel2 = sel1 == getopt( main_menu_opts::LOADCHAR ) ? last_world_pos : 0;
            on_move();
        } else if( action == "UP" || action == "DOWN" ||
                   action == "PAGE_UP" || action == "PAGE_DOWN" ||
                   action == "SCROLL_UP" || action == "SCROLL_DOWN" ) {
            int max_item_count = 0;
            int min_item_val = 0;
            main_menu_opts opt = static_cast<main_menu_opts>( sel1 );
            switch( opt ) {
                case main_menu_opts::MOTD:
                case main_menu_opts::CREDITS:
                    if( action == "UP" || action == "PAGE_UP" || action == "SCROLL_UP" ) {
                        if( sel_line > 0 ) {
                            sel_line--;
                        }
                    } else if( action == "DOWN" || action == "PAGE_DOWN" || action == "SCROLL_DOWN" ) {
                        int effective_height = sel_line + FULL_SCREEN_HEIGHT - 2;
                        if( ( opt == main_menu_opts::CREDITS && effective_height < mmenu_credits_len ) ||
                            ( opt == main_menu_opts::MOTD && effective_height < mmenu_motd_len ) ) {
                            sel_line++;
                        }
                    }
                    break;
                case main_menu_opts::LOADCHAR:
                    max_item_count = world_generator->get_all_worlds().size();
                    break;
                case main_menu_opts::WORLD:
                    // extra 1 = "Create New World"
                    max_item_count = world_generator->get_all_worlds().size() + 1;
                    break;
                case main_menu_opts::NEWCHAR:
                    max_item_count = vNewGameSubItems.size();
                    break;
                case main_menu_opts::SETTINGS:
                    max_item_count = vSettingsSubItems.size();
                    break;
                case main_menu_opts::TUTORIAL:
                case main_menu_opts::HELP:
                case main_menu_opts::QUIT:
#if defined(__ANDROID__)
                case main_menu_opts::DEBUG_LOG:
#endif
                default:
                    break;
            }
            if( max_item_count > 0 ) {
                if( action == "UP" || action == "PAGE_UP" || action == "SCROLL_UP" ) {
                    sel2--;
                    if( sel2 < min_item_val ) {
                        sel2 = max_item_count - 1;
                    }
                } else if( action == "DOWN" || action == "PAGE_DOWN" || action == "SCROLL_DOWN" ) {
                    sel2++;
                    if( sel2 >= max_item_count ) {
                        sel2 = min_item_val;
                    }
                }
                on_move();
            }
        } else if( action == "CONFIRM" ) {
#if defined(__ANDROID__)
            a11y::android::diagnostic_event( "MAIN_MENU", "confirm item=" +
                                             std::to_string( sel1 ) + " subitem=" +
                                             std::to_string( sel2 ) );
#endif
            switch( static_cast<main_menu_opts>( sel1 ) ) {
                case main_menu_opts::HELP: {
                    help_window hw;
                    hw.show();
                    break;
                }
                case main_menu_opts::QUIT:
#if defined(__ANDROID__)
                    a11y::android::normal_exit();
#endif
                    return false;
#if defined(__ANDROID__)
                case main_menu_opts::DEBUG_LOG:
                    a11y::android::open_debug_log();
                    break;
#endif
                case main_menu_opts::TUTORIAL:
                    if( MAP_SHARING::isSharing() ) {
                        on_error();
                        popup( _( "Tutorial doesn't work with shared maps." ) );
                    } else if( !confirm_realtime_progression_for_accessibility() ) {
                        break;
                    } else {
                        on_out_of_scope cleanup( [&player_character]() {
                            g->gamemode.reset();
                            player_character = avatar();
                            world_generator->set_active_world( nullptr );
                        } );
                        g->gamemode = get_special_game( special_game_type::TUTORIAL );
                        // check world
                        WORLD *world = world_generator->make_new_world( special_game_type::TUTORIAL );
                        if( world == nullptr ) {
                            break;
                        }
                        world->active_mod_order.clear();
                        world->active_mod_order.emplace_back( MOD_INFORMATION_dda );
                        world->active_mod_order.emplace_back( MOD_INFORMATION_dda_tutorial );
                        world_generator->set_active_world( world );
                        try {
                            g->setup();
                        } catch( const std::exception &err ) {
                            debugmsg( "Error: %s", err.what() );
                            break;
                        }
                        if( !g->gamemode->init() ) {
                            break;
                        }
                        cleanup.cancel();
                        start = true;
                        if( g->gametype() == special_game_type::TUTORIAL ) {
                            load_game = true;
                        }
                    }
                    break;
                case main_menu_opts::SETTINGS:
                    activate_game_settings_choice( sel2, false );
                    if( sel2 == 0 ) {
                        init_strings();
                    }
                    break;
                case main_menu_opts::WORLD:
                    sel2 = std::min<int>( sel2, world_generator->get_all_worlds().size() );
                    world_tab( sel2 > 0 ? world_generator->get_world_name( sel2 - 1 ) : "" );
                    break;
                case main_menu_opts::LOADCHAR:
                    if( static_cast<std::size_t>( sel2 ) < world_generator->get_all_worlds().size() ) {
                        start = load_character_tab( world_generator->get_world_name( sel2 ) );
                        if( start ) {
                            load_game = true;
                        }
                    } else {
                        popup( _( "No world to load." ) );
                    }
                    break;
                case main_menu_opts::NEWCHAR:
                    start = new_character_tab();
                    break;
                case main_menu_opts::MOTD:
                case main_menu_opts::CREDITS:
                default:
                    break;
            }
        }
    }
    if( start && !load_game && get_scenario() ) {
        add_msg( get_scenario()->description( player_character.male ) );

        if( get_option<std::string>( "ETERNAL_WEATHER" ) != "normal" ) {
            if( player_character.posz() >= 0 ) {
                add_msg( _( "You feel as if this %1$s will last forever…" ),
                         get_options().get_option( "ETERNAL_WEATHER" ).getValueName() );
            }
        }
    }
    return true;
}

bool main_menu::new_character_tab()
{
    if( !confirm_realtime_progression_for_accessibility() ) {
        return false;
    }

    avatar &pc = get_avatar();
    // Preset character templates
    if( sel2 == 1 ) {
        if( templates.empty() ) {
            on_error();
            popup( _( "No templates found!" ) );
            return false;
        }
        while( true ) {
            uilist mmenu( _( "Choose a preset character template" ), {} );
            mmenu.border_color = c_white;
            int opt_val = 0;
            for( const std::string &tmpl : templates ) {
                mmenu.entries.emplace_back( opt_val++, true, MENU_AUTOASSIGN, tmpl );
            }
            mmenu.entries.emplace_back( opt_val, true, 'q', _( "<- Back to Main Menu" ), c_yellow, c_yellow );
            mmenu.query();
            opt_val = mmenu.ret;
            if( opt_val < 0 || static_cast<size_t>( opt_val ) >= templates.size() ) {
                return false;
            }

            std::string res = query_popup()
                              .context( "LOAD_DELETE_CANCEL" ).default_color( c_white )
                              .message( _( "What to do with template \"%s\"?" ), templates[opt_val] )
                              .option( "LOAD" ).option( "DELETE" ).option( "CANCEL" ).cursor( 0 )
                              .query().action;
            if( res == "DELETE" &&
                query_yn( _( "Are you sure you want to delete %s?" ), templates[opt_val] ) ) {
                const auto path = PATH_INFO::templatedir() + templates[opt_val] + ".template";
                if( !remove_file( path ) ) {
                    popup( _( "Sorry, something went wrong." ) );
                } else {
                    const std::string deleted_template = templates[opt_val];
                    templates.erase( templates.begin() + opt_val );
                    if( a11y::enabled() ) {
                        // A successful delete otherwise announces nothing;
                        // the failure case already has its popup above.
                        popup( _( "Template \"%s\" deleted." ), deleted_template );
                    }
                }
            } else if( res == "LOAD" ) {
                on_out_of_scope cleanup( [&pc]() {
                    pc = avatar();
                    world_generator->set_active_world( nullptr );
                } );
                g->gamemode = nullptr;
                WORLD *world = world_generator->pick_world();
                if( world == nullptr ) {
                    continue;
                }
                if( !world->world_saves.empty() ) {
                    if( !query_yn(
                            _( "Many game features will not work correctly with multiple characters in the same world.  Create a new character anyway?" ) ) ) {
                        return false;
                    }
                }

                world_generator->set_active_world( world );
                try {
                    g->setup();
                } catch( const std::exception &err ) {
                    debugmsg( "Error: %s", err.what() );
                    continue;
                }
                if( !pc.create( character_type::TEMPLATE, templates[opt_val] ) ) {
                    load_char_templates();
                    MAPBUFFER.clear();
                    overmap_buffer.clear();
                    return false;
                }
                if( !g->start_game() ) {
                    return false;
                }
                cleanup.cancel();
                return true;
            }

            if( templates.empty() ) {
                return false;
            }
        }
    } else { ///Non-template options
        on_out_of_scope cleanup( [&pc]() {
            pc = avatar();
            world_generator->set_active_world( nullptr );
        } );
        g->gamemode = nullptr;
        // First load the mods, this is done by
        // loading the world.
        // Pick a world, suppressing prompts if it's "play now" mode.
        const bool is_play_now = sel2 == 3 || sel2 == 4;
        if( a11y::enabled() && is_play_now ) {
            const bool has_saves = std::any_of( world_generator->get_all_worlds().begin(),
            world_generator->get_all_worlds().end(), []( const auto & pair ) {
                return !pair.second->world_saves.empty();
            } );
            if( has_saves && !query_yn( _(
                                            "Play Now creates a NEW character, not your saved character.  "
                                            "To resume, use Load Game.  Create another new character?" ) ) ) {
                return false;
            }
            // Quick Play can spend a long time generating a world without a
            // menu snapshot. Confirm activation before the loading UI appears.
            a11y::android::announce( "A11Y_LOADING:" +
                                     std::string( _( "Preparing a new world.  Please wait." ) ), 1 );
        }
        WORLD *world = world_generator->pick_world( !is_play_now, is_play_now );
        if( world == nullptr ) {
            return false;
        }
        if( !world->world_saves.empty() ) {
            if( !query_yn(
                    _( "Many game features will not work correctly with multiple characters in the same world.  Create a new character anyway?" ) ) ) {
                return false;
            }
        }
        world_generator->set_active_world( world );
        try {
            g->setup();
        } catch( const std::exception &err ) {
            debugmsg( "Error: %s", err.what() );
            return false;
        }
        character_type play_type = character_type::CUSTOM;
        switch( sel2 ) {
            case 0:
                play_type = character_type::CUSTOM;
                break;
            case 2:
                play_type = character_type::RANDOM;
                break;
            case 3:
                play_type = character_type::NOW;
                break;
            case 4:
                play_type = character_type::FULL_RANDOM;
                break;
        }
        if( !pc.create( play_type ) ) {
            load_char_templates();
            MAPBUFFER.clear();
            overmap_buffer.clear();
            return false;
        }

        if( !g->start_game() ) {
            return false;
        }
        cleanup.cancel();
        return true;
    }
    return false;
}

bool main_menu::load_game( std::string const &worldname, save_t const &savegame )
{
    if( !confirm_realtime_progression_for_accessibility() ) {
        return false;
    }

    avatar &pc = get_avatar();
    on_out_of_scope cleanup( [&pc]() {
        g->gamemode.reset();
        pc = avatar();
        world_generator->set_active_world( nullptr );
    } );

    g->gamemode = nullptr;
    WORLD *world = world_generator->get_world( worldname );
    world_generator->last_world_name = world->world_name;
    world_generator->last_character_name = savegame.decoded_name();
    world_generator->save_last_world_info();
    world_generator->set_active_world( world );

#if defined(__ANDROID__)
    std::vector<std::string> cache_mod_ids;
    for( const mod_id &mod : world->active_mod_order ) {
        cache_mod_ids.push_back( mod.str() );
    }
    blueprint_cache::begin( ( world->folder_path() /
                              ( savegame.base_path() + ".loadcache" ) ).get_unrelative_path(),
                            getVersionString(), cache_mod_ids,
                            ( world->folder_path() / PATH_INFO::worldoptions() ).get_unrelative_path() );
#endif
    try {
        g->setup( true );
    } catch( const std::exception &err ) {
#if defined(__ANDROID__)
        blueprint_cache::clear();
#endif
        debugmsg( "Error: %s", err.what() );
        if( a11y::enabled() ) {
            // R20.1: a failed load must speak and must offer a way back.
            // Nothing about the save is touched here; returning false lets
            // the main menu loop offer another save or world.
            popup( _( "The save for \"%1$s\" in world \"%2$s\" could not be loaded because the "
                      "world could not be prepared.  The save was not changed, overwritten, or "
                      "deleted.  You can try another save or world from the main menu." ),
                   savegame.decoded_name(), worldname );
        }
        return false;
    }

    bool loaded = false;
    try {
        loaded = g->load( savegame );
    } catch( const std::exception &err ) {
        debugmsg( "Error: %s", err.what() );
    }
    if( loaded ) {
#if defined(__ANDROID__)
        blueprint_cache::persist();
#endif
        cleanup.cancel();
        if( a11y::android::enabled() && !a11y::android::suspended() ) {
            a11y::android::announce( "A11Y_LOADING:" +
                                     string_format( _( "Save loaded: %s." ), savegame.decoded_name() ), 1 );
        }
        return true;
    }

#if defined(__ANDROID__)
    blueprint_cache::clear();
#endif
    if( a11y::enabled() ) {
        // game::load fails silently (or through debugmsg) for a damaged,
        // missing or incompatible character save. Name the save, state
        // that it was left untouched, and name the recovery path: the
        // caller returns to the load list / main menu, where another save
        // can be chosen. No save data is overwritten or deleted on this
        // path.
        popup( _( "The save for \"%1$s\" in world \"%2$s\" could not be loaded.  It may be "
                  "damaged, missing, or from an incompatible version.  The save was not "
                  "changed, overwritten, or deleted.  You can choose another save or return "
                  "to the main menu." ),
               savegame.decoded_name(), worldname );
    }
    return false;
}

static std::optional<std::chrono::seconds> get_playtime_from_save( const WORLD *world,
        const save_t &save )
{
    cata_path playtime_file = world->folder_path() / ( save.base_path() + ".pt" );
    std::optional<std::chrono::seconds> pt_seconds;
    if( file_exist( playtime_file ) ) {
        read_from_file( playtime_file, [&pt_seconds]( std::istream & fin ) {
            if( fin.eof() ) {
                return;
            }
            std::chrono::seconds::rep dur_seconds = 0;
            fin.imbue( std::locale::classic() );
            fin >> dur_seconds;
            pt_seconds = std::chrono::seconds( dur_seconds );
        } );
    }
    return pt_seconds;
}

// R20.1: the save file's own modification time, formatted for the reader
// list. This is filesystem data about the exact file the engine would
// load (plain or zzip-compressed); when neither file exists or the time
// cannot be read, there is nothing truthful to publish and the result
// is empty.
static std::string get_save_last_saved_text( const WORLD *world, const save_t &save )
{
    const cata_path folder = world->folder_path();
    cata_path save_file = folder / ( save.base_path() + SAVE_EXTENSION );
    if( !file_exist( save_file ) ) {
        save_file = folder / ( save.base_path() + SAVE_EXTENSION + std::string( zzip_suffix ) );
        if( !file_exist( save_file ) ) {
            return std::string();
        }
    }
    std::error_code ec;
    const std::filesystem::file_time_type mtime =
        std::filesystem::last_write_time( save_file.get_unrelative_path(), ec );
    if( ec ) {
        return std::string();
    }
    // Same file-time to system-time conversion as tgz_archiver uses.
    const std::time_t when = std::chrono::system_clock::to_time_t(
                                 std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                                     mtime - std::filesystem::file_time_type::clock::now() +
                                     std::chrono::system_clock::now() ) );
    std::tm local_time {};
#if defined(_WIN32)
    localtime_s( &local_time, &when );
#else
    localtime_r( &when, &local_time );
#endif
    // NOLINTNEXTLINE(modernize-avoid-c-arrays)
    char buffer[32] {};
    if( std::strftime( buffer, sizeof( buffer ), "%Y-%m-%d %H:%M", &local_time ) == 0 ) {
        return std::string();
    }
    return buffer;
}

// R20.1: delete one character's save files inside its world folder. The
// set removed is the one the engine itself treats as belonging to the
// character: every file whose name starts with the save's base path
// (the same prefix game::move_save_to_graveyard uses for a dead
// character: .sav/.sav.zzip, .sav.log, .pt, .sav.shortcuts, ...), plus
// the diary file, which is named from save_id + "_diary" instead of the
// save prefix. World files, other characters' saves, and files outside
// the world folder (memorials, achievements) are not touched. Returns
// true only when the loadable save file itself is gone afterwards.
static bool delete_character_save_files( const WORLD *world, const save_t &save )
{
    const cata_path folder = world->folder_path();
    const std::string prefix = save.base_path() + ".";
    for( const cata_path &file : get_files_from_path( prefix, folder ) ) {
        remove_file( file );
    }
    remove_file( folder / ( base64_encode( save.decoded_name() + "_diary" ) + ".json" ) );
    return !file_exist( folder / ( save.base_path() + SAVE_EXTENSION ) ) &&
           !file_exist( folder / ( save.base_path() + SAVE_EXTENSION +
                                   std::string( zzip_suffix ) ) );
}

bool main_menu::load_character_tab( const std::string &worldname )
{
    WORLD *cur_world = world_generator->get_world( worldname );
    savegames = cur_world->world_saves;
    if( MAP_SHARING::isSharing() ) {
        auto new_end = std::remove_if( savegames.begin(), savegames.end(), []( const save_t &str ) {
            return str.decoded_name() != MAP_SHARING::getUsername();
        } );
        savegames.erase( new_end, savegames.end() );
    }

    if( savegames.empty() ) {
        on_error();
        //~ %s = world name
        popup( _( "%s has no characters to load!" ), worldname );
        return false;
    }

    // With the reader on, selecting a save opens a Load/Delete/Cancel
    // choice first (R20.1): browsing never loads, loading is its own
    // confirmation, and deleting one save is a separate confirmation
    // that names the save. The list is rebuilt after a deletion so the
    // reader never acts on a stale entry. With the reader off the
    // original one-step list is kept exactly as it was.
    while( true ) {
        uilist mmenu;
        mmenu.title = string_format( _( "Load character from \"%s\"" ), worldname );
        mmenu.border_color = c_white;
        int opt_val = 0;
        for( const save_t &s : savegames ) {
            std::optional<std::chrono::seconds> playtime = get_playtime_from_save( cur_world, s );
            std::string save_str = s.decoded_name();
            std::string playtime_str;
            if( playtime ) {
                std::chrono::seconds::rep tmp_sec = playtime->count();
                int pt_sec = static_cast<int>( tmp_sec % 60 );
                int pt_min = static_cast<int>( tmp_sec % 3600 ) / 60;
                int pt_hrs = static_cast<int>( tmp_sec / 3600 );
                playtime_str = string_format( "<color_c_light_blue>[%02d:%02d:%02d]</color>",
                                              pt_hrs, pt_min, static_cast<int>( pt_sec ) );
            }
            // TODO: Replace this API to allow adding context without an empty description.
            mmenu.entries.emplace_back( opt_val++, true, MENU_AUTOASSIGN, save_str, "", playtime_str );
            if( a11y::enabled() ) {
                // Reader-only details from the same engine data the list
                // itself uses: the world, the recorded play time (or the
                // fact that none was recorded) and the save file's own
                // modification time when it can be read.
                std::string details = string_format( _( "World: %s." ), worldname );
                if( playtime ) {
                    std::chrono::seconds::rep tmp_sec = playtime->count();
                    details += " " + string_format( _( "Play time: %02d:%02d:%02d." ),
                                                    static_cast<int>( tmp_sec / 3600 ),
                                                    static_cast<int>( tmp_sec % 3600 ) / 60,
                                                    static_cast<int>( tmp_sec % 60 ) );
                } else {
                    details += " " + std::string( _( "Play time: not recorded." ) );
                }
                const std::string last_saved = get_save_last_saved_text( cur_world, s );
                if( !last_saved.empty() ) {
                    details += " " + string_format( _( "Last saved: %s." ), last_saved );
                }
                mmenu.entries.back().a11y_value = details;
            }
        }
        mmenu.entries.emplace_back( opt_val, true, 'q', _( "<- Back to Main Menu" ), c_yellow, c_yellow );
        mmenu.query();
        opt_val = mmenu.ret;
        if( opt_val < 0 || static_cast<size_t>( opt_val ) >= savegames.size() ) {
            return false;
        }

        const save_t chosen = savegames[opt_val];
        if( !a11y::enabled() ) {
            return main_menu::load_game( worldname, chosen );
        }

        const std::string res = query_popup()
                                .context( "LOAD_DELETE_CANCEL" ).default_color( c_white )
                                .message( _( "What to do with the save for \"%s\" in world \"%s\"?" ),
                                          chosen.decoded_name(), worldname )
                                .option( "LOAD" ).option( "DELETE" ).option( "CANCEL" ).cursor( 0 )
                                .query().action;
        if( res == "LOAD" ) {
            return main_menu::load_game( worldname, chosen );
        }
        if( res == "DELETE" &&
            query_yn( string_format(
                          _( "Delete the save for \"%1$s\" in world \"%2$s\" permanently?  This deletes the character's save files in that world.  This cannot be undone." ),
                          chosen.decoded_name(), worldname ) ) ) {
            if( delete_character_save_files( cur_world, chosen ) ) {
                cur_world->world_saves.erase(
                    std::remove( cur_world->world_saves.begin(), cur_world->world_saves.end(),
                                 chosen ),
                    cur_world->world_saves.end() );
                savegames.erase( savegames.begin() + opt_val );
                popup( _( "Save for \"%s\" deleted." ), chosen.decoded_name() );
            } else {
                // The entry stays in the list: claiming a deletion that
                // did not happen would strand the reader with a save
                // they believe is gone.
                popup( _( "The save for \"%s\" could not be deleted completely, so it has not been removed from the list." ),
                       chosen.decoded_name() );
            }
        }
        if( savegames.empty() ) {
            return false;
        }
    }
}

void main_menu::world_tab( const std::string &worldname )
{
    // Create world
    if( sel2 == 0 ) {
        WORLD *world = world_generator->make_new_world();
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        if( world != nullptr && world->world_name < world_generator->all_worldnames()[last_world_pos] ) {
            last_world_pos++;
        }
        return;
    }

    uilist mmenu( string_format( _( "Manage world \"%s\"" ), worldname ), {} );
    mmenu.border_color = c_white;
    int opt_val = 0;
    std::array<char, 6> hotkeys = { 'm', 's', 't', 'c', 'd', 'r' };
    for( const std::string &it : vWorldSubItems ) {
        mmenu.entries.emplace_back( opt_val, true, hotkeys[opt_val],
                                    remove_color_tags( shortcut_text( c_white, it ) ) );
        ++opt_val;
    }
    mmenu.entries.emplace_back( opt_val, true, 'q', _( "<- Back to Main Menu" ), c_yellow, c_yellow );
    mmenu.query();
    opt_val = mmenu.ret;
    if( opt_val < 0 || static_cast<size_t>( opt_val ) >= vWorldSubItems.size() ) {
        return;
    }

    // Returns false when the world folder (delete) or its saves (reset)
    // survived the removal, so the caller can report the failure instead
    // of the unconditional success popup. delete_world itself
    // reports nothing, and its signature cannot change here.
    auto clear_world = [this, &worldname]( bool do_delete ) -> bool {
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        if( last_world_pos > 0 && worldname <= world_generator->all_worldnames()[last_world_pos] )
        {
            last_world_pos--;
        }
        const WORLD *world = world_generator->get_world( worldname );
        const std::filesystem::path folder = world != nullptr
        ? world->folder_path().get_unrelative_path()
        : std::filesystem::path();
        if( folder.empty() )
        {
            return false;
        }
        world_generator->delete_world( worldname, do_delete );
        savegames.clear();
        MAPBUFFER.clear();
        overmap_buffer.clear();
        std::error_code ec;
        if( do_delete )
        {
            const bool gone = !std::filesystem::exists( folder, ec );
            if( ec || !gone ) {
                return false;
            }
            sel2 = 0; // reset to create world selection
            return true;
        }
        // Reset keeps the folder by design, but only options, the mod
        // list and compression dictionaries may remain. Any other file
        // means the saves were not actually removed.
        if( !std::filesystem::exists( folder, ec ) )
        {
            return false;
        }
        for( std::filesystem::recursive_directory_iterator it( folder, ec ), end;
             !ec && it != end; it.increment( ec ) )
        {
            if( !it->is_regular_file( ec ) ) {
                continue;
            }
            const std::filesystem::path file = it->path();
            const std::string filename = file.filename().generic_u8string();
            if( filename == PATH_INFO::worldoptions() || filename == "mods.json" ||
                file.extension().generic_u8string() == ".dict" ) {
                continue;
            }
            return false;
        }
        return !ec;
    };

    switch( opt_val ) {
        case 0: // Active World Mods
            world_generator->show_active_world_mods(
                world_generator->get_world( worldname )->active_mod_order );
            break;
        case 1: // Copy World settings
            world_generator->make_new_world( true, worldname );
            break;
        case 2: // Character to Template
            if( load_character_tab( worldname ) ) {
                avatar &pc = get_avatar();
                pc.setID( character_id(), true );
                pc.reset_all_missions();
                pc.character_to_template( pc.name );
                pc = avatar();
                MAPBUFFER.clear();
                overmap_buffer.clear();
                load_char_templates();
            }
            break;
        case 3: // Toggle save compression
            if( world_generator->get_world( worldname )->has_compression_enabled() ) {
                if( query_yn( _( "Disable save compression?" ) ) ) {
                    const bool changed = world_generator->get_world( worldname )
                                         ->set_compression_enabled( false );
                    if( a11y::enabled() ) {
                        // The toggle otherwise gives the reader no result.
                        popup( changed ? _( "Save compression disabled for world \"%s\"." )
                               : _( "Save compression could not be changed for world \"%s\"." ),
                               worldname );
                    }
                }
            } else {
                if( query_yn( _( "Enable save compression?" ) ) ) {
                    const bool changed = world_generator->get_world( worldname )
                                         ->set_compression_enabled( true );
                    if( a11y::enabled() ) {
                        popup( changed ? _( "Save compression enabled for world \"%s\"." )
                               : _( "Save compression could not be changed for world \"%s\"." ),
                               worldname );
                    }
                }
            }
            break;
        case 4: { // Delete World
            WORLD *world = world_generator->get_world( worldname );
            const size_t save_count = world != nullptr ? world->world_saves.size() : 0;
            const bool confirmed = a11y::enabled()
                                   ? confirm_world_removal_for_reader( worldname, save_count, true )
                                   : query_yn( _( "Delete the world and all saves within?" ) );
            if( confirmed ) {
                const bool deleted = clear_world( true );
                if( a11y::enabled() ) {
                    popup( deleted ? _( "World \"%s\" deleted." )
                           : _( "World \"%s\" could not be deleted." ), worldname );
                }
            }
            break;
        }
        case 5: { // Reset World
            WORLD *world = world_generator->get_world( worldname );
            const size_t save_count = world != nullptr ? world->world_saves.size() : 0;
            const bool confirmed = a11y::enabled()
                                   ? confirm_world_removal_for_reader( worldname, save_count, false )
                                   : query_yn( _( "Remove all saves and regenerate world?" ) );
            if( confirmed ) {
                const bool reset = clear_world( false );
                if( a11y::enabled() ) {
                    popup( reset ? _( "World \"%s\" reset.  All of its saves were removed." )
                           : _( "World \"%s\" could not be reset." ), worldname );
                }
            }
            break;
        }
        default:
            break;
    }
}

std::string main_menu::halloween_spider()
{
    static const std::string spider =
        "\\ \\ \\/ / / / / / / /\n"
        " \\ \\/\\/ / / / / / /\n"
        "\\ \\/__\\/ / / / / /\n"
        " \\/____\\/ / / / /\n"
        "\\/______\\/ / / /\n"
        "/________\\/ / /\n"
        "__________\\/ /\n"
        "___________\\/\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "  , .   |  . ,\n" // NOLINT(cata-text-style)
        "  { | ,--, | }\n" // NOLINT(cata-text-style)
        "   \\\\{~~~~}//\n"
        "  /_/ {<color_c_red>..</color>} \\_\\\n"
        "  { {      } }\n"
        "  , ,      , ."; // NOLINT(cata-text-style)

    return spider;
}

std::string main_menu::halloween_graves()
{
    static const std::string graves =
        "                    _\n"
        "        -q       __(\")_\n"
        "         (\\      \\_  _/\n"
        " .-.   .-''\"'.     |/\n" // NOLINT(cata-text-style)
        "|RIP|  | RIP |   .-.\n"
        "|   |  |     |  |RIP|\n"
        ";   ;  |     | ,'---',"; // NOLINT(cata-text-style)

    return graves;
}
