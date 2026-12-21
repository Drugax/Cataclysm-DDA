#include "ui_mensagens.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <string>
#include <vector>

#include "cata_imgui.h"
#include "cata_utility.h"
#include "input.h"
#include "input_context.h"
#include "messages.h"
#include "output.h"
#include "ui_estilo.h"
#include "ui_manager.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

class mensagens_janela : public cataimgui::window
{
    public:
        mensagens_janela() : cataimgui::window( _d( "Mensagens" ), ImGuiWindowFlags_NoCollapse |
                                                    ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "FILTER" );
            ctxt.register_action( "TEXT.CONFIRM" );
            ctxt.register_action( "TEXT.CLEAR" );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
            for( const auto &m : Messages::recent_messages( 5000 ) ) {
                linhas.emplace_back( m.first, remove_color_tags( m.second ) );
            }
        }

        input_context ctxt;
        bool filtrando = false;
        bool fechar = false;

        void draw() override {
            const ui_estilo::escopo estilo( ui_estilo::neutro );
            cataimgui::window::draw();
        }

        void tecla( int ch ) {
            if( filtrando ) {
                if( ch == KEY_ESCAPE ) {
                    clear_filter();
                    filtrando = false;
                }
                return;
            }
            int numpad = 0;
#if defined(TILES)
            if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
                numpad = ch;
            }
#endif
            const float linha = ImGui::GetTextLineHeightWithSpacing();
            if( ch == KEY_ESCAPE ) {
                fechar = true;
            } else if( ch == KEY_UP || numpad == '8' ) {
                rolar = -linha * 3.0f;
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                rolar = linha * 3.0f;
            } else if( ch == KEY_PPAGE || numpad == '9' ) {
                rolar = -linha * 20.0f;
            } else if( ch == KEY_NPAGE || numpad == '3' ) {
                rolar = linha * 20.0f;
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.7f, 0.86f };
        }

        void draw_controls() override {
            ImGui::TextUnformatted( _d( "Tudo o que aconteceu, da mais antiga (em cima) à mais nova (embaixo)." ) );
            draw_filter( ctxt, filtrando );
            ImGui::Spacing();
            const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 1.6f;
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 14.0f, 10.0f ) );
            if( ImGui::BeginChild( "lista", ImVec2( 0, altura ), ImGuiChildFlags_Borders |
                                   ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                const std::string filtro = get_filter();
                std::string hora_anterior;
                if( ImGui::BeginTable( "msgs", 2, ImGuiTableFlags_SizingFixedFit ) ) {
                    ImGui::TableSetupColumn( "hora", ImGuiTableColumnFlags_WidthFixed,
                                             ImGui::CalcTextSize( "00:00:00 PM" ).x + 10.0f );
                    ImGui::TableSetupColumn( "texto", ImGuiTableColumnFlags_WidthStretch );
                    for( const auto &l : linhas ) {
                        if( !filtro.empty() && !lcmatch( l.second, filtro ) ) {
                            continue;
                        }
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex( 0 );
                        // A hora só aparece quando muda (fica mais limpo).
                        if( l.first != hora_anterior ) {
                            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                            ImGui::TextUnformatted( l.first.c_str() );
                            ImGui::PopStyleColor();
                            hora_anterior = l.first;
                        }
                        ImGui::TableSetColumnIndex( 1 );
                        ImGui::TextWrapped( "%s", l.second.c_str() );
                    }
                    ImGui::EndTable();
                }
                if( primeira_vez ) {
                    ImGui::SetScrollHereY( 1.0f );
                    primeira_vez = false;
                }
                if( rolar != 0.0f ) {
                    ImGui::SetScrollY( ImGui::GetScrollY() + rolar );
                    rolar = 0.0f;
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( _d( "Setas ou 8/2: rolar  ·  9/3: rolar uma página  ·  %s: buscar  ·  Esc: fechar" ),
                                ctxt.get_desc( "FILTER" ).c_str() );
            ImGui::PopStyleColor();
        }

    private:
        std::vector<std::pair<std::string, std::string>> linhas;
        bool primeira_vez = true;
        float rolar = 0.0f;
};

} // namespace

void mensagens_ui::abrir()
{
    mensagens_janela janela;
    while( true ) {
        ui_manager::redraw();
        if( janela.fechar ) {
            break;
        }
        const std::string acao = janela.ctxt.handle_input();
        if( janela.fechar || !janela.get_is_open() ) {
            break;
        }
        if( janela.filtrando ) {
            if( acao == "TEXT.CONFIRM" ) {
                janela.filtrando = false;
            } else if( acao == "ANY_INPUT" ) {
                janela.tecla( janela.ctxt.get_raw_input().get_first_input() );
            }
            continue;
        }
        if( acao == "FILTER" ) {
            janela.filtrando = true;
        } else if( acao == "TEXT.CLEAR" ) {
            janela.clear_filter();
        } else if( acao == "ANY_INPUT" ) {
            janela.tecla( janela.ctxt.get_raw_input().get_first_input() );
        }
    }
}
