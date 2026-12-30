#include "ui_menu_mapa.h"
#include "traducao_doug.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vpart_position.h"

#include <imgui/imgui.h>
#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_imgui.h"
#include "character.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "input.h"
#include "input_context.h"
#include "item.h"
#include "iexamine.h"
#include "item_location.h"
#include "map.h"
#include "monster.h"
#include "npc.h"
#include "output.h"
#include "point.h"
#include "string_formatter.h"
#include "ui_construcao.h"
#include "activity_actor_definitions.h"
#include "game.h"
#include "itype.h"
#include "mapdata.h"
#include "messages.h"
#include "uistate.h"
#include "ui_estilo.h"
#include "ui_manager.h"

// Fora do namespace anônimo: a variável é definida em sdltiles.cpp.
#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

using menu_mapa_ui::escolha;

const ImVec4 &cor_texto_suave = ui_estilo::cor_suave;

struct opcao {
    escolha qual;
    std::string rotulo;
};

// Se o número veio do teclado numérico, devolve o código dele (keycode::kp_N);
// senão, devolve a tecla como veio. Com a entrada de texto ativa o jogo recebe
// só o caractere ("2"), então olhamos qual tecla física o SDL viu por último.
static int tecla_do_numpad( int ch )
{
#if defined(TILES)
    if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
        return keycode::kp_1 + ( ch - '1' );
    }
    if( ch == '0' && nova_interface_ultima_tecla == keycode::kp_0 ) {
        return keycode::kp_0;
    }
#endif
    return ch;
}

class menu_janela : public cataimgui::window
{
    public:
        menu_janela( const std::string &titulo, std::vector<opcao> lista, const ImVec2 &onde ) :
            cataimgui::window( titulo, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize |
                               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                               // Sem a navegação própria do ImGui: ela tinha um destaque à parte e
                               // o Espaço ativava a opção dela, não a marcada pelo numpad.
                               ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus ),
            opcoes( std::move( lista ) ), posicao( onde ) {
            // Modo "keycode": assim o teclado numérico (8, 2, 5) é diferente dos números
            // de cima (1 a 9). As teclas são tratadas à mão em tecla().
            ctxt = input_context( "default", keyboard_mode::keycode );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "SEC_SELECT" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
        }

        input_context ctxt;
        bool escolhido = false;
        bool cancelado = false;
        escolha resultado = escolha::nada;

        // Clique do mouse, visto pelo jogo ("SELECT"): escolhe a opção sob o mouse,
        // ou fecha o menu se o clique foi fora dele. Não depende do ImGui saber
        // se a janela está sob o mouse, o que falhava no primeiro clique.
        void clique( const ImVec2 &m ) {
            const auto dentro_de = []( const ImVec2 & p, const ImVec2 & a, const ImVec2 & b ) {
                return p.x >= a.x && p.x <= b.x && p.y >= a.y && p.y <= b.y;
            };
            for( size_t i = 0; i < retangulos.size(); ++i ) {
                if( dentro_de( m, retangulos[i].first, retangulos[i].second ) ) {
                    if( i < opcoes.size() ) {
                        resultado = opcoes[i].qual;
                        escolhido = true;
                    } else {
                        cancelado = true;
                    }
                    return;
                }
            }
            if( !dentro_de( m, janela_min, janela_max ) ) {
                cancelado = true;
            }
        }

        // Teclado:
        //  - 1 a 9 (fileira de cima) escolhem a opção pelo número;
        //  - 8 e 2 do teclado numérico, ou as setas, marcam a opção de cima/de baixo;
        //  - Espaço, Enter ou 5 do teclado numérico confirmam a opção marcada;
        //  - Esc cancela.
        void tecla( int ch ) {
            ch = tecla_do_numpad( ch );
            const int total = static_cast<int>( opcoes.size() );
            if( total == 0 ) {
                cancelado = true;
                return;
            }
            switch( ch ) {
                case keycode::kp_8:
                case keycode::up:
                case keycode::kp_4:
                case keycode::left:
                    marcada = ( marcada + total - 1 ) % total;
                    return;
                case keycode::kp_2:
                case keycode::down:
                case keycode::kp_6:
                case keycode::right:
                    marcada = ( marcada + 1 ) % total;
                    return;
                case keycode::kp_5:
                case keycode::kp_enter:
                case ' ':
                case '\r':
                case '\n':
                    resultado = opcoes[static_cast<size_t>( marcada )].qual;
                    escolhido = true;
                    return;
                case 27:
                    cancelado = true;
                    return;
                default:
                    break;
            }
            const int indice = ch - '1';
            if( indice >= 0 && indice < total ) {
                resultado = opcoes[static_cast<size_t>( indice )].qual;
                escolhido = true;
            }
        }

        void draw() override {
            const ui_estilo::escopo estilo( ui_estilo::neutro );
            ImGui::PushStyleColor( ImGuiCol_WindowBg, ui_estilo::cor_cartao );
            // Um único destaque: a opção marcada (pelo teclado ou pelo mouse).
            // (O destaque é desenhado à mão em draw_controls; o ImGui não pinta nada.)
            const ImVec4 nada( 0.0f, 0.0f, 0.0f, 0.0f );
            ImGui::PushStyleColor( ImGuiCol_Header, nada );
            ImGui::PushStyleColor( ImGuiCol_HeaderHovered, nada );
            ImGui::PushStyleColor( ImGuiCol_HeaderActive, nada );
            ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( 8.0f, 4.0f ) );
            cataimgui::window::draw();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor( 4 );
        }

    protected:
        cataimgui::bounds get_bounds() override {
            // Perto do mouse, sem sair da tela. -1 na largura e altura: ajusta ao conteúdo.
            const ImVec2 tela = ImGui::GetMainViewport()->Size;
            const float x = std::min( posicao.x + 12.0f, tela.x - 460.0f );
            const float y = std::min( posicao.y, tela.y - 320.0f );
            return { std::max( x, 0.0f ), std::max( y, 0.0f ), -1.0f, -1.0f };
        }

        void draw_controls() override {
            retangulos.clear();
            janela_min = ImGui::GetWindowPos();
            janela_max = ImVec2( janela_min.x + ImGui::GetWindowSize().x, janela_min.y + ImGui::GetWindowSize().y );
            float largura = 300.0f;
            for( const opcao &o : opcoes ) {
                largura = std::max( largura, ImGui::CalcTextSize( o.rotulo.c_str() ).x + 48.0f );
            }
            for( size_t i = 0; i < opcoes.size(); ++i ) {
                ImGui::PushID( static_cast<int>( i ) );
                const std::string rotulo = string_format( "%d  %s", static_cast<int>( i ) + 1, opcoes[i].rotulo );
                const ImVec2 tamanho( largura, ImGui::GetTextLineHeight() + 10.0f );
                if( static_cast<int>( i ) == marcada ) {
                    const ImVec2 a = ImGui::GetCursorScreenPos();
                    ImGui::GetWindowDrawList()->AddRectFilled( ImVec2( a.x - 4.0f, a.y ),
                            ImVec2( a.x + tamanho.x + 4.0f, a.y + tamanho.y ),
                            ImGui::GetColorU32( ui_estilo::laranja.destaque ), 6.0f );
                }
                if( ImGui::Selectable( rotulo.c_str(), false, ImGuiSelectableFlags_None, tamanho ) ) {
                    resultado = opcoes[i].qual;
                    escolhido = true;
                }
                // Mexeu o mouse sobre uma opção: ela passa a ser a marcada.
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                if( ImGui::IsItemHovered() && ( delta.x != 0.0f || delta.y != 0.0f ) ) {
                    marcada = static_cast<int>( i );
                }
                retangulos.emplace_back( ImGui::GetItemRectMin(), ImGui::GetItemRectMax() );
                ImGui::PopID();
            }
            ImGui::Separator();
            ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
            if( ImGui::Selectable( _d( "Setas/8 2: marcar  ·  Espaço/5: escolher  ·  Esc: cancelar" ) ) ) {
                cancelado = true;
            }
            retangulos.emplace_back( ImGui::GetItemRectMin(), ImGui::GetItemRectMax() );
            ImGui::PopStyleColor();
        }

    private:
        std::vector<opcao> opcoes;
        int marcada = 0;   // opção destacada pelo teclado
        ImVec2 posicao;
        // Retângulo de cada opção na tela (o último é "Cancelar") e da janela.
        std::vector<std::pair<ImVec2, ImVec2>> retangulos;
        ImVec2 janela_min;
        ImVec2 janela_max;
};

} // namespace

// Há um corpo que pode se levantar de novo (zumbi caído) nesta casa?
static bool tem_zumbi_caido( map &here, const tripoint_bub_ms &p )
{
    for( const item &it : here.i_at( p ) ) {
        if( it.can_revive() ) {
            return true;
        }
    }
    return false;
}

// Mostra o quadro com `opcoes` e espera a escolha (escolha::nada = cancelado).
static menu_mapa_ui::escolha rodar_menu( const std::string &titulo, const std::vector<opcao> &opcoes,
        bool pelo_teclado )
{
    using menu_mapa_ui::escolha;
    escolha resultado = escolha::nada;
    // Pelo teclado não há mouse: o menu aparece ao lado do personagem (meio da tela).
    const ImVec2 onde = pelo_teclado ? ImVec2( ImGui::GetIO().DisplaySize.x * 0.5f + 40.0f,
                        ImGui::GetIO().DisplaySize.y * 0.4f ) : ImGui::GetIO().MousePos;
    menu_janela janela( titulo + "###menu_mapa", opcoes, onde );
    while( true ) {
        ui_manager::redraw();
        if( janela.escolhido || janela.cancelado ) {
            break;
        }
        const std::string acao = janela.ctxt.handle_input();
        if( janela.escolhido || janela.cancelado || !janela.get_is_open() ) {
            break;
        }
        if( acao == "SELECT" || acao == "SEC_SELECT" ) {
            janela.clique( ImGui::GetIO().MousePos );
            if( janela.escolhido || janela.cancelado ) {
                break;
            }
        }
        if( acao == "ANY_INPUT" ) {
            janela.tecla( janela.ctxt.get_raw_input().get_first_input() );
        }
    }
    if( janela.escolhido ) {
        resultado = janela.resultado;
    }
    return resultado;
}

// As opções do quadro para a casa `alvo` (e o título do quadro).

// Água (ou outra bebida) que dá para beber direto de `p`, sem risco de doença:
// a que está no chão/tanque ou a do próprio terreno. Devolve o item (cópia de um gole)
// e, se vier de um item no mapa, o ponteiro dele (para gastar).

// O primeiro item em progresso (fabricação deixada pela metade) na casa.
static item *fabricacao_em( const tripoint_bub_ms &p )
{
    for( item &it : get_map().i_at( p ) ) {
        if( it.is_craft() ) {
            return &it;
        }
    }
    return nullptr;
}

static std::string rotulo_continuar( const item &it )
{
    return string_format( _d( "Continuar fabricando %s (%d%%)" ), remove_color_tags( it.get_making().result_name() ),
                          static_cast<int>( it.item_counter / 100000 ) );
}

static std::optional<std::pair<item, item *>> fonte_de_bebida( const tripoint_bub_ms &p )
{
    map &here = get_map();
    avatar &u = get_avatar();
    const auto segura = [&u]( const item & it ) {
        return it.made_of( phase_id::LIQUID ) && it.is_comestible() && u.can_consume_as_is( it ) &&
               it.get_comestible()->contamination.empty() && it.get_comestible()->quench > 0;
    };
    for( item &it : here.i_at( p ) ) {
        if( segura( it ) ) {
            item gole = it;
            gole.charges = 1;
            return std::make_pair( gole, &it );
        }
    }
    if( here.has_flag( ter_furn_flag::TFLAG_LIQUID, p ) ) {
        item agua = here.liquid_from( p );
        if( !agua.is_null() && segura( agua ) ) {
            agua.charges = 1;
            return std::make_pair( agua, static_cast<item *>( nullptr ) );
        }
    }
    return std::nullopt;
}

static std::vector<opcao> montar_opcoes( const tripoint_bub_ms &alvo, std::string &titulo,
        bool atualizar_inventario )
{
    avatar &u = get_avatar();
    map &here = get_map();
    creature_tracker &criaturas = get_creature_tracker();

    const tripoint_bub_ms eu = u.pos_bub();
    const int distancia = square_dist( alvo.xy(), eu.xy() );
    const bool eh_aqui = distancia == 0 && alvo.z() == eu.z();
    const bool ao_lado = distancia <= 1 && alvo.z() == eu.z();
    const bool dentro = !here.is_outside( eu );

    std::vector<opcao> opcoes;

    npc *pessoa = criaturas.creature_at<npc>( alvo );
    monster *bicho = criaturas.creature_at<monster>( alvo );
    if( pessoa != nullptr && !u.sees( here, *pessoa ) ) {
        pessoa = nullptr;
    }
    if( bicho != nullptr && !u.sees( here, *bicho ) ) {
        bicho = nullptr;
    }

    if( eh_aqui ) {
        titulo = _d( "Você" );
        if( !u.in_vehicle ) {
            if( here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, alvo ) ) {
                opcoes.push_back( { escolha::descer, _d( "Descer" ) } );
            }
            if( here.has_flag( ter_furn_flag::TFLAG_GOES_UP, alvo ) ) {
                opcoes.push_back( { escolha::subir, _d( "Subir" ) } );
            }
        }
        if( tem_zumbi_caido( here, alvo ) ) {
            opcoes.push_back( { escolha::esmagar, _d( "Esmagar a cabeça do zumbi caído" ) } );
        }
        if( u.get_thirst() > 0 && fonte_de_bebida( alvo ) ) {
            opcoes.push_back( { escolha::beber_ate, _d( "Beber até matar a sede" ) } );
        }
        if( const item *em_progresso = fabricacao_em( alvo ) ) {
            opcoes.push_back( { escolha::continuar_fabricacao, rotulo_continuar( *em_progresso ) } );
        }
        opcoes.push_back( { escolha::inventario, _d( "Abrir o inventário" ) } );
        if( !here.i_at( alvo ).empty() && here.accessible_items( alvo ) ) {
            opcoes.push_back( { escolha::pegar, _d( "Pegar itens do chão" ) } );
        }
        opcoes.push_back( { escolha::examinar, _d( "Examinar este lugar" ) } );
    } else if( pessoa != nullptr ) {
        titulo = pessoa->get_name();
        if( ao_lado ) {
            opcoes.push_back( { escolha::interagir, _d( "Conversar, trocar, pedir…" ) } );
        } else {
            opcoes.push_back( { escolha::andar, _d( "Andar até " ) + pessoa->get_name() } );
        }
    } else if( bicho != nullptr ) {
        titulo = remove_color_tags( bicho->name() );
        if( ao_lado ) {
            opcoes.push_back( { escolha::atacar, _d( "Atacar corpo a corpo" ) } );
        }
        const item_location arma = u.get_wielded_item();
        if( arma && arma->is_gun() ) {
            opcoes.push_back( { escolha::atirar, _d( "Atirar" ) } );
        }
        if( u.sees( here, *bicho ) ) {
            opcoes.push_back( { escolha::arremessar, _d( "Arremessar algo nele…" ) } );
        }
        opcoes.push_back( { escolha::desenho_estranho, _d( "Este desenho ficou estranho" ) } );
    } else {
        titulo = remove_color_tags( here.name( alvo ) );
        // Peça de veículo (porta do carro…): o nome da peça, não o do chão embaixo dela.
        if( const optional_vpart_position vpp = here.veh_at( alvo ) ) {
            if( const std::optional<vpart_reference> porta = vpp->part_with_feature( VPFLAG_OPENABLE, true ) ) {
                titulo = remove_color_tags( porta->part().name( false ) );
            } else if( const std::optional<vpart_reference> mostrada = vpp->part_displayed() ) {
                titulo = remove_color_tags( mostrada->part().name( false ) );
            }
        }
        if( ao_lado ) {
            if( tem_zumbi_caido( here, alvo ) ) {
                titulo = _d( "Zumbi caído" );
                opcoes.push_back( { escolha::esmagar, _d( "Esmagar a cabeça (para não levantar)" ) } );
            }
            if( here.open_door( u, alvo, dentro, true ) ) {
                opcoes.push_back( { escolha::abrir_porta, _d( "Abrir" ) } );
            }
            if( here.close_door( alvo, dentro, true ) ) {
                opcoes.push_back( { escolha::fechar_porta, _d( "Fechar" ) } );
            }
            // Bancada ou local de artesanato: "Fabricar" direto, sem passar por "Examinar".
            const furn_id id_movel = here.furn( alvo );
            const furn_t &movel = id_movel.obj();
            const bool eh_bancada = here.has_furn( alvo ) &&
                                    ( movel.workbench || movel.has_examine( iexamine::workbench ) );
            if( eh_bancada ) {
                opcoes.push_back( { escolha::fabricar, _d( "Fabricar aqui…" ) } );
            }
            // Se o móvel tem ações próprias, diz que elas estão dentro de "Examinar".
            if( here.has_furn( alvo ) && movel.can_examine( alvo ) ) {
                opcoes.push_back( { escolha::examinar, eh_bancada ?
                                    _d( "Mais opções da bancada (recriar, trabalhar numa peça…)" ) :
                                    _d( "Examinar e usar " ) + movel.name() + "…"
                                  } );
            } else {
                opcoes.push_back( { escolha::examinar, _d( "Examinar" ) } );
            }
            if( u.get_thirst() > 0 && fonte_de_bebida( alvo ) ) {
                opcoes.push_back( { escolha::beber_ate, _d( "Beber até matar a sede" ) } );
            }
            if( const item *em_progresso = fabricacao_em( alvo ) ) {
                opcoes.push_back( { escolha::continuar_fabricacao, rotulo_continuar( *em_progresso ) } );
            }
            if( !here.i_at( alvo ).empty() && here.accessible_items( alvo ) ) {
                opcoes.push_back( { escolha::pegar, string_format( _d( "Pegar itens (%d)" ),
                                    static_cast<int>( here.i_at( alvo ).size() ) ) } );
            }
            if( const std::optional<std::string> cavar = construcao_ui::cavar_possivel( alvo,
                    atualizar_inventario ) ) {
                opcoes.push_back( { escolha::cavar, *cavar } );
            }
            if( !u.in_vehicle && !u.is_mounted() ) {
                opcoes.push_back( { escolha::construir, _d( "Construir aqui…" ) } );
            }
        } else {
            opcoes.push_back( { escolha::andar, _d( "Andar até aqui" ) } );
        }
    }
    opcoes.push_back( { escolha::olhar, _d( "Olhar com detalhes" ) } );
    return opcoes;
}

std::vector<menu_mapa_ui::acao_disponivel> menu_mapa_ui::acoes_em( const tripoint_bub_ms &alvo,
        bool atualizar_inventario )
{
    std::string titulo;
    std::vector<acao_disponivel> r;
    for( const opcao &o : montar_opcoes( alvo, titulo, atualizar_inventario ) ) {
        r.push_back( { o.qual, o.rotulo, titulo } );
    }
    return r;
}

menu_mapa_ui::escolha menu_mapa_ui::escolher( const tripoint_bub_ms &alvo, bool pelo_teclado )
{
    std::string titulo;
    const std::vector<opcao> opcoes = montar_opcoes( alvo, titulo, true );

    return rodar_menu( titulo, opcoes, pelo_teclado );
}

menu_mapa_ui::escolha menu_mapa_ui::perguntar( const std::string &titulo,
        const std::vector<std::pair<escolha, std::string>> &escolhas )
{
    std::vector<opcao> opcoes;
    for( const auto &e : escolhas ) {
        opcoes.push_back( { e.first, e.second } );
    }
    return rodar_menu( titulo, opcoes, true );
}

void menu_mapa_ui::beber_ate_matar_sede( const tripoint_bub_ms &fonte )
{
    avatar &u = get_avatar();
    if( u.get_thirst() <= 0 ) {
        add_msg( m_good, _d( "Você matou a sede." ) );
        return;
    }
    if( square_dist( u.pos_bub().xy(), fonte.xy() ) > 1 || u.pos_bub().z() != fonte.z() ) {
        return;
    }
    std::optional<std::pair<item, item *>> f = fonte_de_bebida( fonte );
    if( !f ) {
        add_msg( m_info, _d( "Acabou o que beber aí." ) );
        return;
    }
    const ret_val<edible_rating> pode = u.will_eat( f->first, false );
    if( !pode.success() ) {
        add_msg( m_info, _d( "Você parou de beber: %s" ), pode.str() );
        return;
    }
    u.assign_activity( consume_activity_actor( f->first ) );
    if( f->second != nullptr ) {
        item *origem = f->second;
        origem->charges--;
        if( origem->charges <= 0 ) {
            get_map().i_rem( fonte, origem );
        }
    }
    // Quando terminar o gole, bebe outro (se não aparecer perigo).
    uistate.open_menu = [fonte]() {
        if( g->is_hostile_nearby() != nullptr ) {
            add_msg( m_warning, _d( "Você parou de beber: tem perigo por perto." ) );
            return;
        }
        menu_mapa_ui::beber_ate_matar_sede( fonte );
    };
}

void menu_mapa_ui::continuar_fabricacao( const tripoint_bub_ms &onde )
{
    avatar &u = get_avatar();
    item *it = fabricacao_em( onde );
    if( it == nullptr ) {
        add_msg( m_info, _d( "Não tem nada em progresso aí." ) );
        return;
    }
    if( u.cant_do_mounted() || !u.can_continue_craft( *it ) ) {
        return;
    }
    const recipe &rec = it->get_making();
    if( !u.has_recipe( &rec ) ) {
        add_msg( m_info, _d( "Você não conhece a receita de %s, então não consegue continuar." ), rec.result_name() );
        return;
    }
    add_msg( m_info, _d( "Você volta a trabalhar em %s." ), rec.result_name() );
    item_location loc( map_cursor( onde ), it );
    u.assign_activity( craft_activity_actor( loc, false ) );
}
