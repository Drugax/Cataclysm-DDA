#include "ui_inventario.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "avatar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "color.h"
#include "coordinates.h"
#include "game.h"
#include "game_inventory.h"
#include "input_context.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "map.h"
#include "map_selector.h"
#include "output.h"
#include "pocket_type.h"
#include "point.h"
#include "string_formatter.h"
#include "translation.h"
#include "ui_manager.h"
#include "units.h"
#include "units_utility.h"
#include "uistate.h"

namespace
{

// Cor do modo inventário: azul-turquesa (a fabricação usará laranja).
const ImVec4 cor_fundo_titulo( 0.06f, 0.18f, 0.20f, 1.0f );
const ImVec4 cor_principal( 0.09f, 0.44f, 0.49f, 1.0f );
const ImVec4 cor_principal_clara( 0.17f, 0.70f, 0.76f, 1.0f );
const ImVec4 cor_hover( 0.12f, 0.55f, 0.60f, 1.0f );
const ImVec4 cor_texto_suave( 0.64f, 0.66f, 0.68f, 1.0f );

const char *const payload_item = "CDDA_NOVO_INV_ITEM";

enum class tipo_acao {
    menu_do_item,   // abre o menu clássico de ações do item (comer, vestir, ler...)
    guardar,        // coloca o item dentro de uma bolsa
    pegar,          // pega um item do chão ou de um móvel
    largar,         // larga um item carregado no chão
    inventario_classico
};

struct pedido_acao {
    tipo_acao tipo;
    item_location alvo;
    item_location destino;
};

// Nome curto da direção de um quadrado vizinho, em relação ao personagem.
std::string nome_direcao( const point_rel_ms &d )
{
    if( d.x() == 0 && d.y() == 0 ) {
        return "aqui";
    }
    static const char *const nomes[3][3] = {
        { "noroeste", "norte", "nordeste" },
        { "oeste", "aqui", "leste" },
        { "sudoeste", "sul", "sudeste" }
    };
    return nomes[d.y() + 1][d.x() + 1];
}

// Nome do item sem as marcações de cor do jogo (<color_...>), para textos simples.
std::string nome_limpo( const item &it )
{
    return remove_color_tags( it.display_name( it.count() ) );
}

class inventario_janela : public cataimgui::window
{
    public:
        explicit inventario_janela( avatar &personagem ) :
            cataimgui::window( "Inventário", ImGuiWindowFlags_NoCollapse ), u( personagem ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "QUIT" );
            ctxt.register_action( "FILTER" );
            ctxt.register_action( "RESET_FILTER" );
            ctxt.register_action( "TEXT.CONFIRM" );
            ctxt.register_action( "TEXT.CLEAR" );
            ctxt.register_action( "HELP_KEYBINDINGS" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
        }

        input_context ctxt;
        bool filtrando = false;
        std::optional<pedido_acao> pedido;

        void draw() override {
            ImGui::PushStyleColor( ImGuiCol_TitleBg, cor_fundo_titulo );
            ImGui::PushStyleColor( ImGuiCol_TitleBgActive, cor_fundo_titulo );
            ImGui::PushStyleColor( ImGuiCol_Border, cor_principal );
            ImGui::PushStyleColor( ImGuiCol_Header, cor_principal );
            ImGui::PushStyleColor( ImGuiCol_HeaderHovered, cor_hover );
            ImGui::PushStyleColor( ImGuiCol_HeaderActive, cor_principal_clara );
            ImGui::PushStyleColor( ImGuiCol_Button, cor_principal );
            ImGui::PushStyleColor( ImGuiCol_ButtonHovered, cor_hover );
            ImGui::PushStyleColor( ImGuiCol_PlotHistogram, cor_principal_clara );
            ImGui::PushStyleColor( ImGuiCol_DragDropTarget, cor_principal_clara );
            // A janela base se traz para a frente a cada quadro, o que esconderia
            // os menus suspensos (botão direito, "Guardar em…") e a prévia de
            // arrastar. Enquanto um deles estiver aberto, ela fica onde está.
            force_to_back = ImGui::IsPopupOpen( "", ImGuiPopupFlags_AnyPopupId |
                                                ImGuiPopupFlags_AnyPopupLevel ) ||
                            ImGui::GetDragDropPayload() != nullptr;
            cataimgui::window::draw();
            ImGui::PopStyleColor( 10 );
        }

    protected:
        cataimgui::bounds get_bounds() override {
            // Valores entre 0 e 1 são frações da tela; -1 centraliza.
            return { -1.0f, -1.0f, 0.92f, 0.88f };
        }

        void draw_controls() override {
            desenhar_topo();
            ImGui::Separator();
            if( ImGui::BeginTable( "colunas", 3,
                                   ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV ) ) {
                ImGui::TableSetupColumn( "Com você", ImGuiTableColumnFlags_WidthStretch, 0.42f );
                ImGui::TableSetupColumn( "Ao redor", ImGuiTableColumnFlags_WidthStretch, 0.33f );
                ImGui::TableSetupColumn( "Selecionado", ImGuiTableColumnFlags_WidthStretch, 0.25f );
                ImGui::TableNextRow();
                const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 3.0f;

                ImGui::TableSetColumnIndex( 0 );
                titulo_coluna( "Com você", "arraste itens para dentro das bolsas" );
                if( ImGui::BeginChild( "com_voce", ImVec2( 0, altura ) ) ) {
                    desenhar_com_voce();
                }
                ImGui::EndChild();

                ImGui::TableSetColumnIndex( 1 );
                titulo_coluna( "Ao redor", "o que está ao seu alcance" );
                if( ImGui::BeginChild( "ao_redor", ImVec2( 0, altura ) ) ) {
                    desenhar_ao_redor();
                }
                ImGui::EndChild();

                ImGui::TableSetColumnIndex( 2 );
                if( ImGui::BeginChild( "detalhes", ImVec2( 0, altura ) ) ) {
                    desenhar_detalhes();
                }
                ImGui::EndChild();
                ImGui::EndTable();
            }
            desenhar_menus_suspensos();
            ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
            ImGui::TextWrapped( "Arraste para guardar  ·  clique duplo: pegar ou ver ações  ·  "
                                "botão direito: menu do item  ·  %s filtra  ·  Esc fecha",
                                ctxt.get_desc( "FILTER" ).c_str() );
            ImGui::PopStyleColor();
        }

    private:
        avatar &u;
        item_location selecionado;
        item_location arrastando;
        int mostrados = 0;
        // Menus suspensos são abertos um quadro depois do clique: o jogo entrega
        // "apertar" e "soltar" do mouse no mesmo quadro, e o ImGui fecharia na
        // hora um menu aberto nesse mesmo quadro.
        item_location menu_alvo;
        bool menu_carregado = false;
        int menu_quadro = -1;
        item_location guardar_alvo;
        int guardar_quadro = -1;


        // ---------- partes da tela ----------

        // Menus suspensos e a prévia de arrastar são janelas próprias do ImGui.
        // No quadro em que abrem, a janela do inventário ainda se traz para a
        // frente e os cobre; por isso cada um se traz para a frente ao desenhar.
        static void trazer_para_frente() {
            ImGui::BringWindowToDisplayFront( ImGui::GetCurrentWindow() );
        }

        void desenhar_menus_suspensos() {
            const int quadro = ImGui::GetFrameCount();
            if( menu_quadro >= 0 && quadro > menu_quadro ) {
                ImGui::OpenPopup( "menu_item" );
                menu_quadro = -1;
            }
            if( ImGui::BeginPopup( "menu_item" ) ) {
                trazer_para_frente();
                if( menu_alvo ) {
                    menu_de_contexto( menu_alvo, menu_carregado );
                }
                ImGui::EndPopup();
            }
            if( guardar_quadro >= 0 && quadro > guardar_quadro ) {
                ImGui::OpenPopup( "guardar_em" );
                guardar_quadro = -1;
            }
            if( ImGui::BeginPopup( "guardar_em" ) ) {
                trazer_para_frente();
                if( guardar_alvo ) {
                    ImGui::TextUnformatted( "Guardar em:" );
                    ImGui::Separator();
                    lista_guardar_em( guardar_alvo );
                }
                ImGui::EndPopup();
            }
        }

        void titulo_coluna( const char *titulo, const char *dica ) {
            ImGui::TextUnformatted( titulo );
            ImGui::SameLine();
            ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
            ImGui::TextUnformatted( dica );
            ImGui::PopStyleColor();
            ImGui::Spacing();
        }

        void desenhar_topo() {
            const float peso = convert_weight( u.weight_carried() );
            const float peso_max = convert_weight( u.weight_capacity() );
            const float frac_peso = peso_max > 0 ? peso / peso_max : 0.0f;
            const std::string txt_peso = string_format( "Peso: %.1f de %.1f %s", peso, peso_max,
                                         weight_units() );
            ImGui::ProgressBar( frac_peso, ImVec2( 260, 0 ), txt_peso.c_str() );
            ImGui::SameLine();
            const units::volume vol = u.volume_carried();
            const units::volume vol_max = u.volume_capacity();
            const float frac_vol = vol_max > 0_ml ? static_cast<float>( units::to_milliliter( vol ) ) /
                                   static_cast<float>( units::to_milliliter( vol_max ) ) : 0.0f;
            const std::string txt_vol = string_format( "Volume: %s de %s %s", format_volume( vol ),
                                        format_volume( vol_max ), volume_units_abbr() );
            ImGui::ProgressBar( frac_vol, ImVec2( 260, 0 ), txt_vol.c_str() );
            ImGui::SameLine();
            if( ImGui::Button( "Inventário clássico" ) ) {
                pedido = pedido_acao{ tipo_acao::inventario_classico, item_location(), item_location() };
            }
            draw_filter( ctxt, filtrando );
        }

        void desenhar_com_voce() {
            item_location arma = u.get_wielded_item();
            if( arma ) {
                ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
                ImGui::TextUnformatted( "Na mão" );
                ImGui::PopStyleColor();
                desenhar_item( arma, true );
                ImGui::Spacing();
            }
            ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
            ImGui::TextUnformatted( "Vestindo e carregando" );
            ImGui::PopStyleColor();
            mostrados = 0;
            for( item_location &loc : u.top_items_loc() ) {
                desenhar_item( loc, true );
            }
            if( !get_filter().empty() && mostrados == 0 ) {
                ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
                ImGui::TextWrapped( "Nenhum item seu corresponde a \"%s\".", get_filter().c_str() );
                ImGui::PopStyleColor();
            }
        }

        void desenhar_ao_redor() {
            map &here = get_map();
            const tripoint_bub_ms centro = u.pos_bub();
            bool algo = false;
            for( int dy = -1; dy <= 1; ++dy ) {
                for( int dx = -1; dx <= 1; ++dx ) {
                    const tripoint_bub_ms p = centro + tripoint_rel_ms( dx, dy, 0 );
                    if( !here.inbounds( p ) || here.i_at( p ).empty() ) {
                        continue;
                    }
                    algo = true;
                    std::string titulo = here.has_furn( p ) ? here.furnname( p ) : std::string( "Chão" );
                    titulo += " (" + nome_direcao( point_rel_ms( dx, dy ) ) + ")";
                    ImGui::PushID( dy * 3 + dx );
                    if( ImGui::CollapsingHeader( titulo.c_str(), ImGuiTreeNodeFlags_DefaultOpen ) ) {
                        for( item &it : here.i_at( p ) ) {
                            desenhar_item( item_location( map_cursor( p ), &it ), false );
                        }
                    }
                    ImGui::PopID();
                }
            }
            if( !algo ) {
                ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
                ImGui::TextWrapped( "Nada no chão nem nos móveis ao seu redor." );
                ImGui::PopStyleColor();
            }
        }

        void desenhar_detalhes() {
            if( !selecionado ) {
                ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
                ImGui::TextWrapped( "Clique num item para ver detalhes e o que dá para fazer com ele." );
                ImGui::PopStyleColor();
                return;
            }
            const item &it = *selecionado;
            nc_color cor = it.color_in_inventory( &u );
            cataimgui::draw_colored_text( it.display_name( it.count() ), cor );
            ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
            ImGui::Text( "%.2f %s  ·  %s %s", convert_weight( it.weight() ), weight_units(),
                         format_volume( it.volume() ).c_str(), volume_units_abbr() );
            ImGui::TextUnformatted( onde_esta( selecionado ).c_str() );
            ImGui::PopStyleColor();
            ImGui::Spacing();
            ImGui::TextWrapped( "%s", it.type->description.translated().c_str() );
            ImGui::Spacing();

            // carrier() funciona também para itens dentro de bolsas (where() diria "container").
            const bool carregado = selecionado.carrier() != nullptr;
            const ImVec2 largura( -FLT_MIN, 0 );
            if( !carregado && ImGui::Button( "Pegar", largura ) ) {
                pedido = pedido_acao{ tipo_acao::pegar, selecionado, item_location() };
            }
            if( ImGui::Button( "Ações do item…", largura ) ) {
                pedido = pedido_acao{ tipo_acao::menu_do_item, selecionado, item_location() };
            }
            if( ImGui::Button( "Guardar em…", largura ) ) {
                guardar_alvo = selecionado;
                guardar_quadro = ImGui::GetFrameCount();
            }
            if( carregado && ImGui::Button( "Largar no chão", largura ) ) {
                pedido = pedido_acao{ tipo_acao::largar, selecionado, item_location() };
            }
        }

        // ---------- um item (e o que tem dentro dele) ----------

        void desenhar_item( item_location loc, bool carregado ) {
            if( !loc || !corresponde_ao_filtro( *loc ) ) {
                return;
            }
            item &it = *loc;
            ++mostrados;
            std::vector<item *> dentro;
            for( item *filho : it.all_items_top( pocket_type::CONTAINER ) ) {
                dentro.push_back( filho );
            }

            ImGui::PushID( loc.get_item() );
            ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth |
                                       ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
            if( dentro.empty() ) {
                flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
            } else if( carregado && !loc.has_parent() ) {
                flags |= ImGuiTreeNodeFlags_DefaultOpen;
            }
            if( selecionado && selecionado.get_item() == loc.get_item() ) {
                flags |= ImGuiTreeNodeFlags_Selected;
            }
            if( !get_filter().empty() && !dentro.empty() ) {
                // Com filtro ativo, abre as bolsas para mostrar o que foi encontrado.
                ImGui::SetNextItemOpen( true );
            }

            nc_color cor = it.color_in_inventory( &u );
            ImGui::PushStyleColor( ImGuiCol_Text, cataimgui::imvec4_from_color( cor ) );
            const bool aberto = ImGui::TreeNodeEx( "##item", flags, "%s", nome_limpo( it ).c_str() );
            ImGui::PopStyleColor();

            if( ImGui::IsItemClicked( ImGuiMouseButton_Left ) && !ImGui::IsItemToggledOpen() ) {
                selecionado = loc;
            }
            if( ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) &&
                dentro.empty() ) {
                pedido = pedido_acao{ carregado ? tipo_acao::menu_do_item : tipo_acao::pegar, loc, item_location() };
            }
            arrastar_e_soltar( loc );
            if( ImGui::IsItemHovered() && ImGui::IsMouseReleased( ImGuiMouseButton_Right ) ) {
                selecionado = loc;
                menu_alvo = loc;
                menu_carregado = carregado;
                menu_quadro = ImGui::GetFrameCount();
            }
            barra_de_ocupacao( it );

            if( aberto && !dentro.empty() ) {
                for( item *filho : dentro ) {
                    desenhar_item( item_location( loc, filho ), carregado );
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }

        void barra_de_ocupacao( const item &it ) {
            if( !it.is_container() ) {
                return;
            }
            const units::volume total = it.get_total_capacity();
            if( total <= 0_ml ) {
                return;
            }
            const float frac = static_cast<float>( units::to_milliliter( it.get_total_contained_volume() ) ) /
                               static_cast<float>( units::to_milliliter( total ) );
            ImGui::SameLine( ImGui::GetWindowWidth() - 70.0f - ImGui::GetStyle().WindowPadding.x * 2.0f );
            ImGui::ProgressBar( frac, ImVec2( 70, ImGui::GetTextLineHeight() * 0.6f ), "" );
        }

        void arrastar_e_soltar( const item_location &loc ) {
            if( ImGui::BeginDragDropSource() ) {
                arrastando = loc;
                const int nada = 0;
                ImGui::SetDragDropPayload( payload_item, &nada, sizeof( nada ) );
                trazer_para_frente();
                ImGui::Text( "%s", nome_limpo( *loc ).c_str() );
                ImGui::EndDragDropSource();
            }
            if( loc->is_container() && ImGui::BeginDragDropTarget() ) {
                if( arrastando && pode_guardar( arrastando, loc ) &&
                    ImGui::AcceptDragDropPayload( payload_item ) ) {
                    pedido = pedido_acao{ tipo_acao::guardar, arrastando, loc };
                }
                ImGui::EndDragDropTarget();
            }
        }

        void menu_de_contexto( const item_location &loc, bool carregado ) {
            ImGui::TextUnformatted( nome_limpo( *loc ).c_str() );
            ImGui::Separator();
            if( !carregado && ImGui::MenuItem( "Pegar" ) ) {
                pedido = pedido_acao{ tipo_acao::pegar, loc, item_location() };
            }
            if( ImGui::MenuItem( "Ações do item…" ) ) {
                pedido = pedido_acao{ tipo_acao::menu_do_item, loc, item_location() };
            }
            if( ImGui::BeginMenu( "Guardar em" ) ) {
                trazer_para_frente();
                lista_guardar_em( loc );
                ImGui::EndMenu();
            }
            if( carregado && ImGui::MenuItem( "Largar no chão" ) ) {
                pedido = pedido_acao{ tipo_acao::largar, loc, item_location() };
            }
        }

        void lista_guardar_em( const item_location &loc ) {
            bool algum = false;
            for( item_location &bolsa : bolsas_carregadas() ) {
                if( !pode_guardar( loc, bolsa ) ) {
                    continue;
                }
                algum = true;
                const std::string nome = remove_color_tags( bolsa->display_name() );
                if( ImGui::MenuItem( nome.c_str() ) ) {
                    pedido = pedido_acao{ tipo_acao::guardar, loc, bolsa };
                }
            }
            if( !algum ) {
                ImGui::BeginDisabled();
                ImGui::MenuItem( "Não cabe em nenhuma bolsa" );
                ImGui::EndDisabled();
            }
        }

        // ---------- regras ----------

        std::vector<item_location> bolsas_carregadas() {
            std::vector<item_location> res;
            std::vector<item_location> fila = u.top_items_loc();
            while( !fila.empty() ) {
                item_location atual = fila.back();
                fila.pop_back();
                if( atual->is_container() ) {
                    res.push_back( atual );
                    for( item *filho : atual->all_items_top( pocket_type::CONTAINER ) ) {
                        fila.emplace_back( atual, filho );
                    }
                }
            }
            return res;
        }

        static bool pode_guardar( const item_location &oque, const item_location &onde ) {
            if( !oque || !onde || oque.get_item() == onde.get_item() ) {
                return false;
            }
            // Não deixa guardar uma bolsa dentro dela mesma (ou de algo que está dentro dela).
            if( oque->has_item( *onde ) ) {
                return false;
            }
            // Já está nessa bolsa.
            if( oque.has_parent() && oque.parent_item().get_item() == onde.get_item() ) {
                return false;
            }
            return onde->can_contain( *oque ).success();
        }

        bool corresponde_ao_filtro( const item &it ) {
            const std::string filtro = get_filter();
            if( filtro.empty() || lcmatch( it.tname(), filtro ) ) {
                return true;
            }
            for( const item *filho : it.all_items_top( pocket_type::CONTAINER ) ) {
                if( corresponde_ao_filtro( *filho ) ) {
                    return true;
                }
            }
            return false;
        }

        std::string onde_esta( const item_location &loc ) const {
            if( loc.has_parent() ) {
                return "Dentro de: " + remove_color_tags( loc.parent_item()->display_name() );
            }
            if( loc.carrier() != nullptr ) {
                return "Com você";
            }
            return "Ao seu alcance";
        }
};

// Pede ao jogo para abrir a tela de novo assim que a ação em andamento
// terminar (mesmo mecanismo que o inventário avançado usa).
void reabrir_depois()
{
    uistate.open_menu = inventario_ui::abrir;
}

// Executa a ação escolhida. Retorna true se a tela deve abrir de novo já.
bool executar( avatar &u, const pedido_acao &p )
{
    switch( p.tipo ) {
        case tipo_acao::menu_do_item:
            if( p.alvo ) {
                g->inventory_item_menu( p.alvo );
            }
            if( u.activity ) {
                // O menu iniciou algo que leva tempo (vestir, ler...): o jogo
                // roda a ação e a tela volta sozinha quando ela terminar.
                reabrir_depois();
                return false;
            }
            return true;
        case tipo_acao::guardar: {
            drop_locations itens;
            itens.emplace_back( p.alvo, p.alvo->count() );
            u.assign_activity( insert_item_activity_actor( p.destino, itens ) );
            reabrir_depois();
            return false;
        }
        case tipo_acao::pegar:
            u.assign_activity( pickup_activity_actor( { p.alvo }, { p.alvo->count() },
                               u.pos_bub(), false ) );
            reabrir_depois();
            return false;
        case tipo_acao::largar:
            u.drop( p.alvo, u.pos_bub() );
            reabrir_depois();
            return false;
        case tipo_acao::inventario_classico:
            game_menus::inv::common();
            return false;
    }
    return false;
}

} // namespace

void inventario_ui::abrir()
{
    avatar &u = get_avatar();
    bool reabrir = true;
    while( reabrir ) {
        reabrir = false;
        std::optional<pedido_acao> pedido;
        {
            inventario_janela janela( u );
            while( true ) {
                ui_manager::redraw();
                if( janela.pedido ) {
                    pedido = janela.pedido;
                    break;
                }
                const std::string acao = janela.has_button_action() ? janela.get_button_action() :
                                         janela.ctxt.handle_input();
                if( janela.pedido ) {
                    pedido = janela.pedido;
                    break;
                }
                if( !janela.get_is_open() ) {
                    break;
                }
                if( janela.filtrando ) {
                    if( acao == "QUIT" ) {
                        janela.clear_filter();
                        janela.filtrando = false;
                    } else if( acao == "TEXT.CONFIRM" ) {
                        janela.filtrando = false;
                    }
                    continue;
                }
                if( acao == "QUIT" ) {
                    break;
                } else if( acao == "FILTER" ) {
                    janela.filtrando = true;
                } else if( acao == "RESET_FILTER" || acao == "TEXT.CLEAR" ) {
                    janela.clear_filter();
                }
            }
        }
        // A janela já foi fechada aqui, então menus e atividades do jogo
        // aparecem normalmente.
        if( pedido ) {
            reabrir = executar( u, *pedido );
        }
    }
}
