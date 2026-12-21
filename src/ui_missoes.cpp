#include "ui_missoes.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "coordinates.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "faction.h"
#include "game.h"
#include "input.h"
#include "input_context.h"
#include "line.h"
#include "mission.h"
#include "npc.h"
#include "output.h"
#include "overmap_ui.h"
#include "string_formatter.h"
#include "talker.h"
#include "ui_estilo.h"
#include "ui_manager.h"
#include "ui_mapa.h"
#include "units_utility.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

const ui_estilo::tema &tema_miss = ui_estilo::oliva;

std::string descricao_pronta( mission &m )
{
    std::string d = m.get_description();
    dialogue dlg( get_talker_for( get_avatar() ), nullptr, {} );
    for( const auto &recompensa : m.get_likely_rewards() ) {
        const std::string token = "<reward_count:" + itype_id( recompensa.second.evaluate( dlg ) ).str() + ">";
        d = string_replace( d, token, string_format( "%g", recompensa.first.evaluate( dlg ) ) );
    }
    parse_tags( d, get_player_character(), get_player_character() );
    return remove_color_tags( d );
}

std::string tempo( const time_duration &t )
{
    return get_player_character().has_watch() ? to_string( t ) : to_string_approx( t );
}

class missoes_janela : public cataimgui::window
{
    public:
        missoes_janela() : cataimgui::window( _d( "Missões" ), ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                                                  ImGuiWindowFlags_NoNavFocus ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
            // Abre na missão que é o objetivo atual.
            const std::vector<mission *> l = lista();
            mission *atual = get_avatar().get_active_mission();
            for( size_t i = 0; i < l.size(); ++i ) {
                if( l[i] == atual ) {
                    marcada = static_cast<int>( i );
                }
            }
        }

        input_context ctxt;
        bool fechar = false;
        tripoint_abs_omt ver_no_mapa = tripoint_abs_omt::invalid;

        void draw() override {
            const ui_estilo::escopo estilo( tema_miss );
            cataimgui::window::draw();
        }

        void tecla( int ch ) {
            int numpad = 0;
#if defined(TILES)
            if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
                numpad = ch;
            }
#endif
            const int total = static_cast<int>( lista().size() );
            if( ch == KEY_ESCAPE ) {
                fechar = true;
            } else if( ch == KEY_UP || numpad == '8' ) {
                marcada = total == 0 ? 0 : ( marcada + total - 1 ) % total;
                rolar = true;
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                marcada = total == 0 ? 0 : ( marcada + 1 ) % total;
                rolar = true;
            } else if( ch == KEY_LEFT || numpad == '4' ) {
                trocar_aba( ( aba + 2 ) % 3 );
            } else if( ch == KEY_RIGHT || numpad == '6' || ch == '\t' ) {
                trocar_aba( ( aba + 1 ) % 3 );
            } else if( ch == ' ' || ch == '\n' || ch == '\r' || ch == KEY_ENTER || numpad == '5' ) {
                definir_objetivo();
            } else if( ch == 'm' || ch == 'M' ) {
                mapa();
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.82f, 0.86f };
        }

        void draw_controls() override {
            abas();
            ImGui::Spacing();
            const std::vector<mission *> l = lista();
            const float alt = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 1.6f;
            if( l.empty() ) {
                const char *vazio[] = { _d( "Você não tem missões em andamento." ), _d( "Você ainda não concluiu nenhuma missão." ),
                                               _d( "Você não falhou em nenhuma missão." )
                                             };
                ImGui::BeginChild( "vazio", ImVec2( 0, alt ) );
                ui_estilo::suave( vazio[aba] );
                ImGui::EndChild();
            } else {
                marcada = std::clamp( marcada, 0, static_cast<int>( l.size() ) - 1 );
                const float esq = ImGui::GetContentRegionAvail().x * 0.4f;
                ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 8.0f, 8.0f ) );
                if( ImGui::BeginChild( "lista", ImVec2( esq, alt ), ImGuiChildFlags_Borders |
                                       ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                    desenhar_lista( l );
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::SameLine( 0.0f, 10.0f );
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 18.0f, 14.0f ) );
                if( ImGui::BeginChild( "detalhe", ImVec2( 0, alt ), ImGuiChildFlags_Borders |
                                       ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
                    desenhar_detalhe( *l[marcada] );
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
            }
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( "%s", _d( "Setas ou 8/2: escolher  ·  4/6 ou Tab: trocar de aba  ·  Enter, Espaço ou 5: objetivo atual  ·  "
                                "M: ver no mapa  ·  Esc: fechar" ) );
            ImGui::PopStyleColor();
        }

    private:
        int aba = 0;
        int marcada = 0;
        bool rolar = false;
        std::string descricao_de;   // id da missão cuja descrição está guardada
        std::string descricao;

        std::vector<mission *> lista( int qual = -1 ) const {
            const avatar &u = get_avatar();
            switch( qual < 0 ? aba : qual ) {
                case 1:
                    return u.get_completed_missions();
                case 2:
                    return u.get_failed_missions();
                default:
                    return u.get_active_missions();
            }
        }

        void trocar_aba( int a ) {
            aba = a;
            marcada = 0;
            rolar = true;
        }

        void definir_objetivo() {
            const std::vector<mission *> l = lista();
            if( aba == 0 && marcada < static_cast<int>( l.size() ) ) {
                get_avatar().set_active_mission( *l[marcada] );
            }
        }

        void mapa() {
            const std::vector<mission *> l = lista();
            if( marcada < static_cast<int>( l.size() ) && l[marcada]->has_target() && !mapa_ui::ativo() ) {
                ver_no_mapa = l[marcada]->get_target();
                fechar = true;
            }
        }

        void abas() {
            const char *nomes[] = { _d( "Ativas" ), _d( "Concluídas" ), _d( "Falhas" ) };
            for( int a = 0; a < 3; ++a ) {
                if( a > 0 ) {
                    ImGui::SameLine( 0.0f, 6.0f );
                }
                const std::string rot = string_format( "%s  %d", nomes[a], static_cast<int>( lista( a ).size() ) );
                const bool eh = a == aba;
                ImGui::PushStyleColor( ImGuiCol_Button, eh ? tema_miss.destaque : ui_estilo::cor_cartao_claro );
                ImGui::PushStyleColor( ImGuiCol_ButtonHovered, eh ? tema_miss.destaque_hover : ui_estilo::cor_cartao );
                ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, 14.0f );
                ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 16.0f, 6.0f ) );
                if( ImGui::Button( rot.c_str() ) ) {
                    trocar_aba( a );
                }
                ImGui::PopStyleVar( 2 );
                ImGui::PopStyleColor( 2 );
            }
            if( mission *atual = get_avatar().get_active_mission() ) {
                ImGui::SameLine( 0.0f, 20.0f );
                ImGui::AlignTextToFramePadding();
                ui_estilo::suave( _d( "Objetivo atual:" ) );
                ImGui::SameLine();
                ImGui::PushStyleColor( ImGuiCol_Text, tema_miss.texto_claro );
                ImGui::TextUnformatted( remove_color_tags( atual->name() ).c_str() );
                ImGui::PopStyleColor();
            }
        }

        void desenhar_lista( const std::vector<mission *> &l ) {
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const mission *atual = get_avatar().get_active_mission();
            const tripoint_abs_omt eu = get_player_character().pos_abs_omt();
            const float alt = ImGui::GetTextLineHeight() * 2.0f + 18.0f;
            for( size_t k = 0; k < l.size(); ++k ) {
                mission &m = *l[k];
                ImGui::PushID( static_cast<int>( k ) );
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float largura = ImGui::GetContentRegionAvail().x;
                const ImVec2 b( a.x + largura, a.y + alt - 4.0f );
                ImGui::InvisibleButton( "m", ImVec2( largura, alt ) );
                if( ImGui::IsItemClicked( ImGuiMouseButton_Left ) ) {
                    marcada = static_cast<int>( k );
                    if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) ) {
                        definir_objetivo();
                    }
                }
                const bool eh = static_cast<int>( k ) == marcada;
                if( eh && rolar ) {
                    ImGui::SetScrollHereY( 0.5f );
                }
                dl->AddRectFilled( a, b, ImGui::GetColorU32( eh ? tema_miss.fundo_suave : ImVec4( 1, 1, 1, 0.025f ) ), 6.0f );
                dl->AddRect( a, b, ImGui::GetColorU32( eh ? tema_miss.destaque_claro : ui_estilo::cor_borda ), 6.0f );
                float x = a.x + 10.0f;
                const float y1 = a.y + 6.0f;
                const float y2 = y1 + ImGui::GetTextLineHeight() + 3.0f;
                if( &m == atual ) {
                    // Estrela: objetivo atual.
                    dl->AddNgonFilled( ImVec2( x + 6.0f, y1 + ImGui::GetTextLineHeight() * 0.5f ), 6.0f,
                                       ImGui::GetColorU32( tema_miss.destaque_claro ), 5 );
                    x += 18.0f;
                }
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_texto );
                ImGui::RenderTextEllipsis( dl, ImVec2( x, y1 ), ImVec2( b.x - 10.0f, y1 + ImGui::GetTextLineHeight() ),
                                           b.x - 10.0f, b.x - 10.0f, remove_color_tags( m.name() ).c_str(), nullptr, nullptr );
                ImGui::PopStyleColor();
                // Linha 2: quem deu · distância · prazo.
                std::string l2;
                if( m.get_npc_id().is_valid() ) {
                    if( npc *guy = g->find_npc( m.get_npc_id() ) ) {
                        l2 = guy->disp_name();
                    }
                }
                if( aba == 0 && m.has_target() ) {
                    const int d = rl_dist( eu, m.get_target() );
                    l2 += ( l2.empty() ? "" : "  ·  " ) + string_format( "%s", d == 0 ? std::string( _d( "aqui" ) ) :
                            length_to_string_approx( d * 24_meter ) );
                }
                bool urgente = false;
                if( aba == 0 && m.has_deadline() ) {
                    const time_duration falta = m.get_deadline() - calendar::turn;
                    urgente = falta < 1_days;
                    l2 += ( l2.empty() ? "" : "  ·  " ) + std::string( _d( "prazo: " ) ) + ( falta <= 0_turns ?
                            std::string( _d( "acabou" ) ) : tempo( falta ) );
                }
                ImGui::PushStyleColor( ImGuiCol_Text, urgente ? ui_estilo::cor_falta : ui_estilo::cor_suave );
                ImGui::RenderTextEllipsis( dl, ImVec2( a.x + 10.0f, y2 ), ImVec2( b.x - 10.0f, y2 + ImGui::GetTextLineHeight() ),
                                           b.x - 10.0f, b.x - 10.0f, remove_color_tags( l2 ).c_str(), nullptr, nullptr );
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
            rolar = false;
        }

        void linha( const char *rotulo, const std::string &valor, const ImVec4 &cor = ui_estilo::cor_texto ) {
            ui_estilo::suave( rotulo );
            ImGui::SameLine( 170.0f );
            ImGui::PushStyleColor( ImGuiCol_Text, cor );
            ImGui::TextWrapped( "%s", valor.c_str() );
            ImGui::PopStyleColor();
        }

        void desenhar_detalhe( mission &m ) {
            ImGui::PushStyleColor( ImGuiCol_Text, tema_miss.texto_claro );
            ImGui::SetWindowFontScale( 1.3f );
            ImGui::TextWrapped( "%s", remove_color_tags( m.name() ).c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            if( m.get_npc_id().is_valid() ) {
                if( npc *guy = g->find_npc( m.get_npc_id() ) ) {
                    std::string quem = _d( "Dada por " ) + guy->disp_name();
                    if( guy->get_faction() && guy->get_faction()->id.str() != "no_faction" ) {
                        quem += "  ·  " + remove_color_tags( guy->get_faction()->name );
                    }
                    ui_estilo::suave( quem.c_str() );
                }
            }
            ImGui::Spacing();
            const std::string id = std::to_string( m.get_id() );
            if( descricao_de != id ) {
                descricao_de = id;
                descricao = descricao_pronta( m );
            }
            if( !descricao.empty() ) {
                ImGui::TextWrapped( "%s", descricao.c_str() );
                ImGui::Spacing();
            }
            ui_estilo::comecar_cartao( "dados", false, tema_miss );
            if( m.has_deadline() ) {
                const time_point prazo = m.get_deadline();
                if( aba == 0 ) {
                    const time_duration falta = prazo - calendar::turn;
                    linha( _d( "Prazo" ), to_string( prazo ) );
                    linha( _d( "Tempo restante" ), falta <= 0_turns ? std::string( "acabou!" ) : tempo( falta ),
                           falta < 1_days ? ui_estilo::cor_falta : ui_estilo::cor_texto );
                } else if( prazo != calendar::turn_zero ) {
                    linha( aba == 1 ? _d( "Concluída em" ) : _d( "Falhou em" ), to_string( prazo ),
                           aba == 1 ? tema_miss.destaque_claro : ui_estilo::cor_falta );
                    linha( _d( "Faz" ), tempo( calendar::turn - prazo ) );
                }
            } else if( aba == 0 ) {
                linha( _d( "Prazo" ), _d( "sem prazo" ) );
            }
            if( m.has_target() ) {
                const tripoint_abs_omt eu = get_player_character().pos_abs_omt();
                const tripoint_abs_omt alvo = m.get_target();
                const int d = rl_dist( eu, alvo );
                if( d == 0 ) {
                    linha( _d( "Alvo" ), _d( "você está no lugar" ) );
                } else {
                    const std::string dir = direction_name( direction_from( eu.xy().raw(), alvo.xy().raw() ) );
                    linha( _d( "Alvo" ), string_format( _d( "%d quadrados do mapa (%s), para %s" ), d,
                                                  length_to_string_approx( d * 24_meter ), dir ) );
                }
            }
            ui_estilo::terminar_cartao();
            ImGui::Spacing();
            if( aba == 0 ) {
                const bool ja = get_avatar().get_active_mission() == &m;
                ImGui::BeginDisabled( ja );
                if( ui_estilo::botao_principal( ja ? _d( "Este é o objetivo atual" ) : _d( "Definir como objetivo atual" ), tema_miss,
                                                ImVec2( 280.0f, 0.0f ) ) ) {
                    definir_objetivo();
                }
                ImGui::EndDisabled();
                ImGui::SameLine( 0.0f, 8.0f );
            }
            // (Aberta de dentro do mapa-múndi, o mapa já está atrás: sem "Ver no mapa".)
            ImGui::BeginDisabled( !m.has_target() || mapa_ui::ativo() );
            if( ui_estilo::botao_secundario( _d( "Ver no mapa" ), ImVec2( 160.0f, 0.0f ) ) ) {
                mapa();
            }
            ImGui::EndDisabled();
        }
};

} // namespace

void missoes_ui::abrir()
{
    tripoint_abs_omt mapa = tripoint_abs_omt::invalid;
    {
        missoes_janela j;
        while( true ) {
            ui_manager::redraw();
            if( j.fechar ) {
                break;
            }
            const std::string acao = j.ctxt.handle_input();
            if( j.fechar || !j.get_is_open() ) {
                break;
            }
            if( acao == "ANY_INPUT" ) {
                j.tecla( j.ctxt.get_raw_input().get_first_input() );
            }
        }
        mapa = j.ver_no_mapa;
    }
    if( !mapa.is_invalid() ) {
        // Abre o mapa-múndi com o alvo da missão marcado.
        ui::omap::display_zones( mapa, mapa, -1 );
    }
}
