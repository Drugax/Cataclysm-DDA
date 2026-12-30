#include "ui_coleta.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "input.h"
#include "input_context.h"
#include "item.h"
#include "itype.h"
#include "map.h"
#include "map_selector.h"
#include "messages.h"
#include "output.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_manager.h"
#include "units.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vpart_position.h"

// Fora do namespace anônimo: a variável é definida em sdltiles.cpp.
#if defined(TILES)
extern int nova_interface_ultima_tecla;
#endif

namespace
{

const ui_estilo::tema &tema_col = ui_estilo::turquesa;
constexpr float lado_icone = 22.0f;

// Um grupo = itens iguais no mesmo lugar ("3 latas de feijão").
struct grupo {
    std::vector<item_location> locais;
    std::string nome;
    std::string lugar;          // "Chão · aqui", "carro · norte"…
    std::string tipo;           // para o desenho
    std::string variante;
    bool por_cargas = false;    // munição, pregos…: a quantidade é de cargas
    int maximo = 1;
    int quantidade = 1;         // quanto pegar, se marcado
    bool marcado = false;
    std::string negado;         // por que não dá para pegar (vazio = dá)
    units::mass peso_un = 0_gram;
    units::volume volume_un = 0_ml;
    // Quantos da quantidade escolhida cabem nas suas bolsas (calculado sob demanda).
    int cabem = -1;
    int cabem_para = -1;
};

std::string direcao( const point_rel_ms &d )
{
    if( d.y() < 0 ) {
        return d.x() < 0 ? _d( "noroeste" ) : d.x() > 0 ? _d( "nordeste" ) : _d( "norte" );
    }
    if( d.y() > 0 ) {
        return d.x() < 0 ? _d( "sudoeste" ) : d.x() > 0 ? _d( "sudeste" ) : _d( "sul" );
    }
    return d.x() < 0 ? _d( "oeste" ) : d.x() > 0 ? _d( "leste" ) : _d( "aqui" );
}

std::string motivo_negado( const item &it )
{
    if( it.made_of_from_type( phase_id::GAS ) ) {
        return _d( "gás: não dá para pegar" );
    }
    if( it.made_of_from_type( phase_id::LIQUID ) && !it.is_frozen_liquid() ) {
        return _d( "líquido derramado: use um recipiente" );
    }
    return std::string();
}

// Junta os itens de uma fonte (chão ou carga de veículo) em grupos.
void agrupar( const std::vector<item_location> &itens, const std::string &lugar, std::vector<grupo> &saida )
{
    const size_t inicio = saida.size();
    for( const item_location &loc : itens ) {
        bool juntou = false;
        for( size_t i = inicio; i < saida.size(); ++i ) {
            grupo &g = saida[i];
            if( g.locais.front()->display_stacked_with( *loc ) ) {
                g.locais.push_back( loc );
                g.maximo += g.por_cargas ? loc->charges : 1;
                juntou = true;
                break;
            }
        }
        if( juntou ) {
            continue;
        }
        grupo g;
        g.locais.push_back( loc );
        g.nome = remove_color_tags( loc->tname( 1, false ) );
        g.lugar = lugar;
        g.tipo = loc->typeId().str();
        g.variante = loc->has_itype_variant() ? loc->itype_variant().id : std::string();
        g.por_cargas = loc->count_by_charges() && loc->charges > 1;
        g.maximo = g.por_cargas ? loc->charges : 1;
        g.negado = motivo_negado( *loc );
        const int cargas = std::max( 1, g.por_cargas ? loc->charges : 1 );
        g.peso_un = loc->weight() / cargas;
        g.volume_un = loc->volume() / cargas;
        saida.push_back( g );
    }
    for( size_t i = inicio; i < saida.size(); ++i ) {
        saida[i].quantidade = saida[i].maximo;
    }
}

std::vector<grupo> juntar_itens( const std::optional<tripoint_bub_ms> &onde )
{
    std::vector<grupo> r;
    map &here = get_map();
    avatar &u = get_avatar();
    const tripoint_bub_ms eu = u.pos_bub();
    std::vector<tripoint_bub_ms> casas;
    if( onde ) {
        casas.push_back( *onde );
    } else {
        for( const tripoint_bub_ms &p : here.points_in_radius( eu, 1 ) ) {
            casas.push_back( p );
        }
        // A sua casa primeiro.
        std::stable_partition( casas.begin(), casas.end(), [&eu]( const tripoint_bub_ms & p ) {
            return p == eu;
        } );
    }
    for( const tripoint_bub_ms &p : casas ) {
        if( !here.inbounds( p ) || !u.sees( here, p ) ) {
            continue;
        }
        const std::string dir = direcao( ( p - eu ).xy() );
        // Carga de veículo.
        if( const optional_vpart_position vp = here.veh_at( p ) ) {
            if( const std::optional<vpart_reference> carga = vp->cargo() ) {
                std::vector<item_location> itens;
                for( item &it : carga->vehicle().get_items( carga->part() ) ) {
                    itens.emplace_back( vehicle_cursor( carga->vehicle(), static_cast<std::ptrdiff_t>( carga->part_index() ) ),
                                        &it );
                }
                agrupar( itens, remove_color_tags( carga->vehicle().name ) + " · " + dir, r );
            }
        }
        // Chão (ou móvel).
        std::vector<item_location> itens;
        // Cofre trancado e outros móveis lacrados: não dá para mexer no que está dentro.
        if( here.accessible_items( p ) ) {
            for( item &it : here.i_at( p ) ) {
                itens.emplace_back( map_cursor( p ), &it );
            }
        }
        const std::string onde_txt = here.has_furn( p ) ? here.furnname( p ) : std::string( _d( "Chão" ) );
        agrupar( itens, onde_txt + " · " + dir, r );
    }
    return r;
}

class coleta_janela : public cataimgui::window
{
    public:
        coleta_janela( avatar &personagem, std::vector<grupo> lista, const std::string &onde ) :
            cataimgui::window( _d( "Pegar itens" ), ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                               ImGuiWindowFlags_NoNavFocus ),
            u( personagem ), grupos( std::move( lista ) ), onde_txt( onde ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "FILTER" );
            ctxt.register_action( "TEXT.CONFIRM" );
            ctxt.register_action( "TEXT.CLEAR" );
            ctxt.register_action( "HELP_KEYBINDINGS" );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
        }

        input_context ctxt;
        bool filtrando = false;
        bool confirmado = false;
        bool cancelado = false;

        void draw() override {
            const ui_estilo::escopo estilo( tema_col );
            cataimgui::window::draw();
        }

        drop_locations resultado() const {
            drop_locations r;
            for( const grupo &g : grupos ) {
                if( !g.marcado || !g.negado.empty() || g.quantidade <= 0 ) {
                    continue;
                }
                int falta = g.quantidade;
                for( const item_location &loc : g.locais ) {
                    if( falta <= 0 ) {
                        break;
                    }
                    if( g.por_cargas ) {
                        const int n = std::min( falta, loc->charges );
                        r.emplace_back( loc, n );
                        falta -= n;
                    } else {
                        r.emplace_back( loc, 1 );
                        --falta;
                    }
                }
            }
            return r;
        }

        // Teclado (ver ui_coleta.h).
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
            const std::vector<size_t> vis = visiveis();
            const int total = static_cast<int>( vis.size() );
            if( ch == KEY_ESCAPE ) {
                cancelado = true;
            } else if( ch == KEY_UP || numpad == '8' ) {
                marcada = total == 0 ? 0 : ( marcada + total - 1 ) % total;
                rolar = true;
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                marcada = total == 0 ? 0 : ( marcada + 1 ) % total;
                rolar = true;
            } else if( ch == KEY_LEFT || numpad == '4' || ch == '-' ) {
                if( marcada < total ) {
                    mudar_quantidade( grupos[vis[marcada]], -1 );
                }
            } else if( ch == KEY_RIGHT || numpad == '6' || ch == '+' ) {
                if( marcada < total ) {
                    mudar_quantidade( grupos[vis[marcada]], +1 );
                }
            } else if( ch == ' ' || numpad == '5' ) {
                if( marcada < total ) {
                    alternar( grupos[vis[marcada]] );
                }
            } else if( ch == '\n' || ch == '\r' || ch == KEY_ENTER ) {
                confirmar();
            } else if( ch == 't' || ch == 'T' ) {
                marcar_todos( !todos_marcados() );
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.72f, 0.84f };
        }

        void draw_controls() override {
            ImGui::PushStyleColor( ImGuiCol_Text, tema_col.texto_claro );
            ImGui::TextUnformatted( _d( "O que você quer pegar?" ) );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ui_estilo::suave( onde_txt.c_str() );
            ImGui::Spacing();
            desenhar_carga();
            ImGui::Spacing();
            draw_filter( ctxt, filtrando );
            ImGui::Spacing();

            const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() * 2.6f;
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 10.0f, 8.0f ) );
            if( ImGui::BeginChild( "itens", ImVec2( 0, altura ), ImGuiChildFlags_Borders |
                                   ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                desenhar_lista();
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();

            ImGui::Spacing();
            const int n = quantos_marcados();
            const std::string rot = n > 0 ? string_format( _d( "Pegar %d %s" ), n, n == 1 ? _d( "item" ) : _d( "itens" ) ) :
                                    std::string( _d( "Marque o que quer pegar" ) );
            ImGui::BeginDisabled( n == 0 );
            if( ui_estilo::botao_principal( rot.c_str(), tema_col, ImVec2( 260.0f, 0.0f ) ) ) {
                confirmar();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if( ui_estilo::botao_secundario( todos_marcados() ? _d( "Desmarcar tudo" ) : _d( "Marcar tudo" ),
                                             ImVec2( 160.0f, 0.0f ) ) ) {
                marcar_todos( !todos_marcados() );
            }
            ImGui::SameLine();
            if( ui_estilo::botao_secundario( _d( "Cancelar" ), ImVec2( 120.0f, 0.0f ) ) ) {
                cancelado = true;
            }
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( _d( "Setas ou 8/2: andar  ·  Espaço ou 5: marcar  ·  4/6 ou -/+: quantidade  ·  "
                                "T: marcar tudo  ·  Enter: pegar  ·  %s: buscar  ·  Esc: cancelar" ),
                                ctxt.get_desc( "FILTER" ).c_str() );
            ImGui::PopStyleColor();
        }

    private:
        avatar &u;
        std::vector<grupo> grupos;

        // Quantos itens do grupo cabem nos bolsos e bolsas que você carrega agora.
        // (Não considera os outros itens marcados disputando o mesmo espaço;
        // isso a barra de volume mostra.)
        int quantos_cabem( grupo &g ) {
            if( g.cabem_para != g.quantidade ) {
                // Primeiro a mesma conta que o jogo faz ao pegar: existe um bolso
                // (inclusive dentro de bolsas) onde este item entra?
                const item &it = *g.locais.front();
                const bool algum = u.best_pocket( it, nullptr, false ).second != nullptr;
                if( !algum ) {
                    g.cabem = 0;
                } else if( g.quantidade <= 1 ) {
                    g.cabem = g.quantidade;
                } else {
                    // Vários: estimativa de quantos cabem; ao menos 1, já que achou um bolso.
                    int sobra = g.quantidade;
                    if( g.por_cargas ) {
                        u.can_stash_partial( it, sobra );
                    } else {
                        u.can_stash( it, sobra );
                    }
                    g.cabem = std::clamp( g.quantidade - std::max( 0, sobra ), 1, g.quantidade );
                }
                g.cabem_para = g.quantidade;
            }
            return g.cabem;
        }
        std::string onde_txt;
        int marcada = 0;
        bool rolar = false;

        std::vector<size_t> visiveis() {
            std::vector<size_t> r;
            const std::string filtro = get_filter();
            for( size_t i = 0; i < grupos.size(); ++i ) {
                if( filtro.empty() || lcmatch( grupos[i].nome, filtro ) ) {
                    r.push_back( i );
                }
            }
            return r;
        }

        static void mudar_quantidade( grupo &g, int d ) {
            if( !g.negado.empty() ) {
                return;
            }
            const int passo = g.por_cargas && g.maximo > 20 ? std::max( 1, g.maximo / 10 ) : 1;
            g.quantidade = std::clamp( g.quantidade + d * passo, 1, g.maximo );
            g.marcado = true;
        }

        static void alternar( grupo &g ) {
            if( g.negado.empty() ) {
                g.marcado = !g.marcado;
            }
        }

        int quantos_marcados() const {
            int n = 0;
            for( const grupo &g : grupos ) {
                if( g.marcado && g.negado.empty() ) {
                    n += g.por_cargas ? 1 : g.quantidade;
                }
            }
            return n;
        }

        bool todos_marcados() const {
            bool algum = false;
            for( const grupo &g : grupos ) {
                if( g.negado.empty() ) {
                    algum = true;
                    if( !g.marcado ) {
                        return false;
                    }
                }
            }
            return algum;
        }

        void marcar_todos( bool sim ) {
            for( grupo &g : grupos ) {
                if( g.negado.empty() ) {
                    g.marcado = sim;
                }
            }
        }

        void confirmar() {
            if( quantos_marcados() > 0 ) {
                confirmado = true;
            }
        }

        // Peso e volume: o que você já carrega + o que marcou, contra o máximo.
        void desenhar_carga() {
            units::mass peso_sel = 0_gram;
            units::volume vol_sel = 0_ml;
            for( const grupo &g : grupos ) {
                if( g.marcado && g.negado.empty() ) {
                    peso_sel += g.peso_un * g.quantidade;
                    vol_sel += g.volume_un * g.quantidade;
                }
            }
            const auto barra = [&]( const char *rotulo, double atual, double extra, double maximo,
            const std::string & texto ) {
                const float largura = 300.0f;
                const float alt = 8.0f;
                ImGui::TextUnformatted( rotulo );
                ImGui::SameLine( 70.0f );
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const ImVec2 c( a.x, a.y + ( ImGui::GetTextLineHeight() - alt ) * 0.5f );
                ImDrawList *dl = ImGui::GetWindowDrawList();
                const double m = std::max( maximo, 1e-6 );
                const float f1 = static_cast<float>( std::min( 1.0, atual / m ) );
                const float f2 = static_cast<float>( std::min( 1.0, ( atual + extra ) / m ) );
                const bool passou = atual + extra > maximo;
                dl->AddRectFilled( c, ImVec2( c.x + largura, c.y + alt ), ImGui::GetColorU32( ui_estilo::cor_cartao_claro ),
                                   4.0f );
                dl->AddRectFilled( c, ImVec2( c.x + largura * f2, c.y + alt ),
                                   ImGui::GetColorU32( passou ? ui_estilo::cor_falta : tema_col.destaque_claro ), 4.0f );
                dl->AddRectFilled( c, ImVec2( c.x + largura * f1, c.y + alt ),
                                   ImGui::GetColorU32( ui_estilo::cor_suave ), 4.0f );
                ImGui::Dummy( ImVec2( largura, ImGui::GetTextLineHeight() ) );
                ImGui::SameLine();
                ImGui::PushStyleColor( ImGuiCol_Text, passou ? ui_estilo::cor_falta : ui_estilo::cor_suave );
                ImGui::TextUnformatted( texto.c_str() );
                ImGui::PopStyleColor();
            };
            const units::mass p0 = u.weight_carried();
            const units::mass pm = u.weight_capacity();
            barra( _d( "Peso" ), units::to_gram( p0 ), units::to_gram( peso_sel ), units::to_gram( pm ),
                   string_format( _d( "%.1f + %.1f de %.1f kg%s" ), units::to_kilogram( p0 ), units::to_kilogram( peso_sel ),
                                  units::to_kilogram( pm ), p0 + peso_sel > pm ? _d( "  (pesado demais: você fica lento)" ) : "" ) );
            const units::volume v0 = u.volume_carried();
            const units::volume vm = u.volume_capacity();
            barra( _d( "Volume" ), units::to_milliliter( v0 ), units::to_milliliter( vol_sel ), units::to_milliliter( vm ),
                   string_format( _d( "%.1f + %.1f de %.1f L%s" ), units::to_liter( v0 ), units::to_liter( vol_sel ),
                                  units::to_liter( vm ), v0 + vol_sel > vm ? _d( "  (não cabe tudo)" ) : "" ) );
            // Aviso antes de pegar: itens marcados que não cabem em nenhuma bolsa.
            int nao_cabem = 0;
            for( grupo &g : grupos ) {
                if( g.marcado && g.negado.empty() ) {
                    nao_cabem += g.quantidade - quantos_cabem( g );
                }
            }
            if( nao_cabem > 0 ) {
                const bool mao_livre = !u.get_wielded_item();
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                ImGui::TextWrapped( "%s", string_format( _d( "Atenção: %d %s não %s nas suas bolsas. %s" ), nao_cabem,
                                    nao_cabem == 1 ? _d( "item marcado" ) : _d( "itens marcados" ), nao_cabem == 1 ? _d( "cabe" ) : _d( "cabem" ),
                                    mao_livre ? _d( "Um pode ir para a mão; o resto fica onde está." ) :
                                    _d( "Sua mão está ocupada, então fica(m) onde está(ão)." ) ).c_str() );
                ImGui::PopStyleColor();
            }
        }

        void desenhar_lista() {
            const std::vector<size_t> vis = visiveis();
            if( vis.empty() ) {
                ui_estilo::suave( _d( "Nenhum item encontrado." ) );
                return;
            }
            marcada = std::clamp( marcada, 0, static_cast<int>( vis.size() ) - 1 );
            const float alt_linha = std::max( ImGui::GetTextLineHeight() + 10.0f, lado_icone + 6.0f );
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            std::string lugar_anterior;
            for( size_t k = 0; k < vis.size(); ++k ) {
                grupo &g = grupos[vis[k]];
                if( g.lugar != lugar_anterior ) {
                    if( !lugar_anterior.empty() ) {
                        ImGui::Spacing();
                    }
                    ImGui::PushStyleColor( ImGuiCol_Text, tema_col.texto_claro );
                    ImGui::TextUnformatted( g.lugar.c_str() );
                    ImGui::PopStyleColor();
                    lugar_anterior = g.lugar;
                }
                ImGui::PushID( static_cast<int>( vis[k] ) );
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float largura = ImGui::GetContentRegionAvail().x;
                const ImVec2 b( a.x + largura, a.y + alt_linha );
                ImDrawList *dl = ImGui::GetWindowDrawList();
                const bool eh_marcada = static_cast<int>( k ) == marcada;
                if( eh_marcada ) {
                    dl->AddRectFilled( a, b, ImGui::GetColorU32( tema_col.fundo_suave ), 6.0f );
                    dl->AddRect( a, b, ImGui::GetColorU32( tema_col.destaque_claro ), 6.0f );
                    if( rolar ) {
                        ImGui::SetScrollHereY( 0.5f );
                    }
                }
                // Área clicável da linha (menos os botões de quantidade, que vêm depois).
                // Deixa os botões − e + (desenhados depois, por cima) receberem o clique.
                ImGui::SetNextItemAllowOverlap();
                ImGui::InvisibleButton( "linha", ImVec2( largura, alt_linha ) );
                const bool clicou = ImGui::IsItemClicked( ImGuiMouseButton_Left );
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                if( ImGui::IsItemHovered() && ( delta.x != 0.0f || delta.y != 0.0f ) ) {
                    marcada = static_cast<int>( k );
                }
                // Caixinha de marcar.
                const float cx = a.x + 8.0f;
                const float cy = a.y + ( alt_linha - 16.0f ) * 0.5f;
                const ImU32 cor_caixa = ImGui::GetColorU32( g.negado.empty() ? ( g.marcado ? tema_col.destaque :
                                        ui_estilo::cor_cartao_claro ) : ui_estilo::cor_cartao );
                dl->AddRectFilled( ImVec2( cx, cy ), ImVec2( cx + 16.0f, cy + 16.0f ), cor_caixa, 4.0f );
                dl->AddRect( ImVec2( cx, cy ), ImVec2( cx + 16.0f, cy + 16.0f ), ImGui::GetColorU32( ui_estilo::cor_borda ),
                             4.0f );
                if( g.marcado && g.negado.empty() ) {
                    dl->AddLine( ImVec2( cx + 3.5f, cy + 8.5f ), ImVec2( cx + 7.0f, cy + 12.0f ), IM_COL32_WHITE, 2.0f );
                    dl->AddLine( ImVec2( cx + 7.0f, cy + 12.0f ), ImVec2( cx + 13.0f, cy + 4.5f ), IM_COL32_WHITE, 2.0f );
                }
                // Desenho e nome.
                const ImVec2 centro( cx + 16.0f + 10.0f + lado_icone * 0.5f, a.y + alt_linha * 0.5f );
                if( !ui_estilo::sprite_do_tipo( g.tipo, g.variante, centro, lado_icone, dl ) ) {
                    dl->AddRectFilled( ImVec2( centro.x - 6.0f, centro.y - 6.0f ), ImVec2( centro.x + 6.0f, centro.y + 6.0f ),
                                       ImGui::GetColorU32( ui_estilo::cor_suave ), 3.0f );
                }
                // À direita: quantidade (− N/M +) e peso.
                const float y_txt = a.y + ( alt_linha - ImGui::GetTextLineHeight() ) * 0.5f;
                const std::string peso = string_format( _d( "%.2f kg" ), units::to_kilogram( g.peso_un * std::max( 1,
                                                        g.quantidade ) ) );
                const float x_peso = b.x - 8.0f - ImGui::CalcTextSize( peso.c_str() ).x;
                dl->AddText( ImVec2( x_peso, y_txt ), ImGui::GetColorU32( ui_estilo::cor_suave ), peso.c_str() );
                float x_fim_nome = x_peso - 14.0f;
                if( g.maximo > 1 && g.negado.empty() ) {
                    const std::string qtd = string_format( "%d/%d", g.quantidade, g.maximo );
                    const float lq = ImGui::CalcTextSize( qtd.c_str() ).x;
                    const float bot = alt_linha - 8.0f;
                    const float x_mais = x_fim_nome - bot;
                    const float x_qtd = x_mais - 6.0f - lq;
                    const float x_menos = x_qtd - 6.0f - bot;
                    const auto botao = [&]( float x, const char *id, bool mais ) {
                        ImGui::SetCursorScreenPos( ImVec2( x, a.y + 4.0f ) );
                        if( ImGui::InvisibleButton( id, ImVec2( bot, bot ) ) ) {
                            mudar_quantidade( g, mais ? +1 : -1 );
                        }
                        const bool sobre = ImGui::IsItemHovered();
                        const ImVec2 p0 = ImGui::GetItemRectMin();
                        const ImVec2 p1 = ImGui::GetItemRectMax();
                        dl->AddRectFilled( p0, p1, ImGui::GetColorU32( sobre ? tema_col.fundo_suave : ui_estilo::cor_cartao_claro ),
                                           bot * 0.5f );
                        const ImVec2 c( ( p0.x + p1.x ) * 0.5f, ( p0.y + p1.y ) * 0.5f );
                        dl->AddLine( ImVec2( c.x - 4.0f, c.y ), ImVec2( c.x + 4.0f, c.y ), ImGui::GetColorU32( ui_estilo::cor_texto ),
                                     2.0f );
                        if( mais ) {
                            dl->AddLine( ImVec2( c.x, c.y - 4.0f ), ImVec2( c.x, c.y + 4.0f ), ImGui::GetColorU32( ui_estilo::cor_texto ),
                                         2.0f );
                        }
                    };
                    botao( x_menos, "menos", false );
                    dl->AddText( ImVec2( x_qtd, y_txt ), ImGui::GetColorU32( ui_estilo::cor_texto ), qtd.c_str() );
                    botao( x_mais, "mais", true );
                    x_fim_nome = x_menos - 10.0f;
                    ImGui::SetCursorScreenPos( ImVec2( a.x, b.y ) );
                    ImGui::Dummy( ImVec2( 0.0f, 0.0f ) );
                }
                const float x_nome = centro.x + lado_icone * 0.5f + 8.0f;
                std::string nome = g.nome;
                bool aviso_cabe = false;
                if( !g.negado.empty() ) {
                    nome += "  —  " + g.negado;
                } else if( g.marcado ) {
                    const int cabem = quantos_cabem( g );
                    if( cabem < g.quantidade ) {
                        aviso_cabe = true;
                        nome += cabem == 0 ? _d( "  —  não cabe nas bolsas" ) : string_format( _d( "  —  só cabem %d" ), cabem );
                    }
                }
                const float limite = std::max( x_nome + 20.0f, x_fim_nome );
                if( aviso_cabe ) {
                    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                }
                ImGui::RenderTextEllipsis( dl, ImVec2( x_nome, y_txt ), ImVec2( limite, y_txt + ImGui::GetTextLineHeight() ),
                                           limite, limite, nome.c_str(), nullptr, nullptr );
                if( aviso_cabe ) {
                    ImGui::PopStyleColor();
                }
                if( !g.negado.empty() ) {
                    // Apagado: não dá para pegar.
                    dl->AddRectFilled( a, b, ImGui::GetColorU32( ImVec4( 0, 0, 0, 0.35f ) ), 6.0f );
                }
                // Clique na linha (fora dos botões ±) marca/desmarca.
                if( clicou && !( mouse.x > x_fim_nome && mouse.x < x_peso ) ) {
                    marcada = static_cast<int>( k );
                    alternar( g );
                }
                ImGui::PopID();
            }
            rolar = false;
        }
};

} // namespace

drop_locations coleta_ui::escolher( const std::optional<tripoint_bub_ms> &onde )
{
    avatar &u = get_avatar();
    std::vector<grupo> grupos = juntar_itens( onde );
    if( grupos.empty() ) {
        add_msg( onde ? _d( "Não há nada para pegar aí." ) : _d( "Não há nada para pegar por perto." ) );
        return drop_locations();
    }
    std::string onde_txt = _d( "na sua casa e em volta" );
    if( onde ) {
        onde_txt = *onde == u.pos_bub() ? std::string( _d( "aqui, onde você está" ) ) : _d( "ao " ) + direcao( (
                       *onde - u.pos_bub() ).xy() );
    }
    // Se é uma casa só e um item só, já vem marcado.
    if( grupos.size() == 1 && grupos.front().negado.empty() ) {
        grupos.front().marcado = true;
    }
    coleta_janela janela( u, std::move( grupos ), onde_txt );
    while( true ) {
        ui_manager::redraw();
        if( janela.confirmado || janela.cancelado ) {
            break;
        }
        const std::string acao = janela.ctxt.handle_input();
        if( janela.confirmado || janela.cancelado || !janela.get_is_open() ) {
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
        } else if( acao == "TEXT.CONFIRM" ) {
            janela.tecla( '\n' );
        } else if( acao == "ANY_INPUT" ) {
            janela.tecla( janela.ctxt.get_raw_input().get_first_input() );
        }
    }
    if( !janela.confirmado ) {
        return drop_locations();
    }
    drop_locations r = janela.resultado();
    // A coleta do jogo só guarda em bolsos. Se um item marcado não cabe em bolsa
    // nenhuma (comprido ou grande demais) e a mão está livre, ele vai para a mão,
    // como a tela avisa ("Um pode ir para a mão").
    if( !u.get_wielded_item() ) {
        for( auto it = r.begin(); it != r.end(); ++it ) {
            item_location &loc = it->first;
            if( !loc || loc->count_by_charges() || u.can_stash( *loc ) || !u.can_wield( *loc ).success() ) {
                continue;
            }
            item_location na_mao = loc;
            r.erase( it );
            u.wield( na_mao );
            break;
        }
    }
    return r;
}
