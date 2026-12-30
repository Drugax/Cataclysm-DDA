#include "ui_inventario.h"
#include "traducao_doug.h"
#include "advanced_inv.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <cstdint>
#include <list>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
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
#include "ui_atalhos.h"
#include "ui_escolha.h"
#include "ui_estilo.h"
#include "ui_dialogos.h"
#include "input.h"
#include "ui_fabricacao.h"
#include "item_category.h"

namespace
{
// Itens pegos por último (o endereço do item e o tipo, para conferir que é o mesmo).
struct pego {
    const item *ptr;
    std::string tipo;
};
std::vector<pego> &pegos_recentes()
{
    static std::vector<pego> p;
    return p;
}

// Itens que você colocou no chão por último (largou, ou a fabricação deixou no chão).
std::vector<pego> &colocados_recentes()
{
    static std::vector<pego> p;
    return p;
}

// Itens que você fabricou e que ficaram no chão ou num móvel (bancada, mesa…).
std::vector<pego> &feitos_recentes()
{
    static std::vector<pego> p;
    return p;
}

// Cor do modo inventário: turquesa (a fabricação usa laranja). Ver ui_estilo.
const ui_estilo::tema &tema_inv = ui_estilo::turquesa;
const ImVec4 &cor_texto_suave = ui_estilo::cor_suave;

const char *const payload_item = "CDDA_NOVO_INV_ITEM";

enum class tipo_acao {
    menu_do_item,   // abre o menu clássico de ações do item (comer, vestir, ler...)
    guardar,        // coloca o item dentro de uma bolsa
    passar_conteudo,// passa tudo o que está dentro de `alvo` para `destino`
    pegar,          // pega um item do chão ou de um móvel
    largar,         // larga um item carregado no chão
    receitas,       // abre a fabricação mostrando as receitas que usam o item
    inventario_classico,
    inventario_avancado,
    // Ações diretas do botão direito (sem passar pelo menu clássico):
    comer, usar, ler, vestir, tirar, empunhar, recarregar
};

struct pedido_acao {
    tipo_acao tipo;
    item_location alvo;
    item_location destino;
    // Para "largar": em qual casa (vazio = onde você está).
    std::optional<tripoint_bub_ms> lugar = std::nullopt;
    // Arrastou um monte agrupado ("rocha ×12 · 4 montes"): todos os montes juntos.
    std::vector<item_location> grupo = {};
};

// Nome curto da direção de um quadrado vizinho, em relação ao personagem.
std::string nome_direcao( const point_rel_ms &d )
{
    if( d.x() == 0 && d.y() == 0 ) {
        return _d( "aqui" );
    }
    static const char *const nomes[3][3] = {
        { "noroeste", "norte", "nordeste" },
        { "oeste", "aqui", "leste" },
        { "sudoeste", "sul", "sudeste" }
    };
    return _d( nomes[d.y() + 1][d.x() + 1] );
}

// Borda direita útil da janela (ou cartão) atual, em coordenadas da janela.
float borda_direita()
{
    return ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x;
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
            cataimgui::window( _d( "Inventário" ), ImGuiWindowFlags_NoCollapse ), u( personagem ) {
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
            const ui_estilo::escopo estilo( tema_inv );
            // A janela base se traz para a frente a cada quadro, o que esconderia
            // os menus suspensos (botão direito, "Guardar em…") e a prévia de
            // arrastar. Enquanto um deles estiver aberto, ela fica onde está.
            force_to_back = ImGui::IsPopupOpen( "", ImGuiPopupFlags_AnyPopupId |
                                                ImGuiPopupFlags_AnyPopupLevel ) ||
                            ImGui::GetDragDropPayload() != nullptr;
            cataimgui::window::draw();
        }

    protected:
        cataimgui::bounds get_bounds() override {
            // Valores entre 0 e 1 são frações da tela; -1 centraliza.
            return { -1.0f, -1.0f, 0.92f, 0.88f };
        }

        void draw_controls() override {
            // Ordem em que os itens aparecem neste quadro (para andar com o teclado).
            nav_anterior = std::move( nav_atual );
            nav_atual.clear();
            desenhar_topo();
            ImGui::Spacing();
            ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, ImVec2( 10.0f, 0.0f ) );
            if( ImGui::BeginTable( "colunas", 3, ImGuiTableFlags_Resizable ) ) {
                ImGui::TableSetupColumn( _d( "Com você" ), ImGuiTableColumnFlags_WidthStretch, 0.42f );
                ImGui::TableSetupColumn( _d( "Ao redor" ), ImGuiTableColumnFlags_WidthStretch, 0.33f );
                ImGui::TableSetupColumn( _d( "Selecionado" ), ImGuiTableColumnFlags_WidthStretch, 0.25f );
                ImGui::TableNextRow();
                const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 3.2f - 76.0f;   // 76 px: barra de atalhos

                ImGui::TableSetColumnIndex( 0 );
                titulo_coluna( _d( "Com você" ), _d( "arraste itens para dentro das bolsas" ) );
                if( ImGui::BeginChild( "com_voce", ImVec2( 0, altura ) ) ) {
                    desenhar_com_voce();
                }
                ImGui::EndChild();

                ImGui::TableSetColumnIndex( 1 );
                titulo_coluna( _d( "Ao redor" ), _d( "solte aqui um item seu para largar no chão" ) );
                if( ImGui::BeginChild( "ao_redor", ImVec2( 0, altura ) ) ) {
                    desenhar_ao_redor();
                }
                ImGui::EndChild();
                // A coluna inteira aceita itens seus: larga onde você está.
                alvo_de_largar( std::nullopt );

                ImGui::TableSetColumnIndex( 2 );
                ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 18.0f, 16.0f ) );
                if( ImGui::BeginChild( "detalhes", ImVec2( 0, altura + ImGui::GetTextLineHeightWithSpacing() * 1.4f ),
                                       ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
                    desenhar_detalhes();
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
                ImGui::EndTable();
            }
            ImGui::PopStyleVar();
            // Barra de atalhos 1–0: arraste itens seus para os quadrados.
            atalhos_ui::desenhar_no_inventario( arrastando, payload_item );
            desenhar_menus_suspensos();
            ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
            ImGui::TextWrapped( _d( "Arraste para uma bolsa para guardar, ou para \"Ao redor\" para largar  ·  clique duplo: pegar ou ver ações  ·  "
                                "botão direito: menu do item  ·  %s filtra  ·  Esc fecha" ),
                                ctxt.get_desc( "FILTER" ).c_str() );
            ImGui::PopStyleColor();
        }

    private:
        avatar &u;
        item_location selecionado;
        item_location arrastando;
        std::vector<item_location> arrastando_grupo;   // quando arrasta um monte agrupado
        int mostrados = 0;
        // Grupos "rocha ×12" abertos (chave: bolsa + tipo).
        std::set<std::string> grupos_abertos;
        // Menus suspensos são abertos um quadro depois do clique: o jogo entrega
        // "apertar" e "soltar" do mouse no mesmo quadro, e o ImGui fecharia na
        // hora um menu aberto nesse mesmo quadro.
        item_location menu_alvo;
        bool menu_carregado = false;
    public:
        // ---------- teclado ----------
        struct item_nav {
            item_location loc;
            bool carregado;
        };
        std::vector<item_nav> nav_atual;
        std::vector<item_nav> nav_anterior;
        bool rolar_para_sel = false;
        // Menu do item (botão direito ou Enter): qual opção está marcada.
        int menu_sel = 0;
        int menu_n = 0;
        int menu_total = 0;
        bool menu_ativar = false;
        bool menu_aberto = false;
        bool fechar_menu = false;

        int indice_sel() const {
            for( size_t i = 0; i < nav_atual.size(); ++i ) {
                if( selecionado && nav_atual[i].loc.get_item() == selecionado.get_item() ) {
                    return static_cast<int>( i );
                }
            }
            return -1;
        }
        void mover_selecao( int delta ) {
            if( nav_atual.empty() ) {
                return;
            }
            const int n = static_cast<int>( nav_atual.size() );
            const int k = indice_sel();
            const int novo = k < 0 ? 0 : std::clamp( k + delta, 0, n - 1 );
            selecionado = nav_atual[novo].loc;
            rolar_para_sel = true;
        }
        // 4/6: pula para a outra coluna (com você ↔ ao redor).
        void trocar_coluna() {
            const int k = indice_sel();
            const bool estou_carregado = k >= 0 ? nav_atual[k].carregado : true;
            for( const item_nav &n : nav_atual ) {
                if( n.carregado != estou_carregado ) {
                    selecionado = n.loc;
                    rolar_para_sel = true;
                    return;
                }
            }
        }
        // 5/Enter: abre o menu de ações do item marcado.
        void abrir_menu_do_selecionado() {
            const int k = indice_sel();
            if( k < 0 ) {
                return;
            }
            menu_alvo = nav_atual[k].loc;
            menu_carregado = nav_atual[k].carregado;
            menu_quadro = ImGui::GetFrameCount();
            menu_sel = 0;
        }
        bool marcar_primeiro_se_preciso() {
            if( !selecionado && !nav_atual.empty() ) {
                selecionado = nav_atual.front().loc;
                return true;
            }
            return false;
        }
        void mover_no_menu( int delta ) {
            if( menu_total > 0 ) {
                menu_sel = ( menu_sel + delta + menu_total ) % menu_total;
            }
        }
    private:
        // Uma opção de menu que também responde ao teclado (8/2 marca, 5/Enter escolhe).
        bool opcao( const char *rotulo ) {
            const int i = menu_n++;
            bool r = ImGui::Selectable( rotulo, i == menu_sel );
            if( menu_ativar && i == menu_sel ) {
                r = true;
                ImGui::CloseCurrentPopup();
            }
            return r;
        }
        int menu_quadro = -1;
        item_location guardar_alvo;
        int guardar_quadro = -1;
        item_location passar_alvo;
        int passar_quadro = -1;


        // ---------- partes da tela ----------

        // Menus suspensos e a prévia de arrastar são janelas próprias do ImGui.
        // No quadro em que abrem, a janela do inventário ainda se traz para a
        // frente e os cobre; por isso cada um se traz para a frente ao desenhar.
        static void trazer_para_frente() {
            ImGui::BringWindowToDisplayFront( ImGui::GetCurrentWindow() );
        }

        void desenhar_menus_suspensos() {
            const int quadro = ImGui::GetFrameCount();
            menu_aberto = false;
            if( menu_quadro >= 0 && quadro > menu_quadro ) {
                ImGui::OpenPopup( "menu_item" );
                menu_quadro = -1;
            }
            if( ImGui::BeginPopup( "menu_item" ) ) {
                trazer_para_frente();
                menu_aberto = true;
                menu_n = 0;
                if( menu_alvo ) {
                    menu_de_contexto( menu_alvo, menu_carregado );
                }
                menu_total = menu_n;
                menu_ativar = false;
                if( fechar_menu ) {
                    ImGui::CloseCurrentPopup();
                    fechar_menu = false;
                }
                ImGui::EndPopup();
            }
            if( guardar_quadro >= 0 && quadro > guardar_quadro ) {
                ImGui::OpenPopup( "guardar_em" );
                guardar_quadro = -1;
            }
            if( passar_quadro >= 0 && quadro > passar_quadro ) {
                ImGui::OpenPopup( "passar_para" );
                passar_quadro = -1;
            }
            if( ImGui::BeginPopup( "passar_para" ) ) {
                trazer_para_frente();
                menu_aberto = true;
                menu_n = 0;
                if( passar_alvo ) {
                    ImGui::TextUnformatted( _d( "Passar o que tem dentro para:" ) );
                    ImGui::Separator();
                    lista_passar_para( passar_alvo );
                }
                menu_total = menu_n;
                menu_ativar = false;
                if( fechar_menu ) {
                    ImGui::CloseCurrentPopup();
                    fechar_menu = false;
                }
                ImGui::EndPopup();
            }
            if( ImGui::BeginPopup( "guardar_em" ) ) {
                trazer_para_frente();
                menu_aberto = true;
                menu_n = 0;
                if( guardar_alvo ) {
                    ImGui::TextUnformatted( _d( "Guardar em:" ) );
                    ImGui::Separator();
                    lista_guardar_em( guardar_alvo );
                }
                menu_total = menu_n;
                menu_ativar = false;
                if( fechar_menu ) {
                    ImGui::CloseCurrentPopup();
                    fechar_menu = false;
                }
                ImGui::EndPopup();
            }
        }

        void titulo_coluna( const char *titulo, const char *dica ) {
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_texto );
            ImGui::TextUnformatted( titulo );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::PushStyleColor( ImGuiCol_Text, tema_inv.destaque_claro );
            ImGui::TextUnformatted( dica );
            ImGui::PopStyleColor();
            ImGui::Spacing();
        }

        // Rótulo pequeno + valor + barra fina (peso e volume no topo).
        static void medidor( const char *rotulo, const std::string &valor, float fracao ) {
            ImGui::BeginGroup();
            ui_estilo::suave( rotulo );
            ImGui::SameLine( 70.0f );
            ImGui::TextUnformatted( valor.c_str() );
            ui_estilo::barra( fracao, 220.0f, fracao > 0.85f ? ui_estilo::laranja.destaque_claro :
                              ui_estilo::cor_texto );
            ImGui::EndGroup();
        }

        void desenhar_topo() {
            const float peso = convert_weight( u.weight_carried() );
            const float peso_max = convert_weight( u.weight_capacity() );
            const float frac_peso = peso_max > 0 ? peso / peso_max : 0.0f;
            const std::string txt_peso = string_format( _d( "%.1f de %.1f %s" ), peso, peso_max,
                                         weight_units() );
            medidor( _d( "Peso" ), txt_peso, frac_peso );
            ImGui::SameLine( 0.0f, 32.0f );
            const units::volume vol = u.volume_carried();
            const units::volume vol_max = u.volume_capacity();
            const float frac_vol = vol_max > 0_ml ? static_cast<float>( units::to_milliliter( vol ) ) /
                                   static_cast<float>( units::to_milliliter( vol_max ) ) : 0.0f;
            const std::string txt_vol = string_format( _d( "%s de %s %s" ), format_volume( vol ),
                                        format_volume( vol_max ), volume_units_abbr() );
            medidor( _d( "Volume" ), txt_vol, frac_vol );
            ImGui::SameLine( 0.0f, 32.0f );
            ImGui::BeginGroup();
            draw_filter( ctxt, filtrando );
            ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0, 0, 0, 0 ) );
            ImGui::PushStyleColor( ImGuiCol_Border, ui_estilo::cor_borda );
            ImGui::PushStyleVar( ImGuiStyleVar_FrameBorderSize, 1.0f );
            if( ImGui::Button( _d( "Inventário clássico" ) ) ) {
                pedido = pedido_acao{ tipo_acao::inventario_classico, item_location(), item_location() };
            }
            ImGui::SameLine();
            if( ImGui::Button( _d( "Inventário avançado (antigo)" ) ) ) {
                pedido = pedido_acao{ tipo_acao::inventario_avancado, item_location(), item_location() };
            }
            if( ImGui::IsItemHovered() ) {
                ImGui::SetTooltip( "%s", _d( "A tela antiga de mover itens entre casas, veículos e zonas." ) );
            }
            ImGui::PopStyleVar();
            ImGui::PopStyleColor( 2 );
            ImGui::EndGroup();
        }

        // Bolsa = item com espaço para guardar coisas; ganha um cartão próprio.
        static bool eh_bolsa( const item &it ) {
            return it.is_container() && it.get_total_capacity() > 0_ml;
        }

        // ---------- quadradinho colorido por categoria (depois vira o sprite) ----------

        static ImVec4 cor_hex( unsigned int hex ) {
            return ImVec4( static_cast<float>( ( hex >> 16 ) & 255 ) / 255.0f,
                           static_cast<float>( ( hex >> 8 ) & 255 ) / 255.0f,
                           static_cast<float>( hex & 255 ) / 255.0f, 1.0f );
        }

        static ImVec4 cor_categoria( const item &it ) {
            // Bebidas (líquidos, inclusive dentro de garrafas) em azul.
            if( it.made_of( phase_id::LIQUID ) ) {
                return cor_hex( 0x4fb3c3 );
            }
            for( const item *dentro : it.all_items_top( pocket_type::CONTAINER ) ) {
                if( dentro->made_of( phase_id::LIQUID ) ) {
                    return cor_hex( 0x4fb3c3 );
                }
            }
            const std::string c = it.get_category_of_contents().get_id().str();
            if( c == "food" ) {
                return cor_hex( 0xe2561b );
            } else if( c == "drugs" ) {
                return cor_hex( 0xe86a6a );
            } else if( c == "books" || c == "manuals" || c == "ma_manuals" || c == "maps" ) {
                return cor_hex( 0xa58cf0 );
            } else if( c == "tools" || c == "tool_magazine" ) {
                return cor_hex( 0xc9b26a );
            } else if( c == "weapons" ) {
                return cor_hex( 0xd9d4cc );
            } else if( c == "guns" || c == "magazines" || c == "ammo" ) {
                return cor_hex( 0xb08a5a );
            } else if( c == "currency" ) {
                return cor_hex( 0xe8c34a );
            } else if( c == "chems" || c == "fuel" || c == "seeds" ) {
                return cor_hex( 0x7fbf4a );
            } else if( c == "clothing" || c == "armor" ) {
                return cor_hex( 0x7d8794 );
            }
            return cor_hex( 0x8d939a );
        }

        static void quadradinho( const ImVec2 &canto, const ImVec4 &cor, float lado = 14.0f ) {
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const ImVec2 fim( canto.x + lado, canto.y + lado );
            const ImVec4 escura( cor.x * 0.55f, cor.y * 0.55f, cor.z * 0.55f, 1.0f );
            dl->AddRectFilled( canto, fim, ImGui::GetColorU32( cor ), 3.0f );
            dl->AddRect( canto, fim, ImGui::GetColorU32( escura ), 3.0f, 0, 1.5f );
        }

        // Tamanho do ícone (sprite) nas listas.
        static constexpr float lado_icone = 22.0f;

        // Desenha o sprite do item no tileset do jogo (UltiCa etc.), centralizado em
        // `centro`. Devolve false se não houver tileset ou sprite (modo texto, por exemplo).
        static bool sprite( const item &it, const ImVec2 &centro, float lado ) {
            const std::string variante = it.has_itype_variant() ? it.itype_variant().id : std::string();
            return ui_estilo::sprite_do_tipo( it.typeId().str(), variante, centro, lado );
        }

        // Ícone do item: o sprite do tileset ou, se não houver, o quadradinho da categoria.
        static void icone( const item &it, const ImVec2 &centro, float lado = lado_icone ) {
            if( !sprite( it, centro, lado ) ) {
                const float q = std::min( 14.0f, lado );
                quadradinho( ImVec2( centro.x - q * 0.5f, centro.y - q * 0.5f ), cor_categoria( it ), q );
            }
        }

        // Nome sem quantidade e o "resto" (quantidade, cargas, estado), separados
        // para mostrar a quantidade alinhada à direita, como no desenho.
        static std::pair<std::string, std::string> nome_e_extra( const item &it ) {
            const std::string nome = remove_color_tags( it.tname( it.count(), false ) );
            const std::string base = remove_color_tags( it.tname( it.count(), true ) );
            const std::string completo = remove_color_tags( it.display_name( it.count() ) );
            std::string extra;
            if( completo.size() > base.size() && completo.compare( 0, base.size(), base ) == 0 ) {
                extra = completo.substr( base.size() );
                while( !extra.empty() && extra.front() == ' ' ) {
                    extra.erase( extra.begin() );
                }
            }
            // "(5)" vira "×5".
            if( extra.size() > 2 && extra.front() == '(' && extra.back() == ')' &&
                extra.find_first_not_of( "0123456789", 1 ) == extra.size() - 1 ) {
                extra = "×" + extra.substr( 1, extra.size() - 2 );
            }
            return { nome, extra };
        }

        // Pílula desenhada a partir da direita; devolve onde ela começa.
        static float pilula_a_direita( float direita, float y, const char *texto, const ImVec4 &fundo,
                                       const ImVec4 &cor ) {
            const ImVec2 tam = ImGui::CalcTextSize( texto );
            const float largura = tam.x + 14.0f;
            const float altura = tam.y + 2.0f;
            const ImVec2 a( direita - largura, y + ( ImGui::GetTextLineHeight() - altura ) * 0.5f );
            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled( a, ImVec2( a.x + largura, a.y + altura ), ImGui::GetColorU32( fundo ), altura * 0.5f );
            dl->AddText( ImVec2( a.x + 7.0f, a.y + 1.0f ), ImGui::GetColorU32( cor ), texto );
            return a.x;
        }

        // ---------- cartões ----------

        // Um cartão com um item de topo (bolsa) e tudo o que está dentro dele.
        void cartao_de_bolsa( item_location &loc, const char *onde ) {
            if( !corresponde_ao_filtro( *loc ) ) {
                return;
            }
            const bool aceita = arrastando && pode_guardar( arrastando, loc );
            ImGui::PushID( loc.get_item() );
            ui_estilo::comecar_cartao( "cartao", aceita, tema_inv );
            desenhar_item( loc, true, onde );
            if( aceita ) {
                const units::volume livre = loc->get_remaining_capacity();
                const std::string aviso = string_format( _d( "Solte aqui: cabe (sobram %s %s)" ),
                                          format_volume( livre ), volume_units_abbr() );
                ImGui::PushStyleColor( ImGuiCol_ChildBg, tema_inv.fundo_suave );
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 10.0f, 6.0f ) );
                ImGui::BeginChild( "aviso", ImVec2( 0.0f, 0.0f ),
                                   ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding );
                ImGui::PushStyleColor( ImGuiCol_Text, tema_inv.texto_claro );
                ImGui::TextUnformatted( aviso.c_str() );
                ImGui::PopStyleColor();
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
            }
            ui_estilo::terminar_cartao();
            ImGui::PopID();
        }

        void desenhar_com_voce() {
            mostrados = 0;
            item_location arma = u.get_wielded_item();
            if( arma && corresponde_ao_filtro( *arma ) ) {
                ui_estilo::comecar_cartao( "na_mao", false, tema_inv );
                ui_estilo::suave( _d( "Na mão" ) );
                desenhar_item( arma, true );
                ui_estilo::terminar_cartao();
            }
            desenhar_pegos_recentes( arma );
            std::vector<item_location> soltos;
            for( item_location &loc : u.top_items_loc() ) {
                if( eh_bolsa( *loc ) ) {
                    cartao_de_bolsa( loc, _d( "vestindo" ) );
                } else if( corresponde_ao_filtro( *loc ) ) {
                    soltos.push_back( loc );
                }
            }
            if( !soltos.empty() ) {
                ui_estilo::comecar_cartao( "vestindo", false, tema_inv );
                ui_estilo::suave( _d( "Vestindo" ) );
                grade( soltos, true );
                ui_estilo::terminar_cartao();
            }
            if( !get_filter().empty() && mostrados == 0 ) {
                ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
                ImGui::TextWrapped( _d( "Nenhum item seu corresponde a \"%s\"." ), get_filter().c_str() );
                ImGui::PopStyleColor();
            }
        }

        // Cartão com os últimos itens pegos do chão, estejam no bolso que estiverem.
        void desenhar_pegos_recentes( const item_location &arma ) {
            std::vector<pego> &lista = pegos_recentes();
            if( lista.empty() ) {
                return;
            }
            std::vector<item_location> achados;
            std::vector<pego> ainda;
            for( item_location &loc : u.all_items_loc() ) {
                if( !loc || ( arma && loc.get_item() == arma.get_item() ) || u.is_worn( *loc ) ) {
                    continue;
                }
                for( const pego &p : lista ) {
                    if( p.ptr == loc.get_item() && p.tipo == loc->typeId().str() ) {
                        achados.push_back( loc );
                        break;
                    }
                }
            }
            // Ordem: o mais recente primeiro; esquece o que já não está com você.
            std::vector<item_location> ordenados;
            for( auto it = lista.rbegin(); it != lista.rend(); ++it ) {
                for( item_location &l : achados ) {
                    if( l.get_item() == it->ptr ) {
                        ordenados.push_back( l );
                        ainda.insert( ainda.begin(), *it );
                        break;
                    }
                }
            }
            lista = ainda;
            if( ordenados.empty() ) {
                return;
            }
            ui_estilo::comecar_cartao( "pegos", false, tema_inv );
            ui_estilo::suave( _d( "Pegos por último" ) );
            ImGui::SameLine();
            if( ImGui::SmallButton( "limpar##pegos" ) ) {
                lista.clear();
            }
            grade( ordenados, true );
            ui_estilo::terminar_cartao();
        }

        // Se o item arrastado é seu, soltar aqui pede "largar" na casa `onde`.
        void aceitar_largar( const std::optional<tripoint_bub_ms> &onde ) {
            // Já soltou num cartão (casa específica)? Então a coluna não sobrescreve.
            if( pedido ) {
                return;
            }
            if( arrastando && arrastando.carrier() != nullptr &&
                ImGui::AcceptDragDropPayload( payload_item ) ) {
                pedido = pedido_acao{ tipo_acao::largar, arrastando, item_location(), onde };
            }
        }

        // O último item desenhado (a coluna "Ao redor") vira alvo para largar.
        void alvo_de_largar( const std::optional<tripoint_bub_ms> &onde ) {
            if( ImGui::BeginDragDropTarget() ) {
                aceitar_largar( onde );
                ImGui::EndDragDropTarget();
            }
        }

        void desenhar_ao_redor() {
            map &here = get_map();
            const tripoint_bub_ms centro = u.pos_bub();
            bool algo = false;
            {
                // No topo: os últimos itens que você colocou no chão aqui perto.
                std::vector<pego> &lista = colocados_recentes();
                std::vector<item_location> achados;
                std::vector<pego> ainda;
                for( auto it = lista.rbegin(); it != lista.rend(); ++it ) {
                    bool achou = false;
                    for( int dy = -1; dy <= 1 && !achou; ++dy ) {
                        for( int dx = -1; dx <= 1 && !achou; ++dx ) {
                            const tripoint_bub_ms p = centro + tripoint_rel_ms( dx, dy, 0 );
                            if( !here.inbounds( p ) ) {
                                continue;
                            }
                            // Cofre trancado e outros móveis lacrados: não dá para mexer no que está dentro.
                            if( here.accessible_items( p ) ) {
                                for( item &i : here.i_at( p ) ) {
                                    if( &i == it->ptr && i.typeId().str() == it->tipo ) {
                                        achados.emplace_back( map_cursor( p ), &i );
                                        achou = true;
                                        break;
                                    }
                                }
                            }
                        }
                    }
                    if( achou ) {
                        ainda.insert( ainda.begin(), *it );
                    }
                }
                // Esquece só o que sumiu daqui (pego ou gasto); longe continua lembrado.
                if( !achados.empty() ) {
                    algo = true;
                    ui_estilo::comecar_cartao( "colocados", false, tema_inv );
                    ui_estilo::suave( _d( "Colocados por último" ) );
                    grade( achados, false, 1 );
                    ui_estilo::terminar_cartao();
                }
            }
            {
                // Sempre à mão: o que você fabricou e ficou aqui perto (na bancada, no chão…).
                std::vector<item_location> feitos;
                for( auto it = feitos_recentes().rbegin(); it != feitos_recentes().rend(); ++it ) {
                    bool achou = false;
                    for( int dy = -1; dy <= 1 && !achou; ++dy ) {
                        for( int dx = -1; dx <= 1 && !achou; ++dx ) {
                            const tripoint_bub_ms p = centro + tripoint_rel_ms( dx, dy, 0 );
                            if( !here.inbounds( p ) || !here.accessible_items( p ) ) {
                                continue;
                            }
                            for( item &i : here.i_at( p ) ) {
                                if( &i == it->ptr && i.typeId().str() == it->tipo ) {
                                    feitos.emplace_back( map_cursor( p ), &i );
                                    achou = true;
                                    break;
                                }
                            }
                        }
                    }
                }
                if( !feitos.empty() ) {
                    algo = true;
                    ui_estilo::comecar_cartao( "feitos", false, tema_inv );
                    ui_estilo::suave( _d( "Feitos por você" ) );
                    grade( feitos, false, 1 );
                    ui_estilo::terminar_cartao();
                }
            }
            for( int dy = -1; dy <= 1; ++dy ) {
                for( int dx = -1; dx <= 1; ++dx ) {
                    const tripoint_bub_ms p = centro + tripoint_rel_ms( dx, dy, 0 );
                    if( !here.inbounds( p ) || here.i_at( p ).empty() || !here.accessible_items( p ) ) {
                        continue;
                    }
                    algo = true;
                    const std::string titulo = here.has_furn( p ) ? here.furnname( p ) : std::string( _d( "Chão" ) );
                    const std::string direcao = nome_direcao( point_rel_ms( dx, dy ) );
                    ImGui::PushID( dy * 3 + dx );
                    const ImVec2 topo_cartao = ImGui::GetCursorScreenPos();
                    const float largura_cartao = ImGui::GetContentRegionAvail().x;
                    ui_estilo::comecar_cartao( "lugar", false, tema_inv );
                    ImGui::TextUnformatted( titulo.c_str() );
                    ImGui::SameLine( borda_direita() - ImGui::CalcTextSize( direcao.c_str() ).x );
                    ui_estilo::suave( direcao.c_str() );
                    std::vector<item_location> itens;
                    for( item &it : here.i_at( p ) ) {
                        itens.emplace_back( map_cursor( p ), &it );
                    }
                    grade( itens, false, 1 );
                    ui_estilo::terminar_cartao();
                    // Soltar um item seu em cima deste cartão larga nesta casa.
                    {
                        const ImVec2 fim = ImGui::GetItemRectMax();
                        const ImRect r( topo_cartao, ImVec2( topo_cartao.x + largura_cartao, fim.y ) );
                        if( ImGui::BeginDragDropTargetCustom( r, ImGui::GetID( "soltar_aqui" ) ) ) {
                            aceitar_largar( p );
                            ImGui::EndDragDropTarget();
                        }
                    }
                    ImGui::PopID();
                }
            }
            if( !algo ) {
                ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
                ImGui::TextWrapped( "%s", _d( "Nada no chão nem nos móveis ao seu redor." ) );
                ImGui::PopStyleColor();
            }
        }

        // ---------- painel do item selecionado ----------

        // A bolsa com mais espaço livre onde o item cabe (para "Guardar em …").
        item_location melhor_bolsa( const item_location &oque ) {
            item_location melhor;
            units::volume maior = 0_ml;
            for( item_location &bolsa : bolsas_carregadas() ) {
                if( !pode_guardar( oque, bolsa ) ) {
                    continue;
                }
                const units::volume livre = bolsa->get_remaining_capacity();
                if( !melhor || livre > maior ) {
                    melhor = bolsa;
                    maior = livre;
                }
            }
            return melhor;
        }

        void desenhar_detalhes() {
            if( !selecionado ) {
                ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
                ImGui::TextWrapped( "%s", _d( "Clique num item para ver detalhes e o que dá para fazer com ele." ) );
                ImGui::PopStyleColor();
                return;
            }
            const item &it = *selecionado;
            const auto [nome, extra] = nome_e_extra( it );
            ui_estilo::suave( _d( "Item selecionado" ) );
            ImGui::Spacing();
            const ImVec2 c = ImGui::GetCursorScreenPos();
            icone( it, ImVec2( c.x + 16.0f, c.y + 14.0f ), 32.0f );
            ImGui::Indent( 42.0f );
            ImGui::SetWindowFontScale( 1.45f );
            ImGui::TextWrapped( "%s", nome.c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::Unindent( 42.0f );
            if( !extra.empty() ) {
                ui_estilo::suave( extra.c_str() );
            }
            ImGui::Spacing();
            ImGui::PushStyleColor( ImGuiCol_Text, tema_inv.texto_claro );
            ImGui::Text( "%.2f %s", convert_weight( it.weight() ), weight_units() );
            ImGui::SameLine( 0.0f, 14.0f );
            ImGui::Text( "%s %s", format_volume( it.volume() ).c_str(), volume_units_abbr() );
            ImGui::PopStyleColor();
            ImGui::SameLine( 0.0f, 14.0f );
            ui_estilo::suave( onde_esta( selecionado ).c_str() );
            if( it.goes_bad() || it.damage_level() > 0 ) {
                ImGui::Dummy( ImVec2( 0.0f, 0.0f ) );
                pilulas_de_estado( it );
            }
            ImGui::Spacing();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( "%s", it.type->description.translated().c_str() );
            ImGui::PopStyleColor();
            ImGui::Spacing();
            ImGui::Spacing();

            // carrier() funciona também para itens dentro de bolsas (where() diria "container").
            const bool carregado = selecionado.carrier() != nullptr;
            if( carregado ) {
                if( ui_estilo::botao_principal( _d( "Ações do item…" ), tema_inv ) ) {
                    pedido = pedido_acao{ tipo_acao::menu_do_item, selecionado, item_location() };
                }
            } else {
                const item_location melhor = melhor_bolsa( selecionado );
                if( melhor ) {
                    const std::string rotulo = _d( "Guardar em " ) + remove_color_tags( melhor->tname( 1, false ) );
                    if( ui_estilo::botao_principal( rotulo.c_str(), tema_inv ) ) {
                        pedido = pedido_acao{ tipo_acao::guardar, selecionado, melhor };
                    }
                } else if( ui_estilo::botao_principal( _d( "Pegar" ), tema_inv ) ) {
                    pedido = pedido_acao{ tipo_acao::pegar, selecionado, item_location() };
                }
            }
            if( ui_estilo::botao_secundario( _d( "Guardar em…" ) ) ) {
                guardar_alvo = selecionado;
                guardar_quadro = ImGui::GetFrameCount();
            }
            // Só o nome do tipo ("garrafa de plástico"), sem conteúdo nem estado.
            const std::string receitas = _d( "Ver receitas que usam " ) + item::nname( it.typeId() );
            if( ui_estilo::botao_secundario( receitas.c_str() ) ) {
                pedido = pedido_acao{ tipo_acao::receitas, selecionado, item_location() };
            }
            if( !carregado && ui_estilo::botao_secundario( _d( "Examinar e outras ações…" ) ) ) {
                pedido = pedido_acao{ tipo_acao::menu_do_item, selecionado, item_location() };
            }
            if( carregado && ui_estilo::botao_secundario( _d( "Largar no chão" ) ) ) {
                pedido = pedido_acao{ tipo_acao::largar, selecionado, item_location() };
            }
            // A ação principal do item, direto (tomar a aspirina, ler o livro, vestir a roupa…).
            tipo_acao principal;
            std::string rotulo_principal;
            if( acao_principal( selecionado, principal, rotulo_principal ) ) {
                ImGui::Spacing();
                ImGui::Spacing();
                ui_estilo::suave( _d( "Ação principal" ) );
                if( ui_estilo::botao_principal( rotulo_principal.c_str(), ui_estilo::laranja ) ) {
                    pedido = pedido_acao{ principal, selecionado, item_location() };
                }
            }
        }

        // ---------- itens ----------

        // Pílulas de "perecível" e "danificado" na linha atual, quando se aplicam.
        static void pilulas_de_estado( const item &it ) {
            if( it.goes_bad() ) {
                ImGui::SameLine( 0.0f, 6.0f );
                ui_estilo::pilula( it.rotten() ? _d( "estragado" ) : _d( "perecível" ), ui_estilo::cor_falta_fundo,
                                   ui_estilo::cor_falta );
            }
            if( it.damage_level() > 0 ) {
                ImGui::SameLine( 0.0f, 6.0f );
                ui_estilo::pilula( _d( "danificado" ), ui_estilo::cor_falta_fundo, ui_estilo::cor_falta );
            }
        }

        // Clique, clique duplo, arrastar e botão direito sobre o último item desenhado.
        void interagir( const item_location &loc, bool carregado, bool folha ) {
            nav_atual.push_back( { loc, carregado } );
            if( rolar_para_sel && selecionado && selecionado.get_item() == loc.get_item() ) {
                ImGui::SetScrollHereY( 0.4f );
                rolar_para_sel = false;
            }
            if( ImGui::IsItemClicked( ImGuiMouseButton_Left ) && !ImGui::IsItemToggledOpen() ) {
                selecionado = loc;
            }
            if( folha && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) ) {
                pedido = pedido_acao{ carregado ? tipo_acao::menu_do_item : tipo_acao::pegar, loc, item_location() };
            }
            arrastar_e_soltar( loc );
            if( ImGui::IsItemHovered() && ImGui::IsMouseReleased( ImGuiMouseButton_Right ) ) {
                selecionado = loc;
                menu_alvo = loc;
                menu_carregado = carregado;
                menu_quadro = ImGui::GetFrameCount();
                menu_sel = 0;
            }
        }

        // Uma linha de item simples: quadradinho, nome, pílulas e quantidade à direita.
        void linha_item( const item_location &loc, bool carregado ) {
            const item &it = *loc;
            ++mostrados;
            const auto [nome, extra] = nome_e_extra( it );
            ImGui::PushID( loc.get_item() );
            const bool sel = selecionado && selecionado.get_item() == loc.get_item();
            // O nome é desenhado à parte, depois da quantidade, para poder ser
            // cortado com "…" quando não couber.
            ImGui::Selectable( "##linha", sel, ImGuiSelectableFlags_AllowDoubleClick,
                               ImVec2( 0.0f, std::max( ImGui::GetTextLineHeight(), lado_icone ) ) );
            interagir( loc, carregado, true );
            const ImVec2 a = ImGui::GetItemRectMin();
            const ImVec2 b = ImGui::GetItemRectMax();
            icone( it, ImVec2( a.x + 2.0f + lado_icone * 0.5f, ( a.y + b.y ) * 0.5f ) );
            // Mesma altura do texto do nome (centralizado na linha).
            const float y_texto = a.y + ( b.y - a.y - ImGui::GetTextLineHeight() ) * 0.5f;
            float direita = b.x - 4.0f;
            if( !extra.empty() ) {
                const float w = ImGui::CalcTextSize( extra.c_str() ).x;
                ImGui::GetWindowDrawList()->AddText( ImVec2( direita - w, y_texto ),
                                                     ImGui::GetColorU32( ui_estilo::cor_suave ), extra.c_str() );
                direita -= w + 8.0f;
            }
            if( it.goes_bad() ) {
                direita = pilula_a_direita( direita, y_texto, it.rotten() ? _d( "estragado" ) : _d( "perecível" ),
                                            ui_estilo::cor_falta_fundo, ui_estilo::cor_falta ) - 6.0f;
            }
            if( it.damage_level() > 0 ) {
                direita = pilula_a_direita( direita, y_texto, _d( "danificado" ), ui_estilo::cor_falta_fundo,
                                            ui_estilo::cor_falta ) - 6.0f;
            }
            const float x_nome = a.x + lado_icone + 10.0f;
            const float limite = std::max( x_nome + 20.0f, direita - 6.0f );
            ImGui::RenderTextEllipsis( ImGui::GetWindowDrawList(), ImVec2( x_nome, y_texto ),
                                       ImVec2( limite, y_texto + ImGui::GetTextLineHeight() ), limite, limite,
                                       nome.c_str(), nullptr, nullptr );
            ImGui::PopID();
        }

    public:
        // O pedido veio de arrastar um monte agrupado? Leva todos os montes.
        void anexar_grupo( pedido_acao &p ) const {
            if( !arrastando_grupo.empty() && p.alvo && arrastando_grupo.front().get_item() == p.alvo.get_item() &&
                ( p.tipo == tipo_acao::guardar || p.tipo == tipo_acao::largar || p.tipo == tipo_acao::pegar ) ) {
                p.grupo = arrastando_grupo;
            }
        }
    private:

        // Um grupo de montes do mesmo tipo: linha com seta, nome e total; aberta,
        // mostra cada monte (que pode ser arrastado, clicado etc. como sempre).
        void linha_grupo( const std::vector<item_location> &grupo, bool carregado ) {
            const item &primeiro = *grupo.front();
            int total = 0;
            for( const item_location &l : grupo ) {
                total += l->count();
            }
            const std::string chave = string_format( "%p|%s", static_cast<const void *>(
                                          grupo.front().has_parent() ? grupo.front().parent_item().get_item() : nullptr ),
                                      primeiro.typeId().str() );
            const bool aberto = grupos_abertos.count( chave ) > 0;
            ImGui::PushID( chave.c_str() );
            if( ImGui::Selectable( "##grupo", false, 0,
                                   ImVec2( 0.0f, std::max( ImGui::GetTextLineHeight(), lado_icone ) ) ) ) {
                if( aberto ) {
                    grupos_abertos.erase( chave );
                } else {
                    grupos_abertos.insert( chave );
                }
            }
            if( ImGui::BeginDragDropSource() ) {
                // Arrastar o grupo leva todos os montes juntos.
                arrastando = grupo.front();
                arrastando_grupo = grupo;
                const int nada = 0;
                ImGui::SetDragDropPayload( payload_item, &nada, sizeof( nada ) );
                trazer_para_frente();
                const ImVec2 c = ImGui::GetCursorScreenPos();
                icone( primeiro, ImVec2( c.x + lado_icone * 0.5f, c.y + lado_icone * 0.5f ) );
                ImGui::Dummy( ImVec2( lado_icone, lado_icone ) );
                ImGui::SameLine( 0.0f, 6.0f );
                ImGui::Text( _d( "%s ×%d (todos os montes)" ), remove_color_tags( item::nname( primeiro.typeId(), total ) ).c_str(),
                             total );
                ImGui::EndDragDropSource();
            } else if( ImGui::IsItemHovered() ) {
                ImGui::SetTooltip( "%s", aberto ? _d( "Clique para fechar o grupo." ) :
                                   _d( "Vários montes do mesmo item. Clique para ver cada um; arraste para levar todos." ) );
            }
            const ImVec2 a = ImGui::GetItemRectMin();
            const ImVec2 b = ImGui::GetItemRectMax();
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float y_texto = a.y + ( b.y - a.y - ImGui::GetTextLineHeight() ) * 0.5f;
            ImGui::RenderArrow( dl, ImVec2( a.x, y_texto ), ImGui::GetColorU32( ui_estilo::cor_suave ),
                                aberto ? ImGuiDir_Down : ImGuiDir_Right, 0.7f );
            const float x_icone = a.x + ImGui::GetFontSize() * 0.8f;
            icone( primeiro, ImVec2( x_icone + lado_icone * 0.5f, ( a.y + b.y ) * 0.5f ) );
            const std::string qtd = string_format( _d( "×%d  ·  %d montes" ), total, static_cast<int>( grupo.size() ) );
            const float wq = ImGui::CalcTextSize( qtd.c_str() ).x;
            dl->AddText( ImVec2( b.x - 4.0f - wq, y_texto ), ImGui::GetColorU32( ui_estilo::cor_suave ), qtd.c_str() );
            const std::string nome = remove_color_tags( item::nname( primeiro.typeId(), total ) );
            const float x_nome = x_icone + lado_icone + 8.0f;
            const float limite = std::max( x_nome + 20.0f, b.x - wq - 12.0f );
            ImGui::RenderTextEllipsis( dl, ImVec2( x_nome, y_texto ), ImVec2( limite, y_texto + ImGui::GetTextLineHeight() ),
                                       limite, limite, nome.c_str(), nullptr, nullptr );
            if( aberto ) {
                ImGui::Indent( 14.0f );
                for( const item_location &l : grupo ) {
                    linha_item( l, carregado );
                }
                ImGui::Unindent( 14.0f );
            }
            ImGui::PopID();
        }

        // Itens em grade de 2 colunas (ou 1 quando falta largura); bolsas dentro
        // de bolsas ficam abaixo da grade, cada uma com a sua lista.
        void grade( const std::vector<item_location> &itens, bool carregado, int colunas = 0 ) {
            std::vector<item_location> soltas;
            std::vector<item_location> bolsas;
            for( const item_location &loc : itens ) {
                if( !loc || !corresponde_ao_filtro( *loc ) ) {
                    continue;
                }
                const bool tem_dentro = !loc->all_items_top( pocket_type::CONTAINER ).empty();
                ( tem_dentro ? bolsas : soltas ).push_back( loc );
            }
            // Itens do mesmo tipo espalhados em montes diferentes viram um grupo só
            // ("rocha ×12"), que abre para mostrar cada monte.
            std::vector<std::vector<item_location>> folhas;
            for( const item_location &loc : soltas ) {
                bool juntou = false;
                for( std::vector<item_location> &g : folhas ) {
                    if( g.front()->typeId() == loc->typeId() ) {
                        g.push_back( loc );
                        juntou = true;
                        break;
                    }
                }
                if( !juntou ) {
                    folhas.push_back( { loc } );
                }
            }
            if( colunas == 0 ) {
                colunas = ImGui::GetContentRegionAvail().x > 440.0f ? 2 : 1;
            }
            // A grade tem o próprio espaçamento (a tabela das colunas usa zero na vertical).
            ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, ImVec2( 8.0f, 5.0f ) );
            if( !folhas.empty() && ImGui::BeginTable( "grade", colunas, ImGuiTableFlags_SizingStretchSame ) ) {
                for( const std::vector<item_location> &grupo : folhas ) {
                    ImGui::TableNextColumn();
                    // Cada item no seu "quadradinho": contorno suave em volta da célula,
                    // para os vizinhos não se misturarem.
                    const ImVec2 ini = ImGui::GetCursorScreenPos();
                    const float larg = ImGui::GetContentRegionAvail().x;
                    if( grupo.size() == 1 ) {
                        linha_item( grupo.front(), carregado );
                    } else {
                        linha_grupo( grupo, carregado );
                    }
                    const float fim_y = ImGui::GetItemRectMax().y;
                    ImDrawList *dl = ImGui::GetWindowDrawList();
                    const ImVec2 a( ini.x - 5.0f, ini.y - 3.0f );
                    const ImVec2 b( ini.x + larg + 5.0f, fim_y + 3.0f );
                    dl->AddRectFilled( a, b, ImGui::GetColorU32( ImVec4( 1.0f, 1.0f, 1.0f, 0.025f ) ), 6.0f );
                    dl->AddRect( a, b, ImGui::GetColorU32( ui_estilo::cor_borda ), 6.0f );
                }
                ImGui::EndTable();
            }
            ImGui::PopStyleVar();
            for( const item_location &loc : bolsas ) {
                desenhar_item( loc, carregado );
            }
        }

        // Linha de resumo de uma bolsa fechada: "15 garrafas · vitaminas · mais 3".
        static void resumo( const std::vector<item *> &dentro ) {
            std::string txt;
            const size_t mostrar = std::min<size_t>( dentro.size(), 3 );
            for( size_t i = 0; i < mostrar; ++i ) {
                if( i > 0 ) {
                    txt += "  ·  ";
                }
                txt += remove_color_tags( dentro[i]->display_name( dentro[i]->count() ) );
            }
            if( dentro.size() > mostrar ) {
                txt += string_format( _d( "  ·  mais %d" ), static_cast<int>( dentro.size() - mostrar ) );
            }
            ImGui::Indent( ImGui::GetTreeNodeToLabelSpacing() );
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( "%s", txt.c_str() );
            ImGui::PopStyleColor();
            ImGui::Unindent( ImGui::GetTreeNodeToLabelSpacing() );
        }

        // Um item que é bolsa (com setinha para abrir e fechar) ou, se não for, uma linha simples.
        void desenhar_item( item_location loc, bool carregado, const char *onde = nullptr ) {
            if( !loc || !corresponde_ao_filtro( *loc ) ) {
                return;
            }
            item &it = *loc;
            std::vector<item *> dentro;
            for( item *filho : it.all_items_top( pocket_type::CONTAINER ) ) {
                dentro.push_back( filho );
            }
            if( dentro.empty() && !eh_bolsa( it ) ) {
                linha_item( loc, carregado );
                return;
            }
            ++mostrados;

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

            // Espaços no começo do rótulo abrem lugar para o ícone; FramePadding deixa
            // a linha alta o bastante para o sprite.
            const float espaco = std::max( 1.0f, ImGui::CalcTextSize( " " ).x );
            const std::string rotulo = std::string( static_cast<size_t>( ( lado_icone + 10.0f ) / espaco ) + 1,
                                                    ' ' ) + nome_e_extra( it ).first;
            ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 4.0f, ( lado_icone - ImGui::GetTextLineHeight() ) * 0.5f + 1.0f ) );
            const bool aberto = ImGui::TreeNodeEx( "##item", flags | ImGuiTreeNodeFlags_FramePadding, "%s", rotulo.c_str() );
            ImGui::PopStyleVar();
            interagir( loc, carregado, false );
            const ImVec2 a = ImGui::GetItemRectMin();
            const ImVec2 b = ImGui::GetItemRectMax();
            // Onde o ImGui começa o texto do nó (seta + 2 × FramePadding.x de 4).
            const float x_texto = a.x + ImGui::GetFontSize() + 8.0f;
            icone( it, ImVec2( x_texto + 2.0f + lado_icone * 0.5f, ( a.y + b.y ) * 0.5f ) );
            if( onde != nullptr ) {
                ImGui::SameLine( 0.0f, 8.0f );
                ui_estilo::suave( onde );
            }
            pilulas_de_estado( it );
            barra_de_ocupacao( it );

            const bool tem_filhos = !dentro.empty() && ( flags & ImGuiTreeNodeFlags_Leaf ) == 0;
            if( aberto && tem_filhos ) {
                std::vector<item_location> filhos;
                filhos.reserve( dentro.size() );
                for( item *filho : dentro ) {
                    filhos.emplace_back( loc, filho );
                }
                grade( filhos, carregado );
                ImGui::TreePop();
            } else if( !aberto && tem_filhos ) {
                resumo( dentro );
            }
            ImGui::PopID();
        }

        // Barra fina de quanto a bolsa está cheia, com a porcentagem, à direita da linha.
        static void barra_de_ocupacao( const item &it ) {
            if( !eh_bolsa( it ) ) {
                return;
            }
            const units::volume total = it.get_total_capacity();
            const float frac = static_cast<float>( units::to_milliliter( it.get_total_contained_volume() ) ) /
                               static_cast<float>( units::to_milliliter( total ) );
            const std::string pct = string_format( "%d%%", static_cast<int>( frac * 100.0f + 0.5f ) );
            const float largura_pct = ImGui::CalcTextSize( "100%" ).x;
            const float x = borda_direita() - 80.0f - 8.0f - largura_pct;
            if( x > ImGui::GetCursorPosX() ) {
                ImGui::SameLine( x );
            } else {
                ImGui::SameLine();
            }
            ui_estilo::barra( frac, 80.0f, frac > 0.85f ? ui_estilo::laranja.destaque_claro :
                              ui_estilo::cor_texto );
            ImGui::SameLine( 0.0f, 8.0f );
            ui_estilo::suave( pct.c_str() );
        }

        // Arrastar: a "fichinha" com o nome do item acompanha o mouse.
        void arrastar_e_soltar( const item_location &loc ) {
            ImGui::PushStyleColor( ImGuiCol_PopupBg, ui_estilo::cor_cartao_claro );
            ImGui::PushStyleColor( ImGuiCol_Border, tema_inv.destaque_claro );
            ImGui::PushStyleVar( ImGuiStyleVar_PopupRounding, 8.0f );
            ImGui::PushStyleVar( ImGuiStyleVar_PopupBorderSize, 1.5f );
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 12.0f, 8.0f ) );
            if( ImGui::BeginDragDropSource() ) {
                arrastando = loc;
                arrastando_grupo.clear();
                const int nada = 0;
                ImGui::SetDragDropPayload( payload_item, &nada, sizeof( nada ) );
                trazer_para_frente();
                const ImVec2 c = ImGui::GetCursorScreenPos();
                icone( *loc, ImVec2( c.x + lado_icone * 0.5f, c.y + lado_icone * 0.5f ) );
                ImGui::Dummy( ImVec2( lado_icone, lado_icone ) );
                ImGui::SameLine( 0.0f, 6.0f );
                ImGui::TextUnformatted( nome_e_extra( *loc ).first.c_str() );
                ImGui::EndDragDropSource();
            }
            ImGui::PopStyleVar( 3 );
            ImGui::PopStyleColor( 2 );
            if( loc->is_container() && ImGui::BeginDragDropTarget() ) {
                if( arrastando && pode_guardar( arrastando, loc ) &&
                    ImGui::AcceptDragDropPayload( payload_item ) ) {
                    pedido = pedido_acao{ tipo_acao::guardar, arrastando, loc };
                } else if( arrastando && arrastando.get_item() != loc.get_item() ) {
                    // Não cabe: diz por quê enquanto o item está sendo arrastado por cima.
                    ImGui::SetTooltip( "%s", motivo_nao_cabe( arrastando, loc ).c_str() );
                }
                ImGui::EndDragDropTarget();
            }
        }

        // A ação para a qual o item serve (tomar remédio, ler livro, vestir roupa…).
        // Devolve false se o item não tem uma ação principal clara.
        bool acao_principal( const item_location &loc, tipo_acao &tipo, std::string &rotulo ) const {
            const item &it = *loc;
            const item *dentro = nullptr;
            if( !it.is_comestible() && it.is_container() ) {
                const std::list<const item *> conteudo = it.all_items_top();
                if( conteudo.size() == 1 && conteudo.front()->is_comestible() ) {
                    dentro = conteudo.front();
                }
            }
            const item &comestivel = dentro != nullptr ? *dentro : it;
            const item_location mao = u.get_wielded_item();
            const bool na_mao = mao && mao.get_item() == loc.get_item();
            const std::string nome = remove_color_tags( comestivel.tname( 1, false ) );
            if( comestivel.is_comestible() ) {
                tipo = tipo_acao::comer;
                rotulo = ( comestivel.is_medication() ? _d( "Tomar " ) :
                           comestivel.made_of( phase_id::LIQUID ) ? _d( "Beber " ) : _d( "Comer " ) ) + nome;
                return true;
            }
            if( it.is_book() ) {
                tipo = tipo_acao::ler;
                rotulo = _d( "Ler " ) + nome;
                return true;
            }
            if( it.is_magazine() || ( it.is_gun() && na_mao ) ) {
                tipo = tipo_acao::recarregar;
                rotulo = _d( "Recarregar " ) + nome;
                return true;
            }
            if( it.is_gun() ) {
                tipo = tipo_acao::empunhar;
                rotulo = _d( "Empunhar " ) + nome;
                return true;
            }
            if( it.type->has_use() ) {
                tipo = tipo_acao::usar;
                rotulo = _d( "Usar " ) + nome;
                if( it.type->use_methods.size() == 1 ) {
                    const std::string acao = remove_color_tags( it.type->use_methods.begin()->second.get_name() );
                    if( !acao.empty() ) {
                        rotulo = acao + ": " + nome;
                    }
                }
                return true;
            }
            if( it.is_armor() && !u.is_worn( it ) ) {
                tipo = tipo_acao::vestir;
                rotulo = _d( "Vestir " ) + nome;
                return true;
            }
            if( !it.type->weapon_category.empty() && !na_mao && !u.is_worn( it ) ) {
                tipo = tipo_acao::empunhar;
                rotulo = _d( "Empunhar " ) + nome;
                return true;
            }
            return false;
        }

        void menu_de_contexto( const item_location &loc, bool carregado ) {
            ImGui::TextUnformatted( nome_limpo( *loc ).c_str() );
            ImGui::Separator();
            // As ações principais do item, direto (comer o que é comida, vestir roupa…).
            const item &it = *loc;
            const item *dentro = nullptr;
            if( !it.is_comestible() && it.is_container() ) {
                const std::list<const item *> conteudo = it.all_items_top();
                if( conteudo.size() == 1 && conteudo.front()->is_comestible() ) {
                    dentro = conteudo.front();
                }
            }
            const item &comestivel = dentro != nullptr ? *dentro : it;
            if( comestivel.is_comestible() ) {
                const bool bebida = comestivel.made_of( phase_id::LIQUID );
                const char *rot = comestivel.is_medication() ? _d( "Tomar" ) : bebida ? _d( "Beber" ) : _d( "Comer" );
                if( opcao( rot ) ) {
                    pedido = pedido_acao{ tipo_acao::comer, loc, item_location() };
                }
            }
            if( it.is_book() && opcao( _d( "Ler" ) ) ) {
                pedido = pedido_acao{ tipo_acao::ler, loc, item_location() };
            }
            if( it.type->has_use() && !it.is_comestible() && opcao( _d( "Usar" ) ) ) {
                pedido = pedido_acao{ tipo_acao::usar, loc, item_location() };
            }
            if( u.is_worn( it ) ) {
                if( opcao( _d( "Tirar" ) ) ) {
                    pedido = pedido_acao{ tipo_acao::tirar, loc, item_location() };
                }
            } else if( it.is_armor() && opcao( _d( "Vestir" ) ) ) {
                pedido = pedido_acao{ tipo_acao::vestir, loc, item_location() };
            }
            const item_location mao = u.get_wielded_item();
            if( !( mao && mao.get_item() == loc.get_item() ) && !u.is_worn( it ) && opcao( _d( "Empunhar" ) ) ) {
                pedido = pedido_acao{ tipo_acao::empunhar, loc, item_location() };
            }
            ImGui::Separator();
            if( !carregado && opcao( _d( "Pegar" ) ) ) {
                pedido = pedido_acao{ tipo_acao::pegar, loc, item_location() };
            }
            if( opcao( _d( "Ações do item…" ) ) ) {
                pedido = pedido_acao{ tipo_acao::menu_do_item, loc, item_location() };
            }
            if( opcao( _d( "Guardar em…" ) ) ) {
                guardar_alvo = loc;
                guardar_quadro = ImGui::GetFrameCount();
                menu_sel = 0;
            }
            if( it.is_container() && !it.all_items_top( pocket_type::CONTAINER ).empty() &&
                opcao( _d( "Passar o que tem dentro para…" ) ) ) {
                passar_alvo = loc;
                passar_quadro = ImGui::GetFrameCount();
                menu_sel = 0;
            }
            if( carregado && opcao( _d( "Largar no chão" ) ) ) {
                pedido = pedido_acao{ tipo_acao::largar, loc, item_location() };
            }
            ImGui::Separator();
            if( opcao( _d( "Este desenho ficou estranho" ) ) ) {
                ui_dialogos::anotar_desenho_estranho( "item", it.typeId().str() );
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
                if( opcao( nome.c_str() ) ) {
                    pedido = pedido_acao{ tipo_acao::guardar, loc, bolsa };
                }
            }
            if( !algum ) {
                ImGui::BeginDisabled();
                ImGui::MenuItem( _d( "Não cabe em nenhuma bolsa" ) );
                ImGui::EndDisabled();
                // O motivo, bolsa por bolsa (geralmente o comprimento).
                for( item_location &bolsa : bolsas_carregadas() ) {
                    if( bolsa.get_item() == loc.get_item() ) {
                        continue;
                    }
                    const std::string linha = remove_color_tags( bolsa->tname( 1, false ) ) + ": " +
                                              motivo_nao_cabe( loc, bolsa );
                    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                    ImGui::TextUnformatted( linha.c_str() );
                    ImGui::PopStyleColor();
                }
            }
        }

        // Para onde dá para passar o conteúdo de `origem`: bolsas que você carrega e
        // recipientes no chão em volta onde cabe pelo menos um dos itens.
        void lista_passar_para( const item_location &origem ) {
            std::vector<item_location> candidatos = bolsas_carregadas();
            map &here = get_map();
            for( const tripoint_bub_ms &p : here.points_in_radius( u.pos_bub(), 1 ) ) {
                if( !here.inbounds( p ) || !here.accessible_items( p ) || !u.sees( here, p ) ) {
                    continue;
                }
                for( item &it : here.i_at( p ) ) {
                    if( it.is_container() ) {
                        candidatos.emplace_back( map_cursor( p ), &it );
                    }
                }
            }
            const std::list<const item *> conteudo = origem->all_items_top( pocket_type::CONTAINER );
            bool algum = false;
            for( item_location &destino : candidatos ) {
                if( destino.get_item() == origem.get_item() || origem->has_item( *destino ) ) {
                    continue;
                }
                bool cabe_algo = false;
                for( const item *c : conteudo ) {
                    if( c != destino.get_item() && destino->can_contain( *c ).success() ) {
                        cabe_algo = true;
                        break;
                    }
                }
                if( !cabe_algo ) {
                    continue;
                }
                algum = true;
                std::string nome = remove_color_tags( destino->display_name() );
                if( destino.where() == item_location::type::map ) {
                    nome += _d( "  (no chão)" );
                }
                nome += string_format( _d( "  ·  %s %s livres" ),
                                       format_volume( destino->get_remaining_capacity() ), volume_units_abbr() );
                ImGui::PushID( destino.get_item() );
                if( opcao( nome.c_str() ) ) {
                    pedido = pedido_acao{ tipo_acao::passar_conteudo, origem, destino };
                }
                ImGui::PopID();
            }
            if( !algum ) {
                ImGui::BeginDisabled();
                ImGui::MenuItem( _d( "Nada daqui cabe em outro lugar" ) );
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
            // Recipiente aberto com líquido (tigela, balde): derramaria dentro da bolsa.
            if( oque->is_bucket_nonempty() ) {
                return false;
            }
            return onde->can_contain( *oque ).success();
        }

        // Por que `oque` não entra em `onde` (comprido demais, grande demais…).
        static std::string motivo_nao_cabe( const item_location &oque, const item_location &onde ) {
            if( oque->is_bucket_nonempty() ) {
                return _d( "É aberto e tem líquido dentro: derramaria. Beba, despeje ou passe para uma garrafa antes." );
            }
            if( oque->has_item( *onde ) ) {
                return _d( "Não dá para guardar uma bolsa dentro do que está dentro dela." );
            }
            if( oque.has_parent() && oque.parent_item().get_item() == onde.get_item() ) {
                return _d( "Já está aí dentro." );
            }
            const units::length comp = oque->length();
            const units::length max_comp = onde->max_containable_length();
            if( comp > max_comp ) {
                return string_format( _d( "Não cabe: é comprido demais (%d cm; aqui cabe até %d cm)." ),
                                      static_cast<int>( units::to_centimeter( comp ) ),
                                      static_cast<int>( units::to_centimeter( max_comp ) ) );
            }
            if( oque->volume() > onde->max_containable_volume() ) {
                return string_format( _d( "Não cabe: é grande demais (%s L; aqui cabe item de até %s L)." ),
                                      format_volume( oque->volume() ), format_volume( onde->max_containable_volume() ) );
            }
            if( oque->volume() > onde->get_remaining_capacity() ) {
                return string_format( _d( "Não cabe: falta espaço (precisa de %s L; sobram %s L)." ),
                                      format_volume( oque->volume() ), format_volume( onde->get_remaining_capacity() ) );
            }
            const ret_val<void> r = onde->can_contain( *oque );
            return r.success() ? std::string( _d( "Não dá para guardar aqui." ) ) : _d( "Não cabe: " ) + remove_color_tags( r.str() );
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
                return _d( "Dentro de: " ) + remove_color_tags( loc.parent_item()->display_name() );
            }
            if( loc.carrier() != nullptr ) {
                return _d( "Com você" );
            }
            return _d( "Ao seu alcance" );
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
        case tipo_acao::recarregar: {
            if( !p.alvo ) {
                return true;
            }
            item_location loc = p.alvo;
            g->recarregar_doug( loc );
            if( u.activity ) {
                reabrir_depois();
                return false;
            }
            return true;
        }
        case tipo_acao::comer:
        case tipo_acao::usar:
        case tipo_acao::ler:
        case tipo_acao::vestir:
        case tipo_acao::tirar:
        case tipo_acao::empunhar: {
            if( !p.alvo ) {
                return true;
            }
            item_location loc = p.alvo;
            if( p.tipo == tipo_acao::comer ) {
                // Garrafa de água: bebe a água de dentro.
                item_location alvo = loc;
                if( !loc->is_comestible() ) {
                    for( item *c : loc->all_items_top() ) {
                        if( c->is_comestible() ) {
                            alvo = item_location( loc, c );
                            break;
                        }
                    }
                }
                avatar_action::eat_or_use( u, alvo );
            } else if( p.tipo == tipo_acao::usar ) {
                u.use( loc );
            } else if( p.tipo == tipo_acao::ler ) {
                item_location livro = loc.obtain( u );
                u.read( livro );
            } else if( p.tipo == tipo_acao::vestir ) {
                u.wear( loc );
            } else if( p.tipo == tipo_acao::tirar ) {
                u.takeoff( loc );
            } else {
                u.wield( loc );
            }
            if( u.activity ) {
                reabrir_depois();
                return false;
            }
            return true;
        }
        case tipo_acao::guardar: {
            drop_locations itens;
            if( !p.grupo.empty() ) {
                for( const item_location &l : p.grupo ) {
                    if( l && l.get_item() != p.destino.get_item() ) {
                        itens.emplace_back( l, l->count() );
                    }
                }
            } else {
                itens.emplace_back( p.alvo, p.alvo->count() );
            }
            u.assign_activity( insert_item_activity_actor( p.destino, itens ) );
            reabrir_depois();
            return false;
        }
        case tipo_acao::passar_conteudo: {
            if( !p.alvo || !p.destino ) {
                return true;
            }
            std::vector<item_location> conteudo;
            item_location origem = p.alvo;
            for( item *c : origem->all_items_top( pocket_type::CONTAINER ) ) {
                if( c != p.destino.get_item() ) {
                    conteudo.emplace_back( origem, c );
                }
            }
            // Simula numa cópia do destino o que cabe, um item depois do outro.
            item copia = *p.destino;
            std::set<const item *> cabem;
            for( const item_location &l : conteudo ) {
                if( copia.can_contain( *l ).success() &&
                    copia.put_in( *l, pocket_type::CONTAINER ).success() ) {
                    cabem.insert( l.get_item() );
                }
            }
            drop_locations itens;
            if( cabem.size() == conteudo.size() ) {
                for( const item_location &l : conteudo ) {
                    itens.emplace_back( l, l->count() );
                }
            } else {
                // Não cabe tudo: o jogador escolhe (já vem marcado o que cabe).
                escolha_ui::config c;
                c.titulo = string_format( _d( "Passar para: %s" ), remove_color_tags( p.destino->tname( 1, false ) ) );
                c.dica = string_format( _d( "Não cabe tudo: cabem %d de %d itens (%s %s livres). Já vem marcado o que cabe; troque o que quiser e confirme com Enter." ),
                                        static_cast<int>( cabem.size() ), static_cast<int>( conteudo.size() ),
                                        format_volume( p.destino->get_remaining_capacity() ), volume_units_abbr() );
                c.tema = &ui_estilo::violeta;
                c.verbo = _d( "Passar" );
                c.so_estes = conteudo;
                c.so_estes_lugar = _d( "Dentro de: " ) + remove_color_tags( p.alvo->tname( 1, false ) );
                c.vazio = _d( "Nada para passar." );
                const item_location destino = p.destino;
                c.negar = [destino]( const item_location & l ) {
                    return destino->can_contain( *l ).success() ? std::string() :
                           std::string( _d( "Não cabe lá nem sozinho." ) );
                };
                c.resumo = []( const item_location & l ) {
                    return string_format( "%s %s", format_volume( l->volume() ), volume_units_abbr() );
                };
                c.marcado_no_inicio = [cabem]( const item_location & l ) {
                    return cabem.count( l.get_item() ) > 0;
                };
                itens = escolha_ui::escolher_varios( c );
                if( itens.empty() ) {
                    return true;
                }
            }
            u.assign_activity( insert_item_activity_actor( p.destino, itens ) );
            reabrir_depois();
            return false;
        }
        case tipo_acao::pegar: {
            std::vector<item_location> locs;
            std::vector<int> qtds;
            for( const item_location &l : p.grupo.empty() ? std::vector<item_location> { p.alvo } : p.grupo ) {
                if( l ) {
                    locs.push_back( l );
                    qtds.push_back( l->count() );
                }
            }
            u.assign_activity( pickup_activity_actor( locs, qtds, u.pos_bub(), false ) );
            reabrir_depois();
            return false;
        }
        case tipo_acao::largar:
            if( !p.grupo.empty() ) {
                drop_locations itens;
                for( const item_location &l : p.grupo ) {
                    if( l ) {
                        itens.emplace_back( l, l->count() );
                    }
                }
                u.drop( itens, p.lugar ? *p.lugar : u.pos_bub() );
            } else {
                u.drop( p.alvo, p.lugar ? *p.lugar : u.pos_bub() );
            }
            reabrir_depois();
            return false;
        case tipo_acao::receitas:
            if( p.alvo ) {
                fabricacao_ui::abrir_usando( p.alvo->typeId() );
            }
            return false;
        case tipo_acao::inventario_classico:
            game_menus::inv::common();
            return false;
        case tipo_acao::inventario_avancado:
            create_advanced_inv();
            return false;
    }
    return false;
}

} // namespace

void inventario_ui::lembrar_pego( const item_location &loc )
{
    if( !loc ) {
        return;
    }
    std::vector<pego> &lista = pegos_recentes();
    const item *ptr = loc.get_item();
    lista.erase( std::remove_if( lista.begin(), lista.end(), [ptr]( const pego & p ) {
        return p.ptr == ptr;
    } ), lista.end() );
    lista.push_back( { ptr, loc->typeId().str() } );
    if( lista.size() > 12 ) {
        lista.erase( lista.begin() );
    }
}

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
                // Sempre tem um item marcado (o primeiro, ao abrir), para dar para usar só o teclado.
                if( janela.marcar_primeiro_se_preciso() ) {
                    ui_manager::redraw();
                }
                if( janela.pedido ) {
                    pedido = janela.pedido;
                    janela.anexar_grupo( *pedido );
                    break;
                }
                const std::string acao = janela.has_button_action() ? janela.get_button_action() :
                                         janela.ctxt.handle_input();
                if( janela.pedido ) {
                    pedido = janela.pedido;
                    janela.anexar_grupo( *pedido );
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
                if( janela.menu_aberto ) {
                    // Menu do item aberto: o teclado anda nele.
                    const int ch = acao == "ANY_INPUT" ? janela.ctxt.get_raw_input().get_first_input() : 0;
                    const int np = ui_dialogos::tecla_numpad( ch );
                    if( acao == "QUIT" ) {
                        janela.fechar_menu = true;
                    } else if( ch == KEY_UP || np == '8' ) {
                        janela.mover_no_menu( -1 );
                    } else if( ch == KEY_DOWN || np == '2' ) {
                        janela.mover_no_menu( 1 );
                    } else if( acao == "TEXT.CONFIRM" || ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ' ||
                               np == '5' ) {
                        janela.menu_ativar = true;
                    }
                    continue;
                }
                if( acao == "QUIT" ) {
                    break;
                } else if( acao == "FILTER" ) {
                    janela.filtrando = true;
                } else if( acao == "RESET_FILTER" || acao == "TEXT.CLEAR" ) {
                    janela.clear_filter();
                } else if( acao == "TEXT.CONFIRM" ) {
                    janela.abrir_menu_do_selecionado();
                } else if( acao == "ANY_INPUT" ) {
                    const int ch = janela.ctxt.get_raw_input().get_first_input();
                    const int np = ui_dialogos::tecla_numpad( ch );
                    if( ch == KEY_UP || np == '8' ) {
                        janela.mover_selecao( -1 );
                    } else if( ch == KEY_DOWN || np == '2' ) {
                        janela.mover_selecao( 1 );
                    } else if( ch == KEY_PPAGE || np == '9' ) {
                        janela.mover_selecao( -8 );
                    } else if( ch == KEY_NPAGE || np == '3' ) {
                        janela.mover_selecao( 8 );
                    } else if( ch == KEY_LEFT || ch == KEY_RIGHT || np == '4' || np == '6' || ch == '\t' ) {
                        janela.trocar_coluna();
                    } else if( ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ' || np == '5' ) {
                        janela.abrir_menu_do_selecionado();
                    }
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

void inventario_ui::lembrar_feito( const item_location &loc )
{
    if( !loc ) {
        return;
    }
    std::vector<pego> &lista = feitos_recentes();
    const item *ptr = loc.get_item();
    lista.erase( std::remove_if( lista.begin(), lista.end(), [ptr]( const pego & p ) {
        return p.ptr == ptr;
    } ), lista.end() );
    lista.push_back( { ptr, loc->typeId().str() } );
    while( lista.size() > 30 ) {
        lista.erase( lista.begin() );
    }
}

void inventario_ui::lembrar_no_chao( const std::vector<item_location> &locs )
{
    std::vector<pego> &lista = colocados_recentes();
    for( const item_location &loc : locs ) {
        if( !loc ) {
            continue;
        }
        const item *ptr = loc.get_item();
        lista.erase( std::remove_if( lista.begin(), lista.end(), [ptr]( const pego & p ) {
            return p.ptr == ptr;
        } ), lista.end() );
        lista.push_back( { ptr, loc->typeId().str() } );
    }
    while( lista.size() > 10 ) {
        lista.erase( lista.begin() );
    }
}
