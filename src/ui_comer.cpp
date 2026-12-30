#include "ui_comer.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <string>
#include <vector>

#include "avatar.h"
#include "avatar_action.h"
#include "calendar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "display.h"
#include "input.h"
#include "input_context.h"
#include "item.h"
#include "itype.h"
#include "map.h"
#include "localized_comparator.h"
#include "map_selector.h"
#include "output.h"
#include "ret_val.h"
#include "stomach.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_manager.h"
#include "uistate.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

const ui_estilo::tema &tema_comer = ui_estilo::ambar;
constexpr float lado_icone = 24.0f;

enum class categoria { tudo, comida, bebida, remedio };

struct opcao {
    item_location loc;
    std::string nome;
    std::string onde;
    std::string tipo;
    std::string variante;
    int quantidade = 1;
    categoria cat = categoria::comida;
    bool pode = true;
    std::string motivo;          // por que não dá agora
    int kcal = 0;
    int sede = 0;
    int alegria = 0;
    bool estraga = false;
    time_duration falta_estragar = 0_turns;
    bool estragado = false;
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

bool consumivel( const item &it )
{
    return it.is_comestible() || it.is_medical_tool();
}

opcao montar( avatar &u, const item_location &loc, const std::string &onde )
{
    const item &it = *loc;
    opcao o;
    o.loc = loc;
    o.nome = remove_color_tags( it.tname( 1, false ) );
    o.onde = onde;
    o.tipo = it.typeId().str();
    o.variante = it.has_itype_variant() ? it.itype_variant().id : std::string();
    o.quantidade = it.count();
    if( it.is_medication() || it.is_medical_tool() ) {
        o.cat = categoria::remedio;
    } else if( it.made_of( phase_id::LIQUID ) ) {
        o.cat = categoria::bebida;
    } else {
        o.cat = categoria::comida;
    }
    if( it.is_comestible() ) {
        const ret_val<edible_rating> r = u.will_eat( it, false );
        o.pode = r.success();
        o.motivo = remove_color_tags( r.str() );
        o.kcal = u.compute_effective_nutrients( it ).kcal();
        o.sede = it.get_comestible() ? it.get_comestible()->quench : 0;
        o.alegria = u.fun_for( it ).first;
    }
    if( it.is_frozen_liquid() ) {
        o.pode = false;
        o.motivo = _d( "congelado" );
    }
    o.estraga = it.goes_bad();
    o.estragado = it.rotten();
    if( o.estraga && !o.estragado ) {
        o.falta_estragar = it.get_shelf_life() - it.get_rot();
    }
    o.descricao = remove_color_tags( it.type->description.translated() );
    return o;
}

// O que você carrega e o que está no chão (e dentro de recipientes no chão) em volta.
std::vector<opcao> juntar( avatar &u )
{
    std::vector<opcao> r;
    for( item_location &loc : u.all_items_loc() ) {
        if( loc && !loc->is_null() && consumivel( *loc ) ) {
            std::string onde = _d( "com você" );
            if( loc.has_parent() ) {
                onde = remove_color_tags( loc.parent_item()->tname( 1, false ) );
            }
            r.push_back( montar( u, loc, onde ) );
        }
    }
    map &here = get_map();
    const tripoint_bub_ms eu = u.pos_bub();
    for( const tripoint_bub_ms &p : here.points_in_radius( eu, 1 ) ) {
        if( !here.inbounds( p ) || !u.sees( here, p ) ) {
            continue;
        }
        const std::string onde = _d( "chão · " ) + direcao( ( p - eu ).xy() );
        // Cofre trancado e outros móveis lacrados: não dá para mexer no que está dentro.
        if( here.accessible_items( p ) ) {
            for( item &it : here.i_at( p ) ) {
                item_location loc( map_cursor( p ), &it );
                if( consumivel( it ) ) {
                    r.push_back( montar( u, loc, onde ) );
                }
                for( item *dentro : it.all_items_top( pocket_type::CONTAINER ) ) {
                    if( dentro != nullptr && consumivel( *dentro ) ) {
                        r.push_back( montar( u, item_location( loc, dentro ), onde ) );
                    }
                }
            }
        }
    }
    // O que dá para consumir primeiro; entre isso, o que estraga antes; depois o nome.
    std::stable_sort( r.begin(), r.end(), []( const opcao & a, const opcao & b ) {
        if( a.pode != b.pode ) {
            return a.pode;
        }
        if( a.estraga != b.estraga ) {
            return a.estraga;
        }
        if( a.estraga && a.falta_estragar != b.falta_estragar ) {
            return a.falta_estragar < b.falta_estragar;
        }
        return localized_compare( a.nome, b.nome );
    } );
    return r;
}

std::string tempo_curto( const time_duration &t )
{
    return to_string_clipped( t );
}

class comer_janela : public cataimgui::window
{
    public:
        comer_janela( avatar &personagem, std::vector<opcao> lista ) :
            cataimgui::window( _d( "Comer e beber" ), ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                               ImGuiWindowFlags_NoNavFocus ),
            u( personagem ), opcoes( std::move( lista ) ) {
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
        std::optional<size_t> escolhido;

        void draw() override {
            const ui_estilo::escopo estilo( tema_comer );
            cataimgui::window::draw();
        }

        item_location resultado() const {
            return escolhido ? opcoes[*escolhido].loc : item_location();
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
                rolar = true;
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                marcada = total == 0 ? 0 : ( marcada + 1 ) % total;
                rolar = true;
            } else if( ch == '\t' || ch == KEY_RIGHT || numpad == '6' ) {
                cat = static_cast<categoria>( ( static_cast<int>( cat ) + 1 ) % 4 );
                marcada = 0;
            } else if( ch == KEY_BTAB || ch == KEY_LEFT || numpad == '4' ) {
                cat = static_cast<categoria>( ( static_cast<int>( cat ) + 3 ) % 4 );
                marcada = 0;
            } else if( ch == ' ' || ch == '\n' || ch == '\r' || ch == KEY_ENTER || numpad == '5' ) {
                if( marcada < total ) {
                    confirmar( vis[marcada] );
                }
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.86f, 0.86f };
        }

        void draw_controls() override {
            ImGui::PushStyleColor( ImGuiCol_Text, tema_comer.texto_claro );
            ImGui::TextUnformatted( _d( "O que você quer comer ou beber?" ) );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            desenhar_estado();
            ImGui::Spacing();
            desenhar_categorias();
            ImGui::SameLine( 0.0f, 16.0f );
            draw_filter( ctxt, filtrando );
            ImGui::Spacing();

            const std::vector<size_t> vis = visiveis();
            if( !vis.empty() ) {
                marcada = std::clamp( marcada, 0, static_cast<int>( vis.size() ) - 1 );
            }
            const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 1.8f;
            ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, ImVec2( 10.0f, 0.0f ) );
            if( ImGui::BeginTable( "colunas", 2, ImGuiTableFlags_Resizable ) ) {
                ImGui::TableSetupColumn( _d( "Lista" ), ImGuiTableColumnFlags_WidthStretch, 0.6f );
                ImGui::TableSetupColumn( _d( "Detalhes" ), ImGuiTableColumnFlags_WidthStretch, 0.4f );
                ImGui::TableNextRow();
                ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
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
                ImGui::PopStyleColor();
                ImGui::EndTable();
            }
            ImGui::PopStyleVar();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( _d( "Setas ou 8/2: escolher  ·  4/6 ou Tab: categoria  ·  Enter, Espaço ou 5: consumir  ·  "
                                "clique duplo: consumir  ·  %s: buscar  ·  Esc: fechar" ), ctxt.get_desc( "FILTER" ).c_str() );
            ImGui::PopStyleColor();
        }

    private:
        avatar &u;
        std::vector<opcao> opcoes;
        categoria cat = categoria::tudo;
        int marcada = 0;
        bool rolar = false;

        void confirmar( size_t i ) {
            if( opcoes[i].pode ) {
                escolhido = i;
            }
        }

        std::vector<size_t> visiveis() {
            std::vector<size_t> r;
            const std::string filtro = get_filter();
            for( size_t i = 0; i < opcoes.size(); ++i ) {
                const opcao &o = opcoes[i];
                if( cat != categoria::tudo && o.cat != cat ) {
                    continue;
                }
                if( !filtro.empty() && !lcmatch( o.nome, filtro ) ) {
                    continue;
                }
                r.push_back( i );
            }
            return r;
        }

        // Fome e sede agora, em pílulas (verde = tudo bem).
        void desenhar_estado() {
            const auto pil = []( const std::pair<std::string, nc_color> &tc, const char *se_vazio ) {
                std::string s = remove_color_tags( tc.first );
                const bool ok = s.empty() || tc.second == c_green || tc.second == c_light_green ||
                                tc.second == c_white;
                if( s.empty() ) {
                    s = se_vazio;
                }
                ImGui::SameLine( 0.0f, 8.0f );
                ui_estilo::pilula( s.c_str(), ok ? ui_estilo::cor_tem_fundo : ui_estilo::cor_falta_fundo,
                                   ok ? ui_estilo::cor_tem : ui_estilo::cor_falta );
            };
            pil( display::hunger_text_color( u ), _d( "sem fome" ) );
            pil( display::thirst_text_color( u ), _d( "sem sede" ) );
        }

        void desenhar_categorias() {
            const char *nomes[] = { _d( "Tudo" ), _d( "Comida" ), _d( "Bebida" ), _d( "Remédios" ) };
            for( int i = 0; i < 4; ++i ) {
                int n = 0;
                for( const opcao &o : opcoes ) {
                    if( i == 0 || static_cast<int>( o.cat ) == i ) {
                        ++n;
                    }
                }
                const bool ativa = static_cast<int>( cat ) == i;
                ImGui::PushStyleColor( ImGuiCol_Button, ativa ? tema_comer.destaque : ui_estilo::cor_cartao_claro );
                ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ativa ? tema_comer.destaque_hover : tema_comer.fundo_suave );
                ImGui::PushStyleColor( ImGuiCol_Text, ativa ? ImVec4( 1, 1, 1, 1 ) : ui_estilo::cor_texto );
                ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, 999.0f );
                ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 12.0f, 4.0f ) );
                const std::string rot = string_format( "%s (%d)###cat%d", nomes[i], n, i );
                if( i > 0 ) {
                    ImGui::SameLine( 0.0f, 6.0f );
                }
                if( ImGui::Button( rot.c_str() ) ) {
                    cat = static_cast<categoria>( i );
                    marcada = 0;
                }
                ImGui::PopStyleVar( 2 );
                ImGui::PopStyleColor( 3 );
            }
        }

        // Etiquetas curtas de uma opção: "+20 sede", "450 kcal", "estraga em 2 dias".
        static std::vector<std::pair<std::string, ImVec4>> etiquetas( const opcao &o ) {
            std::vector<std::pair<std::string, ImVec4>> r;
            const ImVec4 azul( 0.36f, 0.72f, 0.86f, 1.0f );
            if( o.sede > 0 ) {
                r.emplace_back( string_format( _d( "sede -%d" ), o.sede ), azul );
            }
            if( o.kcal > 0 ) {
                r.emplace_back( string_format( _d( "%d kcal" ), o.kcal ), ui_estilo::cor_texto );
            }
            if( o.alegria > 0 ) {
                r.emplace_back( string_format( _d( "alegria +%d" ), o.alegria ), ui_estilo::cor_tem );
            } else if( o.alegria < 0 ) {
                r.emplace_back( string_format( _d( "alegria %d" ), o.alegria ), ui_estilo::cor_falta );
            }
            if( o.estragado ) {
                r.emplace_back( _d( "estragado" ), ui_estilo::cor_falta );
            } else if( o.estraga && o.falta_estragar < 3_days ) {
                r.emplace_back( _d( "estraga em " ) + tempo_curto( o.falta_estragar ), ImVec4( 0.94f, 0.62f, 0.15f, 1.0f ) );
            }
            return r;
        }

        void desenhar_lista( const std::vector<size_t> &vis ) {
            if( vis.empty() ) {
                ui_estilo::suave( _d( "Nada para comer ou beber aqui." ) );
                return;
            }
            const float alt_linha = std::max( ImGui::GetTextLineHeight() * 2.0f + 12.0f, lado_icone + 14.0f );
            ImDrawList *dl = ImGui::GetWindowDrawList();
            bool cabecalho_nao_da = false;
            for( size_t k = 0; k < vis.size(); ++k ) {
                const opcao &o = opcoes[vis[k]];
                if( !o.pode && !cabecalho_nao_da ) {
                    cabecalho_nao_da = true;
                    ImGui::Spacing();
                    ui_estilo::suave( _d( "Não dá para consumir agora" ) );
                }
                ImGui::PushID( static_cast<int>( vis[k] ) );
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float largura = ImGui::GetContentRegionAvail().x;
                const ImVec2 b( a.x + largura, a.y + alt_linha );
                ImGui::InvisibleButton( "linha", ImVec2( largura, alt_linha ) );
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                if( ImGui::IsItemHovered() && ( delta.x != 0.0f || delta.y != 0.0f ) ) {
                    marcada = static_cast<int>( k );
                }
                if( ImGui::IsItemClicked( ImGuiMouseButton_Left ) ) {
                    marcada = static_cast<int>( k );
                    if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) ) {
                        confirmar( vis[k] );
                    }
                }
                const bool eh_marcada = static_cast<int>( k ) == marcada;
                dl->AddRectFilled( a, ImVec2( b.x, b.y - 3.0f ), ImGui::GetColorU32( eh_marcada ? tema_comer.fundo_suave :
                                   ImVec4( 1, 1, 1, 0.025f ) ), 6.0f );
                dl->AddRect( a, ImVec2( b.x, b.y - 3.0f ), ImGui::GetColorU32( eh_marcada ? tema_comer.destaque_claro :
                             ui_estilo::cor_borda ), 6.0f );
                if( eh_marcada && rolar ) {
                    ImGui::SetScrollHereY( 0.5f );
                }
                const ImVec2 centro( a.x + 10.0f + lado_icone * 0.5f, a.y + ( alt_linha - 3.0f ) * 0.5f );
                if( !ui_estilo::sprite_do_tipo( o.tipo, o.variante, centro, lado_icone, dl ) ) {
                    dl->AddRectFilled( ImVec2( centro.x - 7.0f, centro.y - 7.0f ), ImVec2( centro.x + 7.0f, centro.y + 7.0f ),
                                       ImGui::GetColorU32( tema_comer.destaque_claro ), 3.0f );
                }
                const float x = centro.x + lado_icone * 0.5f + 10.0f;
                const float y1 = a.y + 6.0f;
                const float y2 = y1 + ImGui::GetTextLineHeight() + 2.0f;
                // Linha 1: nome (×N) e onde está.
                std::string nome = o.nome;
                if( o.quantidade > 1 ) {
                    nome += string_format( "  ×%d", o.quantidade );
                }
                const ImVec2 t_onde = ImGui::CalcTextSize( o.onde.c_str() );
                const float x_onde = b.x - 10.0f - t_onde.x;
                dl->AddText( ImVec2( x_onde, y1 ), ImGui::GetColorU32( ui_estilo::cor_suave ), o.onde.c_str() );
                ImGui::PushStyleColor( ImGuiCol_Text, o.pode ? ui_estilo::cor_texto : ui_estilo::cor_suave );
                const float lim = std::max( x + 20.0f, x_onde - 12.0f );
                ImGui::RenderTextEllipsis( dl, ImVec2( x, y1 ), ImVec2( lim, y1 + ImGui::GetTextLineHeight() ), lim, lim,
                                           nome.c_str(), nullptr, nullptr );
                ImGui::PopStyleColor();
                // Linha 2: etiquetas, ou o motivo de não dar.
                float xe = x;
                if( !o.pode ) {
                    const std::string m = o.motivo.empty() ? std::string( _d( "não dá agora" ) ) : o.motivo;
                    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                    ImGui::RenderTextEllipsis( dl, ImVec2( xe, y2 ), ImVec2( b.x - 10.0f, y2 + ImGui::GetTextLineHeight() ),
                                               b.x - 10.0f, b.x - 10.0f, m.c_str(), nullptr, nullptr );
                    ImGui::PopStyleColor();
                } else {
                    for( const auto &e : etiquetas( o ) ) {
                        const ImVec2 t = ImGui::CalcTextSize( e.first.c_str() );
                        if( xe + t.x + 16.0f > b.x - 10.0f ) {
                            break;
                        }
                        const ImVec2 pa( xe, y2 - 1.0f );
                        const ImVec2 pb( xe + t.x + 14.0f, y2 + t.y + 1.0f );
                        dl->AddRectFilled( pa, pb, ImGui::GetColorU32( ImVec4( e.second.x, e.second.y, e.second.z, 0.16f ) ),
                                           ( pb.y - pa.y ) * 0.5f );
                        dl->AddText( ImVec2( xe + 7.0f, y2 ), ImGui::GetColorU32( e.second ), e.first.c_str() );
                        xe = pb.x + 6.0f;
                    }
                }
                ImGui::PopID();
            }
            rolar = false;
        }

        void desenhar_detalhes( size_t i ) {
            const opcao &o = opcoes[i];
            const ImVec2 c = ImGui::GetCursorScreenPos();
            ui_estilo::sprite_do_tipo( o.tipo, o.variante, ImVec2( c.x + 20.0f, c.y + 20.0f ), 40.0f );
            ImGui::Indent( 52.0f );
            ImGui::PushStyleColor( ImGuiCol_Text, tema_comer.texto_claro );
            ImGui::SetWindowFontScale( 1.3f );
            ImGui::TextWrapped( "%s", o.nome.c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            ui_estilo::suave( o.onde.c_str() );
            ImGui::Unindent( 52.0f );
            ImGui::Spacing();
            if( !o.pode ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                ImGui::TextWrapped( _d( "Não dá agora: %s" ), o.motivo.empty() ? "—" : o.motivo.c_str() );
                ImGui::PopStyleColor();
                ImGui::Spacing();
            }
            const auto linha = []( const char *rotulo, const std::string & valor, const ImVec4 & cor ) {
                ui_estilo::suave( rotulo );
                ImGui::SameLine( 150.0f );
                ImGui::PushStyleColor( ImGuiCol_Text, cor );
                ImGui::TextUnformatted( valor.c_str() );
                ImGui::PopStyleColor();
            };
            if( o.kcal > 0 ) {
                linha( _d( "Fome" ), string_format( _d( "%d kcal" ), o.kcal ), ui_estilo::cor_texto );
            }
            if( o.sede != 0 ) {
                linha( _d( "Sede" ), string_format( "%+d", -o.sede ), ImVec4( 0.36f, 0.72f, 0.86f, 1.0f ) );
            }
            if( o.alegria != 0 ) {
                linha( _d( "Alegria" ), string_format( "%+d", o.alegria ), o.alegria > 0 ? ui_estilo::cor_tem : ui_estilo::cor_falta );
            }
            if( o.estragado ) {
                linha( _d( "Validade" ), _d( "estragado" ), ui_estilo::cor_falta );
            } else if( o.estraga ) {
                linha( _d( "Validade" ), _d( "estraga em " ) + tempo_curto( o.falta_estragar ), ui_estilo::cor_texto );
            } else {
                linha( _d( "Validade" ), _d( "não estraga" ), ui_estilo::cor_suave );
            }
            if( !o.descricao.empty() ) {
                ImGui::Spacing();
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextWrapped( "%s", o.descricao.c_str() );
                ImGui::PopStyleColor();
            }
            ImGui::Spacing();
            ImGui::Spacing();
            const char *verbo = o.cat == categoria::bebida ? _d( "Beber" ) : o.cat == categoria::remedio ? _d( "Tomar / usar" ) :
                                _d( "Comer" );
            ImGui::BeginDisabled( !o.pode );
            if( ui_estilo::botao_principal( verbo, tema_comer ) ) {
                confirmar( i );
            }
            ImGui::EndDisabled();
        }
};

} // namespace

item_location comer_ui::escolher( bool reaberta )
{
    avatar &u = get_avatar();
    std::vector<opcao> lista = juntar( u );
    if( lista.empty() ) {
        if( !reaberta ) {
            popup( _d( "Você não tem nada para comer ou beber, e não há nada por perto." ) );
        }
        return item_location();
    }
    comer_janela janela( u, std::move( lista ) );
    while( true ) {
        ui_manager::redraw();
        if( janela.escolhido || janela.cancelado ) {
            break;
        }
        const std::string acao = janela.ctxt.handle_input();
        if( janela.escolhido || janela.cancelado || !janela.get_is_open() ) {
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
    return janela.resultado();
}

void comer_ui::abrir( bool reaberta )
{
    const item_location escolha = escolher( reaberta );
    if( !escolha ) {
        return;
    }
    avatar_action::eat_or_use( get_avatar(), escolha );
    // Quando terminar de comer/beber, a tela volta (feche com Esc).
    uistate.open_menu = []() {
        comer_ui::abrir( true );
    };
}
