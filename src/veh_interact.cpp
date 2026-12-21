#include "veh_interact.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>

#include "activity_handlers.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "character_id.h"
#include "contents_change_handler.h"
#include "crafting.h"
#include "creature_tracker.h"
#include "debug.h"
#include "enums.h"
#include "faction.h"
#include "fault.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "handle_liquid.h"
#include "inventory.h"
#include "item.h"
#include "item_group.h"
#include "itype.h"
#include "line.h"
#include "localized_comparator.h"
#include "map.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#include "npc.h"
#include "output.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "point.h"
#include "proficiency.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "tileray.h"
#include "translation.h"
#include "translations.h"
#include "cata_imgui.h"
#include "cursesdef.h"
#include "ui_dialogos.h"
#include "ui_estilo.h"
#include "input.h"
#include "input_context.h"
#include "uilist.h"
#include "ui_manager.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_shape.h"
#include "veh_type.h"
#include "veh_utils.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vpart_position.h"
#include "vpart_range.h"

static const activity_id ACT_VEHICLE( "ACT_VEHICLE" );

static const ammotype ammo_battery( "battery" );

static const faction_id faction_no_faction( "no_faction" );

static const itype_id fuel_type_battery( "battery" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_plut_cell( "plut_cell" );

static const proficiency_id proficiency_prof_aircraft_mechanic( "prof_aircraft_mechanic" );

static const quality_id qual_HOSE( "HOSE" );
static const quality_id qual_JACK( "JACK" );
static const quality_id qual_LIFT( "LIFT" );
static const quality_id qual_SELF_JACK( "SELF_JACK" );

static const skill_id skill_mechanics( "mechanics" );

static const trait_id trait_BADBACK( "BADBACK" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );
static const trait_id trait_STRONGBACK( "STRONGBACK" );

static const vpart_id vpart_ap_wall_wiring( "ap_wall_wiring" );

static std::string status_color( bool status )
{
    return status ? "<color_green>" : "<color_red>";
}
static std::string health_color( bool status )
{
    return status ? "<color_light_green>" : "<color_light_red>";
}

// Cap JACK requirements to support arbitrarily large vehicles.
static constexpr units::mass JACK_LIMIT = 8500_kilogram; // 8500kg ( 8.5 metric tonnes )

// cap JACK requirements to support arbitrarily large vehicles
static double jack_quality( map &here, const vehicle &veh )
{
    const units::quantity<double, units::mass::unit_type> mass = std::min( veh.total_mass( here ),
            JACK_LIMIT );
    return std::ceil( mass / lifting_quality_to_mass( 1 ) );
}

/** Can part currently be reloaded with anything? */
static auto can_refill = []( const map &, const vehicle_part &pt )
{
    return pt.can_reload( );
};

static void act_vehicle_unload_fuel( map &here, vehicle *veh );

player_activity veh_interact::serialize_activity( map &here )
{
    const vehicle_part *pt = sel_vehicle_part;
    const vpart_info *vp = sel_vpart_info;

    if( sel_cmd == 'p' ) {
        if( !parts_here.empty() ) {
            const vpart_reference part_here( *veh, parts_here[0] );
            const vpart_reference displayed_part( *veh, veh->part_displayed_at( part_here.mount_pos() ) );
            return veh_shape( here, *veh ).start( displayed_part.pos_bub( here ) );
        }
        return player_activity();
    }

    if( sel_cmd == 'q' || sel_cmd == ' ' || !vp ) {
        return player_activity();
    }

    avatar &player_character = get_avatar();
    time_duration time = 0_seconds;
    switch( sel_cmd ) {
        case 'i':
            time = vp->install_time( player_character );
            break;
        case 'r':
            if( pt != nullptr ) {
                if( pt->is_broken() ) {
                    time = vp->install_time( player_character );
                } else if( pt->is_repairable() ) {
                    time = vp->repair_time( player_character ) * pt->base.repairable_levels();
                }
            }
            break;
        case 'o':
            time = vp->removal_time( player_character );
            break;
        default:
            break;
    }
    if( player_character.has_trait( trait_DEBUG_HS ) ) {
        time = 1_seconds;
    }
    player_activity res( ACT_VEHICLE, to_moves<int>( time ), static_cast<int>( sel_cmd ) );

    // if we're working on an existing part, use that part as the reference point
    // otherwise (e.g. installing a new frame), just use part 0
    const point_rel_ms q = veh->coord_translate( pt ? pt->mount : veh->part( 0 ).mount );
    const vehicle_part *vpt = pt ? pt : &veh->part( 0 );
    for( const tripoint_abs_ms &p : veh->get_points( true ) ) {
        res.coord_set.insert( p );
    }
    res.values.push_back( veh->pos_abs().x() + q.x() );   // values[0]
    res.values.push_back( veh->pos_abs().y() + q.y() );   // values[1]
    res.values.push_back( dd.x() );   // values[2]
    res.values.push_back( dd.y() );   // values[3]
    res.values.push_back( -dd.x() );   // values[4]
    res.values.push_back( -dd.y() );   // values[5]
    res.values.push_back( veh->index_of_part( vpt ) ); // values[6]
    res.str_values.emplace_back( vp->id.str() );
    res.str_values.emplace_back( "" ); // previously stored the part variant, now obsolete
    res.targets.emplace_back( std::move( refill_target ) );

    return res;
}

void orient_part( map &here, vehicle *veh, const vpart_info &vpinfo, int partnum,
                  const std::optional<point_rel_ms> &part_placement )
{
    avatar &player_character = get_avatar();
    // Stash offset and set it to the location of the part so look_around will
    // start there.
    const tripoint_rel_ms old_view_offset = player_character.view_offset;
    tripoint_bub_ms offset = veh->pos_bub( here );
    // Appliances are one tile so the part placement there is always point::zero
    if( part_placement ) {
        point_rel_ms copied_placement = *part_placement;
        offset = offset + copied_placement;
    }
    player_character.view_offset = offset - player_character.pos_bub( here );

    point_rel_ms delta;
    do {
        popup( _( "Press space, choose a facing direction for the new %s and "
                  "confirm with enter." ),
               vpinfo.name() );

        const std::optional<tripoint_bub_ms> chosen = g->look_around();
        if( !chosen ) {
            continue;
        }
        delta = ( *chosen - offset ).xy();
        // atan2 only gives reasonable values when delta is not all zero
    } while( delta == point_rel_ms::zero );

    // Restore previous view offsets.
    player_character.view_offset = old_view_offset;

    units::angle dir = normalize( atan2( delta.raw() ) - veh->face.dir() );

    veh->part( partnum ).direction = dir;
}

player_activity veh_interact::run( map &here, vehicle &veh, const point_rel_ms &p )
{
    veh_interact vehint( here, veh, p );
    vehint.do_main_loop( here );
    return vehint.serialize_activity( here );
}

std::optional<vpart_reference> veh_interact::select_part( map &here, const vehicle &veh,
        const part_selector &sel, const std::string &title )
{
    std::optional<vpart_reference> res = std::nullopt;
    const auto act = [&]( const map &, const vehicle_part & pt ) {
        res = vpart_reference( const_cast<vehicle &>( veh ), veh.index_of_part( &pt ) );
    };
    std::function<bool( const vpart_reference & )> sel_wrapper = [sel,
    &here]( const vpart_reference & vpr ) {
        return sel( here, vpr.part() );
    };

    const vehicle_part_range vpr = veh.get_all_parts();
    int opts = std::count_if( vpr.begin(), vpr.end(), sel_wrapper );

    if( opts == 1 ) {
        act( here, std::find_if( vpr.begin(), vpr.end(), sel_wrapper )->part() );

    } else if( opts != 0 ) {
        veh_interact vehint( here, const_cast<vehicle &>( veh ) );
        vehint.title = title.empty() ? _( "Select part" ) : title;
        vehint.overview( here, sel, act );
    }

    return res;
}

/**
 * Creates a blank veh_interact window.
 */
veh_interact::veh_interact( map &here, vehicle &veh, const point_rel_ms &p )
    : dd( p ), veh( &veh ), main_context( "VEH_INTERACT", keyboard_mode::keycode )
{
    main_context.register_directions();
    main_context.register_action( "QUIT" );
    main_context.register_action( "INSTALL" );
    main_context.register_action( "REPAIR" );
    main_context.register_action( "MEND" );
    main_context.register_action( "REFILL" );
    main_context.register_action( "REMOVE" );
    main_context.register_action( "RENAME" );
    main_context.register_action( "SIPHON" );
    main_context.register_action( "UNLOAD" );
    main_context.register_action( "CHANGE_SHAPE" );
    main_context.register_action( "ASSIGN_CREW" );
    main_context.register_action( "RELABEL" );
    main_context.register_action( "PREV_TAB" );
    main_context.register_action( "NEXT_TAB" );
    main_context.register_action( "OVERVIEW_DOWN" );
    main_context.register_action( "OVERVIEW_UP" );
    main_context.register_action( "FUEL_LIST_DOWN" );
    main_context.register_action( "FUEL_LIST_UP" );
    main_context.register_action( "DESC_LIST_DOWN" );
    main_context.register_action( "DESC_LIST_UP" );
    main_context.register_action( "PAGE_DOWN" );
    main_context.register_action( "PAGE_UP" );
    main_context.register_action( "CONFIRM" );
    main_context.register_action( "HELP_KEYBINDINGS" );
    main_context.register_action( "FILTER" );
    main_context.register_action( "ANY_INPUT" );

    count_durability();
    cache_tool_availability();
    // Initialize info of selected parts
    move_cursor( here, point_rel_ms::zero );
}

veh_interact::~veh_interact() = default;

void veh_interact::allocate_windows()
{
    // grid window
    const point grid( point::south_east );
    const int grid_w = TERMX - 2; // exterior borders take 2
    const int grid_h = TERMY - 2; // exterior borders take 2

    const int mode_h  = 1;
    const int name_h  = 1;

    page_size = grid_h - ( mode_h + stats_h + name_h ) - 2;

    const int pane_y = grid.y + mode_h + 1;

    pane_w = ( grid_w / 3 ) - 1;

    disp_w = grid_w - ( pane_w * 2 ) - 2;
    const int disp_h = page_size * 0.45;
    const int parts_h = page_size - disp_h;
    const int parts_y = pane_y + disp_h;

    const int name_y = pane_y + page_size + 1;
    const int stats_y = name_y + name_h;

    const int list_x = grid.x + disp_w + 1;
    const int msg_x  = list_x + pane_w + 1;

    const int details_y = name_y;
    const int details_x = list_x;

    const int details_h = 7;
    const int details_w = grid.x + grid_w - details_x;

    // make the windows
    w_border = catacurses::newwin( TERMY, TERMX, point::zero );
    w_mode  = catacurses::newwin( mode_h,    grid_w, grid );
    w_msg   = catacurses::newwin( page_size, pane_w, point( msg_x, pane_y ) );
    w_disp  = catacurses::newwin( disp_h,    disp_w, point( grid.x, pane_y ) );
    w_parts = catacurses::newwin( parts_h,   disp_w, point( grid.x, parts_y ) );
    w_list  = catacurses::newwin( page_size, pane_w, point( list_x, pane_y ) );
    w_name  = catacurses::newwin( name_h,    grid_w, point( grid.x, name_y ) );
    w_details = catacurses::newwin( details_h, details_w, point( details_x, details_y ) );
    w_stats_1 = catacurses::newwin( stats_h, disp_w - 2, point( grid.x + 1, stats_y ) );
    w_stats_2 = catacurses::newwin( stats_h, pane_w - 2, point( grid.x + disp_w + 2, stats_y ) );
    w_stats_3 = catacurses::newwin( stats_h, pane_w - 2, point( grid.x + disp_w + pane_w + 3,
                                    stats_y ) );

}

bool veh_interact::format_reqs( std::string &msg, const requirement_data &reqs,
                                const std::map<skill_id, int> &skills, time_duration time ) const
{
    Character &player_character = get_player_character();
    const inventory &inv = player_character.crafting_inventory();
    bool ok = reqs.can_make_with_inventory( inv, is_crafting_component, 1, craft_flags::none, false );

    msg += _( "<color_white>Time required:</color>\n" );
    msg += "> " + to_string_approx( time ) + "\n";

    msg += _( "<color_white>Skills required:</color>\n" );
    for( const auto &e : skills ) {
        bool hasSkill = player_character.get_knowledge_level( e.first ) >= e.second;
        if( !hasSkill ) {
            ok = false;
        }
        //~ %1$s represents the internal color name which shouldn't be translated, %2$s is skill name, and %3$i is skill level
        msg += string_format( _( "> %1$s%2$s %3$i</color>\n" ), status_color( hasSkill ),
                              e.first.obj().name(), e.second );
    }
    if( skills.empty() ) {
        //~ %1$s represents the internal color name which shouldn't be translated, %2$s is the word "NONE"
        msg += string_format( "> %1$s%2$s</color>", status_color( true ), _( "NONE" ) ) + "\n";
    }

    auto comps = reqs.get_folded_components_list( getmaxx( w_msg ) - 2, c_white, inv,
                 is_crafting_component );
    for( const std::string &line : comps ) {
        msg += line + "\n";
    }
    auto tools = reqs.get_folded_tools_list( getmaxx( w_msg ) - 2, c_white, inv );
    for( const std::string &line : tools ) {
        msg += line + "\n";
    }

    return ok;
}

struct veh_interact::install_info_t {
    int pos = 0;
    size_t tab = 0;
    std::vector<const vpart_info *> tab_vparts;
    std::vector<vpart_category> tab_list;
};

struct veh_interact::remove_info_t {
    int pos = 0;
    size_t tab = 0;
};

shared_ptr_fast<ui_adaptor> veh_interact::create_or_get_ui_adaptor( map &here )
{
    shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
    if( !current_ui ) {
        ui = current_ui = make_shared_fast<ui_adaptor>();
        current_ui->on_screen_resize( [this]( ui_adaptor & current_ui ) {
            if( ui_hidden ) {
                current_ui.position( point::zero, point::zero );
                return;
            }
            allocate_windows();
            current_ui.position_from_window( catacurses::stdscr );
        } );
        current_ui->mark_resize();
        current_ui->on_redraw( [&here, this]( const ui_adaptor & ) {
            if( ui_hidden ) {
                return;
            }
            display_grid();
            display_name();
            display_stats( here );
            display_veh( here );

            werase( w_parts );
            veh->print_part_list( w_parts, 0, getmaxy( w_parts ) - 1, getmaxx( w_parts ), cpart,
                                  highlight_part,
                                  true, false );
            wnoutrefresh( w_parts );

            werase( w_msg );
            if( !msg.has_value() ) {
                veh->print_vparts_descs( w_msg, getmaxy( w_msg ), getmaxx( w_msg ), cpart, start_at, start_limit );
            } else {
                const int height = catacurses::getmaxy( w_msg );
                const int width = catacurses::getmaxx( w_msg ) - 2;

                // the following contraption is splitting buffer into separate lines for scrolling
                // since earlier code relies on msg already being folded
                std::vector<std::string> buffer;
                std::istringstream msg_stream( msg.value() );
                while( !msg_stream.eof() ) {
                    std::string line;
                    getline( msg_stream, line );
                    if( utf8_width( line ) <= width ) {
                        buffer.emplace_back( line );
                    } else {
                        std::vector<std::string> folded = foldstring( line, width );
                        std::copy( folded.begin(), folded.end(), std::back_inserter( buffer ) );
                    }
                }

                const int pages = static_cast<int>( buffer.size() / ( height - 2 ) );
                w_msg_scroll_offset = clamp( w_msg_scroll_offset, 0, pages );
                for( int line = 0; line < height; ++line ) {
                    const int idx = w_msg_scroll_offset * ( height - 1 ) + line;
                    if( static_cast<size_t>( idx ) >= buffer.size() ) {
                        break;
                    }
                    nc_color dummy = c_unset;
                    print_colored_text( w_msg, point( 1, line ), dummy, c_unset, buffer[idx] );
                }
            }
            wnoutrefresh( w_msg );

            if( install_info ) {
                display_list( install_info->pos, install_info->tab_vparts, 2 );
                display_details( sel_vpart_info );
            } else if( remove_info ) {
                display_details( sel_vpart_info );
                display_overview( here );
            } else {
                display_overview( here );
            }
            display_mode( here );
        } );
    }
    return current_ui;
}

void veh_interact::hide_ui( map &here, const bool hide )
{
    if( hide != ui_hidden ) {
        ui_hidden = hide;
        create_or_get_ui_adaptor( here )->mark_resize();
    }
}

void veh_interact::do_main_loop( map &here )
{
    // Nova interface: tela principal em ImGui (os modos ainda usam a tela antiga).
    if( ui_dialogos::ativo() && !title.has_value() ) {
        do_main_loop_novo( here );
        return;
    }
    bool finish = false;
    Character &player_character = get_player_character();
    const bool owned_by_player = veh->handle_potential_theft( player_character, true );
    faction *owner_fac;
    if( veh->has_owner() ) {
        owner_fac = g->faction_manager_ptr->get( veh->get_owner() );
    } else {
        owner_fac = g->faction_manager_ptr->get( faction_no_faction );
    }

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    while( !finish ) {
        calc_overview( here );
        ui_manager::redraw();
        const int description_scroll_lines = catacurses::getmaxy( w_parts ) - 4;
        const std::string action = main_context.handle_input();
        msg.reset();
        if( const std::optional<tripoint_rel_ms> vec = main_context.get_direction_rel_ms( action ) ) {
            move_cursor( here, vec->xy() );
        } else if( action == "QUIT" ) {
            finish = true;
        } else if( action == "INSTALL" ) {
            if( veh->handle_potential_theft( player_character ) ) {
                do_install( here );
            }
        } else if( action == "REPAIR" ) {
            if( veh->handle_potential_theft( player_character ) ) {
                do_repair( here );
            }
        } else if( action == "MEND" ) {
            if( veh->handle_potential_theft( player_character ) ) {
                do_mend( here );
            }
        } else if( action == "REFILL" ) {
            if( veh->handle_potential_theft( player_character ) ) {
                do_refill( here );
            }
        } else if( action == "REMOVE" ) {
            if( veh->handle_potential_theft( player_character ) ) {
                do_remove( here );
            }
        } else if( action == "RENAME" ) {
            if( owned_by_player ) {
                do_rename();
            } else {
                if( owner_fac ) {
                    popup( _( "You cannot rename this vehicle as it is owned by: %s." ), _( owner_fac->name ) );
                }
            }
        } else if( action == "SIPHON" ) {
            if( veh->handle_potential_theft( player_character ) ) {
                do_siphon( here );
                // Siphoning may have started a player activity. If so, we should close the
                // vehicle dialog and continue with the activity.
                finish = !player_character.activity.is_null();
                if( !finish ) {
                    // it's possible we just invalidated our crafting inventory
                    cache_tool_availability();
                }
            }
        } else if( action == "UNLOAD" ) {
            if( veh->handle_potential_theft( player_character ) ) {
                finish = do_unload( here );
            }
        } else if( action == "CHANGE_SHAPE" ) {
            sel_cmd = 'p';
        } else if( action == "ASSIGN_CREW" ) {
            if( owned_by_player ) {
                do_assign_crew( here );
            } else {
                if( owner_fac ) {
                    popup( _( "You cannot assign crew on this vehicle as it is owned by: %s." ),
                           _( owner_fac->name ) );
                }
            }
        } else if( action == "RELABEL" ) {
            if( owned_by_player ) {
                do_relabel( here );
            } else {
                if( owner_fac ) {
                    popup( _( "You cannot relabel this vehicle as it is owned by: %s." ), _( owner_fac->name ) );
                }
            }
        } else if( action == "FUEL_LIST_DOWN" ) {
            move_fuel_cursor( here, 1 );
        } else if( action == "FUEL_LIST_UP" ) {
            move_fuel_cursor( here, -1 );
        } else if( action == "OVERVIEW_DOWN" ) {
            move_overview_line( 1 );
        } else if( action == "OVERVIEW_UP" ) {
            move_overview_line( -1 );
        } else if( action == "DESC_LIST_DOWN" ) {
            move_cursor( here, point_rel_ms::zero, 1 );
        } else if( action == "DESC_LIST_UP" ) {
            move_cursor( here, point_rel_ms::zero, -1 );
        } else if( action == "PAGE_DOWN" ) {
            move_cursor( here, point_rel_ms::zero, description_scroll_lines );
        } else if( action == "PAGE_UP" ) {
            move_cursor( here, point_rel_ms::zero, -description_scroll_lines );
        }
        if( sel_cmd != ' ' ) {
            finish = true;
        }
    }
}

// ===========================================================================
// Nova interface: tela principal do veículo em ImGui.
// O veículo é desenhado de cima (frente para cima) com os desenhos do tileset;
// o cursor anda com as setas/teclado numérico ou com um clique numa casa.
// As ações (instalar, consertar…) ainda abrem as telas antigas de cada modo.
// ===========================================================================
#if defined(TILES)
namespace
{
class janela_veiculo : public cataimgui::window
{
    public:
        janela_veiculo() : cataimgui::window( "##veiculo", ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                                  ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                                                  ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoSavedSettings |
                                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
        }
        input_context ctxt;
        std::function<void()> corpo;
        void esconder( bool sim ) {
            hide_ui = sim;
        }
        void draw() override {
            const ui_estilo::escopo estilo( ui_estilo::aco );
            cataimgui::window::draw();
        }
    protected:
        cataimgui::bounds get_bounds() override {
            const ImVec2 t = ImGui::GetMainViewport()->Size;
            return { -1.0f, -1.0f, std::min( 1180.0f, t.x - 24.0f ), std::min( 820.0f, t.y - 24.0f ) };
        }
        void draw_controls() override {
            hide_if_hidden();
            if( corpo ) {
                corpo();
            }
        }
};

struct acao_veiculo {
    const char *id;       // nome interno
    const char *rotulo;
    char tecla;
    char modo;            // letra usada por cant_do ( 0 = sempre pode )
    bool precisa_dono;    // só no veículo que é seu
};

const std::array<acao_veiculo, 11> &acoes_veiculo()
{
    static const std::array<acao_veiculo, 11> a = { {
            { "instalar", "Instalar", 'i', 'i', false },
            { "consertar", "Consertar", 'r', 'r', false },
            { "remendar", "Remendar defeito", 'm', 'm', false },
            { "abastecer", "Abastecer", 'f', 'f', false },
            { "remover", "Remover", 'o', 'o', false },
            { "sifonar", "Sifonar", 's', 's', false },
            { "descarregar", "Descarregar", 'd', 'd', false },
            { "tripulacao", "Tripulação", 'w', 'w', true },
            { "formato", "Formato", 'p', 'p', false },
            { "renomear", "Renomear", 'e', 0, true },
            { "etiqueta", "Etiqueta", 'a', 'a', true },
        }
    };
    return a;
}

std::string motivo_veiculo( task_reason r, char modo )
{
    switch( r ) {
        case task_reason::CAN_DO:
            return std::string();
        case task_reason::INVALID_TARGET:
            switch( modo ) {
                case 'i':
                    return _d( "Não dá para instalar nada nesta casa." );
                case 'r':
                    return _d( "Nada para consertar nesta casa." );
                case 'm':
                    return _d( "Nenhuma peça com defeito para remendar." );
                case 'f':
                    return _d( "Nenhum tanque ou peça para abastecer." );
                case 'o':
                    return _d( "Nenhuma peça para remover nesta casa." );
                case 's':
                    return _d( "Nenhum tanque com líquido para sifonar." );
                case 'd':
                    return _d( "Nada para descarregar." );
                case 'w':
                    return _d( "Não há assentos para a tripulação." );
                case 'p':
                    return _d( "Nenhuma peça desta casa muda de formato." );
                case 'a':
                    return _d( "Nada para etiquetar nesta casa." );
                default:
                    return _d( "Não dá para fazer isso aqui." );
            }
        case task_reason::LACK_TOOLS:
            return _d( "Faltam ferramentas (ou força para levantar a peça)." );
        case task_reason::NOT_FREE:
            return _d( "Esta peça segura outras: tire as de cima primeiro." );
        case task_reason::LACK_SKILL:
            return _d( "Você ainda não tem mecânica suficiente." );
        case task_reason::MOVING_VEHICLE:
            return _d( "O veículo está em movimento." );
        case task_reason::LOW_MORALE:
            return _d( "Seu ânimo está baixo demais para trabalhar." );
        case task_reason::LOW_LIGHT:
            return _d( "Está escuro demais para trabalhar." );
        case task_reason::UNKNOWN_TASK:
        default:
            return _d( "Não dá para fazer isso agora." );
    }
}

// Cor da condição (fração de saúde 0..1).
ImVec4 cor_saude( double saude )
{
    if( saude <= 0.0 ) {
        return ImVec4( 0.90f, 0.32f, 0.30f, 1.0f );
    }
    if( saude < 0.34 ) {
        return ImVec4( 0.95f, 0.50f, 0.25f, 1.0f );
    }
    if( saude < 0.67 ) {
        return ImVec4( 0.92f, 0.78f, 0.30f, 1.0f );
    }
    return ImVec4( 0.45f, 0.80f, 0.42f, 1.0f );
}

// "Rótulo" à esquerda em cinza e valor à direita, numa linha.
void linha_valor( const char *rotulo, const std::string &valor, const ImVec4 &cor = ui_estilo::cor_texto )
{
    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
    ImGui::TextUnformatted( rotulo );
    ImGui::PopStyleColor();
    ImGui::SameLine( 150.0f );
    ImGui::PushStyleColor( ImGuiCol_Text, cor );
    ImGui::TextUnformatted( valor.c_str() );
    ImGui::PopStyleColor();
}
} // namespace

void veh_interact::do_main_loop_novo( map &here )
{
    Character &player_character = get_player_character();
    const bool owned_by_player = veh->handle_potential_theft( player_character, true );
    faction *owner_fac;
    if( veh->has_owner() ) {
        owner_fac = g->faction_manager_ptr->get( veh->get_owner() );
    } else {
        owner_fac = g->faction_manager_ptr->get( faction_no_faction );
    }

    janela_veiculo jan;
    std::string pedido;                 // ação pedida por um botão
    std::string aviso;                  // mensagem curta embaixo
    std::optional<point_rel_ms> mover;  // clique numa casa: quanto andar
    std::string dica_botao;             // motivo de um botão apagado (mouse em cima)

    // Descrição das peças da casa (texto do jogo, com as cores dele).
    int desc_de = -2;
    std::vector<std::pair<std::string, std::string>> descricoes;   // nome, descrição

    const auto voltas = [&]( const point_rel_ms & m ) {
        // casa do veículo (montagem) → posição na tela (frente para cima)
        return m.rotate( 3 );
    };

    // ---------- Modos: instalar, consertar, remover (na mesma janela) ----------
    // "principal" = a tela de examinar; nos modos, a coluna da direita vira a lista.
    std::string modo = "principal";
    int pos_modo = 0;
    bool rolar_lista = false;           // levar a linha marcada para a vista
    size_t aba = 0;                     // categoria (instalar)
    std::string busca;                  // texto da busca (instalar)
    std::vector<const vpart_info *> lista_inst;
    std::vector<int> lista_remendo;     // peças com defeito (o veículo todo)
    std::vector<bool> inst_possivel;    // tem o básico para instalar (lista em cores)
    std::string chave_lista;
    std::string chave_req;
    std::string texto_req;              // requisitos da peça marcada (texto do jogo)
    bool req_ok = false;

    std::vector<vpart_category> categorias;
    for( const vpart_category &cat : vpart_category::all() ) {
        if( cat.get_id() != "_filter" ) {
            categorias.push_back( cat );
        }
    }
    // As janelas de texto antigas precisam existir (os requisitos usam a largura delas),
    // mas nunca são desenhadas.
    allocate_windows();

    const auto tamanho_lista = [&]() -> int {
        if( modo == "instalar" )
        {
            return static_cast<int>( lista_inst.size() );
        }
        if( modo == "consertar" )
        {
            return static_cast<int>( need_repair.size() );
        }
        if( modo == "remover" )
        {
            return static_cast<int>( parts_here.size() );
        }
        if( modo == "remendar" )
        {
            return static_cast<int>( lista_remendo.size() );
        }
        return 0;
    };

    // Requisitos para consertar uma peça (mesma regra da tela antiga).
    const auto requisitos_conserto = [&]( vehicle_part & pt, bool & ok ) {
        const vpart_info &vp = pt.info();
        std::string nmsg;
        ok = true;
        if( pt.is_broken() ) {
            ok = format_reqs( nmsg, vp.install_requirements(), vp.install_skills,
                              vp.install_time( player_character ) );
            if( pt.info().has_flag( "NEEDS_JACKING" ) ) {
                nmsg += _( "<color_white>Additional requirements:</color>\n" );
                std::pair<bool, std::string> res = calc_lift_requirements( here, pt.info() );
                if( !res.first ) {
                    ok = false;
                }
                nmsg += res.second;
            }
            if( pt.has_flag( vp_flag::carried_flag ) ) {
                nmsg += colorize( _( "\nUnracking is required before replacing this part.\n" ), c_red );
                ok = false;
            }
        } else if( !pt.is_repairable() ) {
            nmsg += colorize( _( "This part cannot be repaired.\n" ), c_light_red );
            ok = false;
        } else if( veh->has_part( "NO_MODIFY_VEHICLE" ) && !vp.has_flag( "SIMPLE_PART" ) ) {
            nmsg += colorize( _( "This vehicle cannot be repaired.\n" ), c_light_red );
            ok = false;
        } else {
            const int levels = pt.base.repairable_levels();
            ok = format_reqs( nmsg, vp.repair_requirements() * levels, vp.repair_skills,
                              vp.repair_time( player_character ) * levels );
        }
        if( veh->would_repair_prevent_flyable( pt, player_character ) &&
            !player_character.has_proficiency( proficiency_prof_aircraft_mechanic ) ) {
            nmsg += string_format(
                        _( "\n<color_yellow>You require the \"%s\" proficiency to repair this part safely!</color>\n\n" ),
                        proficiency_prof_aircraft_mechanic->name() );
        }
        return nmsg;
    };

    // Recalcula a lista e os requisitos quando algo muda (casa, aba, busca, linha).
    const auto atualizar_modo = [&]() {
        const std::string casa = string_format( "%d,%d,%d", dd.x(), dd.y(), cpart );
        if( modo == "instalar" ) {
            const std::string chave = casa + "|" + std::to_string( aba ) + "|" + busca;
            if( chave != chave_lista ) {
                chave_lista = chave;
                lista_inst.clear();
                inst_possivel.clear();
                const std::string id_cat = aba < categorias.size() ? categorias[aba].get_id() : "_all";
                for( const vpart_info *vpi : can_mount ) {
                    if( id_cat != "_all" && !vpi->has_category( id_cat ) ) {
                        continue;
                    }
                    if( !busca.empty() && !lcmatch( vpi->name(), busca ) ) {
                        continue;
                    }
                    lista_inst.push_back( vpi );
                    inst_possivel.push_back( can_potentially_install( *vpi ) );
                }
            }
        }
        const int n = tamanho_lista();
        pos_modo = n == 0 ? 0 : std::clamp( pos_modo, 0, n - 1 );
        const std::string chave = modo + "|" + chave_lista + "|" + casa + "|" + std::to_string( pos_modo ) +
                                  "|" + std::to_string( n );
        if( chave == chave_req ) {
            return;
        }
        chave_req = chave;
        texto_req.clear();
        req_ok = false;
        msg.reset();
        if( n == 0 ) {
            sel_vpart_info = nullptr;
            return;
        }
        if( modo == "instalar" ) {
            sel_vpart_info = lista_inst[pos_modo];
            req_ok = update_part_requirements( here );
        } else if( modo == "consertar" ) {
            vehicle_part &pt = veh->part( parts_here[need_repair[pos_modo]] );
            texto_req = requisitos_conserto( pt, req_ok );
            pt.info().format_description( texto_req, pt.is_broken() ? c_dark_gray : c_light_gray, 400 );
        } else if( modo == "remover" ) {
            req_ok = can_remove_part( here, parts_here[pos_modo], player_character );
        } else if( modo == "remendar" ) {
            // Os defeitos da peça; o que precisa para cada conserto aparece no passo seguinte.
            const vehicle_part &pt = veh->part( lista_remendo[pos_modo] );
            for( const fault_id &f : pt.faults() ) {
                texto_req += "<color_white>" + f->name() + "</color>\n" + f->description() + "\n\n";
            }
            texto_req += _d( "<color_light_gray>Ao confirmar, você escolhe como remendar e vê o que precisa.</color>" );
            req_ok = true;
        }
        if( msg.has_value() ) {
            texto_req = *msg;
            msg.reset();
        }
        // O texto do jogo usa o nome com o marcador de estrago na frente ("XX armação");
        // aqui a condição já aparece na lista, então fica só o nome.
        if( modo == "remover" || modo == "consertar" ) {
            const int idx = modo == "remover" ? parts_here[pos_modo] : parts_here[need_repair[pos_modo]];
            const vehicle_part &pt = veh->part( idx );
            const std::string com = pt.name();
            const std::string sem = pt.name( false );
            if( com != sem ) {
                for( size_t p = texto_req.find( com ); p != std::string::npos; p = texto_req.find( com, p + sem.size() ) ) {
                    texto_req.replace( p, com.size(), sem );
                }
            }
        }
    };

    const auto entrar_modo = [&]( const std::string & m ) {
        modo = m;
        pos_modo = 0;
        rolar_lista = true;
        chave_req.clear();
        chave_lista.clear();
        if( m == "remendar" ) {
            lista_remendo.clear();
            // Com o traço de depuração "Debug Hammerspace", entram também as peças que
            // podem ter defeito (como na tela antiga: dá para ligar/desligar defeitos).
            const bool depuracao = player_character.has_trait( trait_DEBUG_HS );
            for( const vpart_reference &vpr : veh->get_all_parts() ) {
                if( vpr.part().is_available() && ( !vpr.part().faults().empty() ||
                                                   ( depuracao && !vpr.part().faults_potential().empty() ) ) ) {
                    lista_remendo.push_back( static_cast<int>( vpr.part_index() ) );
                }
            }
        }
        if( m == "remover" ) {
            // Começa na primeira peça que dá para tirar.
            for( size_t i = 0; i < parts_here.size(); ++i ) {
                if( can_remove_part( here, parts_here[i], player_character ) ) {
                    pos_modo = static_cast<int>( i );
                    break;
                }
            }
            msg.reset();
        }
    };

    const auto sair_modo = [&]() {
        if( modo == "remover" ) {
            veh->recalculate_enchantment_cache();
        }
        modo = "principal";
        sel_vpart_info = nullptr;
        sel_vehicle_part = nullptr;
        aviso.clear();
    };

    // Confirma o modo atual. Devolve true se a tela deve fechar (trabalho escolhido).
    const auto confirmar_modo = [&]() -> bool {
        atualizar_modo();
        if( tamanho_lista() == 0 )
        {
            return false;
        }
        if( !req_ok )
        {
            aviso = _d( "Ainda falta algo para isso: veja o que está em vermelho na lista ao lado." );
            return false;
        }
        if( modo == "instalar" )
        {
            const task_reason reason = cant_do( here, 'i' );
            if( reason == task_reason::LOW_MORALE || reason == task_reason::LOW_LIGHT ||
                reason == task_reason::MOVING_VEHICLE ) {
                aviso = motivo_veiculo( reason, 'i' );
                return false;
            }
            jan.esconder( true );
            bool segue = true;
            if( veh->would_install_prevent_flyable( *sel_vpart_info, player_character ) ) {
                if( query_yn( _( "Installing this part will mean that this vehicle is no longer "
                                 "flightworthy.  Continue?" ) ) ) {
                    veh->set_flyable( false );
                } else {
                    segue = false;
                }
            }
            if( segue && veh->is_foldable() && !sel_vpart_info->folded_volume &&
                !query_yn( _( "Installing this part will make the vehicle unfoldable.  Continue?" ) ) ) {
                segue = false;
            }
            jan.esconder( false );
            if( !segue ) {
                return false;
            }
            sel_cmd = 'i';
            return true;
        }
        if( modo == "consertar" )
        {
            const task_reason reason = cant_do( here, 'r' );
            if( reason == task_reason::LOW_MORALE || reason == task_reason::LOW_LIGHT ||
                reason == task_reason::MOVING_VEHICLE || reason == task_reason::INVALID_TARGET ) {
                aviso = motivo_veiculo( reason, 'r' );
                return false;
            }
            vehicle_part &pt = veh->part( parts_here[need_repair[pos_modo]] );
            if( veh->would_repair_prevent_flyable( pt, player_character ) ) {
                jan.esconder( true );
                const bool sim = query_yn( _( "Repairing this part will mean that this vehicle is no longer flightworthy.  Continue?" ) );
                jan.esconder( false );
                if( !sim ) {
                    return false;
                }
                veh->set_flyable( false );
            }
            sel_vehicle_part = &pt;
            sel_vpart_info = &pt.info();
            for( const Character *helper : player_character.get_crafting_helpers() ) {
                add_msg( m_info, _( "%s helps with this task…" ), helper->get_name() );
            }
            sel_cmd = 'r';
            return true;
        }
        if( modo == "remendar" )
        {
            const task_reason reason = cant_do( here, 'm' );
            if( reason == task_reason::LOW_MORALE || reason == task_reason::LOW_LIGHT ||
                reason == task_reason::MOVING_VEHICLE ) {
                aviso = motivo_veiculo( reason, 'm' );
                return false;
            }
            jan.esconder( true );
            player_character.mend_item( veh->part_base( lista_remendo[pos_modo] ) );
            jan.esconder( false );
            sel_cmd = 'q';
            return true;
        }
        if( modo == "remover" )
        {
            const task_reason reason = cant_do( here, 'o' );
            if( reason == task_reason::LOW_MORALE || reason == task_reason::LOW_LIGHT ||
                reason == task_reason::NOT_FREE || reason == task_reason::MOVING_VEHICLE ) {
                aviso = motivo_veiculo( reason, 'o' );
                return false;
            }
            const int part = parts_here[pos_modo];
            if( veh->would_removal_prevent_flyable( veh->part( part ), player_character ) ) {
                jan.esconder( true );
                const bool sim = query_yn( _( "Removing this part will mean that this vehicle is no longer flightworthy.  Continue?" ) );
                jan.esconder( false );
                if( !sim ) {
                    return false;
                }
                veh->set_flyable( false );
            }
            // can_remove_part já deixou a peça escolhida em sel_vehicle_part / sel_vpart_info.
            can_remove_part( here, part, player_character );
            msg.reset();
            for( const Character *helper : player_character.get_crafting_helpers() ) {
                add_msg( m_info, _( "%s helps with this task…" ), helper->get_name() );
            }
            veh->recalculate_enchantment_cache();
            sel_cmd = 'o';
            return true;
        }
        return false;
    };

    // Coluna da direita nos modos: (abas e busca) + lista + requisitos.
    const auto painel_modo = [&]() {
        atualizar_modo();
        const char *titulo = modo == "instalar" ? _d( "Instalar nesta casa" ) : modo == "consertar" ?
                             _d( "Consertar peça desta casa" ) : modo == "remendar" ? _d( "Remendar defeito (o veículo todo)" ) :
                             _d( "Remover peça desta casa" );
        ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::aco.texto_claro );
        ImGui::TextUnformatted( titulo );
        ImGui::PopStyleColor();
        if( modo == "instalar" ) {
            // Categorias (7/9, Q/E ou Tab trocam).
            for( size_t t = 0; t < categorias.size(); ++t ) {
                const std::string nome = categorias[t].name();
                if( t > 0 ) {
                    const float prox = ImGui::CalcTextSize( nome.c_str() ).x + 30.0f;
                    if( ImGui::GetItemRectMax().x + prox < ImGui::GetWindowPos().x + ImGui::GetContentRegionMax().x ) {
                        ImGui::SameLine( 0.0f, 4.0f );
                    }
                }
                ImGui::PushID( static_cast<int>( t ) + 1000 );
                if( ui_dialogos::pilula( nome.c_str(), t == aba, ui_estilo::aco ) ) {
                    aba = t;
                    pos_modo = 0;
                    rolar_lista = true;
                }
                ImGui::PopID();
            }
            // Busca.
            const std::string rotulo_busca = busca.empty() ? std::string( _d( "Buscar peça  /" ) ) : _d( "Busca: " ) + busca;
            if( ui_dialogos::pilula( rotulo_busca.c_str(), !busca.empty(), ui_estilo::aco ) ) {
                pedido = "buscar";
            }
            if( !busca.empty() ) {
                ImGui::SameLine( 0.0f, 4.0f );
                if( ui_dialogos::pilula( _d( "Limpar busca" ), false, ui_estilo::aco ) ) {
                    busca.clear();
                    pos_modo = 0;
                }
            }
        }
        const int n = tamanho_lista();
        const float alt_lista = std::floor( ImGui::GetContentRegionAvail().y * 0.48f );
        ImGui::BeginChild( "##lista", ImVec2( 0.0f, alt_lista ), true );
        if( n == 0 ) {
            ui_estilo::suave( modo == "instalar" ? ( busca.empty() ? _d( "Nenhuma peça desta categoria cabe aqui." ) :
                              _d( "Nenhuma peça com esse nome." ) ) : modo == "consertar" ?
                              _d( "Nada para consertar nesta casa." ) : modo == "remendar" ? _d( "Nenhuma peça com defeito." ) :
                              _d( "Nenhuma peça nesta casa." ) );
        }
        const float alt_linha = std::max( ImGui::GetTextLineHeight() + 8.0f, 28.0f );
        ImGuiListClipper clip;
        clip.Begin( n, alt_linha );
        if( rolar_lista && n > 0 ) {
            clip.IncludeItemByIndex( pos_modo );
        }
        while( clip.Step() ) {
            for( int i = clip.DisplayStart; i < clip.DisplayEnd; ++i ) {
                std::string nome;
                std::string id;
                std::string variante;
                bool fraco = false;
                double saude = -1.0;
                if( modo == "instalar" ) {
                    nome = lista_inst[i]->name();
                    id = lista_inst[i]->id.str();
                    fraco = !inst_possivel[i];
                } else if( modo == "remendar" ) {
                    const vehicle_part &p = veh->part( lista_remendo[i] );
                    nome = remove_color_tags( p.name( false ) );
                    if( !p.faults().empty() ) {
                        nome += "  ·  " + p.faults().begin()->obj().name();
                        if( p.faults().size() > 1 ) {
                            nome += string_format( " (+%d)", static_cast<int>( p.faults().size() - 1 ) );
                        }
                    }
                    id = p.info().id.str();
                    variante = p.variant;
                } else {
                    const int idx = modo == "consertar" ? parts_here[need_repair[i]] : parts_here[i];
                    const vehicle_part &p = veh->part( idx );
                    nome = remove_color_tags( p.name( false ) );
                    id = p.info().id.str();
                    variante = p.variant;
                    saude = p.is_broken() ? 0.0 : 1.0 - p.damage_percent();
                }
                ImGui::PushID( i );
                const ImVec2 c0 = ImGui::GetCursorScreenPos();
                if( ImGui::Selectable( "##l", i == pos_modo, ImGuiSelectableFlags_AllowDoubleClick,
                                       ImVec2( 0.0f, alt_linha ) ) ) {
                    pos_modo = i;
                    if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) ) {
                        pedido = "confirmar";
                    }
                }
                if( rolar_lista && i == pos_modo ) {
                    ImGui::SetScrollHereY( 0.5f );
                    rolar_lista = false;
                }
                ImDrawList *dl = ImGui::GetWindowDrawList();
                const float lado = alt_linha - 4.0f;
                ui_estilo::sprite_de_peca( id, variante, ImVec2( c0.x + 4.0f + lado * 0.5f, c0.y + alt_linha * 0.5f ),
                                           lado, dl );
                const float y_txt = c0.y + ( alt_linha - ImGui::GetTextLineHeight() ) * 0.5f;
                dl->AddText( ImVec2( c0.x + lado + 14.0f, y_txt ),
                             ImGui::GetColorU32( fraco ? ui_estilo::cor_suave : ui_estilo::cor_texto ), nome.c_str() );
                if( saude >= 0.0 ) {
                    const std::string pct = saude <= 0.0 ? std::string( _d( "quebrada" ) ) :
                                            string_format( "%d%%", static_cast<int>( std::lround( saude * 100.0 ) ) );
                    const float lx = ImGui::CalcTextSize( pct.c_str() ).x;
                    const float xd = c0.x + ImGui::GetContentRegionAvail().x - lx - 6.0f;
                    dl->AddText( ImVec2( xd, y_txt ), ImGui::GetColorU32( cor_saude( saude ) ), pct.c_str() );
                }
                ImGui::PopID();
            }
        }
        clip.End();
        rolar_lista = false;
        ImGui::EndChild();
        // Requisitos e descrição da peça marcada.
        ImGui::BeginChild( "##req", ImVec2( 0.0f, 0.0f ), false );
        if( n > 0 ) {
            ImGui::PushStyleColor( ImGuiCol_Text, req_ok ? ImVec4( 0.45f, 0.80f, 0.42f, 1.0f ) : ui_estilo::cor_falta );
            ImGui::TextUnformatted( req_ok ? _d( "Você tem o que precisa." ) : _d( "Falta algo (em vermelho):" ) );
            ImGui::PopStyleColor();
            cataimgui::draw_colored_text( texto_req, c_light_gray,
                                          ui_dialogos::largura_dobra( ImGui::GetContentRegionAvail().x - 8.0f ) );
        }
        ImGui::EndChild();
    };

    // Rodapé nos modos.
    const auto rodape_modo = [&]() {
        const char *verbo = modo == "instalar" ? _d( "Instalar  (Enter)" ) : modo == "consertar" ? _d( "Consertar  (Enter)" ) :
                            modo == "remendar" ? _d( "Remendar  (Enter)" ) : _d( "Remover  (Enter)" );
        if( !req_ok || tamanho_lista() == 0 ) {
            ImGui::PushStyleVar( ImGuiStyleVar_Alpha, 0.45f );
        }
        if( ui_estilo::botao_principal( verbo, ui_estilo::aco, ImVec2( 0.0f, 0.0f ) ) ) {
            pedido = "confirmar";
        }
        if( !req_ok || tamanho_lista() == 0 ) {
            ImGui::PopStyleVar();
        }
        ImGui::SameLine( 0.0f, 8.0f );
        if( ui_estilo::botao_secundario( _d( "Voltar  (Esc)" ), ImVec2( 0.0f, 0.0f ) ) ) {
            pedido = "voltar";
        }
        if( !aviso.empty() ) {
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
            ImGui::TextUnformatted( aviso.c_str() );
            ImGui::PopStyleColor();
        } else {
            ui_estilo::suave( modo == "instalar" ?
                              _d( "8/2 ou setas: escolher  ·  7/9, Q/E ou Tab: categoria  ·  /: buscar  ·  Enter ou 5: instalar  ·  clique numa casa para mudar de lugar" ) :
                              _d( "8/2 ou setas: escolher  ·  Enter ou 5: confirmar  ·  clique numa casa para mudar de lugar  ·  Esc: voltar" ) );
        }
    };

    jan.corpo = [&]() {
        const float alt_total = ImGui::GetContentRegionAvail().y;
        const float linha = ImGui::GetTextLineHeightWithSpacing();
        dica_botao.clear();

        // ---------- Cabeçalho: nome, dono e estado ----------
        {
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::aco.texto_claro );
            ImGui::SetWindowFontScale( 1.25f );
            ImGui::TextUnformatted( veh->name.c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            ImGui::SameLine( 0.0f, 14.0f );
            const bool seu = veh->is_owned_by( player_character, true );
            const std::string dono = seu ? std::string( _d( "seu" ) ) : _d( "de " ) + veh->get_owner_name();
            ui_estilo::pilula( dono.c_str(), seu ? ui_estilo::verde.fundo_suave : ui_estilo::cor_falta_fundo,
                               seu ? ui_estilo::verde.texto_claro : ui_estilo::cor_falta );
            ImGui::SameLine( 0.0f, 8.0f );
            nc_color c = total_durability_color;
            // Palavras mais claras que as da tradução ("demolido(a)"…).
            std::string palavra = remove_color_tags( total_durability_text );
            if( palavra == _( "like new" ) ) {
                palavra = _d( "como novo" );
            } else if( palavra == _( "dented" ) ) {
                palavra = _d( "amassado" );
            } else if( palavra == _( "battered" ) ) {
                palavra = _d( "bem estragado" );
            } else if( palavra == _( "wrecked" ) ) {
                palavra = _d( "muito destruído" );
            } else if( palavra == _( "destroyed" ) ) {
                palavra = _d( "em pedaços" );
            }
            const std::string estado = _d( "estado: " ) + palavra;
            ImVec4 cor_estado = cataimgui::imvec4_from_color( c );
            ui_estilo::pilula( estado.c_str(), ui_estilo::cor_cartao_claro, cor_estado );
            // Fechar, à direita.
            const char *fechar = _d( "Fechar  (Esc)" );
            const float lf = ImGui::CalcTextSize( fechar ).x + 28.0f;
            ImGui::SameLine( ImGui::GetContentRegionMax().x - lf );
            if( ui_estilo::botao_secundario( fechar, ImVec2( lf, 0.0f ) ) ) {
                pedido = "sair";
            }
        }
        ImGui::Spacing();

        const float alt_rodape = linha * 3.6f;
        const float alt_corpo = std::max( 200.0f, alt_total - ImGui::GetCursorPosY() - alt_rodape );
        const float larg = ImGui::GetContentRegionAvail().x;
        const float larg_esq = std::floor( larg * 0.56f );

        // ---------- Coluna da esquerda: o veículo e a casa marcada ----------
        ImGui::BeginChild( "##esq", ImVec2( larg_esq, alt_corpo ), false );
        {
            // Limites do veículo na tela (com uma casa de folga para instalar em volta).
            int min_x = 0;
            int max_x = 0;
            int min_y = 0;
            int max_y = 0;
            bool primeiro = true;
            const std::vector<int> estruturas = veh->all_parts_at_location( "structure" );
            for( const int idx : estruturas ) {
                const point_rel_ms s = voltas( veh->part( idx ).mount );
                if( primeiro ) {
                    min_x = max_x = s.x();
                    min_y = max_y = s.y();
                    primeiro = false;
                }
                min_x = std::min( min_x, s.x() );
                max_x = std::max( max_x, s.x() );
                min_y = std::min( min_y, s.y() );
                max_y = std::max( max_y, s.y() );
            }
            const point_rel_ms cursor = voltas( -dd );
            min_x = std::min( min_x - 1, cursor.x() );
            max_x = std::max( max_x + 1, cursor.x() );
            min_y = std::min( min_y - 1, cursor.y() );
            max_y = std::max( max_y + 1, cursor.y() );
            const int colunas = max_x - min_x + 1;
            const int linhas_g = max_y - min_y + 1;

            const float alt_grade = std::floor( ImGui::GetContentRegionAvail().y * 0.55f );
            const float lado = std::clamp( std::floor( std::min( ( larg_esq - 16.0f ) / colunas,
                                           alt_grade / linhas_g ) ), 12.0f, 48.0f );
            const ImVec2 tam( lado * colunas, lado * linhas_g );
            const ImVec2 ini = ImGui::GetCursorScreenPos();
            const ImVec2 origem( ini.x + std::max( 0.0f, ( larg_esq - 8.0f - tam.x ) * 0.5f ),
                                 ini.y + std::max( 0.0f, ( alt_grade - tam.y ) * 0.5f ) );
            ImGui::InvisibleButton( "##grade", ImVec2( larg_esq - 8.0f, alt_grade ) );
            const bool clicou = ImGui::IsItemClicked( ImGuiMouseButton_Left );
            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled( ini, ImVec2( ini.x + larg_esq - 8.0f, ini.y + alt_grade ),
                               ImGui::GetColorU32( ui_estilo::cor_fundo ), 10.0f );
            const auto canto = [&]( int sx, int sy ) {
                return ImVec2( origem.x + ( sx - min_x ) * lado, origem.y + ( sy - min_y ) * lado );
            };
            // Casas vazias em volta: quadradinhos bem fracos (dá para instalar nelas).
            for( int sy = min_y; sy <= max_y; ++sy ) {
                for( int sx = min_x; sx <= max_x; ++sx ) {
                    const ImVec2 a = canto( sx, sy );
                    dl->AddRect( ImVec2( a.x + 1.0f, a.y + 1.0f ), ImVec2( a.x + lado - 1.0f, a.y + lado - 1.0f ),
                                 ImGui::GetColorU32( ImVec4( 1.0f, 1.0f, 1.0f, 0.04f ) ), 3.0f );
                }
            }
            // As peças.
            for( const int idx : estruturas ) {
                const vehicle_part &vp = veh->part( idx );
                const point_rel_ms s = voltas( vp.mount );
                const ImVec2 a = canto( s.x(), s.y() );
                const ImVec2 b( a.x + lado, a.y + lado );
                const ImVec2 centro( ( a.x + b.x ) * 0.5f, ( a.y + b.y ) * 0.5f );
                dl->AddRectFilled( a, b, ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 2.0f );
                const vpart_display vd = veh->get_display_of_tile( vp.mount, false, false );
                bool desenhou = false;
                if( !vd.id.is_null() ) {
                    desenhou = ui_estilo::sprite_de_peca( vd.id.str(), vd.variant.id, centro, lado, dl );
                }
                if( !desenhou ) {
                    nc_color cor = vd.color;
                    const std::string simbolo = utf32_to_utf8( static_cast<uint32_t>( vd.symbol ) );
                    const ImVec2 t = ImGui::CalcTextSize( simbolo.c_str() );
                    dl->AddText( ImVec2( centro.x - t.x * 0.5f, centro.y - t.y * 0.5f ),
                                 ImGui::GetColorU32( cataimgui::imvec4_from_color( cor ) ), simbolo.c_str() );
                }
                // Pior estado das peças desta casa: borda colorida se houver estrago.
                double pior = 1.0;
                for( const int i : veh->parts_at_relative( vp.mount, true ) ) {
                    const vehicle_part &p = veh->part( i );
                    pior = std::min( pior, p.is_broken() ? 0.0 : 1.0 - p.damage_percent() );
                }
                if( pior < 0.67 ) {
                    dl->AddRect( ImVec2( a.x + 1.0f, a.y + 1.0f ), ImVec2( b.x - 1.0f, b.y - 1.0f ),
                                 ImGui::GetColorU32( cor_saude( pior ) ), 3.0f, 0, pior <= 0.0 ? 2.5f : 1.5f );
                }
            }
            // Cursor.
            {
                const ImVec2 a = canto( cursor.x(), cursor.y() );
                const ImVec2 b( a.x + lado, a.y + lado );
                dl->AddRect( ImVec2( a.x - 2.0f, a.y - 2.0f ), ImVec2( b.x + 2.0f, b.y + 2.0f ),
                             ImGui::GetColorU32( ui_estilo::aco.texto_claro ), 4.0f, 0, 2.5f );
            }
            // Frente do veículo (seta no alto).
            {
                const ImVec2 c( origem.x + tam.x * 0.5f, ini.y + 10.0f );
                dl->AddTriangleFilled( ImVec2( c.x, c.y - 5.0f ), ImVec2( c.x - 6.0f, c.y + 4.0f ),
                                       ImVec2( c.x + 6.0f, c.y + 4.0f ), ImGui::GetColorU32( ui_estilo::cor_suave ) );
                dl->AddText( ImVec2( c.x + 10.0f, c.y - ImGui::GetTextLineHeight() * 0.5f ),
                             ImGui::GetColorU32( ui_estilo::cor_suave ), _d( "frente" ) );
            }
            if( clicou ) {
                const ImVec2 m = ImGui::GetIO().MousePos;
                const int sx = min_x + static_cast<int>( std::floor( ( m.x - origem.x ) / lado ) );
                const int sy = min_y + static_cast<int>( std::floor( ( m.y - origem.y ) / lado ) );
                if( sx >= min_x && sx <= max_x && sy >= min_y && sy <= max_y ) {
                    mover = point_rel_ms( sx - cursor.x(), sy - cursor.y() );
                }
            }

            // ---------- Peças nesta casa ----------
            ImGui::Spacing();
            ui_dialogos::cartao( "##casa", true, ui_estilo::aco, [&]() {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::aco.texto_claro );
                ImGui::TextUnformatted( _d( "Nesta casa" ) );
                ImGui::PopStyleColor();
                if( cpart < 0 || parts_here.empty() ) {
                    const std::string chao = remove_color_tags( terrain_here.name() );
                    ui_estilo::suave( ( _d( "Vazia (" ) + chao + _d( "). Dá para instalar peças aqui se estiver ao lado do veículo." ) ).c_str() );
                    return;
                }
                for( const int i : parts_here ) {
                    const vehicle_part &p = veh->part( i );
                    const double saude = p.is_broken() ? 0.0 : 1.0 - p.damage_percent();
                    const ImVec2 c0 = ImGui::GetCursorScreenPos();
                    const float l = ImGui::GetTextLineHeight() + 4.0f;
                    ImGui::Dummy( ImVec2( l, l ) );
                    ui_estilo::sprite_de_peca( p.info().id.str(), p.variant, ImVec2( c0.x + l * 0.5f, c0.y + l * 0.5f ),
                                               l, ImGui::GetWindowDrawList() );
                    ImGui::SameLine( 0.0f, 8.0f );
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted( remove_color_tags( p.name( false ) ).c_str() );
                    ImGui::SameLine( ImGui::GetContentRegionMax().x - 175.0f );
                    ui_estilo::barra( static_cast<float>( saude ), 80.0f, cor_saude( saude ) );
                    ImGui::SameLine( 0.0f, 8.0f );
                    ImGui::PushStyleColor( ImGuiCol_Text, cor_saude( saude ) );
                    ImGui::TextUnformatted( p.is_broken() ? _d( "quebrada" ) : string_format( "%d%%",
                                            static_cast<int>( std::lround( saude * 100.0 ) ) ).c_str() );
                    ImGui::PopStyleColor();
                }
            } );

            // ---------- Detalhes (descrição das peças, texto do jogo) ----------
            if( cpart != desc_de ) {
                desc_de = cpart;
                descricoes.clear();
                if( cpart >= 0 ) {
                    for( const int i : veh->parts_at_relative( veh->part( cpart ).mount, true ) ) {
                        const vehicle_part &p = veh->part( i );
                        std::string d;
                        p.info().format_description( d, c_light_gray, 400 );
                        descricoes.emplace_back( remove_color_tags( p.name( false ) ), d );
                    }
                }
            }
            if( !descricoes.empty() ) {
                ImGui::Spacing();
                ImGui::BeginChild( "##desc", ImVec2( 0.0f, 0.0f ), false );
                const float dobra = ui_dialogos::largura_dobra( ImGui::GetContentRegionAvail().x - 8.0f );
                for( const auto &d : descricoes ) {
                    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::aco.texto_claro );
                    ImGui::TextUnformatted( d.first.c_str() );
                    ImGui::PopStyleColor();
                    cataimgui::draw_colored_text( d.second, c_light_gray, dobra );
                    ImGui::Spacing();
                }
                ImGui::EndChild();
            }
        }
        ImGui::EndChild();

        // ---------- Coluna da direita: resumo, combustível, motores ----------
        ImGui::SameLine( 0.0f, 12.0f );
        ImGui::BeginChild( "##dir", ImVec2( 0.0f, alt_corpo ), false );
        if( modo != "principal" ) {
            painel_modo();
        } else {
            const auto vel = []( int v ) {
                return string_format( "%d %s", static_cast<int>( convert_velocity( v, VU_VEHICLE ) ),
                                      velocity_units( VU_VEHICLE ) );
            };
            const bool barco = !veh->floating.empty();
            const bool terra = !veh->wheelcache.empty() || !barco;
            ui_dialogos::cartao( "##resumo", false, ui_estilo::aco, [&]() {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::aco.texto_claro );
                ImGui::TextUnformatted( _d( "Resumo" ) );
                ImGui::PopStyleColor();
                if( terra ) {
                    linha_valor( _d( "Velocidade" ), vel( veh->safe_ground_velocity( here, false ) ) + _d( " segura · " ) +
                                 vel( veh->max_ground_velocity( here, false ) ) + _d( " máx." ) );
                    linha_valor( _d( "Aceleração" ), vel( veh->ground_acceleration( here, false ) ) + _d( " por segundo" ) );
                }
                if( barco ) {
                    linha_valor( _d( "Na água" ), vel( veh->safe_water_velocity( here, false ) ) + _d( " segura · " ) +
                                 vel( veh->max_water_velocity( here, false ) ) + _d( " máx." ) );
                }
                linha_valor( _d( "Peso" ), string_format( "%.0f %s", convert_weight( veh->total_mass( here ) ),
                                                    weight_units() ) );
                units::volume total = 0_ml;
                units::volume livre = 0_ml;
                for( const vpart_reference &vpr : veh->get_any_parts( VPFLAG_CARGO ) ) {
                    const vehicle_stack vs = vpr.items();
                    total += vs.max_volume();
                    livre += vs.free_volume();
                }
                linha_valor( _d( "Carga" ), string_format( _d( "%s de %s %s" ), format_volume( total - livre ),
                                                     format_volume( total ), volume_units_abbr() ) );
                // Rodas (mesma lógica da tela antiga, em palavras simples).
                std::string rodas;
                ImVec4 cor_rodas = ImVec4( 0.45f, 0.80f, 0.42f, 1.0f );
                const float direcao = veh->steering_effectiveness( here );
                if( !veh->sufficient_wheel_config() ) {
                    rodas = barco ? _d( "sem rodas (só água)" ) : _d( "faltam rodas" );
                } else if( !veh->balanced_wheel_config( here ) ) {
                    rodas = _d( "desequilibradas" );
                } else if( direcao < 0 ) {
                    rodas = _d( "sem direção" );
                } else if( direcao < 0.033 ) {
                    rodas = _d( "direção quebrada" );
                } else if( direcao < 0.5 ) {
                    rodas = _d( "direção ruim" );
                } else {
                    rodas = _d( "boas" );
                }
                if( rodas != _d( "boas" ) ) {
                    cor_rodas = ui_estilo::cor_falta;
                }
                if( terra ) {
                    linha_valor( _d( "Rodas" ), rodas, cor_rodas );
                }
                if( barco ) {
                    linha_valor( _d( "Flutua" ), veh->can_float( here ) ? _d( "sim" ) : _d( "não, afunda" ),
                                 veh->can_float( here ) ? ImVec4( 0.45f, 0.80f, 0.42f, 1.0f ) : ui_estilo::cor_falta );
                }
                vehicle_part *pior = get_most_damaged_part();
                if( pior != nullptr && pior->damage_percent() > 0.0 ) {
                    linha_valor( _d( "Mais estragada" ), remove_color_tags( pior->name( false ) ),
                                 cor_saude( pior->is_broken() ? 0.0 : 1.0 - pior->damage_percent() ) );
                }
            } );

            // Combustível e energia: uma barra por tanque/bateria.
            std::vector<int> tanques;
            std::vector<int> motores;
            for( const vpart_reference &vpr : veh->get_all_parts() ) {
                const vehicle_part &p = vpr.part();
                if( p.is_tank() || p.is_battery() || p.is_reactor() ) {
                    tanques.push_back( static_cast<int>( vpr.part_index() ) );
                }
                if( p.is_engine() ) {
                    motores.push_back( static_cast<int>( vpr.part_index() ) );
                }
            }
            ImGui::Spacing();
            ui_dialogos::cartao( "##energia", false, ui_estilo::aco, [&]() {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::aco.texto_claro );
                ImGui::TextUnformatted( _d( "Combustível e energia" ) );
                ImGui::PopStyleColor();
                if( tanques.empty() ) {
                    ui_estilo::suave( _d( "Sem tanques nem baterias." ) );
                }
                for( const int i : tanques ) {
                    const vehicle_part &p = veh->part( i );
                    const int tem = p.ammo_remaining();
                    const int cabe = tem + p.remaining_ammo_capacity();
                    const float f = cabe > 0 ? static_cast<float>( tem ) / static_cast<float>( cabe ) : 0.0f;
                    std::string nome = remove_color_tags( p.name( false ) );
                    std::string conteudo;
                    if( p.is_battery() ) {
                        conteudo = string_format( _d( "%d de %d kJ" ), tem, cabe );
                    } else if( tem > 0 && !p.ammo_current().is_null() ) {
                        conteudo = item::nname( p.ammo_current() );
                    } else {
                        conteudo = _d( "vazio" );
                    }
                    ImGui::TextUnformatted( nome.c_str() );
                    ImGui::SameLine( 0.0f, 8.0f );
                    ui_estilo::suave( conteudo.c_str() );
                    ui_estilo::barra( f, ImGui::GetContentRegionAvail().x - 60.0f,
                                      f < 0.15f ? ui_estilo::cor_falta : ui_estilo::aco.destaque_claro );
                    ImGui::SameLine( 0.0f, 8.0f );
                    ImGui::TextUnformatted( string_format( "%d%%", static_cast<int>( std::lround( f * 100.0f ) ) ).c_str() );
                }
            } );

            ImGui::Spacing();
            ui_dialogos::cartao( "##motores", false, ui_estilo::aco, [&]() {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::aco.texto_claro );
                ImGui::TextUnformatted( motores.size() == 1 ? _d( "Motor" ) : _d( "Motores" ) );
                ImGui::PopStyleColor();
                if( motores.empty() ) {
                    ui_estilo::suave( _d( "Nenhum motor." ) );
                }
                for( const int i : motores ) {
                    const vehicle_part &p = veh->part( i );
                    const double saude = p.is_broken() ? 0.0 : 1.0 - p.damage_percent();
                    ImGui::TextUnformatted( remove_color_tags( p.name( false ) ).c_str() );
                    ImGui::SameLine( 0.0f, 8.0f );
                    if( p.is_broken() ) {
                        ui_estilo::pilula( _d( "quebrado" ), ui_estilo::cor_falta_fundo, ui_estilo::cor_falta );
                    } else if( !p.enabled ) {
                        ui_estilo::pilula( _d( "desligado" ), ui_estilo::cor_cartao_claro, ui_estilo::cor_suave );
                    } else {
                        ImGui::PushStyleColor( ImGuiCol_Text, cor_saude( saude ) );
                        ImGui::TextUnformatted( string_format( "%d%%", static_cast<int>( std::lround( saude * 100.0 ) ) ).c_str() );
                        ImGui::PopStyleColor();
                    }
                }
            } );
        }
        ImGui::EndChild();

        // ---------- Rodapé: ações ----------
        ImGui::Spacing();
        if( modo != "principal" ) {
            rodape_modo();
            return;
        }
        for( size_t k = 0; k < acoes_veiculo().size(); ++k ) {
            const acao_veiculo &ac = acoes_veiculo()[k];
            task_reason r = task_reason::CAN_DO;
            if( ac.modo != 0 ) {
                r = cant_do( here, ac.modo );
            }
            std::string motivo = motivo_veiculo( r, ac.modo );
            if( ac.precisa_dono && !owned_by_player ) {
                motivo = _d( "O veículo não é seu." );
            }
            // Instalar, consertar, remendar e remover abrem a lista mesmo faltando algo
            // (para ver o que precisa); só ficam apagados sem nada a fazer.
            const bool abre_lista = ac.modo == 'i' || ac.modo == 'r' || ac.modo == 'm' || ac.modo == 'o';
            const bool apagado = !motivo.empty() && !( abre_lista && r != task_reason::INVALID_TARGET );
            const std::string texto = string_format( "%s  %c", _d( ac.rotulo ), ac.tecla );
            if( k > 0 ) {
                const float prox = ImGui::CalcTextSize( texto.c_str() ).x + 30.0f;
                if( ImGui::GetItemRectMax().x + prox < ImGui::GetWindowPos().x + ImGui::GetContentRegionMax().x ) {
                    ImGui::SameLine( 0.0f, 6.0f );
                }
            }
            ImGui::PushID( static_cast<int>( k ) );
            if( apagado ) {
                ImGui::PushStyleVar( ImGuiStyleVar_Alpha, 0.45f );
            }
            if( ui_dialogos::pilula( texto.c_str(), false, ui_estilo::aco ) ) {
                pedido = ac.id;
            }
            if( ImGui::IsItemHovered() && !motivo.empty() ) {
                dica_botao = motivo;
            }
            if( apagado ) {
                ImGui::PopStyleVar();
            }
            ImGui::PopID();
        }
        // Linha de aviso / dica.
        const std::string &linha_aviso = !dica_botao.empty() ? dica_botao : aviso;
        if( !linha_aviso.empty() ) {
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
            ImGui::TextUnformatted( linha_aviso.c_str() );
            ImGui::PopStyleColor();
        } else {
            ui_estilo::suave( _d( "Setas ou teclado numérico: mover na grade  ·  clique numa casa  ·  letra: ação  ·  Esc: sair" ) );
        }
    };

    // Executa uma ação. Devolve true se a tela deve fechar.
    const auto executar = [&]( const std::string & id ) -> bool {
        const acao_veiculo *ac = nullptr;
        for( const acao_veiculo &a : acoes_veiculo() )
        {
            if( id == a.id ) {
                ac = &a;
            }
        }
        if( ac == nullptr )
        {
            return false;
        }
        if( ac->precisa_dono && !owned_by_player )
        {
            if( owner_fac ) {
                aviso = string_format( _d( "Este veículo é de: %s." ), _( owner_fac->name ) );
            }
            return false;
        }
        if( ac->modo != 0 )
        {
            const task_reason r = cant_do( here, ac->modo );
            const bool abre_lista = ac->modo == 'i' || ac->modo == 'r' || ac->modo == 'm' || ac->modo == 'o';
            if( r != task_reason::CAN_DO && ( !abre_lista || r == task_reason::INVALID_TARGET ) ) {
                aviso = motivo_veiculo( r, ac->modo );
                return false;
            }
        }
        if( ac->modo != 0 && ac->modo != 'w' && ac->modo != 'a' && ac->modo != 'p' &&
            !veh->handle_potential_theft( player_character ) )
        {
            return false;
        }
        aviso.clear();
        msg.reset();
        bool fim = false;
        if( id == "instalar" || id == "remover" )
        {
            entrar_modo( id );
            return false;
        }
        if( id == "consertar" )
        {
            if( need_repair.empty() ) {
                // Nada aqui: vai até a peça que mais precisa de conserto (como na tela antiga).
                vehicle_part *mais = get_most_repairable_part();
                if( mais && mais->is_repairable() ) {
                    move_cursor( here, ( mais->mount.raw() + dd ).rotate( 3 ) );
                }
            }
            if( need_repair.empty() ) {
                aviso = _d( "Nenhuma peça estragada que dê para consertar." );
                return false;
            }
            entrar_modo( id );
            return false;
        }
        if( id == "remendar" )
        {
            entrar_modo( id );
            if( lista_remendo.empty() ) {
                modo = "principal";
                aviso = motivo_veiculo( task_reason::INVALID_TARGET, 'm' );
            }
            return false;
        }
        jan.esconder( true );
        if( id == "abastecer" )
        {
            do_refill( here );
        } else if( id == "remover" )
        {
            do_remove( here );
        } else if( id == "sifonar" )
        {
            do_siphon( here );
            fim = !player_character.activity.is_null();
            if( !fim ) {
                cache_tool_availability();
            }
        } else if( id == "descarregar" )
        {
            fim = do_unload( here );
        } else if( id == "tripulacao" )
        {
            do_assign_crew( here );
        } else if( id == "formato" )
        {
            sel_cmd = 'p';
        } else if( id == "renomear" )
        {
            do_rename();
        } else if( id == "etiqueta" )
        {
            do_relabel( here );
        }
        jan.esconder( false );
        if( msg.has_value() )
        {
            aviso = remove_color_tags( *msg );
            msg.reset();
        }
        desc_de = -2;   // as peças podem ter mudado
        count_durability();
        move_cursor( here, point_rel_ms::zero );
        return fim || sel_cmd != ' ';
    };

    bool finish = false;
    while( !finish ) {
        ui_manager::redraw();
        const std::string a = jan.ctxt.handle_input();
        if( mover ) {
            move_cursor( here, *mover );
            mover.reset();
            aviso.clear();
            continue;
        }
        if( !pedido.empty() ) {
            const std::string p = pedido;
            pedido.clear();
            if( p == "sair" ) {
                break;
            }
            if( p == "voltar" ) {
                sair_modo();
            } else if( p == "confirmar" ) {
                finish = confirmar_modo();
            } else if( p == "buscar" ) {
                jan.esconder( true );
                const std::optional<std::string> t = ui_dialogos::digitar( _d( "Buscar peça" ), _d( "Parte do nome da peça:" ),
                                                     busca, 100, false );
                jan.esconder( false );
                if( t ) {
                    busca = *t;
                    pos_modo = 0;
                    rolar_lista = true;
                }
            } else {
                finish = executar( p );
            }
            continue;
        }
        if( a != "ANY_INPUT" ) {
            continue;
        }
        const int ch = jan.ctxt.get_raw_input().get_first_input();
        const int np = ui_dialogos::tecla_numpad( ch );
        if( modo != "principal" ) {
            // Teclas dos modos (lista, categoria, busca, confirmar, voltar).
            const int n = tamanho_lista();
            if( ch == KEY_ESCAPE ) {
                sair_modo();
            } else if( ch == KEY_UP || np == '8' ) {
                pos_modo = n == 0 ? 0 : ( pos_modo + n - 1 ) % n;
                rolar_lista = true;
            } else if( ch == KEY_DOWN || np == '2' ) {
                pos_modo = n == 0 ? 0 : ( pos_modo + 1 ) % n;
                rolar_lista = true;
            } else if( ch == KEY_PPAGE ) {
                pos_modo = std::max( 0, pos_modo - 10 );
                rolar_lista = true;
            } else if( ch == KEY_NPAGE ) {
                pos_modo = std::max( 0, std::min( n - 1, pos_modo + 10 ) );
                rolar_lista = true;
            } else if( ch == '\n' || ch == '\r' || ch == ' ' || np == '5' ||
                       ( modo == "instalar" && ch == 'i' ) || ( modo == "consertar" && ch == 'r' ) ||
                       ( modo == "remover" && ch == 'o' ) || ( modo == "remendar" && ch == 'm' ) ) {
                finish = confirmar_modo();
            } else if( modo == "instalar" && !categorias.empty() &&
                       ( np == '7' || np == '9' || ch == 'q' || ch == 'e' || ch == 'Q' || ch == 'E' ||
                         ch == '\t' || ch == KEY_BTAB || ch == '<' || ch == '>' ) ) {
                const bool volta = np == '7' || ch == 'q' || ch == 'Q' || ch == KEY_BTAB || ch == '<';
                aba = ( aba + categorias.size() + ( volta ? categorias.size() - 1 : 1 ) ) % categorias.size();
                pos_modo = 0;
                rolar_lista = true;
            } else if( modo == "instalar" && ch == '/' ) {
                pedido = "buscar";
            }
            continue;
        }
        point_rel_ms d = point_rel_ms::zero;
        if( ch == KEY_UP || np == '8' ) {
            d = point_rel_ms::north;
        } else if( ch == KEY_DOWN || np == '2' ) {
            d = point_rel_ms::south;
        } else if( ch == KEY_LEFT || np == '4' ) {
            d = point_rel_ms::west;
        } else if( ch == KEY_RIGHT || np == '6' ) {
            d = point_rel_ms::east;
        } else if( np == '7' ) {
            d = point_rel_ms::north_west;
        } else if( np == '9' ) {
            d = point_rel_ms::north_east;
        } else if( np == '1' ) {
            d = point_rel_ms::south_west;
        } else if( np == '3' ) {
            d = point_rel_ms::south_east;
        }
        if( d != point_rel_ms::zero ) {
            move_cursor( here, d );
            aviso.clear();
            continue;
        }
        if( ch == KEY_ESCAPE || ch == 'q' ) {
            break;
        }
        for( const acao_veiculo &ac : acoes_veiculo() ) {
            if( ch == ac.tecla ) {
                finish = executar( ac.id );
                break;
            }
        }
    }
}
#else
void veh_interact::do_main_loop_novo( map &here )
{
    ( void )here;
}
#endif

void veh_interact::cache_tool_availability()
{
    map &here = get_map();

    Character &player_character = get_player_character();
    crafting_inv = &player_character.crafting_inventory();

    cache_tool_availability_update_lifting( player_character.pos_bub() );
    int mech_jack = 0;
    if( player_character.is_mounted() ) {
        mech_jack = player_character.mounted_creature->mech_str_addition() + 10;
    }
    int max_quality = std::max( { player_character.max_quality( qual_JACK ), mech_jack,
                                  map_selector( player_character.pos_bub(), PICKUP_RANGE ).max_quality( qual_JACK ),
                                  vehicle_selector( here, player_character.pos_bub(), 2, true, *veh ).max_quality( qual_JACK )
                                } );
    max_jack = lifting_quality_to_mass( max_quality );
}

void veh_interact::cache_tool_availability_update_lifting( const tripoint_bub_ms &world_cursor_pos )
{
    max_lift = get_player_character().best_nearby_lifting_assist( world_cursor_pos );
}

/**
 * Checks if the player is able to perform some command, and returns a nonzero
 * error code if they are unable to perform it. The return from this function
 * should be passed into the various do_whatever functions further down.
 * @param mode The command the player is trying to perform (i.e. 'r' for repair).
 * @return CAN_DO if the player has everything they need,
 *         INVALID_TARGET if the command can't target that square,
 *         LACK_TOOLS if the player lacks tools,
 *         NOT_FREE if something else obstructs the action,
 *         LACK_SKILL if the player's skill isn't high enough,
 *         LOW_MORALE if the player's morale is too low while trying to perform
 *             an action requiring a minimum morale,
 *         UNKNOWN_TASK if the requested operation is unrecognized.
 */
task_reason veh_interact::cant_do( const map &here,  char mode )
{
    bool enough_morale = true;
    bool valid_target = false;
    bool has_tools = false;
    bool part_free = true;
    bool has_skill = true;
    bool enough_light = true;
    const vehicle_part_range vpr = veh->get_all_parts();
    avatar &player_character = get_avatar();
    switch( mode ) {
        case 'i':
            // install mode
            enough_morale = player_character.has_morale_to_craft();
            valid_target = !can_mount.empty();
            //tool checks processed later
            enough_light = player_character.fine_detail_vision_mod() <= 4;
            has_tools = true;
            break;

        case 'r':
            // repair mode
            enough_morale = player_character.has_morale_to_craft();
            valid_target = !need_repair.empty() && cpart >= 0;
            // checked later
            has_tools = true;
            enough_light = player_character.fine_detail_vision_mod() <= 4;
            break;

        case 'm': {
            // mend mode
            enough_morale = player_character.has_morale_to_craft();
            const bool toggling = player_character.has_trait( trait_DEBUG_HS );
            valid_target = std::any_of( vpr.begin(), vpr.end(), [toggling]( const vpart_reference & pt ) {
                if( toggling ) {
                    return pt.part().is_available() && !pt.part().faults_potential().empty();
                } else {
                    return pt.part().is_available() && !pt.part().faults().empty();
                }
            } );
            enough_light = player_character.fine_detail_vision_mod() <= 4;
            // checked later
            has_tools = true;
        }
        break;

        case 'f':
            valid_target = std::any_of( vpr.begin(), vpr.end(), [&here]( const vpart_reference & pt ) {
                return can_refill( here, pt.part() );
            } );
            has_tools = true;
            break;

        case 'o':
            // remove mode
            enough_morale = player_character.has_morale_to_craft();
            valid_target = cpart >= 0;
            part_free = parts_here.size() > 1 ||
                        ( cpart >= 0 && veh->can_unmount( veh->part( cpart ) ).success() );
            //tool and skill checks processed later
            has_tools = true;
            has_skill = true;
            enough_light = player_character.fine_detail_vision_mod() <= 4;
            break;

        case 's':
            // siphon mode
            valid_target = false;
            for( const vpart_reference &vp : veh->get_any_parts( VPFLAG_FLUIDTANK ) ) {
                if( vp.part().base.has_item_with( []( const item & it ) {
                return it.made_of( phase_id::LIQUID );
                } ) ) {
                    valid_target = true;
                    break;
                }
            }
            has_tools = player_character.crafting_inventory( false ).has_quality( qual_HOSE );
            break;

        case 'd':
            // unload mode
            valid_target = false;
            has_tools = true;
            for( auto &e : veh->fuels_left( ) ) {
                if( e.first != fuel_type_battery && item::find_type( e.first )->phase == phase_id::SOLID ) {
                    valid_target = true;
                    break;
                }
            }
            break;

        case 'w':
            // assign crew
            if( g->allies().empty() ) {
                return task_reason::INVALID_TARGET;
            }
            return std::any_of( vpr.begin(), vpr.end(), []( const vpart_reference & e ) {
                return e.part().is_seat();
            } ) ? task_reason::CAN_DO : task_reason::INVALID_TARGET;

        case 'p':
        // change part shape
        // intentional fall-through
        case 'a':
            // relabel
            valid_target = cpart >= 0;
            has_tools = true;
            break;
        default:
            return task_reason::UNKNOWN_TASK;
    }

    if( std::abs( veh->velocity ) > 100 || player_character.controlling_vehicle ) {
        return task_reason::MOVING_VEHICLE;
    }
    if( !valid_target ) {
        return task_reason::INVALID_TARGET;
    }
    if( !enough_morale ) {
        return task_reason::LOW_MORALE;
    }
    if( !enough_light ) {
        return task_reason::LOW_LIGHT;
    }
    if( !has_tools ) {
        return task_reason::LACK_TOOLS;
    }
    if( !part_free ) {
        return task_reason::NOT_FREE;
    }
    // TODO: that is always false!
    if( !has_skill ) {
        return task_reason::LACK_SKILL;
    }
    return task_reason::CAN_DO;
}

bool veh_interact::can_self_jack( map &here )
{
    int lvl = jack_quality( here, *veh );

    for( const vpart_reference &vp : veh->get_avail_parts( "SELF_JACK" ) ) {
        if( vp.part().base.has_quality( qual_SELF_JACK, lvl ) ) {
            return true;
        }
    }
    return false;
}

bool veh_interact::update_part_requirements( map &here )
{
    if( sel_vpart_info == nullptr ) {
        return false;
    }

    if( std::any_of( parts_here.begin(), parts_here.end(), [&]( const int e ) {
    return veh->part( e ).has_flag( vp_flag::carried_flag );
    } ) ) {
        msg = _( "Unracking is required before installing any parts here." );
        return false;
    }

    if( const std::optional<std::string> conflict = veh->has_engine_conflict( *sel_vpart_info ) ) {
        //~ %1$s is fuel_type
        msg = string_format( _( "Only one %1$s powered engine can be installed." ), conflict.value() );
        return false;
    }
    if( veh->has_part( "NO_MODIFY_VEHICLE" ) && !sel_vpart_info->has_flag( "SIMPLE_PART" ) ) {
        msg = _( "This vehicle cannot be modified in this way.\n" );
        return false;
    } else if( sel_vpart_info->has_flag( "NO_INSTALL_PLAYER" ) ) {
        msg = _( "This part cannot be installed.\n" );
        return false;
    }

    if( sel_vpart_info->has_flag( "FUNNEL" ) ) {
        if( std::none_of( parts_here.begin(), parts_here.end(), [&]( const int e ) {
        return veh->part( e ).is_tank();
        } ) ) {
            msg = _( "Funnels need to be installed over a tank." );
            return false;
        }
    }

    if( sel_vpart_info->has_flag( "TURRET" ) ) {
        if( std::any_of( parts_here.begin(), parts_here.end(), [&]( const int e ) {
        return veh->part( e ).is_turret();
        } ) ) {
            msg = _( "Can't install turret on another turret." );
            return false;
        }
    }

    bool is_engine = sel_vpart_info->has_flag( "ENGINE" );
    //count current engines, some engines don't require higher skill
    int engines = 0;
    int dif_eng = 0;
    if( is_engine && sel_vpart_info->has_flag( "E_HIGHER_SKILL" ) ) {
        for( const vpart_reference &vp : veh->get_avail_parts( "ENGINE" ) ) {
            if( vp.has_feature( "E_HIGHER_SKILL" ) ) {
                engines++;
                dif_eng = dif_eng / 2 + 8;
            }
        }
    }

    int dif_steering = 0;
    if( sel_vpart_info->has_flag( "STEERABLE" ) ) {
        std::set<int> axles;
        for( const int p : veh->steering ) {
            const vehicle_part &vp = veh->part( p );
            if( !vp.info().has_flag( "TRACKED" ) ) {
                // tracked parts don't contribute to axle complexity
                axles.insert( vp.mount.x() );
            }
        }

        if( !axles.empty() && axles.count( -dd.x() ) == 0 ) {
            // Installing more than one steerable axle is hard
            // (but adding a wheel to an existing axle isn't)
            dif_steering = axles.size() + 5;
        }
    }

    const requirement_data reqs = sel_vpart_info->install_requirements();

    avatar &player_character = get_avatar();
    std::string nmsg;
    bool ok = format_reqs( nmsg, reqs, sel_vpart_info->install_skills,
                           sel_vpart_info->install_time( player_character ) );

    nmsg += _( "<color_white>Additional requirements:</color>\n" );

    bool allow_more_eng = engines < 2 || player_character.has_trait( trait_DEBUG_HS );

    if( dif_eng > 0 ) {
        if( !allow_more_eng || player_character.get_knowledge_level( skill_mechanics ) < dif_eng ) {
            ok = false;
        }
        if( allow_more_eng ) {
            //~ %1$s represents the internal color name which shouldn't be translated, %2$s is skill name, and %3$i is skill level
            nmsg += string_format( _( "> %1$s%2$s %3$i</color> for extra engines." ),
                                   status_color( player_character.get_knowledge_level( skill_mechanics ) >= dif_eng ),
                                   skill_mechanics.obj().name(), dif_eng ) + "\n";
        } else {
            nmsg += _( "> <color_red>You cannot install any more engines on this vehicle.</color>" ) +
                    std::string( "\n" );
        }
    }

    if( dif_steering > 0 ) {
        if( player_character.get_knowledge_level( skill_mechanics ) < dif_steering ) {
            ok = false;
        }
        //~ %1$s represents the internal color name which shouldn't be translated, %2$s is skill name, and %3$i is skill level
        nmsg += string_format( _( "> %1$s%2$s %3$i</color> for extra steering axles." ),
                               status_color( player_character.get_knowledge_level( skill_mechanics ) >= dif_steering ),
                               skill_mechanics.obj().name(), dif_steering ) + "\n";
    }

    std::pair<bool, std::string> res = calc_lift_requirements( here, *sel_vpart_info );
    if( !res.first ) {
        ok = res.first;
    }
    nmsg += res.second;

    const ret_val<void> can_mount = veh->can_mount( -dd, *sel_vpart_info );
    if( !can_mount.success() ) {
        ok = false;
        nmsg += _( "<color_white>Cannot install due to:</color>\n> " ) +
                colorize( can_mount.str(), c_red ) + "\n";
    }

    sel_vpart_info->format_description( nmsg, c_light_gray, getmaxx( w_msg ) - 4 );

    msg = colorize( nmsg, c_light_gray );
    return ok || player_character.has_trait( trait_DEBUG_HS );
}

/**
 * Moves list of fuels up or down.
 * @param delta -1 if moving up,
 *              1 if moving down
 */
void veh_interact::move_fuel_cursor( map &here, int delta )
{
    int max_fuel_indicators = static_cast<int>( veh->get_printable_fuel_types( here ).size() );
    int height = 5;
    fuel_index += delta;

    if( fuel_index < 0 ) {
        fuel_index = 0;
    } else if( fuel_index > max_fuel_indicators - height ) {
        fuel_index = std::max( max_fuel_indicators - height, 0 );
    }
}

static void sort_uilist_entries_by_line_drawing( std::vector<uilist_entry> &shape_ui_entries )
{
    // An ordering of the line drawing symbols that does not result in
    // connecting when placed adjacent to each other vertically.
    const static std::map<int, int> symbol_order = {
        { LINE_XOXO, 0 }, { LINE_OXOX, 1 },
        { LINE_XOOX, 2 }, { LINE_XXOO, 3 },
        { LINE_XXXX, 4 }, { LINE_OXXO, 5 },
        { LINE_OOXX, 6 }
    };

    std::sort( shape_ui_entries.begin(), shape_ui_entries.end(),
    []( const uilist_entry & a, const uilist_entry & b ) {
        auto a_iter = symbol_order.find( a.extratxt.sym );
        auto b_iter = symbol_order.find( b.extratxt.sym );
        if( a_iter != symbol_order.end() ) {
            if( b_iter != symbol_order.end() ) {
                return a_iter->second < b_iter->second;
            } else {
                return true;
            }
        } else if( b_iter != symbol_order.end() ) {
            return false;
        } else {
            return a.extratxt.sym < b.extratxt.sym;
        }
    } );
}

void veh_interact::do_install( map &here )
{
    task_reason reason = cant_do( here,  'i' );

    if( reason == task_reason::INVALID_TARGET ) {
        msg = _( "Cannot install any part here." );
        return;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Choose new part to install here:" );

    restore_on_out_of_scope prev_install_info( std::move(
                install_info ) );
    install_info = std::make_unique<install_info_t>();

    std::string filter; // The user specified filter
    std::vector<vpart_category> &tab_list = install_info->tab_list = {};
    std::vector <std::function<bool( const vpart_info * )>> tab_filters;

    for( const vpart_category &cat : vpart_category::all() ) {
        tab_list.push_back( cat );
        if( cat.get_id() == "_all" ) {
            tab_filters.emplace_back( []( const vpart_info * ) {
                return true;
            } );
        } else if( cat.get_id() == "_filter" ) {
            tab_filters.emplace_back( [&filter]( const vpart_info * p ) {
                return lcmatch( p->name(), filter );
            } );
        } else {
            tab_filters.emplace_back( [ cat = cat.get_id()]( const vpart_info * p ) {
                return p->has_category( cat );
            } );
        }
    }

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    int &pos = install_info->pos = 0;
    size_t &tab = install_info->tab = 0;
    avatar &player_character = get_avatar();

    std::vector<const vpart_info *> &tab_vparts = install_info->tab_vparts;

    while( true ) {
        tab = ( tab + tab_list.size() ) % tab_list.size(); // handle tabs rolling under/over
        tab_vparts.clear();
        std::copy_if( can_mount.begin(), can_mount.end(), std::back_inserter( tab_vparts ),
                      tab_filters[tab] );
        // tab_vparts can be empty or pos out of bounds
        sel_vpart_info = pos >= 0 && pos < static_cast<int>( tab_vparts.size() )
                         ? tab_vparts[pos] : nullptr;

        const bool can_install = update_part_requirements( here );
        ui_manager::redraw();

        const std::string action = main_context.handle_input();
        msg.reset();
        if( action == "FILTER" ) {
            string_input_popup()
            .title( _( "Search for part" ) )
            .width( 50 )
            .description( _( "Filter" ) )
            .max_length( 100 )
            .edit( filter );
            tab = tab_filters.size() - 1; // Move to the user filter tab.
            pos = 0;
        } else if( action == "REPAIR" ) {
            filter.clear();
            tab = 0;
            pos = 0;
        } else if( action == "INSTALL" || action == "CONFIRM" ) {
            if( !can_install || sel_vpart_info == nullptr ) {
                continue;
            }
            switch( reason ) {
                case task_reason::LOW_MORALE:
                    msg = _( "Your morale is too low to construct…" );
                    return;
                case task_reason::LOW_LIGHT:
                    msg = _( "It's too dark to see what you are doing…" );
                    return;
                case task_reason::MOVING_VEHICLE:
                    msg = _( "You can't install parts while driving." );
                    return;
                default:
                    break;
            }
            // Modifying a vehicle with rotors will make in not flightworthy
            // (until we've got a better model)
            // It can only be the player doing this - an npc won't work well with query_yn
            if( veh->would_install_prevent_flyable( *sel_vpart_info, player_character ) ) {
                if( query_yn(
                        _( "Installing this part will mean that this vehicle is no longer "
                           "flightworthy.  Continue?" ) ) ) {
                    veh->set_flyable( false );
                } else {
                    return;
                }
            }
            if( veh->is_foldable() && !sel_vpart_info->folded_volume &&
                !query_yn( _( "Installing this part will make the vehicle unfoldable. "
                              " Continue?" ) ) ) {
                return;
            }

            sel_cmd = 'i';
            break;
        } else if( action == "QUIT" ) {
            sel_vpart_info = nullptr;
            break;
        } else if( action == "PREV_TAB" ) {
            pos = 0;
            tab--;
        } else if( action == "NEXT_TAB" ) {
            pos = 0;
            tab++;
        } else if( action == "DESC_LIST_DOWN" ) {
            w_msg_scroll_offset++;
        } else if( action == "DESC_LIST_UP" ) {
            w_msg_scroll_offset--;
        } else {
            move_in_list( pos, action, tab_vparts.size(), 2 );
            pos = std::max( pos, 0 ); // move_in_list sets pos to -1 when moving up in empty list
        }
    }
}

bool veh_interact::move_in_list( int &pos, const std::string &action, const int size,
                                 const int header ) const
{
    int lines_per_page = page_size - header;
    if( action == "PREV_TAB" || action == "LEFT" || action == "PAGE_UP" ) {
        pos -= lines_per_page;
    } else if( action == "NEXT_TAB" || action == "RIGHT" || action == "PAGE_DOWN" ) {
        pos += lines_per_page;
    } else if( action == "UP" ) {
        pos--;
    } else if( action == "DOWN" ) {
        pos++;
    } else {
        // Anything else -> no movement
        return false;
    }
    if( pos < 0 ) {
        pos = size - 1;
    } else if( pos >= size ) {
        pos = 0;
    }
    return true;
}

void veh_interact::do_repair( map &here )
{
    task_reason reason = cant_do( here,  'r' );

    if( reason == task_reason::INVALID_TARGET ) {
        vehicle_part *most_repairable = get_most_repairable_part();
        if( most_repairable && most_repairable->is_repairable() ) {
            move_cursor( here, ( most_repairable->mount.raw() + dd ).rotate( 3 ) );
            return;
        }
    }

    auto can_repair = [this, &reason]() {
        switch( reason ) {
            case task_reason::LOW_MORALE:
                msg = _( "Your morale is too low to repair…" );
                return false;
            case task_reason::LOW_LIGHT:
                msg = _( "It's too dark to see what you are doing…" );
                return false;
            case task_reason::MOVING_VEHICLE:
                msg = _( "You can't repair stuff while driving." );
                return false;
            case task_reason::INVALID_TARGET:
                msg = _( "There are no damaged parts on this vehicle." );
                return false;
            default:
                break;
        }
        return true;
    };

    if( !can_repair() ) {
        return;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Choose a part here to repair:" );

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    int pos = 0;

    restore_on_out_of_scope prev_hilight_part( highlight_part );

    avatar &player_character = get_avatar();
    while( true ) {
        vehicle_part &pt = veh->part( parts_here[need_repair[pos]] );
        const vpart_info &vp = pt.info();

        std::string nmsg;

        // this will always be set, but the gcc thinks that sometimes it won't be
        bool ok = true;
        if( pt.is_broken() ) {
            ok = format_reqs( nmsg, vp.install_requirements(), vp.install_skills,
                              vp.install_time( player_character ) );

            if( pt.info().has_flag( "NEEDS_JACKING" ) ) {

                nmsg += _( "<color_white>Additional requirements:</color>\n" );
                std::pair<bool, std::string> res = calc_lift_requirements( here, pt.info() );
                if( !res.first ) {
                    ok = false;
                }
                nmsg += res.second;
            }
            if( pt.has_flag( vp_flag::carried_flag ) ) {
                nmsg += colorize( _( "\nUnracking is required before replacing this part.\n" ),
                                  c_red );
                ok = false;
            }

        } else {
            if( !pt.is_repairable() ) {
                nmsg += colorize( _( "This part cannot be repaired.\n" ), c_light_red );
                ok = false;
            } else if( veh->has_part( "NO_MODIFY_VEHICLE" ) && !vp.has_flag( "SIMPLE_PART" ) ) {
                nmsg += colorize( _( "This vehicle cannot be repaired.\n" ), c_light_red );
                ok = false;
            } else {
                const int levels = pt.base.repairable_levels();
                ok = format_reqs( nmsg, vp.repair_requirements() * levels, vp.repair_skills,
                                  vp.repair_time( player_character ) * levels );
            }
        }

        bool would_prevent_flying = veh->would_repair_prevent_flyable( pt, player_character );
        if( would_prevent_flying &&
            !player_character.has_proficiency( proficiency_prof_aircraft_mechanic ) ) {
            nmsg += string_format(
                        _( "\n<color_yellow>You require the \"%s\" proficiency to repair this part safely!</color>\n\n" ),
                        proficiency_prof_aircraft_mechanic->name() );
        }

        const nc_color desc_color = pt.is_broken() ? c_dark_gray : c_light_gray;
        vp.format_description( nmsg, desc_color, getmaxx( w_msg ) - 4 );

        msg = colorize( nmsg, c_light_gray );

        highlight_part = need_repair[pos];

        ui_manager::redraw();

        const std::string action = main_context.handle_input();
        msg.reset();
        if( ( action == "REPAIR" || action == "CONFIRM" ) && ok ) {
            // Modifying a vehicle with rotors will make in not flightworthy (until we've got a better model)
            if( would_prevent_flying ) {
                // It can only be the player doing this - an npc won't work well with query_yn
                if( query_yn(
                        _( "Repairing this part will mean that this vehicle is no longer flightworthy.  Continue?" ) ) ) {
                    veh->set_flyable( false );
                } else {
                    nmsg += colorize( _( "You chose not to install this part to keep the vehicle flyable.\n" ),
                                      c_light_red );
                    ok = false;
                }
            }
            if( ok ) {
                reason = cant_do( here,  'r' );
                if( !can_repair() ) {
                    return;
                }
                sel_vehicle_part = &pt;
                sel_vpart_info = &vp;
                for( const Character *helper : player_character.get_crafting_helpers() ) {
                    add_msg( m_info, _( "%s helps with this task…" ), helper->get_name() );
                }
                sel_cmd = 'r';
                break;
            }
        } else if( action == "QUIT" ) {
            break;
        } else {
            move_in_list( pos, action, need_repair.size() );
        }
    }
}

void veh_interact::do_mend( map &here )
{
    switch( cant_do( here,  'm' ) ) {
        case task_reason::LOW_MORALE:
            msg = _( "Your morale is too low to mend…" );
            return;
        case task_reason::LOW_LIGHT:
            msg = _( "It's too dark to see what you are doing…" );
            return;
        case task_reason::INVALID_TARGET:
            msg = _( "No faulty parts require mending." );
            return;
        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't mend stuff while driving." );
            return;
        default:
            break;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Choose a part here to mend:" );

    avatar &player_character = get_avatar();
    const bool toggling = player_character.has_trait( trait_DEBUG_HS );
    auto sel = [toggling]( const map &, const vehicle_part & pt ) {
        if( toggling ) {
            return !pt.faults_potential().empty();
        } else {
            return !pt.faults().empty();
        }
    };

    auto act = [&]( const map &, const vehicle_part & pt ) {
        player_character.mend_item( veh->part_base( veh->index_of_part( &pt ) ) );
        sel_cmd = 'q';
    };

    overview( here, sel, act );
}

void veh_interact::do_refill( map &here )
{
    switch( cant_do( here, 'f' ) ) {
        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't refill a moving vehicle." );
            return;

        case task_reason::INVALID_TARGET:
            msg = _( "No parts can currently be refilled." );
            return;

        default:
            break;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Select part to refill:" );

    auto act = [&]( const map &, const vehicle_part & pt ) {
        auto validate = [&]( const item & obj ) {
            if( pt.is_tank() ) {
                if( obj.is_watertight_container() && obj.num_item_stacks() == 1 ) {
                    // we are assuming only one pocket here, and it's a liquid so only one item
                    return pt.can_reload( obj.only_item() );
                }
            } else if( pt.is_fuel_store() ) {
                bool can_reload = pt.can_reload( obj );
                //check base item for fuel_stores that can take multiple types of ammunition (like the fuel_bunker)
                if( pt.get_base().can_reload_with( obj, true ) ) {
                    return true;
                }
                return can_reload;
            }
            return false;
        };

        refill_target = g->inv_map_splice( validate, string_format( _( "Refill %s" ), pt.name() ), 1 );
        if( refill_target ) {
            sel_vehicle_part = &pt;
            sel_vpart_info = &pt.info();
            sel_cmd = 'f';
        }
    };

    overview( here, can_refill, act );
}

void veh_interact::calc_overview( map &here )
{
    const hotkey_queue &hotkeys = hotkey_queue::alphabets();

    const auto next_hotkey = [&]( input_event & evt ) {
        input_event prev = evt;
        evt = main_context.next_unassigned_hotkey( hotkeys, evt );
        return prev;
    };
    auto is_selectable = [&]( const vehicle_part & pt ) {
        return overview_action && overview_enable && overview_enable( here,  pt );
    };

    overview_opts.clear();
    overview_headers.clear();

    units::power epower = veh->net_battery_charge_rate( here, /* include_reactors = */ true );
    overview_headers["1_ENGINE"] = [this, &here]( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray,
                        string_format( _( "Engines: %sSafe %4d kW</color> %sMax %4d kW</color>" ),
                                       health_color( true ), units::to_kilowatt( veh->total_power( here, true, true ) ),
                                       health_color( false ), units::to_kilowatt( veh->total_power( here ) ) ) );
        right_print( w, y, 1, c_light_gray, _( "Fuel     Use" ) );
    };
    overview_headers["2_TANK"] = []( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, _( "Tanks" ) );
        right_print( w, y, 1, c_light_gray, _( "Contents     Qty" ) );
    };
    overview_headers["3_BATTERY"] = [epower]( const catacurses::window & w, int y ) {
        std::string batt;
        if( epower < 10_kW || epower > 10_kW ) {
            batt = string_format( _( "Batteries: %s%+4d W</color>" ),
                                  health_color( epower >= 0_W ), units::to_watt( epower ) );
        } else {
            batt = string_format( _( "Batteries: %s%+4.1f kW</color>" ),
                                  health_color( epower >= 0_W ), units::to_watt( epower ) / 1000.0 );
        }
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, batt );
        right_print( w, y, 1, c_light_gray, _( "Capacity  Status" ) );
    };
    overview_headers["4_REACTOR"] = [this]( const catacurses::window & w, int y ) {
        units::power reactor_epower = veh->max_reactor_epower();
        std::string reactor;
        if( reactor_epower == 0_W ) {
            reactor = _( "Reactors" );
        } else if( reactor_epower < 10_kW ) {
            reactor = string_format( _( "Reactors: Up to %s%+4d W</color>" ),
                                     health_color( reactor_epower > 0_W ), units::to_watt( reactor_epower ) );
        } else {
            reactor = string_format( _( "Reactors: Up to %s%+4.1f kW</color>" ),
                                     health_color( reactor_epower > 0_W ), units::to_watt( reactor_epower ) / 1000.0 );
        }
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, reactor );
        right_print( w, y, 1, c_light_gray, _( "Contents     Qty" ) );
    };
    overview_headers["5_TURRET"] = []( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, _( "Turrets" ) );
        right_print( w, y, 1, c_light_gray, _( "Ammo     Qty" ) );
    };
    overview_headers["6_SEAT"] = []( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, _( "Seats" ) );
        right_print( w, y, 1, c_light_gray, _( "Who" ) );
    };

    input_event hotkey = main_context.first_unassigned_hotkey( hotkeys );
    bool selectable;

    for( const vpart_reference &vpr : veh->get_all_parts() ) {
        if( !vpr.part().is_available() ) {
            continue;
        }

        if( vpr.part().is_engine() ) {
            // if tank contains something then display the contents in milliliters
            auto details = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                right_print(
                    w, y, 1, item::find_type( pt.ammo_current() )->color,
                    string_format(
                        "%s     <color_light_gray>%s</color>",
                        !pt.fuel_current().is_null() ? item::nname( pt.fuel_current() ) : "",
                        //~ translation should not exceed 3 console cells
                        right_justify( pt.enabled ? _( "Yes" ) : _( "No" ), 3 ) ) );
            };

            // display engine faults (if any)
            auto msg_cb = [&]( const vehicle_part & pt ) {
                msg = std::string();
                for( const auto &e : pt.faults() ) {
                    msg = msg.value() + string_format( "%s\n  %s\n\n", colorize( e->name(), c_red ),
                                                       colorize( e->description(), c_light_gray ) );
                }
            };
            selectable = is_selectable( vpr.part() );
            overview_opts.emplace_back( "1_ENGINE", &vpr.part(), selectable,
                                        selectable ? next_hotkey( hotkey ) : input_event(),
                                        details,
                                        msg_cb );
        }

        if( vpr.part().is_tank() || ( vpr.part().is_fuel_store() &&
                                      !( vpr.part().is_turret() || vpr.part().is_battery() || vpr.part().is_reactor() ) ) ) {
            auto tank_details = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                if( !pt.ammo_current().is_null() ) {
                    std::string specials;
                    // vehicle parts can only have one pocket, and we are showing a liquid,
                    // which can only be one.
                    const item &it = pt.base.legacy_front();
                    // a space isn't actually needed in front of the tags here,
                    // but item::display_name tags use a space so this prevents
                    // needing *second* translation for the same thing with a
                    // space in front of it
                    if( it.has_own_flag( flag_FROZEN ) ) {
                        specials += _( " (frozen)" );
                    } else if( it.rotten() ) {
                        specials += _( " (rotten)" );
                    }
                    const itype *pt_ammo_cur = item::find_type( pt.ammo_current() );
                    int offset = 1;
                    std::string fmtstring = "%s %s  %5.1fL";
                    if( pt.is_leaking() ) {
                        fmtstring = str_cat( "%s %s ", leak_marker, "%5.1fL", leak_marker );
                        offset = 0;
                    }
                    right_print( w, y, offset, pt_ammo_cur->color,
                                 string_format( fmtstring, specials, pt_ammo_cur->nname( 1 ),
                                                round_up( units::to_liter( it.volume() ), 1 ) ) );
                } else {
                    if( pt.is_leaking() ) {
                        std::string outputstr = str_cat( leak_marker, "      ", leak_marker );
                        right_print( w, y, 0, c_light_gray, outputstr );
                    }
                }
            };
            auto no_tank_details = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                if( !pt.ammo_current().is_null() ) {
                    const itype *pt_ammo_cur = item::find_type( pt.ammo_current() );
                    double vol_L = to_liter( pt.ammo_remaining( ) * 250_ml /
                                             pt_ammo_cur->stack_size );
                    int offset = 1;
                    std::string fmtstring = "%s  %5.1fL";
                    if( pt.is_leaking() ) {
                        fmtstring = str_cat( "%s  ", leak_marker, "%5.1fL", leak_marker );
                        offset = 0;
                    }
                    right_print( w, y, offset, pt_ammo_cur->color,
                                 string_format( fmtstring, item::nname( pt.ammo_current() ),
                                                round_up( vol_L, 1 ) ) );
                }
            };

            selectable = is_selectable( vpr.part() );
            if( vpr.part().is_tank() ) {
                overview_opts.emplace_back( "2_TANK", &vpr.part(), selectable, selectable ? next_hotkey(
                                                hotkey ) : input_event(),
                                            tank_details );
            } else if( vpr.part().is_fuel_store() && !( vpr.part().is_turret() ||
                       vpr.part().is_battery() || vpr.part().is_reactor() ) ) {
                overview_opts.emplace_back( "2_TANK", &vpr.part(), selectable, selectable ? next_hotkey(
                                                hotkey ) : input_event(),
                                            no_tank_details );
            }
        }

        if( vpr.part().is_battery() ) {
            // always display total battery capacity and percentage charge
            auto details = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                int pct = ( static_cast<double>( pt.ammo_remaining( ) ) / pt.ammo_capacity(
                                ammo_battery ) ) * 100;
                int offset = 1;
                std::string fmtstring = "%i    %3i%%";
                if( pt.is_leaking() ) {
                    fmtstring = str_cat( "%i   ", leak_marker, "%3i%%", leak_marker );
                    offset = 0;
                }
                right_print( w, y, offset, item::find_type( pt.ammo_current() )->color,
                             string_format( fmtstring, pt.ammo_capacity( ammo_battery ), pct ) );
            };
            selectable = is_selectable( vpr.part() );
            overview_opts.emplace_back( "3_BATTERY", &vpr.part(), selectable,
                                        selectable ? next_hotkey( hotkey ) : input_event(), details );
        }

        if( vpr.part().is_reactor() || vpr.part().is_turret() ) {
            auto details_ammo = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                if( pt.ammo_remaining( ) ) {
                    int offset = 1;
                    std::string fmtstring = "%s   %5i";
                    if( pt.is_leaking() ) {
                        fmtstring = str_cat( "%s  ", leak_marker, "%5i", leak_marker );
                        offset = 0;
                    }
                    right_print( w, y, offset, item::find_type( pt.ammo_current() )->color,
                                 string_format( fmtstring, item::nname( pt.ammo_current() ), pt.ammo_remaining( ) ) );
                }
            };
            selectable = is_selectable( vpr.part() );
            if( vpr.part().is_reactor() ) {
                overview_opts.emplace_back( "4_REACTOR", &vpr.part(), selectable,
                                            selectable ? next_hotkey( hotkey ) : input_event(),
                                            details_ammo );
            }
            if( vpr.part().is_turret() ) {
                overview_opts.emplace_back( "5_TURRET", &vpr.part(), selectable,
                                            selectable ? next_hotkey( hotkey ) : input_event(),
                                            details_ammo );
            }
        }

        if( vpr.part().is_seat() ) {
            auto details = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                const npc *who = pt.crew();
                if( who ) {
                    right_print( w, y, 1, pt.passenger_id == who->getID() ? c_green : c_light_gray, who->get_name() );
                }
            };
            selectable = is_selectable( vpr.part() );
            overview_opts.emplace_back( "6_SEAT", &vpr.part(), selectable, selectable ? next_hotkey(
                                            hotkey ) : input_event(), details );
        }
    }

    auto compare = []( veh_interact::part_option & s1,
    veh_interact::part_option & s2 ) {
        // NOLINTNEXTLINE cata-use-localized-sorting
        return  s1.key <  s2.key;
    };
    std::sort( overview_opts.begin(), overview_opts.end(), compare );

}

void veh_interact::display_overview( const map &here )
{
    werase( w_list );
    std::string last;
    int y = 0;
    if( overview_offset ) {
        trim_and_print( w_list, point( 1, y ), getmaxx( w_list ) - 1,
                        c_yellow, _( "'{' to scroll up" ) );
        y++;
    }
    for( int idx = overview_offset; idx != static_cast<int>( overview_opts.size() ); ++idx ) {
        const vehicle_part &pt = *overview_opts[idx].part;

        // if this is a new section print a header row
        if( last != overview_opts[idx].key ) {
            y += last.empty() ? 0 : 1;
            overview_headers[overview_opts[idx].key]( w_list, y );
            y += 2;
            last = overview_opts[idx].key;
        }

        bool highlighted = false;
        // No action means no selecting, just highlight relevant ones
        if( overview_pos < 0 && overview_enable && !overview_action ) {
            highlighted = overview_enable( here, pt );
        } else if( overview_pos == idx ) {
            highlighted = true;
        }

        // print part name
        nc_color col = overview_opts[idx].selectable ? c_white : c_dark_gray;
        trim_and_print( w_list, point( 1, y ), getmaxx( w_list ) - 1,
                        highlighted ? hilite( col ) : col,
                        "<color_dark_gray>%s </color>%s",
                        right_justify( overview_opts[idx].hotkey.short_description(), 2 ), pt.name() );

        // print extra columns (if any)
        overview_opts[idx].details( pt, w_list, y );
        y++;
        if( y < ( getmaxy( w_list ) - 1 ) ) {
            overview_limit = overview_offset;
        } else {
            overview_limit = idx;
            trim_and_print( w_list, point( 1, y ), getmaxx( w_list ) - 1,
                            c_yellow, _( "'}' to scroll down" ) );
            break;
        }
    }

    wnoutrefresh( w_list );
}

void veh_interact::overview( map &here,
                             const overview_enable_t &enable,
                             const overview_action_t &action )
{
    restore_on_out_of_scope prev_overview_enable( overview_enable );
    restore_on_out_of_scope prev_overview_action( overview_action );
    overview_enable = enable;
    overview_action = action;

    restore_on_out_of_scope prev_overview_pos( overview_pos );

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    while( true ) {
        calc_overview( here );

        if( overview_pos < 0 || static_cast<size_t>( overview_pos ) >= overview_opts.size() ) {
            overview_pos = -1;
            do {
                if( ++overview_pos >= static_cast<int>( overview_opts.size() ) ) {
                    overview_pos = -1;
                    break; // nothing could be selected
                }
            } while( !overview_opts[overview_pos].selectable );
        }

        const bool has_any_selectable_part = std::any_of( overview_opts.begin(), overview_opts.end(),
        []( const part_option & e ) {
            return e.selectable;
        } );
        if( !has_any_selectable_part ) {
            return; // nothing is selectable
        }

        if( overview_pos >= 0 && static_cast<size_t>( overview_pos ) < overview_opts.size() ) {
            move_cursor( here, ( overview_opts[overview_pos].part->mount.raw() + dd ).rotate( 3 ) );
        }

        if( overview_pos >= 0 && static_cast<size_t>( overview_pos ) < overview_opts.size() &&
            overview_opts[overview_pos].message ) {
            overview_opts[overview_pos].message( *overview_opts[overview_pos].part );
        } else {
            msg.reset();
        }

        ui_manager::redraw();

        const std::string input = main_context.handle_input();
        msg.reset();
        if( input == "CONFIRM" && overview_opts[overview_pos].selectable && overview_action ) {
            overview_action( here, *overview_opts[overview_pos].part );
            break;

        } else if( input == "QUIT" ) {
            break;

        } else if( input == "UP" ) {
            do {
                move_overview_line( -1 );
                if( --overview_pos < 0 ) {
                    overview_pos = overview_opts.size() - 1;
                }
            } while( !overview_opts[overview_pos].selectable );
        } else if( input == "DOWN" ) {
            do {
                move_overview_line( 1 );
                if( ++overview_pos >= static_cast<int>( overview_opts.size() ) ) {
                    overview_pos = 0;
                }
            } while( !overview_opts[overview_pos].selectable );
        } else if( input == "ANY_INPUT" ) {
            // did we try and activate a hotkey option?
            const input_event hotkey = main_context.get_raw_input();
            if( hotkey != input_event() && overview_action ) {
                auto iter = std::find_if( overview_opts.begin(),
                overview_opts.end(), [&hotkey]( const part_option & e ) {
                    return e.hotkey == hotkey;
                } );
                if( iter != overview_opts.end() ) {
                    overview_action( here,  *iter->part );
                    break;
                }
            }
        }
    }
}

void veh_interact::move_overview_line( int amount )
{
    overview_offset += amount;
    overview_offset = std::max( 0, overview_offset );
    overview_offset = std::min( overview_limit, overview_offset );
}

vehicle_part *veh_interact::get_most_damaged_part() const
{
    auto part_damage_comparison = []( const vpart_reference & a, const vpart_reference & b ) {
        return !b.part().removed && b.part().base.damage() > a.part().base.damage();
    };
    const vehicle_part_range vpr = veh->get_all_parts();
    auto high_damage_iterator = std::max_element( vpr.begin(),
                                vpr.end(),
                                part_damage_comparison );
    if( high_damage_iterator == vpr.end() ||
        high_damage_iterator->part().removed ) {
        return nullptr;
    }

    return &( *high_damage_iterator ).part();
}

vehicle_part *veh_interact::get_most_repairable_part() const
{
    return veh_utils::most_repairable_part( *veh, get_player_character() );
}

bool veh_interact::can_remove_part( map &here, int idx, const Character &you )
{
    sel_vehicle_part = &veh->part( idx );
    sel_vpart_info = &sel_vehicle_part->info();
    std::string nmsg;
    bool smash_remove = sel_vpart_info->has_flag( "SMASH_REMOVE" );

    if( veh->has_part( "NO_MODIFY_VEHICLE" ) && !sel_vpart_info->has_flag( "SIMPLE_PART" ) &&
        !smash_remove ) {
        msg = _( "This vehicle cannot be modified in this way.\n" );
        return false;
    } else if( sel_vpart_info->has_flag( "NO_UNINSTALL" ) ) {
        msg = _( "This part cannot be uninstalled.\n" );
        return false;
    }

    if( sel_vehicle_part->is_broken() ) {
        nmsg += string_format(
                    _( "<color_white>Removing the broken %1$s may yield some fragments.</color>\n" ),
                    sel_vehicle_part->name() );
    } else if( smash_remove ) {
        std::set<std::string> removed_names;
        for( const item &it : sel_vehicle_part->pieces_for_broken_part() ) {
            removed_names.insert( it.tname() );
        }
        nmsg += string_format( _( "<color_white>Removing the %1$s may yield:</color>\n> %2$s\n" ),
                               sel_vehicle_part->name(), enumerate_as_string( removed_names ) );
    } else {
        item result_of_removal = veh->part_to_item( here, *sel_vehicle_part );
        nmsg += string_format(
                    _( "<color_white>Removing the %1$s will yield:</color>\n> %2$s\n" ),
                    sel_vehicle_part->name(), result_of_removal.display_name() );
        for( const item &it : sel_vehicle_part->get_salvageable() ) {
            nmsg += "> " + it.display_name() + "\n";
        }
    }

    const requirement_data reqs = sel_vpart_info->removal_requirements();
    bool ok = format_reqs( nmsg, reqs, sel_vpart_info->removal_skills,
                           sel_vpart_info->removal_time( you ) );

    nmsg += _( "<color_white>Additional requirements:</color>\n" );

    std::pair<bool, std::string> res = calc_lift_requirements( here, *sel_vpart_info );
    if( !res.first ) {
        ok = res.first;
    }
    nmsg += res.second;

    const ret_val<void> unmount = veh->can_unmount( *sel_vehicle_part );
    if( !unmount.success() ) {
        //~ %1$s represents the internal color name which shouldn't be translated, %2$s is pre-translated reason
        nmsg += string_format( _( "> %1$s%2$s</color>" ), status_color( false ), unmount.str() ) + "\n";
        ok = false;
    }
    const nc_color desc_color = sel_vehicle_part->is_broken() ? c_dark_gray : c_light_gray;
    sel_vehicle_part->info().format_description( nmsg, desc_color, getmaxx( w_msg ) - 4 );

    msg = colorize( nmsg, c_light_gray );
    return ok || get_avatar().has_trait( trait_DEBUG_HS );
}

void veh_interact::do_remove( map &here )
{
    task_reason reason = cant_do( here,  'o' );

    if( reason == task_reason::INVALID_TARGET ) {
        msg = _( "No parts here." );
        return;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Choose a part here to remove:" );

    restore_on_out_of_scope prev_remove_info( std::move(
                remove_info ) );
    remove_info = std::make_unique<remove_info_t>();

    avatar &player_character = get_avatar();
    int pos = 0;
    for( size_t i = 0; i < parts_here.size(); i++ ) {
        if( can_remove_part( here, parts_here[ i ], player_character ) ) {
            pos = i;
            break;
        }
    }
    msg.reset();

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    restore_on_out_of_scope prev_overview_enable( overview_enable );

    restore_on_out_of_scope prev_hilight_part( highlight_part );

    while( true ) {
        int part = parts_here[ pos ];

        bool can_remove = can_remove_part( here, part, player_character );

        overview_enable = [this, part]( const map &,  const vehicle_part & pt ) {
            return &pt == &veh->part( part );
        };

        highlight_part = pos;

        calc_overview( here );
        ui_manager::redraw();

        //read input
        const std::string action = main_context.handle_input();
        msg.reset();
        if( can_remove && ( action == "REMOVE" || action == "CONFIRM" ) ) {
            switch( reason ) {
                case task_reason::LOW_MORALE:
                    msg = _( "Your morale is too low to construct…" );
                    return;
                case task_reason::LOW_LIGHT:
                    msg = _( "It's too dark to see what you are doing…" );
                    return;
                case task_reason::NOT_FREE:
                    msg = _( "You cannot remove that part while something is attached to it." );
                    return;
                case task_reason::MOVING_VEHICLE:
                    msg = _( "Better not remove something while driving." );
                    return;
                default:
                    break;
            }

            // Modifying a vehicle with rotors will make in not flightworthy (until we've got a better model)
            // It can only be the player doing this - an npc won't work well with query_yn
            if( veh->would_removal_prevent_flyable( veh->part( part ), player_character ) ) {
                if( query_yn(
                        _( "Removing this part will mean that this vehicle is no longer flightworthy.  Continue?" ) ) ) {
                    veh->set_flyable( false );
                } else {
                    return;
                }
            }
            for( const Character *helper : player_character.get_crafting_helpers() ) {
                add_msg( m_info, _( "%s helps with this task…" ), helper->get_name() );
            }
            sel_cmd = 'o';
            break;
        } else if( action == "QUIT" ) {
            break;
        } else {
            move_in_list( pos, action, parts_here.size() );
        }
    }
    veh->recalculate_enchantment_cache();
}

void veh_interact::do_siphon( map &here )
{
    switch( cant_do( here,  's' ) ) {
        case task_reason::INVALID_TARGET:
            msg = _( "The vehicle has no liquid fuel left to siphon." );
            return;

        case task_reason::LACK_TOOLS:
            msg = _( "You need a <color_red>hose</color> to siphon liquid fuel." );
            return;

        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't siphon from a moving vehicle." );
            return;

        default:
            break;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Select part to siphon:" );

    auto sel = [&]( const map &,  const vehicle_part & pt ) {
        return pt.is_tank() && !pt.base.empty() &&
               pt.base.only_item().made_of( phase_id::LIQUID );
    };

    auto act = [&]( map & here, const vehicle_part & pt ) {
        on_out_of_scope restore_ui( [&]() {
            hide_ui( here, false );
        } );
        hide_ui( here, true );
        const item &base = pt.get_base();
        const int idx = veh->index_of_part( &pt );
        item liquid( base.legacy_front() );
        const int liq_charges = liquid.charges;
        liquid_dest_opt liquid_target;
        if( liquid_handler::handle_liquid( liquid, liquid_target, nullptr, 1, nullptr, veh, idx ) ) {
            veh->drain( here, idx, liq_charges - liquid.charges );
        }
    };

    overview( here, sel, act );
}

bool veh_interact::do_unload( map &here )
{
    switch( cant_do( here, 'd' ) ) {
        case task_reason::INVALID_TARGET:
            msg = _( "The vehicle has no solid fuel left to remove." );
            return false;

        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't unload from a moving vehicle." );
            return false;

        default:
            break;
    }

    act_vehicle_unload_fuel( here, veh );
    return true;
}

static void do_change_shape_menu( vehicle_part &vp )
{
    const vpart_info &vpi = vp.info();
    uilist smenu;
    smenu.text = _( "Choose cosmetic variant:" );
    int ret_code = 0;
    int default_selection = 0;
    std::vector<std::string> variants;
    for( const auto& [variant_id, vv] : vpi.variants ) {
        if( variant_id == vp.variant ) {
            default_selection = ret_code;
        }
        uilist_entry entry( vv.get_label() );
        entry.txt = entry.txt.empty() ? _( "Default" ) : entry.txt;
        entry.retval = ret_code++;
        entry.extratxt.left = 1;
        entry.extratxt.sym = vv.get_symbol_curses( 0_degrees, false );
        entry.extratxt.color = vpi.color;
        variants.emplace_back( variant_id );
        smenu.entries.emplace_back( entry );
    }
    sort_uilist_entries_by_line_drawing( smenu.entries );

    // get default selection after sorting
    for( std::size_t i = 0; i < smenu.entries.size(); ++i ) {
        if( smenu.entries[i].retval == default_selection ) {
            default_selection = i;
            break;
        }
    }

    smenu.selected = default_selection;
    smenu.query();
    if( smenu.ret >= 0 ) {
        vp.variant = variants[smenu.ret];
    }
}

void veh_interact::do_assign_crew( map &here )
{
    if( cant_do( here,  'w' ) != task_reason::CAN_DO ) {
        msg = _( "Need at least one seat and an ally to assign crew members." );
        return;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Assign crew positions:" );

    auto sel = []( const map &, const vehicle_part & pt ) {
        return pt.is_seat();
    };

    auto act = [&]( map &, vehicle_part & pt ) {
        uilist menu;
        menu.text = _( "Select crew member" );

        if( pt.crew() ) {
            menu.addentry( 0, true, 'c', _( "Clear assignment" ) );
        }

        for( const npc *e : g->allies() ) {
            menu.addentry( e->getID().get_value(), true, -1, e->get_name() );
        }

        menu.query();
        if( menu.ret == 0 ) {
            pt.unset_crew();
        } else if( menu.ret > 0 ) {
            const npc &who = *g->critter_by_id<npc>( character_id( menu.ret ) );
            veh->assign_seat( pt, who );
        }
    };

    overview( here, sel, act );
}

void veh_interact::do_rename()
{
    std::string name = string_input_popup()
                       .title( _( "Enter new vehicle name:" ) )
                       .width( 20 )
                       .query_string();
    if( !name.empty() ) {
        veh->name = name;
        if( veh->tracking_on ) {
            overmap_buffer.remove_vehicle( veh );
            // Add the vehicle again, this time with the new name
            overmap_buffer.add_vehicle( veh );
        }
    }
}

void veh_interact::do_relabel( const map &here )
{
    if( cant_do( here,  'a' ) == task_reason::INVALID_TARGET ) {
        msg = _( "There are no parts here to label." );
        return;
    }

    const vpart_position vp( *veh, cpart );
    string_input_popup pop;
    std::string text = pop
                       .title( _( "New label:" ) )
                       .width( 20 )
                       .text( vp.get_label().value_or( "" ) )
                       .query_string();
    if( pop.confirmed() ) {
        vp.set_label( text );
    }
}

std::pair<bool, std::string> veh_interact::calc_lift_requirements( map &here, const vpart_info
        &sel_vpart_info )
{
    int lvl = 0;
    int str = 0;
    quality_id qual;
    bool use_aid = false;
    bool use_str = false;
    bool ok = true;
    std::string nmsg;
    avatar &player_character = get_avatar();

    if( sel_vpart_info.has_flag( "NEEDS_JACKING" ) ) {
        if( terrain_here.has_flag( ter_furn_flag::TFLAG_LIQUID ) ) {
            const auto wrap_badter = foldstring(
                                         _( "<color_red>Unsuitable terrain</color> for working on part that requires jacking." ),
                                         getmaxx( w_msg ) - 4 );
            nmsg += "> " + wrap_badter[0] + "\n";
            for( size_t i = 1; i < wrap_badter.size(); i++ ) {
                nmsg += "  " + wrap_badter[i] + "\n";
            }
            return std::pair<bool, std::string> ( false, nmsg );
        }
        qual = qual_JACK;
        lvl = jack_quality( here, *veh );
        str = veh->lift_strength( here );
        use_aid = ( max_jack >= lifting_quality_to_mass( lvl ) ) || can_self_jack( here );
        use_str = player_character.can_lift( *veh, here );
    } else {
        item base( sel_vpart_info.base_item );
        qual = qual_LIFT;
        lvl = std::ceil( units::quantity<double, units::mass::unit_type>( base.weight() ) /
                         lifting_quality_to_mass( 1 ) );
        str = base.lift_strength();
        use_aid = max_lift >= base.weight();
        use_str = player_character.can_lift( base );
    }

    if( !( use_aid || use_str ) ) {
        ok = false;
    }

    std::string str_suffix;
    int lift_strength = player_character.get_lift_str();
    int total_lift_strength = lift_strength + player_character.get_lift_assist();
    int total_base_strength = player_character.get_arm_str() + player_character.get_lift_assist();

    if( player_character.has_trait( trait_STRONGBACK ) && total_lift_strength >= str &&
        total_base_strength < str ) {
        str_suffix = string_format( _( "(Strong Back helped, giving +%d strength)" ),
                                    lift_strength - player_character.get_str() );
    } else if( player_character.has_trait( trait_BADBACK ) && total_base_strength >= str &&
               total_lift_strength < str ) {
        str_suffix = string_format( _( "(Bad Back reduced usable strength by %d)" ),
                                    lift_strength - player_character.get_str() );
    }
    if( player_character.get_str() > lift_strength ) {
        str_suffix += str_suffix.empty() ? "" : "  ";
        str_suffix += string_format( _( "(Effective lifting strength is %d)" ), lift_strength );
    }

    nc_color aid_color = use_aid ? c_green : ( use_str ? c_dark_gray : c_red );
    nc_color str_color = use_str ? c_green : ( use_aid ? c_dark_gray : c_red );
    const std::vector<Character *> helpers = player_character.get_crafting_helpers();
    //~ %1$s is quality name, %2$d is quality level
    std::string aid_string = string_format( _( "1 tool with %1$s %2$d" ),
                                            qual.obj().name, lvl );

    std::string str_string;
    if( !helpers.empty() ) {
        str_string = string_format( _( "strength ( assisted ) %d %s" ), str, str_suffix );
    } else {
        str_string = string_format( _( "strength %d %s" ), str, str_suffix );
    }

    nmsg += string_format( _( "> %1$s <color_white>OR</color> %2$s" ),
                           colorize( aid_string, aid_color ),
                           colorize( str_string, str_color ) ) + "\n";

    std::pair<bool, std::string> result( ok, nmsg );
    return result;
}

/**
 * Returns the first part on the vehicle at the given position.
 * @param d The coordinates, relative to the viewport's 0-point (?)
 * @return The first vehicle part at the specified coordinates.
 */
int veh_interact::part_at( const point_rel_ms &d )
{
    const point_rel_ms vd{ -dd + d.rotate( 1 ) };
    return veh->part_displayed_at( vd );
}

/**
 * Checks to see if you can potentially install this part at current position.
 * Affects coloring in display_list() and is also used to
 * sort can_mount so potentially installable parts come first.
 */
bool veh_interact::can_potentially_install( const vpart_info &vpart )
{
    bool engine_reqs_met = true;
    bool can_make = vpart.install_requirements().can_make_with_inventory( *crafting_inv,
                    is_crafting_component, 1, craft_flags::none, false );
    bool hammerspace = get_player_character().has_trait( trait_DEBUG_HS );

    int engines = 0;
    if( vpart.has_flag( VPFLAG_ENGINE ) && vpart.has_flag( "E_HIGHER_SKILL" ) ) {
        for( const vpart_reference &vp : veh->get_avail_parts( "ENGINE" ) ) {
            if( vp.has_feature( "E_HIGHER_SKILL" ) ) {
                engines++;
            }
        }
        engine_reqs_met = engines < 2;
    }

    return hammerspace || ( can_make && engine_reqs_met && !vpart.has_flag( VPFLAG_APPLIANCE ) );
}

/**
 * Moves the cursor on the vehicle editing window.
 * @param d How far to move the cursor.
 * @param dstart_at How far to change the start position for vehicle part descriptions
 */
void veh_interact::move_cursor( map &here, const point_rel_ms &d, int dstart_at )
{
    dd += d.rotate( 3 );
    if( d != point_rel_ms::zero ) {
        start_limit = 0;
    } else {
        start_at += dstart_at;
    }

    // Update the current active component index to the new position.
    cpart = part_at( point_rel_ms::zero );
    const point_rel_ms vd = -dd;
    const point_rel_ms q = veh->coord_translate( vd );
    const tripoint_bub_ms vehp = veh->pos_bub( here ) + q;
    const bool has_critter = get_creature_tracker().creature_at( vehp );
    terrain_here = here.ter( vehp ).obj();
    bool obstruct = here.impassable_ter_furn( vehp );
    const optional_vpart_position ovp = here.veh_at( vehp );
    if( ovp && &ovp->vehicle() != veh ) {
        obstruct = true;
    }

    can_mount.clear();
    if( !obstruct ) {
        std::vector<const vpart_info *> req_missing;
        for( const vpart_info &vpi : vehicles::parts::get_all() ) {
            if( has_critter && vpi.has_flag( VPFLAG_OBSTACLE ) ) {
                continue;
            }
            if( vpi.has_flag( "NO_INSTALL_HIDDEN" ) ||
                vpi.has_flag( VPFLAG_APPLIANCE ) ) {
                continue; // hide parts with incompatible flags
            }
            if( can_potentially_install( vpi ) ) {
                can_mount.push_back( &vpi );
            } else {
                req_missing.push_back( &vpi );
            }
        }
        auto vpart_localized_sort = []( const vpart_info * a, const vpart_info * b ) {
            return localized_compare( a->name(), b->name() );
        };
        std::sort( can_mount.begin(), can_mount.end(), vpart_localized_sort );
        std::sort( req_missing.begin(), req_missing.end(), vpart_localized_sort );
        can_mount.insert( can_mount.end(), req_missing.cbegin(), req_missing.cend() );
    }

    need_repair.clear();
    parts_here.clear();
    if( cpart >= 0 ) {
        parts_here = veh->parts_at_relative( veh->part( cpart ).mount, true );
        for( size_t i = 0; i < parts_here.size(); i++ ) {
            vehicle_part &pt = veh->part( parts_here[i] );

            if( pt.is_repairable() || pt.is_broken() ) {
                need_repair.push_back( i );
            }
        }
    }

    /* Update the lifting quality to be the that is available for this newly selected tile */
    cache_tool_availability_update_lifting( vehp );
}

void veh_interact::display_grid()
{
    // border window
    draw_border( w_border );

    wattron( w_border, BORDER_COLOR );

    // match grid lines
    const int y_mode = getmaxy( w_mode ) + 1;
    // |-
    mvwaddch( w_border, point( 0, y_mode ), LINE_XXXO );
    // -|
    mvwaddch( w_border, point( TERMX - 1, y_mode ), LINE_XOXX );
    const int y_list = getbegy( w_list ) + getmaxy( w_list );
    // |-
    mvwaddch( w_border, point( 0, y_list ), LINE_XXXO );
    // -|
    mvwaddch( w_border, point( TERMX - 1, y_list ), LINE_XOXX );

    const int grid_w = getmaxx( w_border ) - 2;

    // Two lines dividing the three middle sections.
    mvwvline( w_border, point( getmaxx( w_disp ) + 1,                     getmaxy( w_mode ) + 2 ),
              LINE_XOXO, page_size );
    mvwvline( w_border, point( getmaxx( w_disp ) + 2 + getmaxx( w_list ), getmaxy( w_mode ) + 2 ),
              LINE_XOXO, page_size );
    // Two lines dividing the vertical menu sections.
    mvwhline( w_border, point( 1,             getmaxy( w_mode ) + 1 ), LINE_OXOX, grid_w );
    mvwhline( w_border, point( 1, getmaxy( w_mode ) + 2 + page_size ), LINE_OXOX, grid_w );
    // Fix up the line intersections.
    mvwaddch( w_border, point( getmaxx( w_disp ) + 1, getmaxy( w_mode ) + 1 ), LINE_OXXX );
    // _|_
    mvwaddch( w_border, point( getmaxx( w_disp ) + 1, getmaxy( w_mode ) + 2 + page_size ), LINE_XXOX );
    mvwaddch( w_border, point( getmaxx( w_disp ) + 2 + getmaxx( w_list ), getmaxy( w_mode ) + 1 ),
              LINE_OXXX );
    // _|_
    mvwaddch( w_border, point( getmaxx( w_disp ) + 2 + getmaxx( w_list ),
                               getmaxy( w_mode ) + 2 + page_size ),
              LINE_XXOX );

    wattroff( w_border, BORDER_COLOR );

    wnoutrefresh( w_border );
}

/**
 * Draws the viewport with the vehicle.
 */
void veh_interact::display_veh( map &here )
{
    werase( w_disp );
    const point h_size = point( getmaxx( w_disp ), getmaxy( w_disp ) ) / 2;

    if( debug_mode ) {
        // show CoM, pivot in debug mode

        const point_rel_ms &pivot = veh->pivot_point( here );
        const point_rel_ms &com = veh->local_center_of_mass( here );

        mvwprintz( w_disp, point::zero, c_green, "CoM   %d,%d", com.x(), com.y() );
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz( w_disp, point( 0, 1 ), c_red,   "Pivot %d,%d", pivot.x(), pivot.y() );

        const point_rel_ms com_s = ( com + dd ).rotate( 3 ) + h_size;
        const point_rel_ms pivot_s = ( pivot + dd ).rotate( 3 ) + h_size;

        mvwhline( w_disp, point( 0, com_s.y() ), c_green, LINE_OXOX, std::min( getmaxx( w_disp ),
                  com_s.x() + 1 ) );
        mvwvline( w_disp, point( com_s.x(), 0 ), c_green, LINE_XOXO, std::min( getmaxy( w_disp ),
                  com_s.y() + 1 ) );

        mvwhline( w_disp, point( std::max( 0, pivot_s.x() ), pivot_s.y() ), c_red, LINE_OXOX,
                  getmaxx( w_disp ) - std::max( 0, pivot_s.x() ) + 1 );
        mvwvline( w_disp, point( pivot_s.x(), std::max( 0, pivot_s.y() ) ), c_red, LINE_XOXO,
                  getmaxy( w_disp ) - std::max( 0, pivot_s.y() ) + 1 );
    }

    // Draw guidelines to make current selection point more visible.
    mvwvline( w_disp, point( h_size.x, 0 ), c_dark_gray, LINE_XOXO, getmaxy( w_disp ) );
    mvwhline( w_disp, point( 0, h_size.y ), c_dark_gray, LINE_OXOX, getmaxx( w_disp ) );

    nc_color col_at_cursor = c_black;
    int sym_at_cursor = ' ';
    //Iterate over structural parts so we only hit each square once
    for( const int structural_part_idx : veh->all_parts_at_location( "structure" ) ) {
        const vehicle_part &vp = veh->part( structural_part_idx );
        const vpart_display vd = veh->get_display_of_tile( vp.mount, false, false );
        const point_rel_ms q = ( vp.mount + dd ).rotate( 3 );

        if( q != point_rel_ms::zero ) { // cursor is not on this part
            mvwputch( w_disp, h_size + q.raw(), vd.color, vd.symbol_curses );
            continue;
        }
        cpart = structural_part_idx;
        col_at_cursor = vd.color;
        sym_at_cursor = vd.symbol_curses;
    }

    const point pt_disp( getmaxx( w_disp ) / 2, getmaxy( w_disp ) / 2 );
    const tripoint_bub_ms pos_at_cursor = veh->pos_bub( here ) + veh->coord_translate( -dd );
    const optional_vpart_position ovp = here.veh_at( pos_at_cursor );
    col_at_cursor = hilite( col_at_cursor );
    if( here.impassable_ter_furn( pos_at_cursor ) || ( ovp && &ovp->vehicle() != veh ) ) {
        col_at_cursor = red_background( col_at_cursor );
    }
    mvwputch( w_disp, pt_disp, col_at_cursor, sym_at_cursor );
    wnoutrefresh( w_disp );
}

static std::string wheel_state_description( map &here, const vehicle &veh )
{
    bool is_boat = !veh.floating.empty();
    bool is_land = !veh.wheelcache.empty() || !is_boat;

    bool suf_land = veh.sufficient_wheel_config();
    bool bal_land = veh.balanced_wheel_config( here );

    bool suf_boat = veh.can_float( here );

    float steer = veh.steering_effectiveness( here );

    std::string wheel_status;
    if( !suf_land && is_boat ) {
        wheel_status = _( "<color_light_red>disabled</color>" );
    } else if( !suf_land ) {
        wheel_status = _( "<color_light_red>lack</color>" );
    } else if( !bal_land ) {
        wheel_status = _( "<color_light_red>unbalanced</color>" );
    } else if( steer < 0 ) {
        wheel_status = _( "<color_light_red>no steering</color>" );
    } else if( steer < 0.033 ) {
        wheel_status = _( "<color_light_red>broken steering</color>" );
    } else if( steer < 0.5 ) {
        wheel_status = _( "<color_light_red>poor steering</color>" );
    } else {
        wheel_status = _( "<color_light_green>enough</color>" );
    }

    std::string boat_status;
    if( !suf_boat ) {
        boat_status = _( "<color_light_red>sinks</color>" );
    } else {
        boat_status = _( "<color_light_blue>floats</color>" );
    }

    if( is_boat && is_land ) {
        return string_format( _( "Wheels/boat: %s/%s" ), wheel_status, boat_status );
    }

    if( is_boat ) {
        return string_format( _( "Boat: %s" ), boat_status );
    }

    return string_format( _( "Wheels: %s" ), wheel_status );
}

/**
 * Displays the vehicle's stats at the bottom of the window.
 */
void veh_interact::display_stats( map &here ) const
{
    werase( w_stats_1 );
    werase( w_stats_2 );
    werase( w_stats_3 );

    on_out_of_scope refresh_windows( [&]() {
        wnoutrefresh( w_stats_1 );
        wnoutrefresh( w_stats_2 );
        wnoutrefresh( w_stats_3 );
    } );

    // 3 * stats_h
    const int slots = 24;
    std::array<const catacurses::window *, slots> win;
    std::array<int, slots> row;

    units::volume total_cargo = 0_ml;
    units::volume free_cargo = 0_ml;
    for( const vpart_reference &vpr : veh->get_any_parts( VPFLAG_CARGO ) ) {
        const vehicle_stack vs = vpr.items();
        total_cargo += vs.max_volume();
        free_cargo += vs.free_volume();
    }

    for( int i = 0; i < slots; i++ ) {
        if( i < stats_h ) {
            // First column
            win[i] = &w_stats_1;
            row[i] = i;
        } else if( i < ( 2 * stats_h ) ) {
            // Second column
            win[i] = &w_stats_2;
            row[i] = i - stats_h;
        } else {
            // Third column
            win[i] = &w_stats_3;
            row[i] = i - 2 * stats_h;
        }
    }

    bool is_boat = !veh->floating.empty();
    bool is_ground = !veh->wheelcache.empty() || !is_boat;
    bool is_aircraft = veh->is_rotorcraft( here ) && veh->is_flying_in_air();

    const auto vel_to_int = []( const double vel ) {
        return static_cast<int>( convert_velocity( vel, VU_VEHICLE ) );
    };

    int i = 0;
    if( is_aircraft ) {
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Air Safe/Top speed: <color_light_green>%3d</color>/<color_light_red>%3d</color> %s" ),
                        vel_to_int( veh->safe_rotor_velocity( here, false ) ),
                        vel_to_int( veh->max_rotor_velocity( here, false ) ),
                        velocity_units( VU_VEHICLE ) );
        i += 1;
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Air acceleration: <color_light_blue>%3d</color> %s/s" ),
                        vel_to_int( veh->rotor_acceleration( here, false ) ),
                        velocity_units( VU_VEHICLE ) );
        i += 1;
    } else {
        if( is_ground ) {
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            _( "Safe/Top speed: <color_light_green>%3d</color>/<color_light_red>%3d</color> %s" ),
                            vel_to_int( veh->safe_ground_velocity( here, false ) ),
                            vel_to_int( veh->max_ground_velocity( here, false ) ),
                            velocity_units( VU_VEHICLE ) );
            i += 1;
            // TODO: extract accelerations units to its own function
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            //~ /t means per turn
                            _( "Acceleration: <color_light_blue>%3d</color> %s/s" ),
                            vel_to_int( veh->ground_acceleration( here, false ) ),
                            velocity_units( VU_VEHICLE ) );
            i += 1;
        } else {
            i += 2;
        }
        if( is_boat ) {
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            _( "Water Safe/Top speed: <color_light_green>%3d</color>/<color_light_red>%3d</color> %s" ),
                            vel_to_int( veh->safe_water_velocity( here, false ) ),
                            vel_to_int( veh->max_water_velocity( here, false ) ),
                            velocity_units( VU_VEHICLE ) );
            i += 1;
            // TODO: extract accelerations units to its own function
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            //~ /t means per turn
                            _( "Water acceleration: <color_light_blue>%3d</color> %s/s" ),
                            vel_to_int( veh->water_acceleration( here, false ) ),
                            velocity_units( VU_VEHICLE ) );
            i += 1;
        } else {
            i += 2;
        }
    }
    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    _( "Mass: <color_light_blue>%5.0f</color> %s" ),
                    convert_weight( veh->total_mass( here ) ), weight_units() );
    i += 1;
    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    disp_w > 35 ? _( "Cargo volume: <color_light_blue>%s</color> / <color_light_blue>%s</color> %s" ) :
                    _( "Cargo: <color_light_blue>%s</color> / <color_light_blue>%s</color> %s" ),
                    format_volume( total_cargo - free_cargo ),
                    format_volume( total_cargo ), volume_units_abbr() );
    i += 1;
    // Write the overall damage
    mvwprintz( *win[i], point( 0, row[i] ), c_light_gray, _( "Status: " ) );
    fold_and_print( *win[i], point( utf8_width( _( "Status: " ) ), row[i] ), getmaxx( *win[i] ),
                    total_durability_color, total_durability_text );
    i += 1;

    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    wheel_state_description( here, *veh ) );
    i += 1;

    if( install_info || remove_info ) {
        // don't draw the second and third columns which would be overwritten by w_details
        return;
    }

    // advance to next column if necessary
    i = std::max( i, stats_h );

    //This lambda handles printing parts in the "Most damaged" and "Needs repair" cases
    //for the veh_interact ui
    const auto print_part = [&]( const std::string & str, int slot, vehicle_part * pt ) {
        mvwprintz( *win[slot], point( 0, row[slot] ), c_light_gray, str );
        int iw = utf8_width( str ) + 1;
        return fold_and_print( *win[slot], point( iw, row[slot] ), getmaxx( *win[slot] ), c_light_gray,
                               pt->name() );
    };

    vehicle_part *mostDamagedPart = get_most_damaged_part();
    vehicle_part *most_repairable = get_most_repairable_part();

    // Write the most damaged part
    if( mostDamagedPart && mostDamagedPart->damage_percent() ) {
        const std::string damaged_header = mostDamagedPart == most_repairable ?
                                           _( "Most damaged:" ) :
                                           _( "Most damaged (can't repair):" );
        i += print_part( damaged_header, i, mostDamagedPart );
    } else {
        i += 1;
    }

    // Write the part that needs repair the most.
    if( most_repairable && most_repairable != mostDamagedPart ) {
        const std::string needsRepair = _( "Needs repair:" );
        i += print_part( needsRepair, i, most_repairable );
    } else {
        i += 1;
    }

    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    _( "Air drag:       <color_light_blue>%5.2f</color>" ),
                    veh->coeff_air_drag() );
    i += 1;

    if( is_boat ) {
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Water drag:     <color_light_blue>%5.2f</color>" ),
                        veh->coeff_water_drag( here ) );
    }
    i += 1;

    if( is_ground ) {
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Rolling drag:   <color_light_blue>%5.2f</color>" ),
                        veh->coeff_rolling_drag( here ) );
    }
    i += 1;

    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    _( "Static drag:    <color_light_blue>%5d</color>" ),
                    units::to_watt( veh->static_drag( false ) ) );
    i += 1;

    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    _( "Offroad:        <color_light_blue>%4d</color>%%" ),
                    static_cast<int>( veh->k_traction( here, veh->wheel_area() *
                                      veh->average_offroad_rating() ) * 100 ) );
    i += 1;

    if( is_boat ) {

        const double water_clearance = veh->water_hull_height( here ) - veh->water_draft( here );
        const char *draft_string = water_clearance > 0 ?
                                   _( "Draft/Clearance:<color_light_blue>%4.2f</color>m/<color_light_blue>%4.2f</color>m" ) :
                                   _( "Draft/Clearance:<color_light_blue>%4.2f</color>m/<color_light_red>%4.2f</color>m" ) ;

        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        draft_string,
                        veh->water_draft( here ), water_clearance );
        i += 1;
    }

    // advance to next column if necessary
    i = std::max( i, 2 * stats_h );

    // Print fuel percentage & type name only if it fits in the window, 10 is width of "E...F 100%"
    veh->print_fuel_indicators( here, *win[i], point( 0, row[i] ), fuel_index, true,
                                ( getmaxx( *win[i] ) > 10 ),
                                ( getmaxx( *win[i] ) > 10 ) );

}

void veh_interact::display_name()
{
    werase( w_name );
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    mvwprintz( w_name, point( 1, 0 ), c_light_gray, _( "Name: " ) );

    mvwprintz( w_name, point( 1 + utf8_width( _( "Name: " ) ), 0 ),
               !veh->is_owned_by( get_player_character(), true ) ? c_light_red : c_light_green,
               string_format( _( "%s (%s)" ), veh->name, veh->get_owner_name() ) );
    wnoutrefresh( w_name );
}

static std::string veh_act_desc( const input_context &ctxt, const std::string &id,
                                 const std::string &desc, const task_reason reason )
{
    static const translation inline_fmt_enabled = to_translation(
                "keybinding", "<color_light_gray>%1$s<color_light_green>%2$s</color>%3$s</color>" );
    static const translation inline_fmt_disabled = to_translation(
                "keybinding", "<color_dark_gray>%1$s<color_green>%2$s</color>%3$s</color>" );
    static const translation separate_fmt_enabled = to_translation(
                "keybinding", "<color_light_gray><color_light_green>%1$s</color>-%2$s</color>" );
    static const translation separate_fmt_disabled = to_translation(
                "keybinding", "<color_dark_gray><color_green>%1$s</color>-%2$s</color>" );
    if( reason == task_reason::CAN_DO ) {
        return ctxt.get_desc( id, desc, input_context::allow_all_keys,
                              inline_fmt_enabled, separate_fmt_enabled );
    } else {
        return ctxt.get_desc( id, desc, input_context::allow_all_keys,
                              inline_fmt_disabled, separate_fmt_disabled );
    }
}

/**
 * Prints the list of usable commands, and highlights the hotkeys used to activate them.
 */
void veh_interact::display_mode( const map &here )
{
    werase( w_mode );

    if( title.has_value() ) {
        nc_color title_col = c_light_gray;
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        print_colored_text( w_mode, point( 1, 0 ), title_col, title_col, title.value() );
    } else {
        constexpr size_t action_cnt = 12;
        const std::array<std::string, action_cnt> actions = { {
                veh_act_desc( main_context, "INSTALL",
                              pgettext( "veh_interact", "install" ),
                              cant_do( here,  'i' ) ),
                veh_act_desc( main_context, "REPAIR",
                              pgettext( "veh_interact", "repair" ),
                              cant_do( here, 'r' ) ),
                veh_act_desc( main_context, "MEND",
                              pgettext( "veh_interact", "mend" ),
                              cant_do( here, 'm' ) ),
                veh_act_desc( main_context, "REFILL",
                              pgettext( "veh_interact", "refill" ),
                              cant_do( here,  'f' ) ),
                veh_act_desc( main_context, "REMOVE",
                              pgettext( "veh_interact", "remove" ),
                              cant_do( here,  'o' ) ),
                veh_act_desc( main_context, "SIPHON",
                              pgettext( "veh_interact", "siphon" ),
                              cant_do( here,  's' ) ),
                veh_act_desc( main_context, "UNLOAD",
                              pgettext( "veh_interact", "unload" ),
                              cant_do( here,  'd' ) ),
                veh_act_desc( main_context, "ASSIGN_CREW",
                              pgettext( "veh_interact", "crew" ),
                              cant_do( here, 'w' ) ),
                veh_act_desc( main_context, "CHANGE_SHAPE",
                              pgettext( "veh_interact", "shape" ),
                              cant_do( here, 'p' ) ),
                veh_act_desc( main_context, "RENAME",
                              pgettext( "veh_interact", "rename" ),
                              task_reason::CAN_DO ),
                veh_act_desc( main_context, "RELABEL",
                              pgettext( "veh_interact", "label" ),
                              cant_do( here,  'a' ) ),
                veh_act_desc( main_context, "QUIT",
                              pgettext( "veh_interact", "back" ),
                              task_reason::CAN_DO ),
            }
        };

        std::array < int, action_cnt + 1 > pos;
        pos[0] = 0;
        for( size_t i = 0; i < action_cnt; i++ ) {
            pos[i + 1] = pos[i] + utf8_width( actions[i], true );
        }
        const int space = std::max<int>( getmaxx( w_mode ) - pos.back(), action_cnt + 1 );
        for( size_t i = 0; i < action_cnt; i++ ) {
            nc_color dummy = c_white;
            print_colored_text( w_mode, point( pos[i] + space * ( i + 1 ) / ( action_cnt + 1 ), 0 ),
                                dummy, c_white, actions[i] );
        }
    }
    wnoutrefresh( w_mode );
}

/**
 * Draws the list of parts that can be mounted in the selected square. Used
 * when installing new parts.
 * @param pos The current cursor position in the list.
 * @param list The list to display parts from.
 * @param header Number of lines occupied by the list header
 */
void veh_interact::display_list( size_t pos, const std::vector<const vpart_info *> &list,
                                 const int header )
{
    werase( w_list );
    int lines_per_page = page_size - header;
    size_t page = pos / lines_per_page;
    for( size_t i = page * lines_per_page; i < ( page + 1 ) * lines_per_page && i < list.size(); i++ ) {
        const vpart_info &info = *list[i];
        const vpart_variant &vv = info.variants.at( info.variant_default );
        int y = i - page * lines_per_page + header;
        mvwputch( w_list, point( 1, y ), info.color, vv.get_symbol_curses( 0_degrees, false ) );
        nc_color col = can_potentially_install( info ) ? c_white : c_dark_gray;
        trim_and_print( w_list, point( 3, y ), getmaxx( w_list ) - 3, pos == i ? hilite( col ) : col,
                        info.name() );
    }

    if( install_info ) {
        auto &tab_list = install_info->tab_list;
        size_t &tab = install_info->tab;
        // draw tab menu
        int tab_x = 0;
        for( size_t i = 0; i < tab_list.size(); i++ ) {
            bool active = tab == i; // current tab is active
            std::string tab_name = active ? tab_list[i].name() : tab_list[i].short_name();
            tab_x += active; // add a space before selected tab
            draw_subtab( w_list, tab_x, tab_name, active, false );
            // one space padding and add a space after selected tab
            tab_x += 1 + utf8_width( tab_name ) + active;
        }
    }
    wnoutrefresh( w_list );
}

/**
 * Used when installing parts.
 * Opens up w_details containing info for part currently selected in w_list.
 */
void veh_interact::display_details( const vpart_info *part )
{
    const int details_w = getmaxx( w_details );

    werase( w_details );

    draw_border( w_details );

    if( part == nullptr ) {
        wnoutrefresh( w_details );
        return;
    }
    // displays data in two columns
    int column_width = details_w / 2;
    int col_1 = 2;
    int col_2 = col_1 + column_width;
    int line = 0;
    bool small_mode = column_width < 20;

    // line 0: part name
    fold_and_print( w_details, point( col_1, line ), details_w, c_light_green, part->name() );

    // line 1: (column 1) durability   (column 2) damage mod
    fold_and_print( w_details, point( col_1, line + 1 ), column_width, c_white,
                    "%s: <color_light_gray>%d</color>",
                    small_mode ? _( "Dur" ) : _( "Durability" ),
                    part->durability );
    fold_and_print( w_details, point( col_2, line + 1 ), column_width, c_white,
                    "%s: <color_light_gray>%d%%</color>",
                    small_mode ? _( "Dmg" ) : _( "Damage" ),
                    part->dmg_mod );

    // line 2: (column 1) weight   (column 2) folded volume (if applicable)
    fold_and_print( w_details, point( col_1, line + 2 ), column_width, c_white,
                    "%s: <color_light_gray>%.1f%s</color>",
                    small_mode ? _( "Wgt" ) : _( "Weight" ),
                    convert_weight( item::find_type( part->base_item )->weight ),
                    weight_units() );
    if( part->folded_volume ) {
        fold_and_print( w_details, point( col_2, line + 2 ), column_width, c_white,
                        "%s: <color_light_gray>%s %s</color>",
                        small_mode ? _( "FoldVol" ) : _( "Folded Volume" ),
                        format_volume( part->folded_volume.value() ),
                        volume_units_abbr() );
    }

    // line 3: (column 1) size, bonus, wheel diameter (if applicable)    (column 2) epower, wheel width (if applicable)
    if( part->size > 0_ml && part->has_flag( VPFLAG_CARGO ) ) {
        fold_and_print( w_details, point( col_1, line + 3 ), column_width, c_white,
                        "%s: <color_light_gray>%s %s</color>",
                        small_mode ? _( "Cap" ) : _( "Capacity" ),
                        format_volume( part->size ), volume_units_abbr() );
    }

    if( part->bonus > 0 ) {
        std::string label;
        if( part->has_flag( VPFLAG_SEATBELT ) ) {
            label = small_mode ? _( "Str" ) : _( "Strength" );
        } else if( part->has_flag( "HORN" ) ) {
            label = _( "Noise" );
        } else if( part->has_flag( "MUFFLER" ) ) {
            label = small_mode ? _( "NoisRed" ) : _( "Noise Reduction" );
        } else if( part->has_flag( VPFLAG_EXTENDS_VISION ) ) {
            label = _( "Range" );
        } else if( part->has_flag( VPFLAG_LIGHT ) || part->has_flag( VPFLAG_CONE_LIGHT ) ||
                   part->has_flag( VPFLAG_WIDE_CONE_LIGHT ) ||
                   part->has_flag( VPFLAG_CIRCLE_LIGHT ) || part->has_flag( VPFLAG_DOME_LIGHT ) ||
                   part->has_flag( VPFLAG_AISLE_LIGHT ) || part->has_flag( VPFLAG_EVENTURN ) ||
                   part->has_flag( VPFLAG_ODDTURN ) || part->has_flag( VPFLAG_ATOMIC_LIGHT ) ) {
            label = _( "Light" );
        }

        if( !label.empty() ) {
            fold_and_print( w_details, point( col_1, line + 3 ), column_width, c_white,
                            "%s: <color_light_gray>%d</color>", label,
                            part->bonus );
        }
    }

    if( part->has_flag( VPFLAG_WHEEL ) ) {
        // Note: there is no guarantee that whl is non-empty!
        const cata::value_ptr<islot_wheel> &whl = item::find_type( part->base_item )->wheel;
        fold_and_print( w_details, point( col_1, line + 3 ), column_width, c_white,
                        "%s: <color_light_gray>%d\"</color>",
                        small_mode ? _( "Dia" ) : _( "Wheel Diameter" ),
                        whl ? whl->diameter : 0 );
        fold_and_print( w_details, point( col_2, line + 3 ), column_width, c_white,
                        "%s: <color_light_gray>%d\"</color>",
                        small_mode ? _( "Wdt" ) : _( "Wheel Width" ),
                        whl ? whl->width : 0 );
    }

    if( part->epower != 0_W ) {
        fold_and_print( w_details, point( col_2, line + 3 ), column_width, c_white,
                        "%s: <color_light_gray>%+4d</color>",
                        small_mode ? _( "Epwr" ) : _( "Electric Power" ),
                        units::to_watt( part->epower ) );
    }

    // line 4 [horizontal]: fuel_type (if applicable)
    // line 4 [vertical/hybrid]: (column 1) fuel_type (if applicable)    (column 2) power (if applicable)
    // line 5 [horizontal]: power (if applicable)
    if( !part->fuel_type.is_null() ) {
        fold_and_print( w_details, point( col_1, line + 4 ), column_width,
                        c_white, _( "Charge: <color_light_gray>%s</color>" ),
                        item::nname( part->fuel_type ) );
    }
    int part_consumption = units::to_watt( part->energy_consumption );
    if( part_consumption != 0 ) {
        fold_and_print( w_details, point( col_2, line + 4 ), column_width, c_white,
                        _( "Drain: <color_light_gray>%+8d</color>" ), -part_consumption );
    }

    // line 5 [vertical/hybrid] flags
    std::vector<std::string> flags = { { "OPAQUE", "OPENABLE", "BOARDABLE" } };
    std::vector<std::string> flag_labels = { { _( "opaque" ), _( "openable" ), _( "boardable" ) } };
    std::string label;
    for( size_t i = 0; i < flags.size(); i++ ) {
        if( part->has_flag( flags[i] ) ) {
            label += ( label.empty() ? "" : " " ) + flag_labels[i];
        }
    }
    // 6 [horizontal]: (column 1) flags    (column 2) battery capacity (if applicable)
    fold_and_print( w_details, point( col_1, line + 5 ), details_w, c_yellow, label );

    if( part->fuel_type == itype_battery && !part->has_flag( VPFLAG_ENGINE ) &&
        !part->has_flag( VPFLAG_ALTERNATOR ) ) {
        const cata::value_ptr<islot_magazine> &battery = item::find_type( part->base_item )->magazine;
        fold_and_print( w_details, point( col_2, line + 5 ), column_width, c_white,
                        "%s: <color_light_gray>%8d</color>",
                        small_mode ? _( "BatCap" ) : _( "Battery Capacity" ),
                        battery->capacity );
    } else {
        units::power part_power = part->power;
        if( part_power != 0_W ) {
            fold_and_print( w_details, point( col_2, line + 5 ), column_width, c_white,
                            _( "Power: <color_light_gray>%+8d</color>" ), units::to_watt( part_power ) );
        }
    }

    wnoutrefresh( w_details );
}

void veh_interact::count_durability()
{
    const vehicle_part_range vpr = veh->get_all_parts();
    int qty = std::accumulate( vpr.begin(), vpr.end(), 0,
    []( int lhs, const vpart_reference & rhs ) {
        return lhs + std::max( rhs.part().base.damage(), rhs.part().base.degradation() );
    } );

    int total = std::accumulate( vpr.begin(), vpr.end(), 0,
    []( int lhs, const vpart_reference & rhs ) {
        return lhs + rhs.part().base.max_damage();
    } );

    int pct = total ? 100 * qty / total : 0;

    if( pct < 5 ) {
        total_durability_text = _( "like new" );
        total_durability_color = c_light_green;

    } else if( pct < 33 ) {
        total_durability_text = _( "dented" );
        total_durability_color = c_yellow;

    } else if( pct < 66 ) {
        total_durability_text = _( "battered" );
        total_durability_color = c_magenta;

    } else if( pct < 100 ) {
        total_durability_text = _( "wrecked" );
        total_durability_color = c_red;

    } else {
        total_durability_text = _( "destroyed" );
        total_durability_color = c_dark_gray;
    }
}

void act_vehicle_siphon( map &here, vehicle *veh )
{
    std::vector<itype_id> fuels;
    bool has_liquid = false;
    // Check all tanks on this vehicle to see if they contain any liquid
    for( const vpart_reference &vp : veh->get_any_parts( VPFLAG_FLUIDTANK ) ) {
        if( vp.part().contains_liquid() ) {
            has_liquid = true;
            break;
        }
    }
    if( !has_liquid ) {
        add_msg( m_info, _( "The vehicle has no liquid fuel left to siphon." ) );
        return;
    }

    std::string title = _( "Select tank to siphon:" );
    auto sel = []( const map &, const vehicle_part & pt ) {
        return pt.contains_liquid();
    };
    if( const std::optional<vpart_reference> tank = veh_interact::select_part( here, *veh, sel,
            title ) ) {
        item liquid( tank->part().get_base().only_item() );
        const int liq_charges = liquid.charges;
        liquid_dest_opt liquid_target;
        if( liquid_handler::handle_liquid( liquid, liquid_target, nullptr, 1, nullptr, veh,
                                           tank->part_index() ) ) {
            veh->drain( here, tank->part_index(), liq_charges - liquid.charges );
            veh->invalidate_mass();
        }
    }
}

void act_vehicle_unload_fuel( map &here, vehicle *veh )
{
    std::vector<itype_id> fuels;
    for( auto &e : veh->fuels_left( ) ) {
        const itype *type = item::find_type( e.first );

        if( e.first == fuel_type_battery || type->phase != phase_id::SOLID ) {
            // This skips battery and plutonium cells
            continue;
        }
        fuels.push_back( e.first );
    }
    if( fuels.empty() ) {
        add_msg( m_info, _( "The vehicle has no solid fuel left to remove." ) );
        return;
    }
    itype_id fuel;
    if( fuels.size() > 1 ) {
        uilist smenu;
        smenu.text = _( "Remove what?" );
        for( auto &fuel : fuels ) {
            if( fuel == itype_plut_cell && veh->fuel_left( here,  fuel ) < PLUTONIUM_CHARGES ) {
                continue;
            }
            smenu.addentry( item::nname( fuel ) );
        }
        smenu.query();
        if( smenu.ret < 0 || static_cast<size_t>( smenu.ret ) >= fuels.size() ) {
            add_msg( m_info, _( "Never mind." ) );
            return;
        }
        fuel = fuels[smenu.ret];
    } else {
        fuel = fuels.front();
    }

    Character &player_character = get_player_character();
    int qty = veh->fuel_left( here, fuel );
    if( fuel == itype_plut_cell ) {
        if( qty / PLUTONIUM_CHARGES == 0 ) {
            add_msg( m_info, _( "The vehicle has no charged plutonium cells." ) );
            return;
        }
        item plutonium( fuel, calendar::turn, qty / PLUTONIUM_CHARGES );
        player_character.i_add( plutonium );
        veh->drain( here, fuel, qty - ( qty % PLUTONIUM_CHARGES ) );
    } else {
        item solid_fuel( fuel, calendar::turn, qty );
        player_character.i_add( solid_fuel );
        veh->drain( here, fuel, qty );
    }

}

/**
 * Called when the activity timer for installing parts, repairing, etc times
 * out and the action is complete.
 */
void veh_interact::complete_vehicle( map &here, Character &you )
{
    if( you.activity.values.size() < 7 ) {
        debugmsg( "ACT_VEHICLE values.size() is %d", you.activity.values.size() );
        return;
    }
    if( you.activity.str_values.empty() ) {
        debugmsg( "ACT_VEHICLE str_values is empty" );
        return;
    }
    const tripoint_abs_ms act_pos( you.activity.values[0], you.activity.values[1], you.posz() );
    optional_vpart_position ovp = here.veh_at( act_pos );
    if( !ovp ) {
        // so the vehicle could have lost some of its parts from other NPCS works
        // during this player/NPCs activity.
        // check the vehicle points that were stored at beginning of activity.
        for( const tripoint_abs_ms &pt : you.activity.coord_set ) {
            ovp = here.veh_at( here.get_bub( pt ) );
            if( ovp ) {
                break;
            }
        }
        // check again, to see if it really is a case of vehicle gone missing.
        if( !ovp ) {
            debugmsg( "Activity ACT_VEHICLE: vehicle not found" );
            return;
        }
    }

    vehicle &veh = ovp->vehicle();
    const point_rel_ms d( you.activity.values[4], you.activity.values[5] );
    const vpart_id part_id( you.activity.str_values[0] );
    const vpart_info &vpinfo = part_id.obj();

    // cmd = Install Repair reFill remOve Siphon Unload reName relAbel
    switch( static_cast<char>( you.activity.index ) ) {
        case 'i': {
            const inventory &inv = you.crafting_inventory();
            const requirement_data reqs = vpinfo.install_requirements();
            if( !reqs.can_make_with_inventory( inv, is_crafting_component, 1, craft_flags::none, false ) ) {
                you.add_msg_player_or_npc( m_info,
                                           _( "You don't meet the requirements to install the %s." ),
                                           _( "<npcname> doesn't meet the requirements to install the %s." ),
                                           vpinfo.name() );
                break;
            }

            // consume items extracting a match for the parts base item
            item base;
            std::vector<item> installed_with;
            for( const std::vector<item_comp> &e : reqs.get_components() ) {
                for( item &obj : you.consume_items( e, 1, is_crafting_component, [&vpinfo]( const itype_id & itm ) {
                return itm == vpinfo.base_item;
            } ) ) {
                    if( obj.typeId() == vpinfo.base_item ) {
                        base = obj;
                    } else {
                        installed_with.push_back( obj );
                    }
                }
            }
            if( base.is_null() ) {
                if( !you.has_trait( trait_DEBUG_HS ) ) {
                    add_msg( m_info, _( "Could not find base part in requirements for %s." ), vpinfo.name() );
                    break;
                } else {
                    base = item( vpinfo.base_item );
                }
            }

            for( const auto &e : reqs.get_tools() ) {
                you.consume_tools( e );
            }

            you.invalidate_crafting_inventory();
            const int partnum = veh.install_part( here, d, part_id, std::move( base ), installed_with );
            if( partnum < 0 ) {
                debugmsg( "complete_vehicle install part fails dx=%d dy=%d id=%s",
                          d.x(), d.y(), part_id.c_str() );
                break;
            }
            ::vehicle_part &vp_new = veh.part( partnum );
            if( vp_new.info().variants.size() > 1 ) {
                do_change_shape_menu( vp_new );
            }

            // Need map-relative coordinates to compare to output of look_around.
            // Need to call coord_translate() directly since it's a new part.
            const point_rel_ms q = veh.coord_translate( d );

            if( vpinfo.has_flag( VPFLAG_CONE_LIGHT ) ||
                vpinfo.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ||
                vpinfo.has_flag( VPFLAG_HALF_CIRCLE_LIGHT ) ) {
                orient_part( here, &veh, vpinfo, partnum, q );
            }

            const tripoint_bub_ms vehp = veh.pos_bub( here ) + tripoint_rel_ms( q, 0 );
            // TODO: allow boarding for non-players as well.
            Character *const pl = get_creature_tracker().creature_at<Character>( vehp );
            if( vpinfo.has_flag( VPFLAG_BOARDABLE ) && pl ) {
                here.board_vehicle( vehp, pl );
            }

            you.add_msg_if_player( m_good, _( "You install a %1$s into the %2$s." ), vp_new.name(), veh.name );

            for( const auto &sk : vpinfo.install_skills ) {
                you.practice( sk.first, veh_utils::calc_xp_gain( vpinfo, sk.first, you ) );
            }
            here.add_vehicle_to_cache( &veh );
            break;
        }

        case 'r': {
            vehicle_part &vp = veh.part( you.activity.values[6] );
            veh_utils::repair_part( here, veh, vp, you );
            break;
        }

        case 'f': {
            if( you.activity.targets.empty() || !you.activity.targets.front() ) {
                debugmsg( "Activity ACT_VEHICLE: missing refill source" );
                break;
            }

            item_location &src = you.activity.targets.front();
            vehicle_part &vp = veh.part( you.activity.values[6] );
            if( vp.is_tank() && src->is_container() && !src->empty() ) {
                item_location contained( src, &src->only_item() );
                contained->charges -= vp.base.fill_with( *contained, contained->charges );

                contents_change_handler handler;
                handler.unseal_pocket_containing( contained );

                // if code goes here, we can assume "vp" has already refilled with "contained" something.
                int remaining_ammo_capacity = vp.ammo_capacity( contained->ammo_type() ) - vp.ammo_remaining(
                                              );

                if( remaining_ammo_capacity ) {
                    //~ 1$s vehicle name, 2$s tank name
                    you.add_msg_if_player( m_good, _( "You refill the %1$s's %2$s." ), veh.name, vp.name() );
                } else {
                    //~ 1$s vehicle name, 2$s tank name
                    you.add_msg_if_player( m_good, _( "You completely refill the %1$s's %2$s." ), veh.name, vp.name() );
                }

                if( contained->charges == 0 ) {
                    contained.remove_item();
                } else {
                    you.add_msg_if_player( m_good, _( "There's some left over!" ) );
                }

                handler.handle_by( you );
            } else if( vp.is_fuel_store() ) {
                contents_change_handler handler;
                handler.unseal_pocket_containing( src );

                int qty = src->charges;
                vp.base.reload( you, std::move( src ), qty );

                //~ 1$s vehicle name, 2$s reactor name
                you.add_msg_if_player( m_good, _( "You refuel the %1$s's %2$s." ), veh.name, vp.name() );

                handler.handle_by( you );
            } else {
                debugmsg( "vehicle part is not reloadable" );
                break;
            }

            veh.invalidate_mass();
            break;
        }

        case 'O': // 'O' = remove appliance
        case 'o': {
            int vp_index = you.activity.values[6];
            if( vp_index >= veh.part_count() ) {
                vp_index = veh.get_next_shifted_index( vp_index, you );
                if( vp_index == -1 ) {
                    you.add_msg_if_player( m_info,
                                           //~ 1$s is the vehicle part name
                                           _( "The %1$s has already been removed by someone else." ),
                                           vpinfo.name() );
                    return;
                }
            }
            vehicle_part *vp = &veh.part( vp_index );
            const vpart_info &vpi = vp->info();
            const bool appliance_removal = static_cast<char>( you.activity.index ) == 'O';
            const bool wall_wire_removal = appliance_removal && vpi.id == vpart_ap_wall_wiring;
            const bool broken = vp->is_broken();
            const bool smash_remove = vpi.has_flag( "SMASH_REMOVE" );
            const inventory &inv = you.crafting_inventory();
            const requirement_data &reqs = vpi.removal_requirements();
            if( !reqs.can_make_with_inventory( inv, is_crafting_component ) ) {
                //~  1$s is the vehicle part name
                add_msg( m_info, _( "You don't meet the requirements to remove the %1$s." ), vpi.name() );
                break;
            }
            for( const auto &e : reqs.get_components() ) {
                you.consume_items( e, 1, is_crafting_component );
            }
            for( const auto &e : reqs.get_tools() ) {
                you.consume_tools( e );
            }

            you.invalidate_crafting_inventory();

            // This will be a list of all the items which arise from this removal.
            std::list<item> resulting_items;

            // First we get all the contents of the part
            vehicle_stack contents = veh.get_items( *vp );
            resulting_items.insert( resulting_items.end(), contents.begin(), contents.end() );
            contents.clear();

            if( broken ) {
                you.add_msg_if_player( _( "You remove the broken %1$s from the %2$s." ), vp->name(), veh.name );
            } else if( smash_remove ) {
                you.add_msg_if_player( _( "You smash the %1$s to bits, removing it from the %2$s." ),
                                       vp->name(), veh.name );
            } else {
                you.add_msg_if_player( _( "You remove the %1$s from the %2$s." ), vp->name(), veh.name );
            }

            if( wall_wire_removal ) {
                veh.part_to_item( here, *vp ); // what's going on here? this line isn't doing anything...
            } else if( vpi.has_flag( "TOW_CABLE" ) ) {
                veh.invalidate_towing( here, true, &you );
            } else if( broken ) {
                item_group::ItemList pieces = vp->pieces_for_broken_part();
                resulting_items.insert( resulting_items.end(), pieces.begin(), pieces.end() );
            } else {
                if( smash_remove ) {
                    item_group::ItemList pieces = vp->pieces_for_broken_part();
                    resulting_items.insert( resulting_items.end(), pieces.begin(), pieces.end() );
                } else {
                    resulting_items.push_back( veh.removed_part( here, *vp ) );

                    // damage reduces chance of success (0.8^damage_level)
                    const double component_success_chance = std::pow( 0.8, vp->damage_level() );
                    const double charges_min = std::clamp( component_success_chance, 0.0, 1.0 );
                    const double charges_max = std::clamp( component_success_chance + 0.1, 0.0, 1.0 );
                    for( item &it : vp->get_salvageable() ) {
                        if( it.count_by_charges() ) {
                            const int charges_befor = it.charges;
                            it.charges *= rng_float( charges_min, charges_max );
                            const int charges_destroyed = charges_befor - it.charges;
                            if( charges_destroyed > 0 ) {
                                you.add_msg_player_or_npc( m_bad,
                                                           _( "You fail to recover %1$d %2$s." ),
                                                           _( "<npcname> fails to recover %1$d %2$s." ),
                                                           charges_destroyed,
                                                           it.type_name( charges_destroyed ) );
                            }
                            if( it.charges > 0 ) {
                                resulting_items.push_back( it );
                            }
                        } else if( component_success_chance > rng_float( 0, 1 ) ) {
                            resulting_items.push_back( it );
                        } else {
                            you.add_msg_player_or_npc( m_bad,
                                                       _( "You fail to recover %1$s." ),
                                                       _( "<npcname> fails to recover %1$s." ),
                                                       it.type_name() );
                        }
                    }
                }
                for( const std::pair<const skill_id, int> &sk : vpi.install_skills ) {
                    // removal is half as educational as installation
                    you.practice( sk.first, veh_utils::calc_xp_gain( vpi, sk.first, you ) / 2 );
                }
            }

            // Power cables must remove parts from the target vehicle, too.
            if( vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
                veh.remove_remote_part( here, *vp );
            }

            if( appliance_removal && veh.part_count() > 1 ) {
                // Split up power grids
                veh.find_and_split_vehicles( here, { vp_index } );
                veh.part_removal_cleanup( here );
                // Ensure the position, pivot, and precalc points are up-to-date
                veh.pos -= veh.pivot_anchor[0];
                veh.precalc_mounts( 0, veh.turn_dir, point_rel_ms::zero );
                here.rebuild_vehicle_level_caches();

                if( auto newpart = here.veh_at( act_pos ).part_with_feature( VPFLAG_APPLIANCE, false ) ) {
                    vp = &newpart->part();
                } else {
                    debugmsg( "No appliance part left to remove after splitting vehicle!" );
                    vp = nullptr;
                }
                //always stop after removing an appliance
                you.activity.set_to_null();
            }

            // Save these values now so they aren't lost when parts or vehicles are destroyed.
            const point_rel_ms part_mount = vp->mount;
            const tripoint_bub_ms part_pos = veh.bub_part_pos( here, *vp );

            veh.unlink_cables( here, part_mount, you,
                               false, /* unneeded as items will be unlinked if the connected part is removed */
                               appliance_removal || vpi.location == "structure",
                               appliance_removal || vpi.has_flag( VPFLAG_CABLE_PORTS ) || vpi.has_flag( VPFLAG_BATTERY ) );

            if( veh.part_count_real() <= 1 ) {
                you.add_msg_if_player( _( "You completely dismantle the %s." ), veh.name );
                you.activity.set_to_null();
                // destroy vehicle clears the cache
                here.destroy_vehicle( &veh );
            } else if( vp ) {
                veh.remove_part( *vp );
                // part_removal_cleanup calls refresh, so parts_at_relative is valid
                veh.part_removal_cleanup( here );
                if( veh.parts_at_relative( part_mount, true ).empty() ) {
                    here.clear_vehicle_point_from_cache( &veh, part_pos );
                }
            }
            // This will be part of an NPC "job" where they need to clean up the activity
            // items afterwards
            if( you.is_npc() ) {
                for( item &it : resulting_items ) {
                    it.set_var( "activity_var", you.name );
                }
            }
            // Finally, put all the results somewhere (we wanted to wait until this
            // point because we don't want to put them back into the vehicle part
            // that just got removed).
            std::vector<item_location> locs = put_into_vehicle_or_drop_ret_locs( you,
                                              item_drop_reason::deliberate,
                                              resulting_items );
            if( you.is_npc() ) {
                for( const item_location &itl : locs ) {
                    you.may_activity_occupancy_after_end_items_loc.push_back( itl );
                }
            }
            break;
        }
        case 'u': {
            // Unplug action just sheds loose connections,
            // assuming vehicle::shed_loose_parts was already called so that
            // the removed parts have had time to be processed
            you.add_msg_if_player( _( "You disconnect the %s's power connection." ), veh.name );
            break;
        }
    }
    you.invalidate_crafting_inventory();
    you.invalidate_weight_carried_cache();
}
