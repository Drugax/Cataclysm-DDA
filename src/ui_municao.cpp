#include "ui_municao.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <set>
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
#include "localized_comparator.h"
#include "map.h"
#include "map_selector.h"
#include "output.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_manager.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

const ui_estilo::tema &tema_mun = ui_estilo::neutro;
constexpr float lado_icone = 24.0f;

struct carregavel {
    item_location loc;
    std::string nome;      // inclui a carga, ex.: "pistola (6/15)"
    std::string onde;
    std::string tipo;
    std::string variante;
    bool recarrega = false;
    bool descarrega = false;
    bool tem_carga = false;  // há munição ou bateria COM carga que sirva
    std::string dica;        // "usa: bateria leve (12/16 kJ)" ou "só tem bateria vazia"
    std::string vazia;       // nome da única que serve, mas está vazia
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

// Procura com você um carregador ou bateria que encaixa no item mas está vazio
// (o jogo nem lista esses como opção de recarga).
std::string carregador_vazio( avatar &u, const item &alvo )
{
    const std::set<itype_id> servem = alvo.magazine_compatible();
    if( servem.empty() ) {
        return std::string();
    }
    for( const item_location &m : u.all_items_loc() ) {
        if( m && m->is_magazine() && servem.count( m->typeId() ) > 0 && m->ammo_remaining() <= 0 ) {
            return remove_color_tags( m->display_name() );
        }
    }
    return std::string();
}

void talvez_incluir( avatar &u, const item_location &loc, const std::string &onde, std::vector<carregavel> &r )
{
    const bool rec = u.rate_action_reload( *loc ) == hint_rating::good;
    // Descarregar só armas, carregadores e ferramentas (bolsas têm a própria tela).
    const bool desc = u.rate_action_unload( *loc ) == hint_rating::good && !loc->is_container() &&
                      !loc->is_armor();
    if( !rec && !desc ) {
        return;
    }
    carregavel c;
    c.loc = loc;
    c.nome = remove_color_tags( loc->display_name() );
    c.onde = onde;
    c.tipo = loc->typeId().str();
    c.variante = loc->has_itype_variant() ? loc->itype_variant().id : std::string();
    c.recarrega = rec;
    c.descarrega = desc;
    if( rec ) {
        std::vector<item::reload_option> com_carga;
        std::vector<item::reload_option> qualquer;
        u.list_ammo( loc, com_carga, false );
        u.list_ammo( loc, qualquer, true );
        c.tem_carga = !com_carga.empty();
        if( c.tem_carga && com_carga.front().ammo ) {
            c.dica = _d( "usa: " ) + remove_color_tags( com_carga.front().ammo->display_name() );
            if( com_carga.size() > 1 ) {
                c.dica += string_format( " (+%d)", static_cast<int>( com_carga.size() - 1 ) );
            }
        } else if( !qualquer.empty() && qualquer.front().ammo ) {
            c.vazia = remove_color_tags( qualquer.front().ammo->display_name() );
            c.dica = _d( "só tem " ) + c.vazia + _d( ", vazia" );
        } else if( const std::string v = carregador_vazio( u, *loc ); !v.empty() ) {
            c.vazia = v;
            c.dica = _d( "só tem " ) + c.vazia + _d( ", vazia" );
        } else {
            c.dica = _d( "nada que sirva com você" );
        }
    }
    r.push_back( c );
}

std::vector<carregavel> juntar( avatar &u )
{
    std::vector<carregavel> r;
    const item_location na_mao = u.get_wielded_item();
    for( item_location &loc : u.all_items_loc() ) {
        if( loc && !loc->is_null() ) {
            const std::string onde = na_mao && loc.get_item() == na_mao.get_item() ? std::string( _d( "na mão" ) ) :
                                     loc.has_parent() ? remove_color_tags( loc.parent_item()->tname( 1, false ) ) :
                                     std::string( _d( "com você" ) );
            talvez_incluir( u, loc, onde, r );
        }
    }
    map &here = get_map();
    const tripoint_bub_ms eu = u.pos_bub();
    for( const tripoint_bub_ms &p : here.points_in_radius( eu, 1 ) ) {
        if( !here.inbounds( p ) || !u.sees( here, p ) ) {
            continue;
        }
        // Cofre trancado e outros móveis lacrados: não dá para mexer no que está dentro.
        if( here.accessible_items( p ) ) {
            for( item &it : here.i_at( p ) ) {
                talvez_incluir( u, item_location( map_cursor( p ), &it ), _d( "chão · " ) + direcao( ( p - eu ).xy() ), r );
            }
        }
    }
    // A arma da mão primeiro; depois o nome.
    std::stable_sort( r.begin(), r.end(), []( const carregavel & a, const carregavel & b ) {
        if( ( a.onde == _d( "na mão" ) ) != ( b.onde == _d( "na mão" ) ) ) {
            return a.onde == _d( "na mão" );
        }
        return localized_compare( a.nome, b.nome );
    } );
    return r;
}

class municao_janela : public cataimgui::window
{
    public:
        municao_janela( std::vector<carregavel> lista, bool descarregar ) :
            cataimgui::window( _d( "Recarregar e descarregar" ), ImGuiWindowFlags_NoCollapse |
                               ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus ),
            itens( std::move( lista ) ), acao_descarregar( descarregar ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
        }

        input_context ctxt;
        bool cancelado = false;
        std::optional<municao_ui::pedido> pedido;

        void draw() override {
            const ui_estilo::escopo estilo( tema_mun );
            cataimgui::window::draw();
        }

        void tecla( int ch ) {
            int numpad = 0;
#if defined(TILES)
            if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
                numpad = ch;
            }
#endif
            const int total = static_cast<int>( itens.size() );
            if( ch == KEY_ESCAPE ) {
                cancelado = true;
            } else if( ch == KEY_UP || numpad == '8' ) {
                marcada = total == 0 ? 0 : ( marcada + total - 1 ) % total;
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                marcada = total == 0 ? 0 : ( marcada + 1 ) % total;
            } else if( ch == KEY_LEFT || ch == KEY_RIGHT || numpad == '4' || numpad == '6' ) {
                acao_descarregar = !acao_descarregar;
            } else if( ch == ' ' || ch == '\n' || ch == '\r' || ch == KEY_ENTER || numpad == '5' ) {
                if( marcada < total ) {
                    fazer( itens[marcada], acao_descarregar );
                }
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.7f, 0.75f };
        }

        void draw_controls() override {
            ImGui::PushStyleColor( ImGuiCol_Text, tema_mun.texto_claro );
            ImGui::TextUnformatted( _d( "O que você quer recarregar ou descarregar?" ) );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ui_estilo::suave( _d( "armas, carregadores, lanternas e aparelhos com bateria" ) );
            ImGui::Spacing();
            const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() *
                                 ( aviso.empty() ? 1.8f : 3.0f );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 10.0f, 8.0f ) );
            if( ImGui::BeginChild( "lista", ImVec2( 0, altura ), ImGuiChildFlags_Borders |
                                   ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                desenhar_lista();
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            if( !aviso.empty() ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.95f, 0.45f, 0.40f, 1.0f ) );
                ImGui::TextWrapped( "%s", aviso.c_str() );
                ImGui::PopStyleColor();
            }
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( "%s", _d( "Setas ou 8/2: escolher  ·  4/6: recarregar ou descarregar  ·  Enter, Espaço ou 5: "
                                "fazer  ·  Esc: fechar" ) );
            ImGui::PopStyleColor();
        }

    private:
        std::vector<carregavel> itens;
        bool acao_descarregar = false;
        int marcada = 0;

        std::string aviso;   // por que não deu para recarregar (aparece em vermelho)

        void fazer( const carregavel &c, bool descarregar ) {
            aviso.clear();
            if( descarregar && c.descarrega ) {
                pedido = municao_ui::pedido{ c.loc, false };
            } else if( !descarregar && c.recarrega ) {
                if( !c.tem_carga ) {
                    // Pôr uma bateria vazia não adianta: avisa em vez de "não fazer nada".
                    aviso = c.vazia.empty() ?
                            _d( "Você não tem munição nem bateria que sirva em " ) + c.nome + "." :
                            _d( "Não adianta: o que serve em " ) + c.nome + " é " + c.vazia +
                            _d( ", que está vazia. Encontre uma com carga." );
                    return;
                }
                pedido = municao_ui::pedido{ c.loc, true };
            }
        }

        void desenhar_lista() {
            const float alt_linha = std::max( ImGui::GetTextLineHeight() + 18.0f, lado_icone + 12.0f );
            ImDrawList *dl = ImGui::GetWindowDrawList();
            for( size_t k = 0; k < itens.size(); ++k ) {
                const carregavel &c = itens[k];
                ImGui::PushID( static_cast<int>( k ) );
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float largura = ImGui::GetContentRegionAvail().x;
                const ImVec2 b( a.x + largura, a.y + alt_linha - 4.0f );
                const bool eh = static_cast<int>( k ) == marcada;
                dl->AddRectFilled( a, b, ImGui::GetColorU32( eh ? tema_mun.fundo_suave : ImVec4( 1, 1, 1, 0.025f ) ), 6.0f );
                dl->AddRect( a, b, ImGui::GetColorU32( eh ? tema_mun.destaque_claro : ui_estilo::cor_borda ), 6.0f );
                const ImVec2 centro( a.x + 10.0f + lado_icone * 0.5f, ( a.y + b.y ) * 0.5f );
                if( !ui_estilo::sprite_do_tipo( c.tipo, c.variante, centro, lado_icone, dl ) ) {
                    dl->AddRectFilled( ImVec2( centro.x - 7.0f, centro.y - 7.0f ), ImVec2( centro.x + 7.0f, centro.y + 7.0f ),
                                       ImGui::GetColorU32( ui_estilo::cor_suave ), 3.0f );
                }
                // Botões à direita: Recarregar / Descarregar.
                const float bw = 120.0f;
                const float bh = alt_linha - 12.0f;
                float xb = b.x - 8.0f - bw * 2.0f - 6.0f;
                const auto botao = [&]( const char *rot, bool pode, bool descarregar ) {
                    ImGui::SetCursorScreenPos( ImVec2( xb, a.y + 4.0f ) );
                    ImGui::BeginDisabled( !pode );
                    const bool marcado = eh && acao_descarregar == descarregar && pode;
                    ImGui::PushStyleColor( ImGuiCol_Button, marcado ? tema_mun.destaque : ui_estilo::cor_cartao_claro );
                    if( ImGui::Button( rot, ImVec2( bw, bh ) ) ) {
                        marcada = static_cast<int>( k );
                        fazer( c, descarregar );
                    }
                    ImGui::PopStyleColor();
                    ImGui::EndDisabled();
                    xb += bw + 6.0f;
                };
                botao( _d( "Recarregar" ), c.recarrega, false );
                botao( _d( "Descarregar" ), c.descarrega, true );
                // Nome e onde está.
                const float x = centro.x + lado_icone * 0.5f + 10.0f;
                const float y = a.y + ( b.y - a.y - ImGui::GetTextLineHeight() ) * 0.5f;
                const float x_onde = b.x - 8.0f - bw * 2.0f - 6.0f - 14.0f - ImGui::CalcTextSize( c.onde.c_str() ).x;
                dl->AddText( ImVec2( x_onde, y ), ImGui::GetColorU32( ui_estilo::cor_suave ), c.onde.c_str() );
                const float lim = std::max( x + 20.0f, x_onde - 12.0f );
                ImGui::RenderTextEllipsis( dl, ImVec2( x, y ), ImVec2( lim, y + ImGui::GetTextLineHeight() ), lim, lim,
                                           c.nome.c_str(), nullptr, nullptr );
                // Ao lado do nome: o que dá para pôr (ou por que não dá).
                if( !c.dica.empty() ) {
                    const float x_dica = x + ImGui::CalcTextSize( c.nome.c_str() ).x + 16.0f;
                    if( x_dica + 40.0f < lim ) {
                        const ImVec4 cor = c.tem_carga ? ui_estilo::cor_suave : ImVec4( 0.93f, 0.55f, 0.45f, 1.0f );
                        ImGui::PushStyleColor( ImGuiCol_Text, cor );
                        ImGui::RenderTextEllipsis( dl, ImVec2( x_dica, y ), ImVec2( lim, y + ImGui::GetTextLineHeight() ), lim,
                                                   lim, c.dica.c_str(), nullptr, nullptr );
                        ImGui::PopStyleColor();
                    }
                }
                // Linha inteira: passar o mouse marca.
                ImGui::SetCursorScreenPos( a );
                ImGui::Dummy( ImVec2( largura, alt_linha ) );
                const ImVec2 m = ImGui::GetIO().MousePos;
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                if( m.x >= a.x && m.x < b.x && m.y >= a.y && m.y < b.y && ( delta.x != 0.0f || delta.y != 0.0f ) ) {
                    marcada = static_cast<int>( k );
                }
                ImGui::PopID();
            }
        }
};

} // namespace

std::optional<municao_ui::pedido> municao_ui::escolher( bool descarregar_primeiro )
{
    avatar &u = get_avatar();
    std::vector<carregavel> lista = juntar( u );
    if( lista.empty() ) {
        popup( _d( "Você não tem nada para recarregar ou descarregar." ) );
        return std::nullopt;
    }
    municao_janela janela( std::move( lista ), descarregar_primeiro );
    while( true ) {
        ui_manager::redraw();
        if( janela.pedido || janela.cancelado ) {
            break;
        }
        const std::string acao = janela.ctxt.handle_input();
        if( janela.pedido || janela.cancelado || !janela.get_is_open() ) {
            break;
        }
        if( acao == "ANY_INPUT" ) {
            janela.tecla( janela.ctxt.get_raw_input().get_first_input() );
        }
    }
    return janela.pedido;
}
