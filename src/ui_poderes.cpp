#include "ui_poderes.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <string>
#include <vector>

#include "avatar.h"
#include "bionics.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "input.h"
#include "input_context.h"
#include "mutation.h"
#include "output.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_manager.h"
#include "units.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

// Um "poder": mutação ou biônico, com estado ligado/desligado.
struct poder {
    std::string nome;
    std::string descricao;
    bool ativavel = false;
    bool ligado = false;
    std::string custo;
    trait_id mutacao;            // se for mutação
    int bionico = -1;            // índice em my_bionics, se for biônico
};

std::vector<poder> juntar( avatar &u, bool bionicos )
{
    std::vector<poder> r;
    if( !bionicos ) {
        for( const trait_id &t : u.get_mutations( false ) ) {
            poder p;
            p.nome = remove_color_tags( t->name() );
            p.descricao = remove_color_tags( t->desc() );
            p.ativavel = t->activated;
            p.ligado = u.has_active_mutation( t );
            p.mutacao = t;
            if( p.ativavel && t->cost > 0 ) {
                p.custo = string_format( _d( "custo %d" ), t->cost );
            }
            r.push_back( p );
        }
    } else {
        for( size_t i = 0; i < u.my_bionics->size(); ++i ) {
            const bionic &b = ( *u.my_bionics )[i];
            poder p;
            p.nome = remove_color_tags( b.info().name.translated() );
            p.descricao = remove_color_tags( b.info().description.translated() );
            p.ativavel = b.info().activated;
            p.ligado = b.powered;
            p.bionico = static_cast<int>( i );
            if( p.ativavel ) {
                const int ativar = units::to_kilojoule( b.info().power_activate );
                const int manter = units::to_kilojoule( b.info().power_over_time );
                p.custo = string_format( _d( "%d kJ para ligar%s" ), ativar, manter > 0 ? string_format( _d( ", %d kJ enquanto ligado" ),
                                         manter ) : std::string() );
            }
            r.push_back( p );
        }
    }
    // Os que dá para ligar primeiro.
    std::stable_sort( r.begin(), r.end(), []( const poder & a, const poder & b ) {
        return a.ativavel && !b.ativavel;
    } );
    return r;
}

class poderes_janela : public cataimgui::window
{
    public:
        poderes_janela( avatar &personagem, bool bio ) :
            cataimgui::window( bio ? _d( "Biônicos" ) : _d( "Mutações" ), ImGuiWindowFlags_NoCollapse |
                               ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus ), u( personagem ), bionicos( bio ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
            lista = juntar( u, bionicos );
        }

        input_context ctxt;
        bool fechar = false;
        bool classico = false;

        void draw() override {
            const ui_estilo::escopo estilo( bionicos ? ui_estilo::azul : ui_estilo::verde );
            cataimgui::window::draw();
        }

        void tecla( int ch ) {
            int numpad = 0;
#if defined(TILES)
            if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
                numpad = ch;
            }
#endif
            const int total = static_cast<int>( lista.size() );
            if( ch == KEY_ESCAPE ) {
                fechar = true;
            } else if( ch == KEY_UP || numpad == '8' ) {
                marcada = total == 0 ? 0 : ( marcada + total - 1 ) % total;
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                marcada = total == 0 ? 0 : ( marcada + 1 ) % total;
            } else if( ch == ' ' || ch == '\n' || ch == '\r' || ch == KEY_ENTER || numpad == '5' ) {
                if( marcada < total ) {
                    alternar( lista[marcada] );
                }
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.7f, 0.8f };
        }

        void draw_controls() override {
            const ui_estilo::tema &t = bionicos ? ui_estilo::azul : ui_estilo::verde;
            ImGui::PushStyleColor( ImGuiCol_Text, t.texto_claro );
            ImGui::TextUnformatted( bionicos ? _d( "Seus biônicos" ) : _d( "Suas mutações e características" ) );
            ImGui::PopStyleColor();
            if( bionicos && u.get_max_power_level() > 0_kJ ) {
                ImGui::SameLine( 0.0f, 20.0f );
                ui_estilo::suave( string_format( _d( "energia: %d de %d kJ" ), units::to_kilojoule( u.get_power_level() ),
                                                 units::to_kilojoule( u.get_max_power_level() ) ).c_str() );
            }
            ImGui::SameLine( ImGui::GetWindowWidth() - 200.0f );
            if( ui_estilo::botao_secundario( _d( "Tela clássica" ), ImVec2( 180.0f, 0.0f ) ) ) {
                classico = true;
            }
            ImGui::Spacing();
            const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 1.6f;
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 14.0f, 10.0f ) );
            if( ImGui::BeginChild( "lista", ImVec2( 0, altura ), ImGuiChildFlags_Borders |
                                   ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                if( lista.empty() ) {
                    ui_estilo::suave( bionicos ? _d( "Você não tem biônicos instalados." ) : _d( "Nenhuma mutação." ) );
                }
                ImDrawList *dl = ImGui::GetWindowDrawList();
                for( size_t k = 0; k < lista.size(); ++k ) {
                    const poder &p = lista[k];
                    ImGui::PushID( static_cast<int>( k ) );
                    ImGui::BeginGroup();
                    const ImVec2 a = ImGui::GetCursorScreenPos();
                    // Interruptor (ligado/desligado) à esquerda, se dá para ativar.
                    if( p.ativavel ) {
                        const ImVec2 s( a.x, a.y + 2.0f );
                        const ImVec2 e( a.x + 34.0f, a.y + 20.0f );
                        dl->AddRectFilled( s, e, ImGui::GetColorU32( p.ligado ? t.destaque : ui_estilo::cor_cartao_claro ), 9.0f );
                        const float cx = p.ligado ? e.x - 9.0f : s.x + 9.0f;
                        dl->AddCircleFilled( ImVec2( cx, ( s.y + e.y ) * 0.5f ), 7.0f, IM_COL32_WHITE );
                    }
                    ImGui::SetCursorScreenPos( ImVec2( a.x + 44.0f, a.y ) );
                    ImGui::PushStyleColor( ImGuiCol_Text, static_cast<int>( k ) == marcada ? t.texto_claro :
                                           ui_estilo::cor_texto );
                    ImGui::TextUnformatted( p.nome.c_str() );
                    ImGui::PopStyleColor();
                    if( !p.custo.empty() ) {
                        ImGui::SameLine();
                        ui_estilo::suave( ( "  ·  " + p.custo ).c_str() );
                    }
                    ImGui::SetCursorScreenPos( ImVec2( a.x + 44.0f, ImGui::GetCursorScreenPos().y ) );
                    ImGui::PushTextWrapPos( 0.0f );
                    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                    ImGui::TextUnformatted( p.descricao.c_str() );
                    ImGui::PopStyleColor();
                    ImGui::PopTextWrapPos();
                    ImGui::EndGroup();
                    if( ImGui::IsItemHovered() ) {
                        marcada = static_cast<int>( k );
                        if( ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) {
                            alternar( lista[k] );
                        }
                    }
                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( "%s", _d( "Setas ou 8/2: escolher  ·  Enter, Espaço, 5 ou clique: ligar/desligar  ·  Esc: fechar" ) );
            ImGui::PopStyleColor();
        }

    private:
        avatar &u;
        bool bionicos;
        std::vector<poder> lista;
        int marcada = 0;

        void alternar( poder &p ) {
            if( !p.ativavel ) {
                return;
            }
            if( p.bionico >= 0 ) {
                bionic &b = ( *u.my_bionics )[p.bionico];
                if( b.powered ) {
                    u.deactivate_bionic( b );
                } else {
                    u.activate_bionic( b );
                }
                p.ligado = b.powered;
            } else {
                if( u.has_active_mutation( p.mutacao ) ) {
                    u.deactivate_mutation( p.mutacao );
                } else {
                    u.activate_mutation( p.mutacao );
                }
                p.ligado = u.has_active_mutation( p.mutacao );
            }
        }
};

void abrir_tela( bool bionicos )
{
    avatar &u = get_avatar();
    bool classico = false;
    {
        poderes_janela janela( u, bionicos );
        while( true ) {
            ui_manager::redraw();
            if( janela.fechar || janela.classico ) {
                break;
            }
            const std::string acao = janela.ctxt.handle_input();
            if( janela.fechar || janela.classico || !janela.get_is_open() ) {
                break;
            }
            if( acao == "ANY_INPUT" ) {
                janela.tecla( janela.ctxt.get_raw_input().get_first_input() );
            }
        }
        classico = janela.classico;
    }
    if( classico ) {
        if( bionicos ) {
            u.power_bionics();
        } else {
            u.power_mutations();
        }
    }
}

} // namespace

void poderes_ui::mutacoes()
{
    abrir_tela( false );
}

void poderes_ui::bionicos()
{
    abrir_tela( true );
}
