#include "ui_troca.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include "avatar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "clzones.h"
#include "input.h"
#include "input_context.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "localized_comparator.h"
#include "map.h"
#include "map_selector.h"
#include "npc.h"
#include "npctrade.h"
#include "npctrade_utils.h"
#include "options.h"
#include "output.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_manager.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vpart_position.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

const ui_estilo::tema &tema_troca = ui_estilo::esmeralda;
constexpr float lado_icone = 24.0f;

struct linha {
    std::vector<item_location> locs;   // itens iguais juntos (cada um conta 1)
    bool por_carga = false;            // munição, moedas…: uma posição, várias cargas
    int maximo = 0;
    int escolhido = 0;
    std::string nome;
    std::string onde;
    std::string tipo;
    std::string variante;
    std::string negado;                // por que não dá para trocar este
    int preco_unidade = 0;
};

std::string onde_esta( const item_location &loc, const Character &dono )
{
    if( loc.has_parent() ) {
        return remove_color_tags( loc.parent_item()->tname( 1, false ) );
    }
    if( loc.where() == item_location::type::map || loc.where() == item_location::type::vehicle ) {
        return _d( "no chão" );
    }
    if( dono.is_wielding( *loc ) ) {
        return _d( "na mão" );
    }
    if( dono.is_worn( *loc ) ) {
        return _d( "vestindo" );
    }
    return std::string();
}

// Junta os itens de um lado da troca em linhas.
std::vector<linha> montar( std::vector<item_location> todos, Character &dono, Character &outro )
{
    const trade_preset preset( dono, outro );
    std::vector<linha> r;
    std::map<std::string, size_t> grupos;
    for( item_location &loc : todos ) {
        if( !loc || loc->is_null() || !preset.is_shown( loc ) ) {
            continue;
        }
        const item &it = *loc;
        const int preco = npc_trading::trading_price( outro, dono, { loc, 1 } );
        const std::string onde = onde_esta( loc, dono );
        if( !it.count_by_charges() ) {
            const std::string chave = it.typeId().str() + "|" + it.tname( 1 ) + "|" + onde + "|" +
                                      std::to_string( preco ) + "|" +
                                      ( loc.has_parent() ? std::to_string( reinterpret_cast<uintptr_t>( loc.parent_item().get_item() ) ) :
                                        std::string() ) + "|" + std::to_string( it.is_container_empty() ? 0 : 1 );
            const auto achou = grupos.find( chave );
            if( achou != grupos.end() && it.is_container_empty() ) {
                linha &l = r[achou->second];
                l.locs.push_back( loc );
                l.maximo++;
                continue;
            }
            grupos.emplace( chave, r.size() );
        }
        linha l;
        l.locs.push_back( loc );
        l.por_carga = it.count_by_charges();
        l.maximo = l.por_carga ? std::max( 1, it.charges ) : 1;
        l.nome = remove_color_tags( it.display_name( 1 ) );
        l.onde = onde;
        l.tipo = it.typeId().str();
        l.variante = it.has_itype_variant() ? it.itype_variant().id : std::string();
        l.negado = remove_color_tags( preset.get_denial( loc ) );
        l.preco_unidade = preco;
        r.push_back( l );
    }
    // Primeiro o que dá para trocar; depois por nome. Vestido e na mão no fim.
    std::stable_sort( r.begin(), r.end(), []( const linha & a, const linha & b ) {
        if( a.negado.empty() != b.negado.empty() ) {
            return a.negado.empty();
        }
        const bool a_fim = a.onde == _d( "vestindo" ) || a.onde == _d( "na mão" );
        const bool b_fim = b.onde == _d( "vestindo" ) || b.onde == _d( "na mão" );
        if( a_fim != b_fim ) {
            return !a_fim;
        }
        return localized_compare( a.nome, b.nome );
    } );
    return r;
}

std::vector<item_location> itens_no_chao( Character &dono, int raio )
{
    std::vector<item_location> r;
    map &here = get_map();
    for( const tripoint_bub_ms &p : here.points_in_radius( dono.pos_bub(), raio ) ) {
        if( !here.inbounds( p ) ) {
            continue;
        }
        for( item &it : here.i_at( p ) ) {
            r.emplace_back( map_cursor( p ), &it );
        }
    }
    return r;
}

class troca_janela : public cataimgui::window
{
    public:
        troca_janela( avatar &voce, npc &np, int custo, const std::string &titulo ) :
            cataimgui::window( _d( "Troca" ), ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                               ImGuiWindowFlags_NoNavFocus ), u( voce ), outro( np ), titulo_troca( titulo ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );

            // Lado do NPC: o que ele carrega, e o estoque (lojistas) ou o chão em volta.
            std::vector<item_location> dele = np.all_items_loc();
            if( np.is_shopkeeper() ) {
                add_fallback_zone( np );
                zone_manager &zmgr = zone_manager::get_manager();
                const std::unordered_set<tripoint_bub_ms> pontos =
                    zmgr.get_point_set_loot( np.pos_abs(), PICKUP_RANGE, np.get_fac_id() );
                map &here = get_map();
                for( const tripoint_bub_ms &pt : pontos ) {
                    for( item &it : here.i_at( pt ) ) {
                        dele.emplace_back( map_cursor( pt ), &it );
                    }
                    if( const std::optional<vpart_reference> ovp = here.veh_at( pt ).cargo() ) {
                        for( item &it : ovp->items() ) {
                            dele.emplace_back( vehicle_cursor( ovp->vehicle(), ovp->part_index() ), &it );
                        }
                    }
                }
            } else if( !np.is_player_ally() ) {
                for( item_location &l : itens_no_chao( np, 1 ) ) {
                    dele.push_back( l );
                }
            }
            lados[0] = montar( dele, np, voce );
            std::vector<item_location> meus = voce.all_items_loc();
            for( item_location &l : itens_no_chao( voce, 1 ) ) {
                meus.push_back( l );
            }
            lados[1] = montar( meus, voce, np );

            de_graca = np.will_exchange_items_freely();
            custo_base = de_graca ? 0 : np.op_of_u.owed - custo;
            banco = voce.cash;
            recalcular();
        }

        input_context ctxt;
        bool pronto = false;
        trade_ui::trade_result_t resultado;

        void draw() override {
            const ui_estilo::escopo estilo( tema_troca );
            cataimgui::window::draw();
        }

        void tecla( int ch ) {
            int numpad = 0;
#if defined(TILES)
            if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
                numpad = ch;
            }
#endif
            std::vector<linha> &l = lados[coluna];
            const int total = static_cast<int>( l.size() );
            if( ch == KEY_ESCAPE ) {
                pronto = true;
            } else if( ch == KEY_UP || numpad == '8' ) {
                marcada[coluna] = total == 0 ? 0 : ( marcada[coluna] + total - 1 ) % total;
                rolar = true;
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                marcada[coluna] = total == 0 ? 0 : ( marcada[coluna] + 1 ) % total;
                rolar = true;
            } else if( ch == KEY_LEFT || ch == KEY_RIGHT || numpad == '4' || numpad == '6' || ch == '\t' ) {
                coluna = 1 - coluna;
                rolar = true;
            } else if( ch == ' ' || numpad == '5' ) {
                if( marcada[coluna] < total ) {
                    linha &x = l[marcada[coluna]];
                    definir( x, x.escolhido > 0 ? 0 : x.maximo );
                }
            } else if( ch == '+' || ch == '=' ) {
                if( marcada[coluna] < total ) {
                    definir( l[marcada[coluna]], l[marcada[coluna]].escolhido + 1 );
                }
            } else if( ch == '-' ) {
                if( marcada[coluna] < total ) {
                    definir( l[marcada[coluna]], l[marcada[coluna]].escolhido - 1 );
                }
            } else if( ch == 'e' || ch == 'E' ) {
                equilibrar();
            } else if( ch == '\n' || ch == '\r' || ch == KEY_ENTER ) {
                confirmar();
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.92f, 0.9f };
        }

        void draw_controls() override {
            cabecalho();
            const float alt = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() * 1.4f -
                              ImGui::GetTextLineHeightWithSpacing() * 1.4f;
            const float meia = ( ImGui::GetContentRegionAvail().x - 10.0f ) * 0.5f;
            coluna_de_itens( 0, meia, alt );
            ImGui::SameLine( 0.0f, 10.0f );
            coluna_de_itens( 1, meia, alt );
            rodape();
        }

    private:
        avatar &u;
        npc &outro;
        std::string titulo_troca;
        std::vector<linha> lados[2];
        int marcada[2] = { 0, 0 };
        int coluna = 0;
        bool rolar = false;
        bool de_graca = false;
        int custo_base = 0;
        int saldo = 0;
        int banco = 0;
        int delta_banco = 0;
        int valor[2] = { 0, 0 };
        std::string aviso;

        // Algum "pai" (bolsa onde está) já foi escolhido inteiro?
        bool dentro_de_escolhido( const linha &l, const std::set<const item *> &escolhidos ) const {
            item_location p = l.locs.front();
            while( p.has_parent() ) {
                p = p.parent_item();
                if( escolhidos.count( p.get_item() ) ) {
                    return true;
                }
            }
            return false;
        }

        std::set<const item *> escolhidos( int lado ) const {
            std::set<const item *> r;
            for( const linha &l : lados[lado] ) {
                const int n = l.por_carga ? ( l.escolhido > 0 ? 1 : 0 ) : l.escolhido;
                for( int k = 0; k < n && k < static_cast<int>( l.locs.size() ); ++k ) {
                    r.insert( l.locs[k].get_item() );
                }
            }
            return r;
        }

        trade_selector::select_t selecao( int lado ) const {
            trade_selector::select_t r;
            const std::set<const item *> pais = escolhidos( lado );
            for( const linha &l : lados[lado] ) {
                if( l.escolhido <= 0 || dentro_de_escolhido( l, pais ) ) {
                    continue;
                }
                if( l.por_carga ) {
                    r.emplace_back( l.locs.front(), l.escolhido );
                } else {
                    for( int k = 0; k < l.escolhido && k < static_cast<int>( l.locs.size() ); ++k ) {
                        r.emplace_back( l.locs[k], 1 );
                    }
                }
            }
            return r;
        }

        void recalcular() {
            for( int lado = 0; lado < 2; ++lado ) {
                valor[lado] = 0;
                Character &dono = lado == 0 ? static_cast<Character &>( outro ) : static_cast<Character &>( u );
                Character &comprador = lado == 0 ? static_cast<Character &>( u ) : static_cast<Character &>( outro );
                for( const trade_selector::entry_t &e : selecao( lado ) ) {
                    valor[lado] += npc_trading::trading_price( comprador, dono, e );
                }
            }
            if( !de_graca ) {
                saldo = custo_base + valor[1] - valor[0] + delta_banco;
            }
            aviso.clear();
        }

        void definir( linha &l, int n ) {
            if( !l.negado.empty() ) {
                aviso = l.negado;
                return;
            }
            const bool antes = l.escolhido > 0;
            l.escolhido = std::clamp( n, 0, l.maximo );
            recalcular();
            // Bolsa ou roupa com coisas dentro: tudo vai junto. Avisa.
            const item &it = *l.locs.front();
            if( !antes && l.escolhido > 0 && !it.is_container_empty() ) {
                const int n_dentro = static_cast<int>( it.all_items_top( pocket_type::CONTAINER ).size() );
                if( n_dentro > 0 ) {
                    aviso = string_format( _d( "Atenção: %s vai com tudo o que está dentro (%d %s)." ),
                                           l.nome, n_dentro, n_dentro == 1 ? _d( "item" ) : _d( "itens" ) );
                }
            }
        }

        // Escolhe a quantidade do item marcado que deixa a troca o mais perto de zero.
        void equilibrar() {
            std::vector<linha> &l = lados[coluna];
            if( marcada[coluna] >= static_cast<int>( l.size() ) || de_graca ) {
                return;
            }
            linha &x = l[marcada[coluna]];
            if( !x.negado.empty() || x.preco_unidade <= 0 ) {
                return;
            }
            // Coluna do NPC: pegar mais dele reduz o saldo; coluna sua: dar mais aumenta.
            const int sinal = coluna == 1 ? 1 : -1;
            if( ( sinal > 0 && saldo >= 0 ) || ( sinal < 0 && saldo <= 0 ) ) {
                aviso = coluna == 1 ? _d( "A troca já está a seu favor." ) : _d( "Não sobra crédito para pegar mais." );
                return;
            }
            const double falta = -static_cast<double>( saldo ) * sinal;
            const int extra = sinal > 0 ? static_cast<int>( std::ceil( falta / x.preco_unidade ) ) :
                              static_cast<int>( std::floor( falta / x.preco_unidade ) );
            definir( x, x.escolhido + extra );
        }

        void usar_banco() {
            if( !get_option<bool>( "CAPITALISM" ) ) {
                return;
            }
            banco += delta_banco;
            delta_banco = -( saldo - delta_banco );
            if( delta_banco > 0 ) {
                delta_banco = std::clamp( delta_banco, 0, banco );
            }
            banco -= delta_banco;
            recalcular();
        }

        bool aceita() const {
            return npc_trading::npc_will_accept_trade( outro, saldo );
        }

        void confirmar() {
            if( !aceita() ) {
                aviso = outro.max_credit_extended() == 0 ?
                        string_format( _d( "%s quer mais do que isso." ), outro.get_name() ) :
                        string_format( _d( "%s só aceita ficar devendo até %s." ), outro.get_name(),
                                       format_money( outro.max_credit_extended() ) );
                return;
            }
            const trade_selector::select_t meus = selecao( 1 );
            if( !outro.is_shopkeeper() && !npc_trading::npc_can_fit_items( outro, meus ) ) {
                aviso = string_format( _d( "%s não tem onde guardar o que você está dando." ), outro.get_name() );
                return;
            }
            if( npc_trading::calc_npc_owes_you( outro, saldo ) < saldo ) {
                if( !query_yn( _( "I'm never going to be able to pay you back for all that.  The most I'm "
                                  "willing to owe you is %s.\n\nContinue with trade?" ),
                               format_money( outro.max_willing_to_owe() ) ) ) {
                    return;
                }
            }
            resultado = { true, saldo, delta_banco, valor[1], valor[0], meus, selecao( 0 ) };
            pronto = true;
        }

        void cabecalho() {
            ImGui::PushStyleColor( ImGuiCol_Text, tema_troca.texto_claro );
            ImGui::SetWindowFontScale( 1.2f );
            ImGui::TextUnformatted( remove_color_tags( titulo_troca ).c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ui_estilo::suave( ( _d( "com " ) + outro.get_name() ).c_str() );

            ui_estilo::comecar_cartao( "saldo", false, tema_troca );
            if( de_graca ) {
                ImGui::PushStyleColor( ImGuiCol_Text, tema_troca.destaque_claro );
                ImGui::TextUnformatted( _d( "Troca livre" ) );
                ImGui::PopStyleColor();
                ImGui::SameLine();
                ui_estilo::suave( string_format( _d( "%s divide as coisas com você sem cobrar." ), outro.get_name() ).c_str() );
            } else {
                const bool ok = aceita();
                ImGui::BeginGroup();
                ui_estilo::suave( _d( "Você dá" ) );
                ImGui::Text( "%s", format_money( valor[1] ).c_str() );
                ImGui::EndGroup();
                ImGui::SameLine( 0.0f, 30.0f );
                ImGui::BeginGroup();
                ui_estilo::suave( _d( "Você recebe" ) );
                ImGui::Text( "%s", format_money( valor[0] ).c_str() );
                ImGui::EndGroup();
                ImGui::SameLine( 0.0f, 30.0f );
                ImGui::BeginGroup();
                ui_estilo::suave( saldo >= 0 ? _d( "Seu crédito" ) : _d( "Sua dívida" ) );
                ImGui::PushStyleColor( ImGuiCol_Text, ok ? tema_troca.destaque_claro : ui_estilo::cor_falta );
                ImGui::SetWindowFontScale( 1.2f );
                ImGui::Text( "%s", format_money( std::abs( saldo ) ).c_str() );
                ImGui::SetWindowFontScale( 1.0f );
                ImGui::PopStyleColor();
                ImGui::EndGroup();
                ImGui::SameLine( 0.0f, 30.0f );
                ImGui::BeginGroup();
                ui_estilo::suave( _d( "Situação" ) );
                if( ok ) {
                    ImGui::PushStyleColor( ImGuiCol_Text, tema_troca.destaque_claro );
                    ImGui::TextUnformatted( string_format( _d( "%s aceita" ), outro.get_name() ).c_str() );
                } else {
                    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                    const int falta = -( saldo + outro.max_credit_extended() );
                    ImGui::TextUnformatted( string_format( _d( "falta oferecer %s" ), format_money( falta ) ).c_str() );
                }
                ImGui::PopStyleColor();
                ImGui::EndGroup();
                if( outro.max_credit_extended() > 0 ) {
                    ImGui::SameLine( 0.0f, 30.0f );
                    ImGui::BeginGroup();
                    ui_estilo::suave( _d( "Fiado até" ) );
                    ImGui::Text( "%s", format_money( outro.max_credit_extended() ).c_str() );
                    ImGui::EndGroup();
                }
                if( get_option<bool>( "CAPITALISM" ) ) {
                    ImGui::SameLine( 0.0f, 30.0f );
                    ImGui::BeginGroup();
                    ui_estilo::suave( _d( "No banco" ) );
                    ImGui::Text( "%s", format_money( banco ).c_str() );
                    ImGui::EndGroup();
                    ImGui::SameLine( 0.0f, 12.0f );
                    if( ui_estilo::botao_secundario( _d( "Acertar com o banco" ), ImVec2( 180.0f, 0.0f ) ) ) {
                        usar_banco();
                    }
                }
            }
            ui_estilo::terminar_cartao();
        }

        void coluna_de_itens( int lado, float largura, float altura ) {
            ImGui::BeginGroup();
            ImGui::PushStyleColor( ImGuiCol_Text, coluna == lado ? tema_troca.texto_claro : ui_estilo::cor_suave );
            ImGui::TextUnformatted( lado == 0 ? string_format( _d( "%s oferece" ), outro.get_name() ).c_str() :
                                    _d( "Você oferece" ) );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ui_estilo::suave( format_money( valor[lado] ).c_str() );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            ImGui::PushStyleColor( ImGuiCol_Border, coluna == lado ? tema_troca.destaque : ui_estilo::cor_borda );
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 8.0f, 6.0f ) );
            ImGui::PushID( lado );
            if( ImGui::BeginChild( "lista", ImVec2( largura, altura ), ImGuiChildFlags_Borders |
                                   ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                linhas( lado );
            }
            ImGui::EndChild();
            ImGui::PopID();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor( 2 );
            ImGui::EndGroup();
        }

        void linhas( int lado ) {
            std::vector<linha> &l = lados[lado];
            if( l.empty() ) {
                ui_estilo::suave( lado == 0 ? _d( "Nada para trocar." ) : _d( "Você não tem nada que dê para trocar." ) );
                return;
            }
            const std::set<const item *> pais = escolhidos( lado );
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float alt_linha = std::max( ImGui::GetTextLineHeight() + 14.0f, lado_icone + 8.0f );
            for( size_t k = 0; k < l.size(); ++k ) {
                linha &x = l[k];
                ImGui::PushID( static_cast<int>( k ) );
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float largura = ImGui::GetContentRegionAvail().x;
                const ImVec2 b( a.x + largura, a.y + alt_linha - 2.0f );
                const bool eh = coluna == lado && static_cast<int>( k ) == marcada[lado];
                const bool negado = !x.negado.empty();
                const bool no_pai = !negado && dentro_de_escolhido( x, pais );
                ImGui::InvisibleButton( "linha", ImVec2( largura - 120.0f, alt_linha ) );
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                if( ImGui::IsItemHovered() && ( delta.x != 0.0f || delta.y != 0.0f ) ) {
                    coluna = lado;
                    marcada[lado] = static_cast<int>( k );
                }
                if( ImGui::IsItemClicked( ImGuiMouseButton_Left ) ) {
                    coluna = lado;
                    marcada[lado] = static_cast<int>( k );
                    definir( x, x.escolhido > 0 ? 0 : x.maximo );
                }
                if( ImGui::IsItemHovered() && ( negado || no_pai ) ) {
                    ImGui::SetTooltip( "%s", negado ? x.negado.c_str() : _d( "Já vai junto com a bolsa onde está." ) );
                }
                if( eh && rolar ) {
                    ImGui::SetScrollHereY( 0.5f );
                }
                const bool tem = x.escolhido > 0 && !no_pai;
                dl->AddRectFilled( a, b, ImGui::GetColorU32( tem ? tema_troca.fundo_suave :
                                   eh ? ui_estilo::cor_cartao_claro : ImVec4( 1, 1, 1, 0.02f ) ), 6.0f );
                if( eh ) {
                    dl->AddRect( a, b, ImGui::GetColorU32( tema_troca.destaque_claro ), 6.0f );
                }
                // Caixinha.
                const float cy = ( a.y + b.y ) * 0.5f;
                const ImVec2 ca( a.x + 8.0f, cy - 7.0f );
                const ImVec2 cb( a.x + 22.0f, cy + 7.0f );
                dl->AddRect( ca, cb, ImGui::GetColorU32( negado ? ui_estilo::cor_apagado : ui_estilo::cor_suave ), 3.0f );
                if( tem ) {
                    dl->AddRectFilled( ImVec2( ca.x + 3.0f, ca.y + 3.0f ), ImVec2( cb.x - 3.0f, cb.y - 3.0f ),
                                       ImGui::GetColorU32( tema_troca.destaque_claro ), 2.0f );
                }
                const ImVec2 centro( a.x + 30.0f + lado_icone * 0.5f, cy );
                ui_estilo::sprite_do_tipo( x.tipo, x.variante, centro, lado_icone, dl );
                const float x_txt = centro.x + lado_icone * 0.5f + 8.0f;
                const float y_txt = cy - ImGui::GetTextLineHeight() * 0.5f;
                // Preço e onde à direita (antes da quantidade).
                const std::string preco = format_money( x.preco_unidade * std::max( 1, x.escolhido ) );
                const float x_qtd = b.x - 112.0f;
                const ImVec2 tp = ImGui::CalcTextSize( preco.c_str() );
                dl->AddText( ImVec2( x_qtd - 10.0f - tp.x, y_txt ),
                             ImGui::GetColorU32( tem ? tema_troca.texto_claro : ui_estilo::cor_suave ), preco.c_str() );
                float lim = x_qtd - 20.0f - tp.x;
                if( !x.onde.empty() ) {
                    // "Onde está" ocupa no máximo um terço da linha; o nome tem prioridade.
                    const float l_onde = std::min( ImGui::CalcTextSize( x.onde.c_str() ).x, ( lim - x_txt ) * 0.35f );
                    const float xo = lim - l_onde;
                    if( l_onde > 30.0f ) {
                        ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_apagado );
                        ImGui::RenderTextEllipsis( dl, ImVec2( xo, y_txt ), ImVec2( lim, y_txt + ImGui::GetTextLineHeight() ),
                                                   lim, lim, x.onde.c_str(), nullptr, nullptr );
                        ImGui::PopStyleColor();
                        lim = xo - 10.0f;
                    }
                }
                std::string nome = x.nome;
                if( x.maximo > 1 ) {
                    nome += string_format( "  ×%d", x.maximo );
                }
                ImGui::PushStyleColor( ImGuiCol_Text, negado || no_pai ? ui_estilo::cor_apagado : ui_estilo::cor_texto );
                ImGui::RenderTextEllipsis( dl, ImVec2( x_txt, y_txt ), ImVec2( lim, y_txt + ImGui::GetTextLineHeight() ),
                                           lim, lim, nome.c_str(), nullptr, nullptr );
                ImGui::PopStyleColor();
                // Quantidade: - n +
                ImGui::SameLine( 0.0f, 0.0f );
                ImGui::SetCursorScreenPos( ImVec2( x_qtd, a.y + ( alt_linha - ImGui::GetFrameHeight() ) * 0.5f ) );
                if( x.maximo > 1 && !negado ) {
                    if( ImGui::SmallButton( "-" ) ) {
                        coluna = lado;
                        marcada[lado] = static_cast<int>( k );
                        definir( x, x.escolhido - 1 );
                    }
                    ImGui::SameLine( 0.0f, 4.0f );
                    const std::string q = string_format( "%d/%d", x.escolhido, x.maximo );
                    ImGui::TextUnformatted( q.c_str() );
                    ImGui::SameLine( 0.0f, 4.0f );
                    if( ImGui::SmallButton( "+" ) ) {
                        coluna = lado;
                        marcada[lado] = static_cast<int>( k );
                        definir( x, x.escolhido + 1 );
                    }
                } else {
                    ImGui::Dummy( ImVec2( 1.0f, 1.0f ) );
                }
                ImGui::SetCursorScreenPos( ImVec2( a.x, a.y + alt_linha ) );
                ImGui::Dummy( ImVec2( 0.0f, 0.0f ) );
                ImGui::PopID();
            }
            if( coluna == lado ) {
                rolar = false;
            }
        }

        void rodape() {
            if( !aviso.empty() ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                ImGui::TextWrapped( "%s", aviso.c_str() );
                ImGui::PopStyleColor();
            } else {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextWrapped( "%s", _d( "Clique ou Espaço/5: marcar  ·  -/+: quantidade  ·  4/6 ou Tab: trocar de lado  ·  "
                                    "E: equilibrar com o item marcado  ·  Enter: trocar  ·  Esc: cancelar" ) );
                ImGui::PopStyleColor();
            }
            const bool tem_algo = !selecao( 0 ).empty() || !selecao( 1 ).empty();
            ImGui::BeginDisabled( !tem_algo );
            if( ui_estilo::botao_principal( _d( "Trocar" ), tema_troca, ImVec2( 200.0f, 0.0f ) ) ) {
                confirmar();
            }
            ImGui::EndDisabled();
            ImGui::SameLine( 0.0f, 8.0f );
            ImGui::BeginDisabled( de_graca );
            if( ui_estilo::botao_secundario( _d( "Equilibrar com o item marcado" ), ImVec2( 260.0f, 0.0f ) ) ) {
                equilibrar();
            }
            ImGui::EndDisabled();
            ImGui::SameLine( 0.0f, 8.0f );
            if( ui_estilo::botao_secundario( _d( "Cancelar" ), ImVec2( 140.0f, 0.0f ) ) ) {
                pronto = true;
            }
        }
};

} // namespace

trade_ui::trade_result_t troca_ui::negociar( avatar &voce, npc &np, int custo, const std::string &titulo )
{
    troca_janela j( voce, np, custo, titulo );
    while( true ) {
        ui_manager::redraw();
        if( j.pronto ) {
            break;
        }
        const std::string acao = j.ctxt.handle_input();
        if( j.pronto || !j.get_is_open() ) {
            break;
        }
        if( acao == "ANY_INPUT" ) {
            j.tecla( j.ctxt.get_raw_input().get_first_input() );
        }
    }
    return j.resultado;
}
