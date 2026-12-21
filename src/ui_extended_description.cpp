#include "ui_extended_description.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <algorithm>

#include "character.h"
#include "color.h"
#include "creature.h"
#include "creature_tracker.h"
#include "map.h"
#include "mapdata.h"
#include "point.h"
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "ui_manager.h"
#include "viewer.h"
#include "ui_dialogos.h"
#include "ui_estilo.h"
#include "input.h"
#include "vpart_position.h"

static const trait_id trait_ILLITERATE( "ILLITERATE" );

static description_target &operator++( description_target &c )
{
    c = static_cast<description_target>( static_cast<int>( c ) + 1 );
    if( c == description_target::num_targets ) {
        c = static_cast<description_target>( 0 );
    }
    return c;
}

static description_target &operator--( description_target &c )
{
    if( c == static_cast<description_target>( 0 ) ) {
        c = description_target::num_targets;
    }
    c = static_cast<description_target>( static_cast<int>( c ) - 1 );
    return c;
}

static const Creature *seen_critter( const tripoint_bub_ms &p )
{
    const map &here = get_map();

    const Creature *critter = get_creature_tracker().creature_at( p, true );
    if( critter != nullptr && get_player_view().sees( here, *critter ) ) {
        return critter;
    }

    return nullptr;
}

static void draw_sign_text( const tripoint_bub_ms &p )
{
    std::string signage = get_map().get_signage( p );
    if( !signage.empty() ) {
        ImGui::Separator();
        cataimgui::draw_colored_text( get_player_character().has_trait( trait_ILLITERATE ) ?
                                      // NOLINTNEXTLINE(cata-text-style): the question mark does not end a sentence
                                      _( "Sign: ???" ) : string_format( _( "Sign: %s" ), signage ) );
    }
}

static void draw_graffiti_text( const tripoint_bub_ms &p )
{
    std::string graffiti = get_map().graffiti_at( p );
    if( !graffiti.empty() ) {
        ImGui::Separator();
        cataimgui::draw_colored_text( get_player_character().has_trait( trait_ILLITERATE ) ?
                                      // NOLINTNEXTLINE(cata-text-style): the question mark does not end a sentence
                                      _( "Inscription: ???" ) : string_format( _( "Inscription: %s" ), graffiti ) );
    }
}

void draw_extended_description( const std::vector<std::string> &description, const uint64_t width )
{
    for( const std::string &s : description ) {
        if( s == "--" ) {
            ImGui::Separator();
        } else {
            cataimgui::draw_colored_text( s, c_light_gray, width );
        }
    }
}

extended_description_window::extended_description_window( tripoint_bub_ms &p ) :
    cataimgui::window( "ext_desc",
                       ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                       ImGuiWindowFlags_NoNavInputs ),
    p( p )
{
    const map &here = get_map();

    ctxt = input_context( "EXTENDED_DESCRIPTION" );
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "PREV_TAB" );
    ctxt.register_action( "CREATURE" );
    ctxt.register_action( "FURNITURE" );
    ctxt.register_action( "TERRAIN" );
    ctxt.register_action( "VEHICLE" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.set_timeout( 10 );
    novo = ui_dialogos::ativo();
    if( novo ) {
        ctxt.register_action( "ANY_INPUT" );
        ctxt.register_action( "SELECT" );
        ctxt.register_action( "MOUSE_MOVE" );
        ctxt.set_timeout( 50 );
    }

    const Creature *critter = seen_critter( p );
    if( critter ) {
        creature_description = critter->extended_description();
    }
    bool sees = get_player_character().sees( here, p );
    const furn_id &furn = here.furn( p );
    if( sees && furn ) {
        furniture_description = furn->extended_description();
    }
    const ter_id &ter = here.ter( p );
    if( sees && ter ) {
        terrain_description = ter->extended_description();
    }
    const optional_vpart_position &vp = here.veh_at( p );
    if( sees && vp ) {
        veh_app_description = vp.extended_description();
    }

    if( critter ) {
        switch_target = description_target::creature;
    } else if( here.has_furn( p ) ) {
        switch_target = description_target::furniture;
    } else if( here.veh_at( p ) ) {
        switch_target = description_target::vehicle;
    }


}

void extended_description_window::draw()
{
    if( novo ) {
        const ui_estilo::escopo estilo( ui_estilo::anil );
        cataimgui::window::draw();
    } else {
        cataimgui::window::draw();
    }
}

void extended_description_window::draw_controls_novo()
{
    const ui_estilo::tema &tema = ui_estilo::anil;
    const map &here = get_map();
    if( switch_target != description_target::num_targets ) {
        cur_target = switch_target;
        switch_target = description_target::num_targets;
    }
    // Título: o que há neste lugar, com o desenho do chão e do móvel.
    {
        const float lado = 48.0f;
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled( p0, ImVec2( p0.x + lado + 8.0f, p0.y + lado + 8.0f ), ImGui::GetColorU32( ui_estilo::cor_cartao ),
                           8.0f );
        const ImVec2 c( p0.x + ( lado + 8.0f ) * 0.5f, p0.y + ( lado + 8.0f ) * 0.5f );
        ui_estilo::sprite_do_mapa( here.ter( p ).id().str(), false, c, lado, dl );
        if( here.has_furn( p ) ) {
            ui_estilo::sprite_do_mapa( here.furn( p ).id().str(), true, c, lado, dl );
        }
        ImGui::Dummy( ImVec2( lado + 8.0f, lado + 8.0f ) );
        ImGui::SameLine( 0.0f, 14.0f );
        ImGui::BeginGroup();
        ImGui::SetWindowFontScale( 1.35f );
        ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
        ImGui::TextUnformatted( _d( "Descrição completa" ) );
        ImGui::PopStyleColor();
        ImGui::SetWindowFontScale( 1.0f );
        ui_estilo::suave( uppercase_first_letter( here.tername( p ) ).c_str() );
        ImGui::EndGroup();
    }
    ImGui::Spacing();
    // Abas em pílulas; as vazias ficam apagadas.
    struct aba {
        description_target alvo;
        const char *nome;
        const std::vector<std::string> *texto;
    };
    const aba abas[] = {
        { description_target::creature, _d( "Criatura" ), &creature_description },
        { description_target::furniture, _d( "Móvel" ), &furniture_description },
        { description_target::terrain, _d( "Terreno" ), &terrain_description },
        { description_target::vehicle, _d( "Veículo / aparelho" ), &veh_app_description },
    };
    for( size_t i = 0; i < 4; ++i ) {
        if( i > 0 ) {
            ImGui::SameLine( 0.0f, 4.0f );
        }
        const bool eh = abas[i].alvo == cur_target;
        const bool vazia = abas[i].texto->empty();
        ImGui::PushID( static_cast<int>( i ) );
        if( vazia && !eh ) {
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_apagado );
        }
        if( ui_dialogos::pilula( abas[i].nome, eh, tema ) ) {
            switch_target = abas[i].alvo;
        }
        if( vazia && !eh ) {
            ImGui::PopStyleColor();
        }
        ImGui::PopID();
    }
    ImGui::Spacing();
    const float rodape = ImGui::GetFrameHeightWithSpacing() + 8.0f;
    ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 20.0f, 16.0f ) );
    if( ImGui::BeginChild( "texto", ImVec2( 0.0f, ImGui::GetContentRegionAvail().y - rodape ),
                           ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
        const float w = ui_dialogos::largura_dobra( ImGui::GetContentRegionAvail().x );
        const std::vector<std::string> *texto = nullptr;
        const char *vazio = "";
        switch( cur_target ) {
            case description_target::creature:
                texto = &creature_description;
                vazio = _d( "Você não vê nenhuma criatura aqui." );
                break;
            case description_target::furniture:
                texto = &furniture_description;
                vazio = _d( "Não há móvel aqui (ou você não consegue ver)." );
                break;
            case description_target::vehicle:
                texto = &veh_app_description;
                vazio = _d( "Não há veículo nem aparelho aqui (ou você não consegue ver)." );
                break;
            default:
                texto = &terrain_description;
                vazio = _d( "Você não consegue ver o chão daqui." );
                break;
        }
        if( texto->empty() ) {
            ui_estilo::suave( vazio );
        } else {
            for( const std::string &s : *texto ) {
                if( s == "--" ) {
                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();
                } else {
                    cataimgui::draw_colored_text( s, c_light_gray, w );
                }
            }
        }
        if( cur_target == description_target::furniture ) {
            draw_sign_text( p );
        } else if( cur_target == description_target::terrain ) {
            draw_graffiti_text( p );
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::Spacing();
    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted( _d( "4/6 ou Tab: trocar de aba  ·  Esc ou Enter: fechar" ) );
    ImGui::PopStyleColor();
    ImGui::SameLine( ImGui::GetWindowContentRegionMax().x - 120.0f );
    if( ui_estilo::botao_principal( _d( "Fechar" ), tema, ImVec2( 120.0f, 0.0f ) ) ) {
        fechar = true;
    }
}

void extended_description_window::draw_controls()
{
    if( novo ) {
        draw_controls_novo();
        return;
    }
    if( ImGui::BeginTabBar( "description tabs" ) ) {
        draw_creature_tab();
        draw_furniture_tab();
        draw_terrain_tab();
        draw_vehicle_tab();
        ImGui::EndTabBar();
    }
}

void extended_description_window::draw_creature_tab()
{
    ImGuiTabItemFlags_ flags = ImGuiTabItemFlags_None;
    if( switch_target == description_target::creature ) {
        flags = ImGuiTabItemFlags_SetSelected;
        switch_target = description_target::num_targets;
    }
    std::string title = string_format( _( "[%s] Creature" ), ctxt.get_desc( "CREATURE" ) );
    if( ImGui::BeginTabItem( title.c_str(), nullptr, flags ) ) {
        cur_target = description_target::creature;
        if( !creature_description.empty() ) {
            draw_extended_description( creature_description, str_width_to_pixels( TERMX ) );
        } else {
            cataimgui::draw_colored_text( _( "You do not see any creature here." ), c_light_gray );
        }
        ImGui::EndTabItem();
    }
}

void extended_description_window::draw_furniture_tab()
{
    ImGuiTabItemFlags_ flags = ImGuiTabItemFlags_None;
    if( switch_target == description_target::furniture ) {
        flags = ImGuiTabItemFlags_SetSelected;
        switch_target = description_target::num_targets;
    }
    std::string title = string_format( _( "[%s] Furniture" ), ctxt.get_desc( "FURNITURE" ) );
    if( ImGui::BeginTabItem( title.c_str(), nullptr, flags ) ) {
        cur_target = description_target::furniture;
        if( !furniture_description.empty() ) {
            draw_extended_description( furniture_description, str_width_to_pixels( TERMX ) );
        } else {
            cataimgui::draw_colored_text( _( "You do not see any furniture here." ), c_light_gray );
        }
        draw_sign_text( p );
        ImGui::EndTabItem();
    }
}

void extended_description_window::draw_terrain_tab()
{
    ImGuiTabItemFlags_ flags = ImGuiTabItemFlags_None;
    if( switch_target == description_target::terrain ) {
        flags = ImGuiTabItemFlags_SetSelected;
        switch_target = description_target::num_targets;
    }
    std::string title = string_format( _( "[%s] Terrain" ), ctxt.get_desc( "TERRAIN" ) );
    if( ImGui::BeginTabItem( title.c_str(), nullptr, flags ) ) {
        cur_target = description_target::terrain;
        if( !terrain_description.empty() ) {
            draw_extended_description( terrain_description, str_width_to_pixels( TERMX ) );
        } else {
            cataimgui::draw_colored_text( _( "You can't see the terrain here." ), c_light_gray );
        }
        draw_graffiti_text( p );
        ImGui::EndTabItem();
    }
}

void extended_description_window::draw_vehicle_tab()
{
    ImGuiTabItemFlags_ flags = ImGuiTabItemFlags_None;
    if( switch_target == description_target::vehicle ) {
        flags = ImGuiTabItemFlags_SetSelected;
        switch_target = description_target::num_targets;
    }
    std::string title = string_format( _( "[%s] Vehicle/Appliance" ), ctxt.get_desc( "VEHICLE" ) );
    if( ImGui::BeginTabItem( title.c_str(), nullptr, flags ) ) {
        cur_target = description_target::vehicle;
        if( !veh_app_description.empty() ) {
            draw_extended_description( veh_app_description, str_width_to_pixels( TERMX ) );
        } else {
            cataimgui::draw_colored_text( _( "You can't see vehicles or appliances here." ), c_light_gray );
        }
        ImGui::EndTabItem();
    }
}

cataimgui::bounds extended_description_window::get_bounds()
{
    if( novo ) {
        const ImVec2 t = ImGui::GetMainViewport()->Size;
        const float w = std::min( 1000.0f, t.x - 40.0f );
        const float h = t.y * 0.85f;
        return { -1.0f, -1.0f, w, h };   // centraliza no mapa (sem cobrir a coluna)
    }
    return bounds;
}

void extended_description_window::show()
{
    while( true ) {
        if( novo ) {
            ui_manager::redraw();
        } else {
            ui_manager::redraw_invalidated();
        }
        std::string action = ctxt.handle_input();
        if( action == "NEXT_TAB" ) {
            switch_target = cur_target;
            ++switch_target;
        } else if( action == "PREV_TAB" ) {
            switch_target = cur_target;
            --switch_target;
        } else if( action == "CREATURE" ) {
            switch_target = description_target::creature;
        } else if( action == "FURNITURE" ) {
            switch_target = description_target::furniture;
        } else if( action == "TERRAIN" ) {
            switch_target = description_target::terrain;
        } else if( action == "VEHICLE" ) {
            switch_target = description_target::vehicle;
        } else if( action == "CONFIRM" || action == "QUIT" ) {
            return;
        } else if( novo && action == "ANY_INPUT" ) {
            const int ch = ctxt.get_raw_input().get_first_input();
            const int np = ui_dialogos::tecla_numpad( ch );
            if( ch == KEY_ESCAPE || ch == '\n' || ch == ' ' || np == '5' ) {
                return;
            } else if( ch == KEY_RIGHT || np == '6' || np == '9' ) {
                switch_target = cur_target;
                ++switch_target;
            } else if( ch == KEY_LEFT || np == '4' || np == '7' ) {
                switch_target = cur_target;
                --switch_target;
            }
        }
        if( fechar ) {
            return;
        }
    }
}
