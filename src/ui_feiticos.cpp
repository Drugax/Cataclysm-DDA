#include "ui_feiticos.h"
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
#include "character.h"
#include "input.h"
#include "input_context.h"
#include "magic.h"
#include "output.h"
#include "string_formatter.h"
#include "ui_atalhos.h"
#include "ui_estilo.h"
#include "ui_manager.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

const ui_estilo::tema &tema_mag = ui_estilo::anil;

struct feitico {
    spell_id id;
    std::string nome;
    std::string descricao;
    int nivel = 0;
    int nivel_max = 0;
    float progresso = 0.0f;     // até o próximo nível (0 a 1)
    std::string custo;
    std::string tempo;
    int alcance = 0;
    int falha = 0;              // %
    std::string dano;
    std::string duracao;
    bool pode = true;
    std::string motivo;
};

std::vector<feitico> juntar( avatar &u )
{
    std::vector<feitico> r;
    for( const spell_id &id : u.magic->spells() ) {
        spell &sp = u.magic->get_spell( id );
        feitico f;
        f.id = id;
        f.nome = remove_color_tags( sp.name() );
        f.descricao = remove_color_tags( sp.description() );
        f.nivel = sp.get_level();
        f.nivel_max = sp.get_max_level( u );
        if( !sp.is_max_level( u ) ) {
            const int falta = sp.exp_to_next_level();
            const int tem = sp.xp();
            f.progresso = falta + tem > 0 ? static_cast<float>( tem ) / static_cast<float>( tem + falta ) : 0.0f;
        } else {
            f.progresso = 1.0f;
        }
        f.custo = remove_color_tags( sp.energy_cost_string( u ) );
        if( f.custo == "nada" || f.custo == "none" ) {
            f.custo = _d( "grátis" );
        }
        if( !f.custo.empty() && sp.energy_string().size() > 0 ) {
            f.custo += " " + remove_color_tags( sp.energy_string() );
        }
        const int movimentos = sp.casting_time( u );
        f.tempo = movimentos <= 0 ? std::string( _d( "instantâneo" ) ) :
                  to_string_clipped( time_duration::from_moves( movimentos ) );
        f.alcance = sp.range( u );
        f.falha = static_cast<int>( std::round( sp.spell_fail( u ) * 100.0f ) );
        f.dano = remove_color_tags( sp.damage_string( u ) );
        if( f.dano == "0" ) {
            f.dano.clear();
        }
        f.duracao = sp.duration( u ) > 0 ? remove_color_tags( sp.duration_string( u ) ) : std::string();
        // O jogo às vezes escreve a duração em "moves" (sem tradução).
        if( const size_t pos = f.duracao.find( _d( " moves" ) ); pos != std::string::npos ) {
            f.duracao.replace( pos, 6, _d( " movimentos" ) );
        }
        f.pode = sp.can_cast( u );
        if( !f.pode ) {
            f.motivo = _d( "falta energia, ou algo impede agora" );
        }
        r.push_back( f );
    }
    std::stable_sort( r.begin(), r.end(), []( const feitico & a, const feitico & b ) {
        return a.pode && !b.pode;
    } );
    return r;
}

class feiticos_janela : public cataimgui::window
{
    public:
        feiticos_janela( avatar &personagem, std::vector<feitico> lista ) :
            cataimgui::window( _d( "Feitiços" ), ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                               ImGuiWindowFlags_NoNavFocus ), u( personagem ), feiticos( std::move( lista ) ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
        }

        input_context ctxt;
        bool cancelado = false;
        std::optional<spell_id> escolhido;
        std::string aviso;

        void draw() override {
            const ui_estilo::escopo estilo( tema_mag );
            cataimgui::window::draw();
        }

        void tecla( int ch ) {
            int numpad = 0;
#if defined(TILES)
            if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
                numpad = ch;
            }
#endif
            const int total = static_cast<int>( feiticos.size() );
            if( ch == KEY_ESCAPE ) {
                cancelado = true;
            } else if( ch == KEY_UP || numpad == '8' ) {
                marcada = total == 0 ? 0 : ( marcada + total - 1 ) % total;
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                marcada = total == 0 ? 0 : ( marcada + 1 ) % total;
            } else if( ch == ' ' || ch == '\n' || ch == '\r' || ch == KEY_ENTER || numpad == '5' ) {
                if( marcada < total ) {
                    lancar( static_cast<size_t>( marcada ) );
                }
            } else if( ch >= '0' && ch <= '9' && numpad == 0 && marcada < total ) {
#if defined(TILES)
                if( ch == '0' && nova_interface_ultima_tecla == keycode::kp_0 ) {
                    return;
                }
#endif
                // Número da fileira de cima: põe o feitiço marcado naquele atalho.
                const int slot = ch == '0' ? 9 : ch - '1';
                atalhos_ui::definir_feitico( slot, feiticos[marcada].id.str() );
                aviso = string_format( _d( "%s foi para o atalho %s." ), feiticos[marcada].nome,
                                       atalhos_ui::tecla_do_slot( slot ) );
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.8f, 0.84f };
        }

        void draw_controls() override {
            ImGui::PushStyleColor( ImGuiCol_Text, tema_mag.texto_claro );
            ImGui::TextUnformatted( _d( "Qual feitiço você quer lançar?" ) );
            ImGui::PopStyleColor();
            // Mana disponível.
            const int mana = u.magic->available_mana();
            const int max = std::max( 1, u.magic->max_mana( u ) );
            ImGui::SameLine( 0.0f, 20.0f );
            ui_estilo::suave( _d( "Mana" ) );
            ImGui::SameLine();
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const float w = 240.0f;
            const float h = 8.0f;
            const ImVec2 c( a.x, a.y + ( ImGui::GetTextLineHeight() - h ) * 0.5f );
            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled( c, ImVec2( c.x + w, c.y + h ), ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 4.0f );
            dl->AddRectFilled( c, ImVec2( c.x + w * std::clamp( static_cast<float>( mana ) / max, 0.0f, 1.0f ), c.y + h ),
                               ImGui::GetColorU32( tema_mag.destaque_claro ), 4.0f );
            ImGui::Dummy( ImVec2( w, ImGui::GetTextLineHeight() ) );
            ImGui::SameLine();
            ImGui::Text( "%d / %d", mana, max );
            ImGui::Spacing();
            const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 3.4f -
                                 52.0f;
            ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, ImVec2( 10.0f, 0.0f ) );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            if( ImGui::BeginTable( "colunas", 2, ImGuiTableFlags_Resizable ) ) {
                ImGui::TableSetupColumn( _d( "Lista" ), ImGuiTableColumnFlags_WidthStretch, 0.5f );
                ImGui::TableSetupColumn( _d( "Detalhes" ), ImGuiTableColumnFlags_WidthStretch, 0.5f );
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex( 0 );
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 10.0f, 8.0f ) );
                if( ImGui::BeginChild( "lista", ImVec2( 0, altura ), ImGuiChildFlags_Borders |
                                       ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                    desenhar_lista();
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::TableSetColumnIndex( 1 );
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 18.0f, 16.0f ) );
                if( ImGui::BeginChild( "detalhes", ImVec2( 0, altura ), ImGuiChildFlags_Borders |
                                       ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
                    desenhar_detalhes();
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::EndTable();
            }
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            atalhos_ui::desenhar_para_feiticos( "feitico" );
            if( !aviso.empty() ) {
                ImGui::SameLine( 0.0f, 16.0f );
                ImGui::AlignTextToFramePadding();
                ImGui::PushStyleColor( ImGuiCol_Text, tema_mag.texto_claro );
                ImGui::TextUnformatted( aviso.c_str() );
                ImGui::PopStyleColor();
            }
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( "%s", _d( "Setas ou 8/2: escolher  ·  Enter, Espaço ou 5: lançar  ·  clique duplo: lançar  ·  "
                                "1 a 0 (fileira de cima): pôr no atalho  ·  Esc: fechar" ) );
            ImGui::PopStyleColor();
        }

    private:
        avatar &u;
        std::vector<feitico> feiticos;
        int marcada = 0;

        void lancar( size_t i ) {
            if( feiticos[i].pode ) {
                escolhido = feiticos[i].id;
            }
        }

        void desenhar_lista() {
            const float alt_linha = ImGui::GetTextLineHeight() * 2.0f + 18.0f;
            ImDrawList *dl = ImGui::GetWindowDrawList();
            for( size_t k = 0; k < feiticos.size(); ++k ) {
                const feitico &f = feiticos[k];
                ImGui::PushID( static_cast<int>( k ) );
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float largura = ImGui::GetContentRegionAvail().x;
                const ImVec2 b( a.x + largura, a.y + alt_linha - 4.0f );
                ImGui::InvisibleButton( "linha", ImVec2( largura, alt_linha ) );
                // Arrastar o feitiço para um quadrado da barra de atalhos.
                if( ImGui::BeginDragDropSource( ImGuiDragDropFlags_SourceAllowNullID ) ) {
                    const std::string id = f.id.str();
                    ImGui::SetDragDropPayload( "feitico", id.c_str(), id.size() + 1 );
                    ImGui::TextUnformatted( f.nome.c_str() );
                    ImGui::EndDragDropSource();
                }
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                if( ImGui::IsItemHovered() && ( delta.x != 0.0f || delta.y != 0.0f ) ) {
                    marcada = static_cast<int>( k );
                }
                if( ImGui::IsItemClicked( ImGuiMouseButton_Left ) ) {
                    marcada = static_cast<int>( k );
                    if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) ) {
                        lancar( k );
                    }
                }
                const bool eh = static_cast<int>( k ) == marcada;
                dl->AddRectFilled( a, b, ImGui::GetColorU32( eh ? tema_mag.fundo_suave : ImVec4( 1, 1, 1, 0.025f ) ), 6.0f );
                dl->AddRect( a, b, ImGui::GetColorU32( eh ? tema_mag.destaque_claro : ui_estilo::cor_borda ), 6.0f );
                const float x = a.x + 12.0f;
                const float y1 = a.y + 6.0f;
                const float y2 = y1 + ImGui::GetTextLineHeight() + 3.0f;
                const std::string nivel = string_format( _d( "nível %d/%d" ), f.nivel, f.nivel_max );
                const float x_nivel = b.x - 10.0f - ImGui::CalcTextSize( nivel.c_str() ).x;
                dl->AddText( ImVec2( x_nivel, y1 ), ImGui::GetColorU32( ui_estilo::cor_suave ), nivel.c_str() );
                dl->AddText( ImVec2( x, y1 ), ImGui::GetColorU32( f.pode ? ui_estilo::cor_texto : ui_estilo::cor_suave ),
                             f.nome.c_str() );
                const std::string linha2 = f.pode ? string_format( _d( "%s  ·  %s  ·  falha %d%%" ), f.custo, f.tempo,
                                           f.falha ) : f.motivo;
                ImGui::PushStyleColor( ImGuiCol_Text, f.pode ? tema_mag.destaque_claro : ui_estilo::cor_falta );
                ImGui::RenderTextEllipsis( dl, ImVec2( x, y2 ), ImVec2( b.x - 10.0f, y2 + ImGui::GetTextLineHeight() ),
                                           b.x - 10.0f, b.x - 10.0f, linha2.c_str(), nullptr, nullptr );
                ImGui::PopStyleColor();
                // Barrinha de progresso até o próximo nível, no pé do cartão.
                dl->AddRectFilled( ImVec2( a.x + 8.0f, b.y - 4.0f ), ImVec2( b.x - 8.0f, b.y - 2.0f ),
                                   ImGui::GetColorU32( ui_estilo::cor_cartao_claro ) );
                dl->AddRectFilled( ImVec2( a.x + 8.0f, b.y - 4.0f ), ImVec2( a.x + 8.0f + ( b.x - a.x - 16.0f ) * f.progresso,
                                   b.y - 2.0f ), ImGui::GetColorU32( tema_mag.destaque ) );
                ImGui::PopID();
            }
        }

        void desenhar_detalhes() {
            if( feiticos.empty() ) {
                return;
            }
            marcada = std::clamp( marcada, 0, static_cast<int>( feiticos.size() ) - 1 );
            const feitico &f = feiticos[marcada];
            ImGui::PushStyleColor( ImGuiCol_Text, tema_mag.texto_claro );
            ImGui::SetWindowFontScale( 1.3f );
            ImGui::TextWrapped( "%s", f.nome.c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            ui_estilo::suave( string_format( _d( "nível %d de %d  ·  %d%% até o próximo" ), f.nivel, f.nivel_max,
                                             static_cast<int>( f.progresso * 100.0f ) ).c_str() );
            ImGui::Spacing();
            if( !f.descricao.empty() ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextWrapped( "%s", f.descricao.c_str() );
                ImGui::PopStyleColor();
                ImGui::Spacing();
            }
            const auto linha = []( const char *r, const std::string & v ) {
                if( v.empty() ) {
                    return;
                }
                ui_estilo::suave( r );
                ImGui::SameLine( 150.0f );
                ImGui::TextWrapped( "%s", v.c_str() );
            };
            linha( _d( "Custo" ), f.custo );
            linha( _d( "Tempo para lançar" ), f.tempo );
            linha( _d( "Alcance" ), f.alcance > 0 ? string_format( _d( "%d casas" ), f.alcance ) : std::string( _d( "em você" ) ) );
            linha( _d( "Chance de falhar" ), string_format( "%d%%", f.falha ) );
            linha( _d( "Dano" ), f.dano );
            linha( _d( "Duração" ), f.duracao );
            if( !f.pode ) {
                ImGui::Spacing();
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                ImGui::TextWrapped( _d( "Não dá para lançar agora: %s." ), f.motivo.c_str() );
                ImGui::PopStyleColor();
            }
            ImGui::Spacing();
            ImGui::BeginDisabled( !f.pode );
            if( ui_estilo::botao_principal( _d( "Lançar" ), tema_mag, ImVec2( 220.0f, 0.0f ) ) ) {
                lancar( static_cast<size_t>( marcada ) );
            }
            ImGui::EndDisabled();
        }
};

} // namespace

spell_id feiticos_ui::escolher()
{
    avatar &u = get_avatar();
    std::vector<feitico> lista = juntar( u );
    if( lista.empty() ) {
        return spell_id::NULL_ID();
    }
    feiticos_janela janela( u, std::move( lista ) );
    while( true ) {
        ui_manager::redraw();
        if( janela.escolhido || janela.cancelado ) {
            break;
        }
        const std::string acao = janela.ctxt.handle_input();
        if( janela.escolhido || janela.cancelado || !janela.get_is_open() ) {
            break;
        }
        if( acao == "ANY_INPUT" ) {
            janela.tecla( janela.ctxt.get_raw_input().get_first_input() );
        }
    }
    return janela.escolhido ? *janela.escolhido : spell_id::NULL_ID();
}
