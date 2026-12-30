#include "ui_usar.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "avatar.h"
#include "avatar_action.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "input.h"
#include "input_context.h"
#include "item.h"
#include "item_category.h"
#include "item_location.h"
#include "itype.h"
#include "iuse.h"
#include "localized_comparator.h"
#include "map.h"
#include "map_selector.h"
#include "output.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_manager.h"
#include "uistate.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

const ui_estilo::tema &tema_usar = ui_estilo::rosa;
constexpr float lado_icone = 24.0f;

struct uso {
    std::string id;      // nome interno do método (para avatar_action::use_item)
    std::string nome;    // "Ligar", "Acender"…
};

struct util {
    item_location loc;
    std::string nome;        // com carga, ex.: "lanterna (off) (56/56 bateria)"
    std::string onde;
    std::string tipo;
    std::string variante;
    std::string categoria;
    bool ligado = false;
    std::vector<uso> usos;
    std::string descricao;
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

bool tem_uso( const item &it )
{
    // Comida e livros têm telas próprias (comer, ler).
    return it.type->has_use() && !it.is_comestible();
}

util montar( const item_location &loc, const std::string &onde )
{
    const item &it = *loc;
    util u;
    u.loc = loc;
    u.nome = remove_color_tags( it.display_name() );
    u.onde = onde;
    u.tipo = it.typeId().str();
    u.variante = it.has_itype_variant() ? it.itype_variant().id : std::string();
    u.categoria = remove_color_tags( it.get_category_shallow().name_header() );
    u.ligado = it.active;
    for( const auto &m : it.type->use_methods ) {
        u.usos.push_back( { m.first, remove_color_tags( m.second.get_name() ) } );
    }
    u.descricao = remove_color_tags( it.type->description.translated() );
    return u;
}

std::vector<util> juntar( avatar &av )
{
    std::vector<util> r;
    for( item_location &loc : av.all_items_loc() ) {
        if( loc && !loc->is_null() && tem_uso( *loc ) ) {
            const std::string onde = loc.has_parent() ? remove_color_tags( loc.parent_item()->tname( 1,
                                     false ) ) : loc.get_item() == av.get_wielded_item().get_item() ? std::string( _d( "na mão" ) ) :
                                     std::string( _d( "com você" ) );
            r.push_back( montar( loc, onde ) );
        }
    }
    map &here = get_map();
    const tripoint_bub_ms eu = av.pos_bub();
    for( const tripoint_bub_ms &p : here.points_in_radius( eu, 1 ) ) {
        if( !here.inbounds( p ) || !av.sees( here, p ) ) {
            continue;
        }
        // Cofre trancado e outros móveis lacrados: não dá para mexer no que está dentro.
        if( here.accessible_items( p ) ) {
            for( item &it : here.i_at( p ) ) {
                if( tem_uso( it ) ) {
                    r.push_back( montar( item_location( map_cursor( p ), &it ), _d( "chão · " ) + direcao( ( p - eu ).xy() ) ) );
                }
            }
        }
    }
    // Ligados primeiro; depois por categoria e nome.
    std::stable_sort( r.begin(), r.end(), []( const util & a, const util & b ) {
        if( a.ligado != b.ligado ) {
            return a.ligado;
        }
        if( a.categoria != b.categoria ) {
            return localized_compare( a.categoria, b.categoria );
        }
        return localized_compare( a.nome, b.nome );
    } );
    return r;
}

struct pedido_uso {
    item_location loc;
    std::string metodo;
};

class usar_janela : public cataimgui::window
{
    public:
        explicit usar_janela( std::vector<util> lista ) :
            cataimgui::window( _d( "Usar" ), ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                               ImGuiWindowFlags_NoNavFocus ), itens( std::move( lista ) ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "FILTER" );
            ctxt.register_action( "TEXT.CONFIRM" );
            ctxt.register_action( "TEXT.CLEAR" );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
        }

        input_context ctxt;
        bool filtrando = false;
        bool cancelado = false;
        std::optional<pedido_uso> pedido;

        void draw() override {
            const ui_estilo::escopo estilo( tema_usar );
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
            const std::vector<size_t> vis = visiveis();
            const int total = static_cast<int>( vis.size() );
            if( ch == KEY_ESCAPE ) {
                cancelado = true;
            } else if( ch == KEY_UP || numpad == '8' ) {
                marcada = total == 0 ? 0 : ( marcada + total - 1 ) % total;
                metodo = 0;
                rolar = true;
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                marcada = total == 0 ? 0 : ( marcada + 1 ) % total;
                metodo = 0;
                rolar = true;
            } else if( ch == KEY_LEFT || numpad == '4' ) {
                --metodo;
            } else if( ch == KEY_RIGHT || numpad == '6' ) {
                ++metodo;
            } else if( ch == ' ' || ch == '\n' || ch == '\r' || ch == KEY_ENTER || numpad == '5' ) {
                if( marcada < total ) {
                    usar( vis[marcada] );
                }
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.86f, 0.86f };
        }

        void draw_controls() override {
            ImGui::PushStyleColor( ImGuiCol_Text, tema_usar.texto_claro );
            ImGui::TextUnformatted( _d( "O que você quer usar?" ) );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ui_estilo::suave( _d( "ferramentas, luzes, aparelhos e remédios de aplicar" ) );
            draw_filter( ctxt, filtrando );
            ImGui::Spacing();
            const std::vector<size_t> vis = visiveis();
            if( !vis.empty() ) {
                marcada = std::clamp( marcada, 0, static_cast<int>( vis.size() ) - 1 );
            }
            const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 1.8f;
            ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, ImVec2( 10.0f, 0.0f ) );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            if( ImGui::BeginTable( "colunas", 2, ImGuiTableFlags_Resizable ) ) {
                ImGui::TableSetupColumn( _d( "Lista" ), ImGuiTableColumnFlags_WidthStretch, 0.58f );
                ImGui::TableSetupColumn( _d( "Detalhes" ), ImGuiTableColumnFlags_WidthStretch, 0.42f );
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex( 0 );
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 10.0f, 8.0f ) );
                if( ImGui::BeginChild( "lista", ImVec2( 0, altura ), ImGuiChildFlags_Borders |
                                       ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                    desenhar_lista( vis );
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::TableSetColumnIndex( 1 );
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 18.0f, 16.0f ) );
                if( ImGui::BeginChild( "detalhes", ImVec2( 0, altura ), ImGuiChildFlags_Borders |
                                       ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
                    if( !vis.empty() ) {
                        desenhar_detalhes( vis[marcada] );
                    }
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::EndTable();
            }
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( _d( "Setas ou 8/2: escolher  ·  4/6: escolher o uso  ·  Enter, Espaço ou 5: usar  ·  "
                                "clique duplo: usar  ·  %s: buscar  ·  Esc: fechar" ), ctxt.get_desc( "FILTER" ).c_str() );
            ImGui::PopStyleColor();
        }

    private:
        std::vector<util> itens;
        int marcada = 0;
        int metodo = 0;
        bool rolar = false;

        void usar( size_t i ) {
            const util &u = itens[i];
            std::string m;
            if( !u.usos.empty() ) {
                const int n = static_cast<int>( u.usos.size() );
                m = u.usos[( ( metodo % n ) + n ) % n].id;
            }
            pedido = pedido_uso{ u.loc, m };
        }

        std::vector<size_t> visiveis() {
            std::vector<size_t> r;
            const std::string filtro = get_filter();
            for( size_t i = 0; i < itens.size(); ++i ) {
                if( filtro.empty() || lcmatch( itens[i].nome, filtro ) || lcmatch( itens[i].categoria, filtro ) ) {
                    r.push_back( i );
                }
            }
            return r;
        }

        void desenhar_lista( const std::vector<size_t> &vis ) {
            if( vis.empty() ) {
                ui_estilo::suave( _d( "Nada para usar com você nem no chão em volta." ) );
                return;
            }
            const float alt_linha = std::max( ImGui::GetTextLineHeight() * 2.0f + 12.0f, lado_icone + 14.0f );
            ImDrawList *dl = ImGui::GetWindowDrawList();
            std::string cabecalho;
            for( size_t k = 0; k < vis.size(); ++k ) {
                const util &u = itens[vis[k]];
                const std::string grupo = u.ligado ? std::string( _d( "Ligados agora" ) ) : u.categoria;
                if( grupo != cabecalho ) {
                    if( !cabecalho.empty() ) {
                        ImGui::Spacing();
                    }
                    ImGui::PushStyleColor( ImGuiCol_Text, tema_usar.texto_claro );
                    ImGui::TextUnformatted( grupo.c_str() );
                    ImGui::PopStyleColor();
                    cabecalho = grupo;
                }
                ImGui::PushID( static_cast<int>( vis[k] ) );
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float largura = ImGui::GetContentRegionAvail().x;
                const ImVec2 b( a.x + largura, a.y + alt_linha - 3.0f );
                ImGui::InvisibleButton( "linha", ImVec2( largura, alt_linha ) );
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                if( ImGui::IsItemHovered() && ( delta.x != 0.0f || delta.y != 0.0f ) && marcada != static_cast<int>( k ) ) {
                    marcada = static_cast<int>( k );
                    metodo = 0;
                }
                if( ImGui::IsItemClicked( ImGuiMouseButton_Left ) ) {
                    marcada = static_cast<int>( k );
                    if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) ) {
                        usar( vis[k] );
                    }
                }
                const bool eh = static_cast<int>( k ) == marcada;
                dl->AddRectFilled( a, b, ImGui::GetColorU32( eh ? tema_usar.fundo_suave : ImVec4( 1, 1, 1, 0.025f ) ), 6.0f );
                dl->AddRect( a, b, ImGui::GetColorU32( eh ? tema_usar.destaque_claro : ui_estilo::cor_borda ), 6.0f );
                if( eh && rolar ) {
                    ImGui::SetScrollHereY( 0.5f );
                }
                const ImVec2 centro( a.x + 10.0f + lado_icone * 0.5f, ( a.y + b.y ) * 0.5f );
                if( !ui_estilo::sprite_do_tipo( u.tipo, u.variante, centro, lado_icone, dl ) ) {
                    dl->AddRectFilled( ImVec2( centro.x - 7.0f, centro.y - 7.0f ), ImVec2( centro.x + 7.0f, centro.y + 7.0f ),
                                       ImGui::GetColorU32( tema_usar.destaque_claro ), 3.0f );
                }
                const float x = centro.x + lado_icone * 0.5f + 10.0f;
                const float y1 = a.y + 6.0f;
                const float y2 = y1 + ImGui::GetTextLineHeight() + 2.0f;
                const ImVec2 t_onde = ImGui::CalcTextSize( u.onde.c_str() );
                const float x_onde = b.x - 10.0f - t_onde.x;
                dl->AddText( ImVec2( x_onde, y1 ), ImGui::GetColorU32( ui_estilo::cor_suave ), u.onde.c_str() );
                const float lim = std::max( x + 20.0f, x_onde - 12.0f );
                ImGui::RenderTextEllipsis( dl, ImVec2( x, y1 ), ImVec2( lim, y1 + ImGui::GetTextLineHeight() ), lim, lim,
                                           u.nome.c_str(), nullptr, nullptr );
                // Linha 2: os usos, em pílulas.
                float xe = x;
                for( const uso &m : u.usos ) {
                    const ImVec2 t = ImGui::CalcTextSize( m.nome.c_str() );
                    if( xe + t.x + 16.0f > b.x - 10.0f ) {
                        break;
                    }
                    const ImVec2 pa( xe, y2 - 1.0f );
                    const ImVec2 pb( xe + t.x + 14.0f, y2 + t.y + 1.0f );
                    dl->AddRectFilled( pa, pb, ImGui::GetColorU32( tema_usar.fundo_suave ), ( pb.y - pa.y ) * 0.5f );
                    dl->AddText( ImVec2( xe + 7.0f, y2 ), ImGui::GetColorU32( tema_usar.texto_claro ), m.nome.c_str() );
                    xe = pb.x + 6.0f;
                }
                ImGui::PopID();
            }
            rolar = false;
        }

        void desenhar_detalhes( size_t i ) {
            const util &u = itens[i];
            const ImVec2 c = ImGui::GetCursorScreenPos();
            ui_estilo::sprite_do_tipo( u.tipo, u.variante, ImVec2( c.x + 20.0f, c.y + 20.0f ), 40.0f );
            ImGui::Indent( 52.0f );
            ImGui::PushStyleColor( ImGuiCol_Text, tema_usar.texto_claro );
            ImGui::SetWindowFontScale( 1.25f );
            ImGui::TextWrapped( "%s", u.nome.c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            ui_estilo::suave( ( u.onde + ( u.ligado ? _d( "  ·  ligado" ) : "" ) ).c_str() );
            ImGui::Unindent( 52.0f );
            ImGui::Spacing();
            if( !u.descricao.empty() ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextWrapped( "%s", u.descricao.c_str() );
                ImGui::PopStyleColor();
                ImGui::Spacing();
            }
            ui_estilo::suave( u.usos.size() > 1 ? _d( "O que fazer (4/6 trocam):" ) : _d( "O que fazer:" ) );
            const int n = static_cast<int>( u.usos.size() );
            for( int k = 0; k < n; ++k ) {
                ImGui::PushID( k );
                const bool escolhido = ( ( metodo % n ) + n ) % n == k;
                const std::string rot = u.usos[k].nome;
                bool clicou = false;
                if( escolhido ) {
                    clicou = ui_estilo::botao_principal( rot.c_str(), tema_usar );
                } else {
                    clicou = ui_estilo::botao_secundario( rot.c_str() );
                }
                if( clicou ) {
                    metodo = k;
                    usar( i );
                }
                ImGui::PopID();
            }
        }
};

} // namespace

void usar_ui::abrir( bool reaberta )
{
    avatar &u = get_avatar();
    std::vector<util> lista = juntar( u );
    if( lista.empty() ) {
        if( !reaberta ) {
            popup( _d( "Você não tem nada para usar, e não há nada por perto." ) );
        }
        return;
    }
    std::optional<pedido_uso> pedido;
    {
        usar_janela janela( std::move( lista ) );
        while( true ) {
            ui_manager::redraw();
            if( janela.pedido || janela.cancelado ) {
                break;
            }
            const std::string acao = janela.ctxt.handle_input();
            if( janela.pedido || janela.cancelado || !janela.get_is_open() ) {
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
        pedido = janela.pedido;
    }
    if( !pedido ) {
        return;
    }
    item_location loc = pedido->loc;
    avatar_action::use_item( u, loc, pedido->metodo );
    uistate.open_menu = []() {
        usar_ui::abrir( true );
    };
}
