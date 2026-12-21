#include "main_menu.h"
#include "ui_salvamentos.h"
#include "traducao_doug.h"
#include "ui_traducao.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <initializer_list>
#include <istream>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <string>

#if defined(EMSCRIPTEN)
#include <emscripten.h>
#endif

#include "auto_pickup.h"
#include "avatar.h"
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
#include "cata_imgui.h"
#include "input.h"
#include "ui_estilo.h"
#include "ui_dialogos.h"
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#if defined(TILES)
#include "sdl_wrappers.h"
#include "sdltiles.h"
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

static const mod_id MOD_INFORMATION_dda( "dda" );
static const mod_id MOD_INFORMATION_dda_tutorial( "dda_tutorial" );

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
    NUM_MENU_OPTS,
};

std::string main_menu::queued_world_to_load;
std::string main_menu::queued_save_id_to_load;

static int getopt( main_menu_opts o )
{
    return static_cast<int>( o );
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
    center_print( w_open, iLine, c_light_blue,
                  string_format( _( "Version: 0.I-1 (Ito-1) Stable Release" ),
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
        _( "Allows you to fully customize points pool, scenario, and character's profession, stats, traits, skills and other parameters." ) );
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

    vSettingsSubItems.clear();
    vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "<O|o>ptions" ) );
    vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "Ke<y|Y>bindings" ) );
    vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "A<u|U>topickup" ) );
    vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "Sa<f|F>emode" ) );
    vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "Colo<r|R>s" ) );
    vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "ImGui <S|s>tyles" ) );
    vSettingsSubItems.emplace_back( pgettext( "Main Menu|Settings", "<I|i>mGui Demo Screen" ) );
    // Doug Edition (índice 7).
    vSettingsSubItems.emplace_back( _d( "<T|t>raduzir o jogo" ) );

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

    for( std::string path : get_files_from_path( ".template", PATH_INFO::templatedir(), false,
            true ) ) {
        path.erase( path.find( ".template" ), std::string::npos );
        path.erase( 0, path.find_last_of( "\\/" ) + 1 );
        templates.push_back( path );
    }
    std::sort( templates.begin(), templates.end(), localized_compare );
}


// ---------------------------------------------------------------------------
// Nova interface: menu principal em ImGui.
// À esquerda, o título e os botões grandes (com ícones desenhados); à direita,
// o "submenu" da opção marcada (novo jogo, mundos, configurações...) em cartões.
// A lógica do jogo continua a mesma: a janela só muda sel1/sel2 e pede
// "CONFIRM" ao laço de opening_screen().
// ---------------------------------------------------------------------------
namespace
{
// Tira as marcas de tecla "<N|n>" dos textos do jogo ("<N|n>ovo" -> "Novo").
std::string sem_marcas( const std::string &t )
{
    std::string r;
    for( size_t i = 0; i < t.size(); ++i ) {
        if( t[i] == '<' ) {
            const size_t barra = t.find( '|', i );
            const size_t fim = t.find( '>', i );
            if( barra != std::string::npos && fim != std::string::npos && barra < fim ) {
                r += t.substr( i + 1, barra - i - 1 );
                i = fim;
                continue;
            }
        }
        r += t[i];
    }
    return r;
}

enum class icone_menu { continuar, novo, carregar, mundo, tutorial, config, ajuda, novidades, creditos, sair };

// Lixeira simples (tampa, alça e corpo com listras).
static void desenhar_lixeira( ImDrawList *dl, const ImVec2 &c, float r, ImU32 cor )
{
    dl->AddLine( ImVec2( c.x - r, c.y - r * 0.7f ), ImVec2( c.x + r, c.y - r * 0.7f ), cor, 2.0f );
    dl->AddRect( ImVec2( c.x - r * 0.35f, c.y - r * 1.05f ), ImVec2( c.x + r * 0.35f, c.y - r * 0.7f ), cor, 1.0f, 0, 1.5f );
    dl->AddRect( ImVec2( c.x - r * 0.75f, c.y - r * 0.55f ), ImVec2( c.x + r * 0.75f, c.y + r ), cor, 2.0f, 0, 1.8f );
    dl->AddLine( ImVec2( c.x - r * 0.3f, c.y - r * 0.3f ), ImVec2( c.x - r * 0.3f, c.y + r * 0.75f ), cor, 1.5f );
    dl->AddLine( ImVec2( c.x + r * 0.3f, c.y - r * 0.3f ), ImVec2( c.x + r * 0.3f, c.y + r * 0.75f ), cor, 1.5f );
}

void desenhar_icone( ImDrawList *dl, icone_menu ic, const ImVec2 &c, float r, ImU32 cor )
{
    const float g = std::max( 1.5f, r * 0.14f );
    switch( ic ) {
        case icone_menu::continuar:
            dl->AddTriangleFilled( ImVec2( c.x - r * 0.45f, c.y - r * 0.6f ), ImVec2( c.x - r * 0.45f, c.y + r * 0.6f ),
                                   ImVec2( c.x + r * 0.6f, c.y ), cor );
            break;
        case icone_menu::novo:
            dl->AddLine( ImVec2( c.x - r * 0.6f, c.y ), ImVec2( c.x + r * 0.6f, c.y ), cor, g * 1.3f );
            dl->AddLine( ImVec2( c.x, c.y - r * 0.6f ), ImVec2( c.x, c.y + r * 0.6f ), cor, g * 1.3f );
            break;
        case icone_menu::carregar:
            dl->AddRect( ImVec2( c.x - r * 0.65f, c.y - r * 0.35f ), ImVec2( c.x + r * 0.65f, c.y + r * 0.55f ), cor, 2.0f, 0, g );
            dl->AddLine( ImVec2( c.x - r * 0.65f, c.y - r * 0.35f ), ImVec2( c.x - r * 0.2f, c.y - r * 0.6f ), cor, g );
            dl->AddLine( ImVec2( c.x - r * 0.2f, c.y - r * 0.6f ), ImVec2( c.x + r * 0.1f, c.y - r * 0.35f ), cor, g );
            break;
        case icone_menu::mundo:
            dl->AddCircle( c, r * 0.65f, cor, 24, g );
            dl->AddLine( ImVec2( c.x - r * 0.65f, c.y ), ImVec2( c.x + r * 0.65f, c.y ), cor, g );
            dl->AddBezierCubic( ImVec2( c.x, c.y - r * 0.65f ), ImVec2( c.x - r * 0.45f, c.y - r * 0.2f ),
                                ImVec2( c.x - r * 0.45f, c.y + r * 0.2f ), ImVec2( c.x, c.y + r * 0.65f ), cor, g );
            dl->AddBezierCubic( ImVec2( c.x, c.y - r * 0.65f ), ImVec2( c.x + r * 0.45f, c.y - r * 0.2f ),
                                ImVec2( c.x + r * 0.45f, c.y + r * 0.2f ), ImVec2( c.x, c.y + r * 0.65f ), cor, g );
            break;
        case icone_menu::tutorial:
            dl->AddRect( ImVec2( c.x - r * 0.55f, c.y - r * 0.6f ), ImVec2( c.x + r * 0.55f, c.y + r * 0.6f ), cor, 2.0f, 0, g );
            dl->AddLine( ImVec2( c.x - r * 0.3f, c.y - r * 0.25f ), ImVec2( c.x + r * 0.3f, c.y - r * 0.25f ), cor, g );
            dl->AddLine( ImVec2( c.x - r * 0.3f, c.y + r * 0.05f ), ImVec2( c.x + r * 0.3f, c.y + r * 0.05f ), cor, g );
            dl->AddLine( ImVec2( c.x - r * 0.3f, c.y + r * 0.35f ), ImVec2( c.x + r * 0.1f, c.y + r * 0.35f ), cor, g );
            break;
        case icone_menu::config:
            dl->AddCircle( c, r * 0.32f, cor, 16, g );
            for( int k = 0; k < 8; ++k ) {
                const float a = k * IM_PI / 4.0f;
                dl->AddLine( ImVec2( c.x + std::cos( a ) * r * 0.45f, c.y + std::sin( a ) * r * 0.45f ),
                             ImVec2( c.x + std::cos( a ) * r * 0.68f, c.y + std::sin( a ) * r * 0.68f ), cor, g * 1.4f );
            }
            break;
        case icone_menu::ajuda: {
            dl->AddCircle( c, r * 0.65f, cor, 24, g );
            const ImVec2 t = ImGui::CalcTextSize( "?" );
            dl->AddText( ImVec2( c.x - t.x * 0.5f, c.y - t.y * 0.5f ), cor, "?" );
            break;
        }
        case icone_menu::novidades:
            dl->AddRect( ImVec2( c.x - r * 0.6f, c.y - r * 0.45f ), ImVec2( c.x + r * 0.6f, c.y + r * 0.45f ), cor, 2.0f, 0, g );
            dl->AddLine( ImVec2( c.x - r * 0.6f, c.y - r * 0.45f ), ImVec2( c.x, c.y + r * 0.05f ), cor, g );
            dl->AddLine( ImVec2( c.x + r * 0.6f, c.y - r * 0.45f ), ImVec2( c.x, c.y + r * 0.05f ), cor, g );
            break;
        case icone_menu::creditos:
            dl->AddNgonFilled( c, r * 0.6f, cor, 5 );
            break;
        case icone_menu::sair:
            dl->AddRect( ImVec2( c.x - r * 0.5f, c.y - r * 0.65f ), ImVec2( c.x + r * 0.15f, c.y + r * 0.65f ), cor, 2.0f, 0, g );
            dl->AddLine( ImVec2( c.x, c.y ), ImVec2( c.x + r * 0.7f, c.y ), cor, g );
            dl->AddLine( ImVec2( c.x + r * 0.7f, c.y ), ImVec2( c.x + r * 0.45f, c.y - r * 0.25f ), cor, g );
            dl->AddLine( ImVec2( c.x + r * 0.7f, c.y ), ImVec2( c.x + r * 0.45f, c.y + r * 0.25f ), cor, g );
            break;
    }
}
} // namespace


// Nova interface: o mouse só escolhe uma opção quando é de fato mexido. Assim,
// com o mouse parado, as setas não "brigam" com ele quando a lista rola embaixo.
static bool mouse_mexeu()
{
    const ImVec2 d = ImGui::GetIO().MouseDelta;
    return d.x != 0.0f || d.y != 0.0f;
}

class menu_principal_novo : public cataimgui::window
{
    public:
        explicit menu_principal_novo( main_menu &m ) : cataimgui::window( "##menu_principal",
                    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus |
                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus ), mm( m ) {
            preparar_continuar();
#if defined(TILES)
            // A arte da tela de carregamento (o jornal "CATACLYSM!!!") enfeita o menu.
            try {
                SDL_Surface_Ptr surf = load_image( ( PATH_INFO::gfxdir() / "cdda.png" ).get_unrelative_path().u8string().c_str() );
                if( surf ) {
                    arte_tam = ImVec2( static_cast<float>( surf->w ), static_cast<float>( surf->h ) );
                    arte = CreateTextureFromSurface( get_sdl_renderer(), surf );
                }
            } catch( const std::exception & ) {
                // Sem a imagem, o menu fica só com o título.
            }
            // O "Z" verde, ícone do jogo.
            try {
                SDL_Surface_Ptr surf = load_image( ( PATH_INFO::datadir_path() / "cataicon.ico" ).get_unrelative_path().u8string().c_str() );
                if( surf ) {
                    icone_z = CreateTextureFromSurface( get_sdl_renderer(), surf );
                }
            } catch( const std::exception & ) {
            }
#endif
        }

        int foco = 0;               // 0 = botões da esquerda, 1 = submenu da direita
        bool confirmar = false;     // pedir "CONFIRM" com sel1/sel2 atuais
        bool continuar = false;     // carregar o último jogo
        bool abrir_salvamentos = false;   // botão "Jogos salvos"
        std::string apagar_mundo;   // pedido de apagar este mundo (lixeira no cartão)
        std::string pedido_idioma;  // código do idioma, ou "jogador:<nome>" (barra de idiomas)
        std::string continuar_mundo;
        std::string continuar_personagem;

        void draw() override {
            const ui_estilo::escopo estilo( ui_estilo::laranja );
            cataimgui::window::draw();
        }

        // Ordem dos botões da esquerda: -1 = "Continuar".
        std::vector<int> ordem() const {
            std::vector<int> r;
            if( !continuar_mundo.empty() ) {
                r.push_back( -1 );
            }
            for( main_menu_opts o : {
                     main_menu_opts::NEWCHAR, main_menu_opts::LOADCHAR, main_menu_opts::WORLD,
                     main_menu_opts::SETTINGS, main_menu_opts::TUTORIAL, main_menu_opts::HELP,
                     main_menu_opts::MOTD, main_menu_opts::CREDITS, main_menu_opts::QUIT
                 } ) {
                r.push_back( static_cast<int>( o ) );
            }
            return r;
        }

        int marcado_esquerda = -2;   // -2 = segue sel1; -1 = "Continuar"

        int item_esquerda() const {
            return marcado_esquerda == -2 ? mm.sel1 : marcado_esquerda;
        }

        bool tem_submenu( int opt ) const {
            switch( static_cast<main_menu_opts>( opt ) ) {
                case main_menu_opts::NEWCHAR:
                case main_menu_opts::LOADCHAR:
                case main_menu_opts::WORLD:
                case main_menu_opts::SETTINGS:
                    return tamanho_submenu( opt ) > 0;
                default:
                    return false;
            }
        }

        int tamanho_submenu( int opt ) const {
            switch( static_cast<main_menu_opts>( opt ) ) {
                case main_menu_opts::NEWCHAR:
                    return static_cast<int>( mm.vNewGameSubItems.size() );
                case main_menu_opts::LOADCHAR:
                    return static_cast<int>( world_generator->get_all_worlds().size() );
                case main_menu_opts::WORLD:
                    return static_cast<int>( world_generator->get_all_worlds().size() ) + 1;
                case main_menu_opts::SETTINGS:
                    return static_cast<int>( mm.vSettingsSubItems.size() );
                default:
                    return 0;
            }
        }

        void escolher_esquerda( int opt ) {
            if( opt == -1 ) {
                marcado_esquerda = -1;
                return;
            }
            marcado_esquerda = -2;
            if( mm.sel1 != opt ) {
                mm.sel1 = opt;
                mm.sel2 = opt == static_cast<int>( main_menu_opts::LOADCHAR ) ? static_cast<int>( mm.last_world_pos ) : 0;
                mm.on_move();
            }
        }

        void mover_esquerda( int d ) {
            const std::vector<int> o = ordem();
            const int atual = item_esquerda();
            int i = 0;
            for( size_t k = 0; k < o.size(); ++k ) {
                if( o[k] == atual ) {
                    i = static_cast<int>( k );
                }
            }
            i = ( i + d + static_cast<int>( o.size() ) ) % static_cast<int>( o.size() );
            escolher_esquerda( o[i] );
        }

        // Enter / Espaço / 5 nos botões da esquerda.
        void ativar_esquerda() {
            const int opt = item_esquerda();
            if( opt == -1 ) {
                continuar = true;
            } else if( tem_submenu( opt ) ) {
                foco = 1;
            } else {
                confirmar = true;
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            const ImVec2 t = ImGui::GetMainViewport()->Size;
            return { 0.0f, 0.0f, t.x, t.y };
        }

        void draw_controls() override {
            const ImVec2 tela = ImGui::GetContentRegionAvail();
            const float esq = std::clamp( tela.x * 0.32f, 300.0f, 460.0f );
            desenhar_fundo( esq );
            ImGui::BeginChild( "esquerda", ImVec2( esq, tela.y ), ImGuiChildFlags_None, ImGuiWindowFlags_NoNavInputs );
            coluna_esquerda();
            ImGui::EndChild();
            ImGui::SameLine( 0.0f, 24.0f );
            ImGui::BeginChild( "direita", ImVec2( 0.0f, tela.y ), ImGuiChildFlags_None, ImGuiWindowFlags_NoNavInputs );
            coluna_direita();
            ImGui::EndChild();
        }

    private:
        main_menu &mm;
        int ultimo_hover = -999;
        bool algum_hover = false;
#if defined(TILES)
        SDL_Texture_Ptr arte;
        SDL_Texture_Ptr icone_z;
#endif
        ImVec2 arte_tam = ImVec2( 0, 0 );

        // Fundo: a arte do jogo, bem apagada, do lado direito; e uma faixa mais
        // escura atrás dos botões.
        void desenhar_fundo( float esq ) {
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const ImVec2 p = ImGui::GetWindowPos();
            const ImVec2 t = ImGui::GetWindowSize();
            dl->AddRectFilledMultiColor( p, ImVec2( p.x + esq + 30.0f, p.y + t.y ),
                                         IM_COL32( 30, 16, 10, 255 ), IM_COL32( 22, 22, 24, 255 ),
                                         IM_COL32( 22, 22, 24, 255 ), IM_COL32( 40, 18, 10, 255 ) );
#if defined(TILES)
            if( arte && arte_tam.x > 0 ) {
                const float alt = t.y * 0.92f;
                const float larg = alt * arte_tam.x / arte_tam.y;
                const float x1 = p.x + t.x - 10.0f;
                const ImVec2 a( std::max( p.x + esq + 40.0f, x1 - larg ), p.y + ( t.y - alt ) * 0.5f );
                const ImVec2 b( a.x + larg, a.y + alt );
                dl->AddImage( reinterpret_cast<ImTextureID>( arte.get() ), a, b, ImVec2( 0, 0 ), ImVec2( 1, 1 ),
                              IM_COL32( 255, 255, 255, 46 ) );
            }
#endif
            // Se o mouse saiu de todos os botões, o próximo que ele tocar marca de novo.
            if( !algum_hover ) {
                ultimo_hover = -999;
            }
            algum_hover = false;
        }

        // O logo original do jogo, em letras ASCII (data/title), desenhado na área
        // livre do lado direito: uma homenagem à comunidade que mantém o jogo.
        // Cada caractere vai numa "casa" de largura fixa, como num terminal.
        // O título do jogo (com as versões de época do próprio jogo: Natal, Halloween...).
        std::vector<std::string> titulo_normal;

        void desenhar_logo_ascii() {
            if( titulo_normal.empty() ) {
                titulo_normal = mm.mmenu_title;
            }
            if( titulo_normal.empty() ) {
                return;
            }
            size_t colunas = 0;
            for( const std::string &l : titulo_normal ) {
                colunas = std::max( colunas, static_cast<size_t>( utf8_width( remove_color_tags( l ) ) ) );
            }
            if( colunas == 0 ) {
                return;
            }
            const float rodape = ImGui::GetTextLineHeight() * 2.6f;
            const ImVec2 inicio = ImGui::GetCursorScreenPos();
            const float larg = ImGui::GetContentRegionAvail().x;
            const float livre = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y - inicio.y - 24.0f - rodape;
            const float linhas = static_cast<float>( titulo_normal.size() );
            // Tamanho da letra: o maior que cabe na largura e na altura livres.
            float tam = std::min( { 22.0f, larg * 0.9f / ( colunas * 0.62f ), livre / ( linhas * 1.12f ) } );
            if( tam < 7.0f ) {
                return;   // não cabe: melhor não mostrar do que mostrar espremido
            }
            const float cel_x = tam * 0.62f;
            const float cel_y = tam * 1.12f;
            const float larg_logo = cel_x * colunas;
            const float alt_logo = cel_y * linhas;
            const ImVec2 origem( inicio.x + ( larg - larg_logo ) * 0.5f,
                                 inicio.y + std::max( 12.0f, ( livre - alt_logo ) * 0.5f ) );
            ImDrawList *dl = ImGui::GetWindowDrawList();
            // Um fundo escuro atrás do logo, para ele aparecer bem por cima da arte.
            dl->AddRectFilled( ImVec2( origem.x - 18.0f, origem.y - 14.0f ),
                               ImVec2( origem.x + larg_logo + 18.0f, origem.y + alt_logo + rodape + 10.0f ),
                               IM_COL32( 10, 10, 12, 215 ), 12.0f );
            ImFont *fonte = ImGui::GetFont();
            float y = origem.y;
            for( const std::string &linha : titulo_normal ) {
                std::vector<nc_color> pilha = { c_white };
                float x = origem.x;
                for( size_t i = 0; i < linha.size(); ) {
                    if( linha[i] == '<' ) {
                        const size_t fim = linha.find( '>', i );
                        if( fim != std::string::npos ) {
                            const color_tag_parse_result r = get_color_from_tag( std::string_view( linha ).substr( i, fim - i + 1 ),
                                                             report_color_error::no );
                            if( r.type == color_tag_parse_result::open_color_tag ) {
                                pilha.push_back( r.color );
                                i = fim + 1;
                                continue;
                            } else if( r.type == color_tag_parse_result::close_color_tag ) {
                                if( pilha.size() > 1 ) {
                                    pilha.pop_back();
                                }
                                i = fim + 1;
                                continue;
                            }
                        }
                    }
                    // Um caractere UTF-8.
                    size_t n = 1;
                    const unsigned char c = static_cast<unsigned char>( linha[i] );
                    if( c >= 0xF0 ) {
                        n = 4;
                    } else if( c >= 0xE0 ) {
                        n = 3;
                    } else if( c >= 0xC0 ) {
                        n = 2;
                    }
                    const std::string ch = linha.substr( i, n );
                    if( ch != " " ) {
                        const ImVec2 tc = fonte->CalcTextSizeA( tam, FLT_MAX, 0.0f, ch.c_str() );
                        dl->AddText( fonte, tam, ImVec2( x + ( cel_x - tc.x ) * 0.5f, y ),
                                     ImGui::GetColorU32( cataimgui::imvec4_from_color( pilha.back() ) ), ch.c_str() );
                    }
                    x += cel_x;
                    i += n;
                }
                y += cel_y;
            }
            // Reconhecimento.
            const char *agradecimento = _d( "Cataclysm: Dark Days Ahead é feito por uma comunidade de voluntários." );
            const char *agradecimento2 = _d( "Obrigado a todas as pessoas que constroem este jogo (veja os Créditos)." );
            const ImVec2 t1 = ImGui::CalcTextSize( agradecimento );
            const ImVec2 t2 = ImGui::CalcTextSize( agradecimento2 );
            const float cx = origem.x + larg_logo * 0.5f;
            dl->AddText( ImVec2( cx - t1.x * 0.5f, y + 8.0f ), ImGui::GetColorU32( ui_estilo::cor_suave ), agradecimento );
            dl->AddText( ImVec2( cx - t2.x * 0.5f, y + 8.0f + t1.y + 2.0f ), ImGui::GetColorU32( ui_estilo::cor_apagado ),
                         agradecimento2 );
        }

        void preparar_continuar() {
            const std::string &mundo = world_generator->last_world_name;
            const std::string &nome = world_generator->last_character_name;
            if( mundo.empty() || nome.empty() ) {
                return;
            }
            WORLD *w = world_generator->get_world( mundo );
            if( w == nullptr ) {
                return;
            }
            for( const save_t &s : w->world_saves ) {
                if( s.decoded_name() == nome ) {
                    continuar_mundo = mundo;
                    continuar_personagem = nome;
                    return;
                }
            }
        }

        std::string rotulo( int opt ) const {
            switch( opt ) {
                case -1:
                    return _d( "Continuar" );
                case static_cast<int>( main_menu_opts::NEWCHAR ):
                    return _d( "Novo jogo" );
                case static_cast<int>( main_menu_opts::LOADCHAR ):
                    return _d( "Carregar" );
                case static_cast<int>( main_menu_opts::WORLD ):
                    return _d( "Mundos" );
                case static_cast<int>( main_menu_opts::SETTINGS ):
                    return _d( "Configurações" );
                case static_cast<int>( main_menu_opts::TUTORIAL ):
                    return _d( "Tutorial" );
                case static_cast<int>( main_menu_opts::HELP ):
                    return _d( "Ajuda" );
                case static_cast<int>( main_menu_opts::MOTD ):
                    return _d( "Mensagem do dia" );
                case static_cast<int>( main_menu_opts::CREDITS ):
                    return _d( "Créditos" );
                case static_cast<int>( main_menu_opts::QUIT ):
                    return _d( "Sair" );
            }
            return "?";
        }

        icone_menu icone( int opt ) const {
            switch( opt ) {
                case -1:
                    return icone_menu::continuar;
                case static_cast<int>( main_menu_opts::NEWCHAR ):
                    return icone_menu::novo;
                case static_cast<int>( main_menu_opts::LOADCHAR ):
                    return icone_menu::carregar;
                case static_cast<int>( main_menu_opts::WORLD ):
                    return icone_menu::mundo;
                case static_cast<int>( main_menu_opts::SETTINGS ):
                    return icone_menu::config;
                case static_cast<int>( main_menu_opts::TUTORIAL ):
                    return icone_menu::tutorial;
                case static_cast<int>( main_menu_opts::HELP ):
                    return icone_menu::ajuda;
                case static_cast<int>( main_menu_opts::MOTD ):
                    return icone_menu::novidades;
                case static_cast<int>( main_menu_opts::CREDITS ):
                    return icone_menu::creditos;
                default:
                    return icone_menu::sair;
            }
        }

        void coluna_esquerda() {
            const ui_estilo::tema &t = ui_estilo::laranja;
            // Título: letras grandes com sombra e um "rasgo" vermelho embaixo.
            {
                ImDrawList *dt = ImGui::GetWindowDrawList();
                ImGui::Dummy( ImVec2( 1.0f, 22.0f ) );
                ImVec2 p = ImGui::GetCursorScreenPos();
                const char *nome = "CATACLYSM";
                // O maior tamanho que cabe na coluna (contando o ícone, que tem 1,5x a letra).
                const float w1 = ImGui::GetFont()->CalcTextSizeA( 1.0f, FLT_MAX, 0.0f, nome ).x;
                const float tam = std::min( ImGui::GetFontSize() * 3.1f,
                                            ( ImGui::GetContentRegionAvail().x - 14.0f ) / ( w1 + 1.5f ) );
#if defined(TILES)
                if( icone_z ) {
                    // O ícone "Z" do jogo antes do nome.
                    const float lado = tam * 1.5f;
                    dt->AddImage( reinterpret_cast<ImTextureID>( icone_z.get() ), ImVec2( p.x, p.y - 4.0f ),
                                  ImVec2( p.x + lado, p.y - 4.0f + lado ) );
                    p.x += lado + 10.0f;
                }
#endif
                for( int k = 3; k >= 1; --k ) {
                    dt->AddText( ImGui::GetFont(), tam, ImVec2( p.x + k, p.y + k ), IM_COL32( 0, 0, 0, 120 ), nome );
                }
                dt->AddText( ImGui::GetFont(), tam, p, ImGui::GetColorU32( t.texto_claro ), nome );
                const ImVec2 tn = ImGui::GetFont()->CalcTextSizeA( tam, FLT_MAX, 0.0f, nome );
                const float yl = p.y + tn.y + 4.0f;
                dt->AddRectFilled( ImVec2( p.x, yl ), ImVec2( p.x + tn.x, yl + 4.0f ), IM_COL32( 170, 40, 30, 255 ), 2.0f );
                dt->AddRectFilled( ImVec2( p.x + tn.x * 0.62f, yl + 4.0f ), ImVec2( p.x + tn.x * 0.66f, yl + 12.0f ),
                                   IM_COL32( 170, 40, 30, 200 ), 1.0f );
                dt->AddRectFilled( ImVec2( p.x + tn.x * 0.2f, yl + 4.0f ), ImVec2( p.x + tn.x * 0.215f, yl + 9.0f ),
                                   IM_COL32( 170, 40, 30, 170 ), 1.0f );
                const float tam2 = ImGui::GetFontSize() * 1.35f;
                const char *sub = "D A R K   D A Y S   A H E A D";
                dt->AddText( ImGui::GetFont(), tam2, ImVec2( p.x + 2.0f, yl + 16.0f ), ImGui::GetColorU32( ui_estilo::cor_suave ),
                             sub );
                ImGui::Dummy( ImVec2( tn.x, tn.y + 16.0f + tam2 + 8.0f ) );
            }
            // O nome desta versão (não oficial), discreto, embaixo do título.
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::laranja.destaque_claro );
            ImGui::TextUnformatted( _d( "Doug Edition" ) );
            ImGui::PopStyleColor();
            ImGui::SameLine( 0.0f, 8.0f );
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_apagado );
            ImGui::TextUnformatted( string_format( _d( "·  versão não oficial  ·  %s" ), getVersionString() ).c_str() );
            ImGui::PopStyleColor();
            ImGui::Dummy( ImVec2( 1.0f, 18.0f ) );

            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float largura = ImGui::GetContentRegionAvail().x;
            const float alt = ImGui::GetTextLineHeight() + 22.0f;
            const int marcado = item_esquerda();
            for( const int opt : ordem() ) {
                if( opt == static_cast<int>( main_menu_opts::TUTORIAL ) || opt == static_cast<int>( main_menu_opts::QUIT ) ) {
                    ImGui::Dummy( ImVec2( 1.0f, 8.0f ) );
                }
                ImGui::PushID( opt + 10 );
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const ImVec2 b( a.x + largura, a.y + alt );
                ImGui::InvisibleButton( "b", ImVec2( largura, alt ) );
                // O mouse só marca quando passa para outro botão (assim não "briga"
                // com as setas se ficar parado em cima de um botão).
                if( ImGui::IsItemHovered() ) {
                    if( ultimo_hover != opt + 100 && mouse_mexeu() ) {
                        ultimo_hover = opt + 100;
                        escolher_esquerda( opt );
                        foco = 0;
                    }
                    algum_hover = true;
                }
                if( ImGui::IsItemClicked( ImGuiMouseButton_Left ) ) {
                    escolher_esquerda( opt );
                    if( opt == -1 || !tem_submenu( opt ) ) {
                        ativar_esquerda();
                    } else {
                        foco = 1;
                    }
                }
                const bool eh = marcado == opt;
                const bool destaque = opt == -1;
                ImU32 fundo = ImGui::GetColorU32( eh ? ( foco == 0 ? t.fundo_suave : ui_estilo::cor_cartao_claro ) :
                                                  ImVec4( 1, 1, 1, 0.0f ) );
                if( destaque ) {
                    fundo = ImGui::GetColorU32( eh ? t.destaque_hover : t.destaque );
                }
                dl->AddRectFilled( a, b, fundo, 8.0f );
                if( eh && !destaque ) {
                    dl->AddRect( a, b, ImGui::GetColorU32( foco == 0 ? t.destaque_claro : ui_estilo::cor_borda ), 8.0f, 0,
                                 1.5f );
                }
                const ImU32 cor_txt = ImGui::GetColorU32( destaque ? ImVec4( 1, 1, 1, 1 ) : eh ? t.texto_claro :
                                      ui_estilo::cor_texto );
                desenhar_icone( dl, icone( opt ), ImVec2( a.x + 24.0f, ( a.y + b.y ) * 0.5f ), 11.0f, cor_txt );
                const std::string r = rotulo( opt );
                ImGui::SetWindowFontScale( 1.15f );
                dl->AddText( ImGui::GetFont(), ImGui::GetFontSize(), ImVec2( a.x + 48.0f,
                             ( a.y + b.y - ImGui::GetFontSize() ) * 0.5f ), cor_txt, r.c_str() );
                ImGui::SetWindowFontScale( 1.0f );
                if( opt == -1 ) {
                    const std::string sub = continuar_personagem;
                    const ImVec2 ts = ImGui::CalcTextSize( sub.c_str() );
                    dl->AddText( ImVec2( b.x - ts.x - 12.0f, ( a.y + b.y - ts.y ) * 0.5f ),
                                 ImGui::GetColorU32( ImVec4( 1, 1, 1, 0.8f ) ), sub.c_str() );
                }
                ImGui::Dummy( ImVec2( 1.0f, 4.0f ) );
                ImGui::PopID();
            }
            // Dica do dia, no fim da coluna.
            if( !mm.vdaytip.empty() ) {
                ImGui::Dummy( ImVec2( 1.0f, 14.0f ) );
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextWrapped( _d( "Dica: %s" ), remove_color_tags( mm.vdaytip ).c_str() );
                ImGui::PopStyleColor();
            }
            ImGui::Dummy( ImVec2( 1.0f, 6.0f ) );
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_apagado );
            ImGui::TextWrapped( "%s", _d( "Setas ou 8/2: escolher  ·  6 ou Enter: abrir  ·  4 ou Esc: voltar" ) );
            ImGui::PopStyleColor();
        }

        // Um cartão clicável do submenu. Devolve true se clicado.
        bool cartao( int indice, const std::string &titulo, const std::string &texto, const std::string &direita = "",
                     const std::string &lixeira_mundo = "" ) {
            const ui_estilo::tema &t = ui_estilo::laranja;
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float largura = ImGui::GetContentRegionAvail().x;
            const float larg_txt = largura - 28.0f;
            const ImVec2 tt = texto.empty() ? ImVec2( 0, 0 ) : ImGui::CalcTextSize( texto.c_str(), nullptr, false, larg_txt );
            const float alt = ImGui::GetTextLineHeight() * 1.2f + ( texto.empty() ? 0.0f : tt.y + 6.0f ) + 22.0f;
            ImGui::PushID( indice );
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const ImVec2 b( a.x + largura, a.y + alt );
            if( !lixeira_mundo.empty() ) {
                ImGui::SetNextItemAllowOverlap();
            }
            ImGui::InvisibleButton( "c", ImVec2( largura, alt ) );
            if( ImGui::IsItemHovered() ) {
                if( ultimo_hover != indice + 1000 && mouse_mexeu() ) {
                    ultimo_hover = indice + 1000;
                    mm.sel2 = indice;
                    foco = 1;
                }
                algum_hover = true;
            }
            bool clicou = ImGui::IsItemClicked( ImGuiMouseButton_Left );
            const bool eh = foco == 1 && mm.sel2 == indice;
            if( eh && rolar ) {
                ImGui::SetScrollHereY( 0.5f );
            }
            dl->AddRectFilled( a, b, ImGui::GetColorU32( eh ? t.fundo_suave : ui_estilo::cor_cartao ), 10.0f );
            dl->AddRect( a, b, ImGui::GetColorU32( eh ? t.destaque_claro : ui_estilo::cor_borda ), 10.0f, 0, eh ? 1.5f : 1.0f );
            ImGui::SetWindowFontScale( 1.1f );
            dl->AddText( ImGui::GetFont(), ImGui::GetFontSize(), ImVec2( a.x + 14.0f, a.y + 11.0f ),
                         ImGui::GetColorU32( eh ? t.texto_claro : ui_estilo::cor_texto ), titulo.c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            float dir_x = b.x;
            if( !lixeira_mundo.empty() ) {
                // Lixeira: apagar o mundo.
                const float lado = 30.0f;
                const ImVec2 la( b.x - lado - 10.0f, a.y + ( alt - lado ) * 0.5f );
                const ImVec2 cur = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos( la );
                if( ImGui::InvisibleButton( "lixo", ImVec2( lado, lado ) ) ) {
                    apagar_mundo = lixeira_mundo;
                    clicou = false;
                }
                const bool hl = ImGui::IsItemHovered();
                if( hl ) {
                    ImGui::SetTooltip( "%s", _d( "Apagar este mundo" ) );
                    algum_hover = true;
                }
                ImGui::SetCursorScreenPos( cur );
                dl->AddRectFilled( la, ImVec2( la.x + lado, la.y + lado ), ImGui::GetColorU32( hl ?
                                   ImVec4( 0.55f, 0.16f, 0.14f, 1.0f ) : ui_estilo::cor_cartao_claro ), 6.0f );
                desenhar_lixeira( dl, ImVec2( la.x + lado * 0.5f, la.y + lado * 0.5f ), lado * 0.32f,
                                  ImGui::GetColorU32( hl ? ImVec4( 1, 0.85f, 0.85f, 1 ) : ui_estilo::cor_suave ) );
                dir_x = la.x - 4.0f;
            }
            if( !direita.empty() ) {
                const ImVec2 td = ImGui::CalcTextSize( direita.c_str() );
                dl->AddText( ImVec2( dir_x - td.x - 14.0f, a.y + 13.0f ), ImGui::GetColorU32( ui_estilo::cor_suave ),
                             direita.c_str() );
            }
            if( !texto.empty() ) {
                dl->AddText( ImGui::GetFont(), ImGui::GetFontSize(), ImVec2( a.x + 14.0f,
                             a.y + 11.0f + ImGui::GetTextLineHeight() * 1.2f + 6.0f ),
                             ImGui::GetColorU32( ui_estilo::cor_suave ), texto.c_str(), nullptr, larg_txt );
            }
            ImGui::Dummy( ImVec2( 1.0f, 6.0f ) );
            ImGui::PopID();
            if( clicou ) {
                mm.sel2 = indice;
                foco = 1;
                confirmar = true;
            }
            return clicou;
        }

        bool rolar = false;
        int sel2_visto = -1;

        void titulo( const char *t, const char *sub = nullptr ) {
            ImGui::Dummy( ImVec2( 1.0f, 18.0f ) );
            ImGui::SetWindowFontScale( 1.5f );
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::laranja.texto_claro );
            ImGui::TextUnformatted( t );
            ImGui::PopStyleColor();
            ImGui::SetWindowFontScale( 1.0f );
            if( sub != nullptr ) {
                ui_estilo::suave( sub );
            }
            ImGui::Dummy( ImVec2( 1.0f, 10.0f ) );
        }

        void texto_longo( const std::string &txt ) {
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 18.0f, 14.0f ) );
            if( ImGui::BeginChild( "texto", ImVec2( 0.0f, ImGui::GetContentRegionAvail().y - 10.0f ),
                                   ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
                cataimgui::draw_colored_text( txt, c_light_gray, ImGui::GetContentRegionAvail().x );
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
        }

        // Barra de idiomas, no canto de cima da direita. Os nomes "Português" e
        // "English" nunca passam pela tradução: mesmo com uma tradução toda bagunçada,
        // dá para voltar com um clique.
        void barra_idiomas() {
            const ImVec2 volta = ImGui::GetCursorPos();
            const bool pt = traducao_doug::interface_em_portugues();
            const std::string em_uso = traducao_doug::traducao_em_uso();
            const std::string jogo = traducao_doug::idioma_do_jogo();
            const bool eh_pt = em_uso.empty() && jogo == "pt_BR";
            const bool eh_en = em_uso.empty() && ( jogo == "en" || jogo.rfind( "en_", 0 ) == 0 );
            std::string mais = pt ? "Mais idiomas…" : "More languages…";
            if( !em_uso.empty() ) {
                mais = em_uso + "  …";
            } else if( !eh_pt && !eh_en ) {
                for( const traducao_doug::idioma_oficial &o : traducao_doug::idiomas_oficiais() ) {
                    if( o.codigo == jogo ) {
                        mais = o.nome + "  …";
                    }
                }
            }
            const ImGuiStyle &st = ImGui::GetStyle();
            const auto larg = [&]( const std::string & s ) {
                return ImGui::CalcTextSize( s.c_str() ).x + st.FramePadding.x * 2.0f + 16.0f;
            };
            const float total = larg( "Português" ) + larg( "English" ) + larg( mais ) + 16.0f;
            ImGui::SetCursorPos( ImVec2( std::max( volta.x, ImGui::GetWindowContentRegionMax().x - total ), volta.y + 6.0f ) );
            const ui_estilo::tema &t = ui_estilo::laranja;
            if( ui_dialogos::pilula( "Português", eh_pt, t ) && !eh_pt ) {
                pedido_idioma = "pt_BR";
            }
            if( ImGui::IsItemHovered() ) {
                algum_hover = true;
            }
            ImGui::SameLine( 0.0f, 8.0f );
            if( ui_dialogos::pilula( "English", eh_en, t ) && !eh_en ) {
                pedido_idioma = "en";
            }
            if( ImGui::IsItemHovered() ) {
                algum_hover = true;
            }
            ImGui::SameLine( 0.0f, 8.0f );
            if( ui_dialogos::pilula( mais.c_str(), !eh_pt && !eh_en, t ) ) {
                ImGui::OpenPopup( "idiomas" );
            }
            if( ImGui::IsItemHovered() ) {
                algum_hover = true;
            }
            if( ImGui::BeginPopup( "idiomas" ) ) {
                const std::vector<std::string> deles = traducao_doug::traducoes_de_jogador();
                ImGui::TextDisabled( "%s", pt ? "Traduções feitas por jogadores" : "Player translations" );
                if( deles.empty() ) {
                    ImGui::TextDisabled( "%s", pt ? "  (nenhuma: crie a sua em Configurações → Traduzir o jogo)" :
                                         "  (none yet: make one in Settings → Translate the game)" );
                }
                for( const std::string &n : deles ) {
                    if( ImGui::Selectable( n.c_str(), em_uso == n ) ) {
                        pedido_idioma = "jogador:" + n;
                    }
                }
                ImGui::Separator();
                ImGui::TextDisabled( "%s", pt ? "Idiomas do jogo (a interface nova fica em inglês)" :
                                     "Game languages (the new interface stays in English)" );
                for( const traducao_doug::idioma_oficial &o : traducao_doug::idiomas_oficiais() ) {
                    if( ImGui::Selectable( o.nome.c_str(), em_uso.empty() && o.codigo == jogo ) ) {
                        pedido_idioma = o.codigo;
                    }
                }
                ImGui::EndPopup();
            }
            ImGui::SetCursorPos( volta );
        }

        void coluna_direita() {
            barra_idiomas();
            rolar = sel2_visto != mm.sel2;
            sel2_visto = mm.sel2;
            const int opt = item_esquerda();
            if( opt == -1 ) {
                titulo( _d( "Continuar" ), _d( "Voltar para o último jogo." ) );
                cartao( 0, continuar_personagem, _d( "Mundo: " ) + continuar_mundo );
                if( confirmar ) {
                    confirmar = false;
                    continuar = true;
                }
                desenhar_logo_ascii();
                return;
            }
            switch( static_cast<main_menu_opts>( opt ) ) {
                case main_menu_opts::NEWCHAR:
                    titulo( _d( "Novo jogo" ), _d( "Como você quer criar o personagem?" ) );
                    for( size_t i = 0; i < mm.vNewGameSubItems.size(); ++i ) {
                        cartao( static_cast<int>( i ), sem_marcas( mm.vNewGameSubItems[i] ),
                                i < mm.vNewGameHints.size() ? mm.vNewGameHints[i] : std::string() );
                    }
                    break;
                case main_menu_opts::LOADCHAR: {
                    titulo( _d( "Carregar" ), _d( "Escolha o mundo; depois, o personagem." ) );
                    {
                        // Doug Edition: os jogos salvos em espaços (automático, rápidos, seus).
                        const int n_espacos = salvamentos_ui::quantos();
                        const std::string rot = string_format( _d( "Jogos salvos (%d)" ), n_espacos );
                        if( ui_estilo::botao_principal( rot.c_str(), ui_estilo::violeta, ImVec2( 220.0f, 0.0f ) ) ) {
                            abrir_salvamentos = true;
                        }
                        ImGui::SameLine( 0.0f, 10.0f );
                        ui_estilo::suave( _d( "voltar a um momento salvo (até depois de morrer)" ) );
                        ImGui::Dummy( ImVec2( 1.0f, 8.0f ) );
                    }
                    const size_t n = world_generator->get_all_worlds().size();
                    if( n == 0 ) {
                        ui_estilo::suave( _d( "Nenhum mundo criado ainda. Comece um Novo jogo." ) );
                    }
                    for( size_t i = 0; i < n; ++i ) {
                        const std::string nome = world_generator->get_world_name( i );
                        WORLD *w = world_generator->get_world( nome );
                        const int saves = w ? static_cast<int>( w->world_saves.size() ) : 0;
                        std::string quem;
                        if( w ) {
                            for( const save_t &s : w->world_saves ) {
                                quem += ( quem.empty() ? "" : ", " ) + s.decoded_name();
                            }
                        }
                        cartao( static_cast<int>( i ), nome, quem,
                                string_format( saves == 1 ? _d( "%d personagem" ) : _d( "%d personagens" ), saves ), nome );
                    }
                    break;
                }
                case main_menu_opts::WORLD: {
                    titulo( _d( "Mundos" ), _d( "Crie um mundo novo ou mexa em um que já existe." ) );
                    cartao( 0, _d( "Criar mundo novo" ), _d( "Escolha os mods e as opções do mundo." ) );
                    const size_t n = world_generator->get_all_worlds().size();
                    for( size_t i = 0; i < n; ++i ) {
                        const std::string nome = world_generator->get_world_name( i );
                        WORLD *w = world_generator->get_world( nome );
                        const int mods = w ? static_cast<int>( w->active_mod_order.size() ) : 0;
                        cartao( static_cast<int>( i + 1 ), nome, _d( "Ver mods, copiar opções, apagar ou reiniciar." ),
                                string_format( _d( "%d mods" ), mods ), nome );
                    }
                    break;
                }
                case main_menu_opts::SETTINGS: {
                    titulo( _d( "Configurações" ) );
                    const char *descricoes[] = {
                        _d( "Gráficos, som, interface, jogabilidade." ),
                        _d( "Qual tecla faz o quê." ),
                        _d( "Regras para pegar itens automaticamente." ),
                        _d( "Quais monstros avisam quando aparecem." ),
                        _d( "Cores do texto do jogo." ),
                        _d( "Tema das janelas." ),
                        _d( "Demonstração da biblioteca de janelas (para testes)." ),
                        _d( "Traduza o jogo para qualquer idioma (itens e monstros: dentro do jogo, Esc → Traduzir)." )
                    };
                    for( size_t i = 0; i < mm.vSettingsSubItems.size(); ++i ) {
                        cartao( static_cast<int>( i ), sem_marcas( mm.vSettingsSubItems[i] ), i < 8 ? descricoes[i] : "" );
                    }
                    break;
                }
                case main_menu_opts::TUTORIAL:
                    titulo( _d( "Tutorial" ), _d( "Um mundo pequeno com instruções passo a passo." ) );
                    botao_acao( _d( "Começar o tutorial" ) );
                    break;
                case main_menu_opts::HELP:
                    titulo( _d( "Ajuda" ), _d( "Explicações sobre o jogo e suas telas." ) );
                    botao_acao( _d( "Abrir a ajuda" ) );
                    break;
                case main_menu_opts::MOTD:
                    titulo( _d( "Mensagem do dia" ) );
                    texto_longo( mm.mmenu_motd );
                    break;
                case main_menu_opts::CREDITS:
                    titulo( _d( "Créditos" ) );
                    texto_longo( mm.mmenu_credits );
                    break;
                case main_menu_opts::QUIT:
                    titulo( _d( "Sair" ), _d( "Fechar o jogo." ) );
                    botao_acao( _d( "Sair do jogo" ) );
                    break;
                default:
                    break;
            }
            // Na área que sobra embaixo (menos nas telas de texto longo): o logo original.
            if( opt != static_cast<int>( main_menu_opts::MOTD ) && opt != static_cast<int>( main_menu_opts::CREDITS ) ) {
                desenhar_logo_ascii();
            }
        }

        void botao_acao( const char *t ) {
            if( ui_estilo::botao_principal( t, ui_estilo::laranja, ImVec2( 260.0f, 0.0f ) ) ) {
                confirmar = true;
            }
        }
};

bool main_menu::opening_screen()
{
    // Doug Edition: a tradução feita pelo jogador (se houver) vale desde o menu.
    traducao_doug::iniciar();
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

    // Nova interface: o menu principal em ImGui (classe menu_principal_novo, acima).
    std::unique_ptr<menu_principal_novo> novo;
#if defined(TILES)
    novo = std::make_unique<menu_principal_novo>( *this );
#endif

    ui_adaptor ui;
    // Com a nova interface, o menu antigo (ASCII) nunca aparece: nem atrás das
    // telas abertas pelo menu (criar mundo, mods...), quando a janela nova sai da frente.
    const bool menu_novo_ligado = novo != nullptr;
    ui.on_redraw( [&]( const ui_adaptor & ) {
        if( !menu_novo_ligado ) {
            print_menu( w_open, sel1, menu_offset, sel_line );
        } else if( !novo ) {
            werase( w_open );
            wnoutrefresh( w_open );
        }
    } );
    ui.on_screen_resize( [this]( ui_adaptor & ui ) {
        init_windows();
        ui.position_from_window( w_open );
    } );
    ui.mark_resize();

    if( !queued_world_to_load.empty() && !salvamentos_ui::aplicar_pendente() ) {
        queued_world_to_load.clear();
        queued_save_id_to_load.clear();
    }
    if( !queued_world_to_load.empty() ) {
        save_t const &save_to_load = queued_save_id_to_load.empty() ? world_generator->get_world(
                                         queued_world_to_load )->world_saves.front() : save_t::from_save_id( queued_save_id_to_load );
        start = main_menu::load_game( queued_world_to_load, save_to_load );
        queued_world_to_load.clear();
        queued_save_id_to_load.clear();
        if( start ) {
            load_game = true;
        }
    }

#if defined(EMSCRIPTEN)
    EM_ASM( window.dispatchEvent( new Event( 'menuready' ) ); );
#endif

    while( !start ) {
        ui_manager::redraw();
        std::string action;
        input_event sInput;
        if( novo && novo->abrir_salvamentos ) {
            novo->abrir_salvamentos = false;
            novo.reset();
            std::string mundo;
            std::string id;
            if( salvamentos_ui::escolher_no_menu( mundo, id ) && world_generator->get_world( mundo ) != nullptr ) {
                start = main_menu::load_game( mundo, save_t::from_save_id( id ) );
            }
            if( start ) {
                load_game = true;
            } else {
                novo = std::make_unique<menu_principal_novo>( *this );
            }
            continue;
        }
        if( novo && novo->continuar ) {
            // "Continuar": carrega o último personagem jogado.
            novo->continuar = false;
            const std::string mundo = novo->continuar_mundo;
            const std::string personagem = novo->continuar_personagem;
            novo.reset();   // sai da frente da tela de carregamento
            WORLD *w = world_generator->get_world( mundo );
            if( w != nullptr ) {
                for( const save_t &sv : w->world_saves ) {
                    if( sv.decoded_name() == personagem ) {
                        start = main_menu::load_game( mundo, sv );
                        break;
                    }
                }
            }
            if( start ) {
                load_game = true;
            } else {
                novo = std::make_unique<menu_principal_novo>( *this );
            }
            continue;
        }
        if( novo && !novo->pedido_idioma.empty() ) {
            // Barra de idiomas: troca o idioma e monta o menu de novo.
            const std::string pedido = novo->pedido_idioma;
            const int foco_antes = novo->foco;
            const int marcado_antes = novo->marcado_esquerda;
            novo.reset();
            if( pedido.rfind( "jogador:", 0 ) == 0 ) {
                traducao_doug::escolher_traducao_de_jogador( pedido.substr( 8 ) );
            } else {
                traducao_doug::escolher_idioma_do_jogo( pedido );
                // Letras que não são do alfabeto latino só aparecem depois de reabrir o jogo.
                for( const char *c : { "ar", "el", "ja", "ko", "ru", "sr", "uk_UA", "zh_CN", "zh_TW" } ) {
                    if( pedido == c ) {
                        popup( "%s", "Restart the game to load all the letters of this language." );
                    }
                }
            }
            init_strings();
            novo = std::make_unique<menu_principal_novo>( *this );
            novo->foco = foco_antes;
            novo->marcado_esquerda = marcado_antes;
            continue;
        }
        if( novo && !novo->apagar_mundo.empty() ) {
            // Lixeira no cartão do mundo.
            const std::string nome = novo->apagar_mundo;
            novo->apagar_mundo.clear();
            const int foco_antes = novo->foco;
            const int marcado_antes = novo->marcado_esquerda;
            novo.reset();
            if( world_generator->get_world( nome ) != nullptr &&
                query_yn( string_format( _d( "Apagar o mundo \"%s\" e todos os personagens dele?  Não dá para desfazer." ), nome ) ) ) {
                const std::vector<std::string> nomes = world_generator->all_worldnames();
                // NOLINTNEXTLINE(cata-use-localized-sorting)
                if( last_world_pos > 0 && last_world_pos < nomes.size() && nome <= nomes[last_world_pos] ) {
                    last_world_pos--;
                }
                world_generator->delete_world( nome, true );
                savegames.clear();
                MAPBUFFER.clear();
                overmap_buffer.clear();
                sel2 = 0;
            }
            novo = std::make_unique<menu_principal_novo>( *this );
            novo->foco = foco_antes;
            novo->marcado_esquerda = marcado_antes;
            continue;
        }
        if( novo && novo->confirmar ) {
            // Clique num botão ou cartão do menu novo.
            novo->confirmar = false;
            action = "CONFIRM";
        } else {
            // Com o menu novo, acorda de vez em quando para o ImGui terminar de
            // processar os cliques (aperta e solta chegam em quadros separados).
            action = novo ? ctxt.handle_input( 50 ) : ctxt.handle_input();
            sInput = ctxt.get_raw_input();
            if( action == "TIMEOUT" ) {
                continue;
            }
        }
        if( novo && action != "CONFIRM" ) {
            // Teclado no menu novo: 8/2 (ou setas) andam, 6/Enter abrem, 4/Esc voltam.
            const int ch = sInput.sequence.empty() ? 0 : sInput.get_first_input();
            int numpad = 0;
#if defined(TILES)
            if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
                numpad = ch;
            }
#endif
            if( action == "SELECT" || action == "MOUSE_MOVE" || action == "SCROLL_UP" || action == "SCROLL_DOWN" ) {
                action.clear();   // o mouse é tratado pela própria janela
            } else if( numpad == '8' ) {
                action = "UP";
            } else if( numpad == '2' ) {
                action = "DOWN";
            } else if( numpad == '4' ) {
                action = "LEFT";
            } else if( numpad == '6' ) {
                action = "RIGHT";
            } else if( numpad == '5' || ch == ' ' ) {
                action = "CONFIRM";
            }
            if( numpad != 0 || ch == ' ' ) {
                sInput = input_event();   // não vale como atalho de letra
            }
            if( !sInput.text.empty() ) {
                novo->marcado_esquerda = -2;
            }
            if( novo->foco == 0 ) {
                if( action == "UP" || action == "DOWN" ) {
                    novo->mover_esquerda( action == "UP" ? -1 : 1 );
                    action.clear();
                } else if( action == "RIGHT" ) {
                    if( novo->tem_submenu( novo->item_esquerda() ) ) {
                        novo->foco = 1;
                    }
                    action.clear();
                } else if( action == "LEFT" ) {
                    action.clear();
                } else if( action == "CONFIRM" ) {
                    novo->ativar_esquerda();
                    action = novo->confirmar ? "CONFIRM" : "";
                    novo->confirmar = false;
                }
            } else {
                if( action == "LEFT" || action == "QUIT" ) {
                    novo->foco = 0;
                    action.clear();
                } else if( action == "RIGHT" ) {
                    action.clear();
                }
            }
            if( action.empty() && sInput.text.empty() ) {
                continue;
            }
        }

        // check automatic menu shortcuts
        bool match = false;
        for( int i = 0; static_cast<size_t>( i ) < vMenuHotkeys.size() && !match; ++i ) {
            for( const std::string &hotkey : vMenuHotkeys[i] ) {
                if( sInput.text == hotkey && sel1 != i ) {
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
                return false;
            }
#endif
        } else if( action == "LEFT" || action == "PREV_TAB" || action == "RIGHT" || action == "NEXT_TAB" ) {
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
            // Nova interface: a janela do menu sai da frente enquanto a outra tela
            // (criação de personagem, opções, mundos...) estiver aberta.
            const bool tinha_novo = novo != nullptr;
            const int foco_antes = tinha_novo ? novo->foco : 0;
            const int marcado_antes = tinha_novo ? novo->marcado_esquerda : -2;
            novo.reset();
            on_out_of_scope volta_menu( [&]() {
                if( tinha_novo && !start ) {
                    novo = std::make_unique<menu_principal_novo>( *this );
                    novo->foco = foco_antes;
                    novo->marcado_esquerda = marcado_antes;
                }
            } );
            switch( static_cast<main_menu_opts>( sel1 ) ) {
                case main_menu_opts::HELP:
                    get_help().display_help();
                    break;
                case main_menu_opts::QUIT:
                    return false;
                case main_menu_opts::TUTORIAL:
                    if( MAP_SHARING::isSharing() ) {
                        on_error();
                        popup( _( "Tutorial doesn't work with shared maps." ) );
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
                    if( sel2 == 0 ) {        /// Options
                        get_options().show( false );
                        // The language may have changed- gracefully handle this.
                        init_strings();
                    } else if( sel2 == 1 ) { /// Keybindings
                        input_context ctxt_default = get_default_mode_input_context();
                        ctxt_default.display_menu();
                    } else if( sel2 == 2 ) { /// Autopickup
                        get_auto_pickup().show();
                    } else if( sel2 == 3 ) { /// Safemode
                        get_safemode().show();
                    } else if( sel2 == 4 ) { /// Colors
                        all_colors.show_gui();
                    } else if( sel2 == 5 ) {
                        style_picker picker;
                        picker.show();
                    } else if( sel2 == 6 ) { /// ImGui demo
                        imgui_demo_ui demo;
                        demo.run();
                    } else if( sel2 == 7 ) { /// Doug Edition: traduzir o jogo
                        traducao_ui::abrir();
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
                    templates.erase( templates.begin() + opt_val );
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
    avatar &pc = get_avatar();
    on_out_of_scope cleanup( [&pc]() {
        pc = avatar();
        world_generator->set_active_world( nullptr );
    } );

    g->gamemode = nullptr;
    WORLD *world = world_generator->get_world( worldname );
    world_generator->last_world_name = world->world_name;
    world_generator->last_character_name = savegame.decoded_name();
    world_generator->save_last_world_info();
    world_generator->set_active_world( world );

    try {
        g->setup();
    } catch( const std::exception &err ) {
        debugmsg( "Error: %s", err.what() );
        return false;
    }

    if( g->load( savegame ) ) {
        cleanup.cancel();
        return true;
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

// Nova interface: escolher o personagem do mundo, com lixeira para apagar.
// Apagar move os arquivos do personagem para a pasta "graveyard" (dá para recuperar à mão).
static bool apagar_personagem( WORLD *w, const save_t &sv )
{
    const cata_path pasta = w->folder_path();
    const cata_path cemiterio = PATH_INFO::graveyarddir_path() / ( "apagado-" + sv.base_path() );
    assure_dir_exist( cemiterio );
    bool ok = true;
    for( const cata_path &arq : get_files_from_path( sv.base_path() + ".", pasta ) ) {
        const cata_path destino = cemiterio / arq.get_relative_path().filename();
        if( !rename_file( arq, destino ) && !remove_file( arq ) ) {
            ok = false;
        }
    }
    w->world_saves.erase( std::remove_if( w->world_saves.begin(), w->world_saves.end(),
    [&]( const save_t &s ) {
        return s.base_path() == sv.base_path();
    } ), w->world_saves.end() );
    return ok;
}

bool main_menu::escolher_personagem_novo( const std::string &worldname )
{
    WORLD *cur_world = world_generator->get_world( worldname );
    const ui_estilo::tema &tema = ui_estilo::laranja;
    int sel = 0;
    bool rolar = true;
    int ultimo_hover = -1;
    int escolhido = -1;
    std::string apagar;
    ui_dialogos::janela_livre j( "##personagens", tema, 760.0f, 0.8f );
    const auto tempo = [&]( const save_t &sv ) -> std::string {
        std::optional<std::chrono::seconds> playtime = get_playtime_from_save( cur_world, sv );
        if( !playtime ) {
            return std::string();
        }
        const long long t = playtime->count();
        return string_format( _d( "jogado por %lldh%02lld" ), t / 3600, ( t % 3600 ) / 60 );
    };
    j.corpo = [&]() {
        ImGui::SetWindowFontScale( 1.4f );
        ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
        ImGui::TextUnformatted( _d( "Carregar personagem" ) );
        ImGui::PopStyleColor();
        ImGui::SetWindowFontScale( 1.0f );
        ui_estilo::suave( string_format( _d( "Mundo: %s" ), worldname ).c_str() );
        ImGui::Spacing();
        const float rodape = ImGui::GetFrameHeightWithSpacing() * 2.0f + 6.0f;
        if( ImGui::BeginChild( "lista", ImVec2( 0.0f, ImGui::GetContentRegionAvail().y - rodape ), ImGuiChildFlags_None,
                               ImGuiWindowFlags_NoNavInputs ) ) {
            if( savegames.empty() ) {
                ui_estilo::suave( _d( "Este mundo não tem mais personagens." ) );
            }
            for( int i = 0; i < static_cast<int>( savegames.size() ); ++i ) {
                const save_t &sv = savegames[i];
                const bool eh = i == sel;
                ImGui::PushID( i );
                const bool h = ui_dialogos::cartao( "p", eh, tema, [&]() {
                    const float w = ImGui::GetContentRegionAvail().x;
                    ImGui::SetWindowFontScale( 1.15f );
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted( sv.decoded_name().c_str() );
                    ImGui::SetWindowFontScale( 1.0f );
                    const std::string t = tempo( sv );
                    if( !t.empty() ) {
                        ImGui::SameLine( 0.0f, 14.0f );
                        ui_estilo::suave( t.c_str() );
                    }
                    ImGui::SameLine( std::max( ImGui::GetCursorPosX() + 10.0f, w - 210.0f ) );
                    if( ui_estilo::botao_principal( _d( "Jogar" ), tema, ImVec2( 110.0f, 0.0f ) ) ) {
                        escolhido = i;
                    }
                    ImGui::SameLine( 0.0f, 8.0f );
                    ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.55f, 0.16f, 0.14f, 1.0f ) );
                    if( ui_estilo::botao_secundario( _d( "Apagar" ), ImVec2( 80.0f, 0.0f ) ) ) {
                        sel = i;
                        apagar = "sim";
                    }
                    ImGui::PopStyleColor();
                } );
                ImGui::PopID();
                if( h && ui_dialogos::mouse_mexeu() && ultimo_hover != i ) {
                    ultimo_hover = i;
                    sel = i;
                }
                if( eh && rolar ) {
                    ImGui::SetScrollHereY( 0.5f );
                    rolar = false;
                }
                ImGui::Dummy( ImVec2( 0.0f, 2.0f ) );
            }
        }
        ImGui::EndChild();
        ImGui::Spacing();
        ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted( _d( "8/2: escolher  ·  Enter, Espaço ou 5: jogar  ·  Del: apagar  ·  Esc: voltar" ) );
        ImGui::PopStyleColor();
        ImGui::SameLine( ImGui::GetWindowContentRegionMax().x - 120.0f );
        if( ui_estilo::botao_secundario( _d( "Voltar" ), ImVec2( 120.0f, 0.0f ) ) ) {
            j.acao = "VOLTAR";
        }
    };
    while( true ) {
        const int ch = j.proxima_tecla();
        const std::string acao = j.pegar_acao();
        const int total = static_cast<int>( savegames.size() );
        if( acao == "VOLTAR" ) {
            return false;
        }
        if( ch != 0 ) {
            const int np = ui_dialogos::tecla_numpad( ch );
            if( ch == KEY_ESCAPE ) {
                return false;
            } else if( total > 0 && ( ch == KEY_UP || np == '8' ) ) {
                sel = ( sel + total - 1 ) % total;
                rolar = true;
            } else if( total > 0 && ( ch == KEY_DOWN || np == '2' ) ) {
                sel = ( sel + 1 ) % total;
                rolar = true;
            } else if( total > 0 && ( ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ' || np == '5' ) ) {
                escolhido = sel;
            } else if( total > 0 && ( ch == KEY_DC || ch == 127 ) ) {
                apagar = "sim";
            }
        }
        if( escolhido >= 0 && escolhido < total ) {
            return main_menu::load_game( worldname, savegames[escolhido] );
        }
        escolhido = -1;
        if( !apagar.empty() && total > 0 ) {
            apagar.clear();
            const save_t sv = savegames[sel];
            const ui_dialogos::oculta_livre o( j );
            if( query_yn( string_format( _d( "Apagar o personagem \"%s\"?  Os arquivos vão para a pasta \"graveyard\"." ),
                                         sv.decoded_name() ) ) ) {
                if( !apagar_personagem( cur_world, sv ) ) {
                    popup( _d( "Não consegui mover todos os arquivos do personagem." ) );
                }
                savegames.erase( savegames.begin() + sel );
                sel = std::max( 0, std::min( sel, static_cast<int>( savegames.size() ) - 1 ) );
                rolar = true;
            }
        }
        apagar.clear();
    }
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

    if( ui_dialogos::ativo() ) {
        return escolher_personagem_novo( worldname );
    }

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
    }
    mmenu.entries.emplace_back( opt_val, true, 'q', _( "<- Back to Main Menu" ), c_yellow, c_yellow );
    mmenu.query();
    opt_val = mmenu.ret;
    if( opt_val < 0 || static_cast<size_t>( opt_val ) >= savegames.size() ) {
        return false;
    }

    return main_menu::load_game( worldname, savegames[opt_val] );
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

    auto clear_world = [this, &worldname]( bool do_delete ) {
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        if( last_world_pos > 0 && worldname <= world_generator->all_worldnames()[last_world_pos] ) {
            last_world_pos--;
        }
        world_generator->delete_world( worldname, do_delete );
        savegames.clear();
        MAPBUFFER.clear();
        overmap_buffer.clear();
        if( do_delete ) {
            sel2 = 0; // reset to create world selection
        }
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
                    world_generator->get_world( worldname )->set_compression_enabled( false );
                }
            } else {
                if( query_yn( _( "Enable save compression?" ) ) ) {
                    world_generator->get_world( worldname )->set_compression_enabled( true );
                }
            }
            break;
        case 4: // Delete World
            if( query_yn( _( "Delete the world and all saves within?" ) ) ) {
                clear_world( true );
            }
            break;
        case 5: // Reset World
            if( query_yn( _( "Remove all saves and regenerate world?" ) ) ) {
                clear_world( false );
            }
            break;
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
