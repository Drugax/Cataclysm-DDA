#include "ui_fabricacao.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <optional>
#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "color.h"
#include "crafting.h"
#include "crafting_gui.h"
#include "input_context.h"
#include "inventory.h"
#include "item.h"
#include "itype.h"
#include "map.h"
#include "localized_comparator.h"
#include "messages.h"
#include "output.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "player_activity.h"
#include "ui_dialogos.h"
#include "input.h"
#include "requirements.h"
#include "skill.h"
#include "string_formatter.h"
#include "translation.h"
#include "ui_estilo.h"
#include "ui_manager.h"
#include "uistate.h"

namespace
{

// Cor do modo fabricação: laranja (o inventário usa turquesa). Ver ui_estilo.
const ui_estilo::tema &tema_fab = ui_estilo::laranja;
const ImVec4 &cor_texto_suave = ui_estilo::cor_suave;
const ImVec4 &cor_tem = ui_estilo::cor_tem;
const ImVec4 &cor_falta = ui_estilo::cor_falta;

enum class situacao { pode, pouco, longe };

// Tamanho do ícone (sprite ou "?") na lista de receitas.
constexpr float lado_icone = 24.0f;

struct info_receita {
    const recipe *rec = nullptr;
    std::string nome;
    situacao sit = situacao::longe;
    int faltando = 0;
    bool treino = false;   // receita de treino: pratica uma habilidade, não produz item
};

struct linha_req {
    std::string texto;
    bool tem = false;
    // Cada alternativa do grupo ("graveto", "tábua"…) e se você tem aquela.
    std::vector<std::pair<std::string, bool>> alternativas;
};

enum class tipo_pedido { fabricar, classico_na_receita, classico };

struct pedido_fabricacao {
    tipo_pedido tipo;
    const recipe *rec;
    int lote = 1;   // quantas de uma vez
};

// Quantos grupos de requisitos não têm nenhuma alternativa disponível.
template<typename T>
int grupos_faltando( const std::vector<std::vector<T>> &grupos, const inventory &inv,
                     const std::function<bool( const item & )> &filtro )
{
    int n = 0;
    for( const std::vector<T> &grupo : grupos ) {
        bool ok = grupo.empty();
        for( const T &alternativa : grupo ) {
            if( alternativa.has( inv, filtro, 1, craft_flags::start_only ) ) {
                ok = true;
                break;
            }
        }
        if( !ok ) {
            ++n;
        }
    }
    return n;
}

// Uma linha por grupo: alternativas ligadas por "ou", marcada se você tem alguma.
template<typename T>
void montar_linhas( const std::vector<std::vector<T>> &grupos, const inventory &inv,
                    const std::function<bool( const item & )> &filtro, std::vector<linha_req> &saida )
{
    for( const std::vector<T> &grupo : grupos ) {
        linha_req linha;
        for( size_t i = 0; i < grupo.size(); ++i ) {
            if( i > 0 ) {
                linha.texto += _d( " ou " );
            }
            const std::string alt = remove_color_tags( grupo[i].to_string( 1 ) );
            const bool tem_alt = grupo[i].has( inv, filtro, 1, craft_flags::start_only );
            linha.texto += alt;
            linha.alternativas.emplace_back( alt, tem_alt );
            if( tem_alt ) {
                linha.tem = true;
            }
        }
        if( !grupo.empty() ) {
            saida.push_back( linha );
        }
    }
}

// O jogador já fabricou este item? (O desenho só aparece depois da primeira vez.)
// As receitas usadas recentemente também contam, para saves anteriores a este registro.
bool ja_fabricou( const recipe &r )
{
    if( uistate.itens_fabricados.count( r.result() ) > 0 ) {
        return true;
    }
    return std::find( uistate.recent_recipes.begin(), uistate.recent_recipes.end(),
                      r.ident() ) != uistate.recent_recipes.end();
}

// Ícone da receita: o sprite do resultado, ou "?" se ainda não fabricou.
void icone_receita( const recipe &r, const ImVec2 &centro, float lado )
{
    if( r.is_practice() ) {
        return;
    }
    if( !ja_fabricou( r ) || !ui_estilo::sprite_do_tipo( r.result().str(), "", centro, lado ) ) {
        ui_estilo::interrogacao( centro, lado * 0.85f );
    }
}

const char *nome_situacao( situacao s )
{
    switch( s ) {
        case situacao::pode:
            return _d( "pode fazer" );
        case situacao::pouco:
            return _d( "falta pouco" );
        case situacao::longe:
            return _d( "falta mais" );
    }
    return "";
}

ImVec4 cor_situacao( situacao s )
{
    switch( s ) {
        case situacao::pode:
            return cor_tem;
        case situacao::pouco:
            return cor_falta;
        case situacao::longe:
            return cor_texto_suave;
    }
    return cor_texto_suave;
}

class fabricacao_janela : public cataimgui::window
{
    public:
        fabricacao_janela( avatar &personagem, const std::optional<itype_id> &usando,
                           const std::optional<tripoint_bub_ms> &onde ) :
            cataimgui::window( _d( "Fabricação" ), ImGuiWindowFlags_NoCollapse ), u( personagem ),
            componente( usando ), bancada( onde ) {
            if( componente ) {
                aba = 2;
                escolher_aba = true;
            }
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
            calcular_receitas();
        }

        input_context ctxt;
        bool filtrando = false;
        std::optional<pedido_fabricacao> pedido;
        bool fabricar_tudo = false;
        int lote = 1;                     // quantas fazer de uma vez
        const recipe *lote_de = nullptr;  // a receita a que `lote` se refere
        std::string aviso_lote;           // "só dá para fazer N" (quando passa do material)

        // Mais um no lote, se o material der para todos.
        void aumentar_lote() {
            if( lote_de == nullptr || lote >= 50 ) {
                return;
            }
            if( u.can_start_craft( lote_de, recipe_filter_flags::none, lote + 1 ) ) {
                lote++;
                aviso_lote.clear();
            } else {
                aviso_lote = lote == 1 ? std::string( _d( "Só dá para fazer 1 com o material que você tem." ) ) :
                             string_format( _d( "Só dá para fazer %d com o material que você tem." ), lote );
            }
        }
        int rolar_ate = -1;   // índice em `visiveis` para rolar a lista até lá (uma vez)

        // ---------- teclado ----------
        // Sobe/desce na lista (a receita marcada é a que aparece nos detalhes).
        void mover_selecao( int delta ) {
            if( visiveis.empty() ) {
                return;
            }
            int k = -1;
            for( size_t i = 0; i < visiveis.size(); ++i ) {
                if( receitas[visiveis[i]].rec == selecionada ) {
                    k = static_cast<int>( i );
                }
            }
            const int n = static_cast<int>( visiveis.size() );
            k = k < 0 ? 0 : std::clamp( k + delta, 0, n - 1 );
            selecionada = receitas[visiveis[k]].rec;
            rolar_para_selecionada = true;
        }
        void proxima_ordem() {
            ordem = ( ordem + 1 ) % 3;
        }
        void trocar_aba( int delta ) {
            aba = ( aba + delta + 4 ) % 4;
            escolher_aba = true;
            selecionada = nullptr;   // a primeira da aba nova fica marcada
        }
        // Enter/5/Espaço: fabrica (ou treina) a receita marcada, se der.
        void confirmar() {
            if( selecionada == nullptr ) {
                return;
            }
            for( const info_receita &i : receitas ) {
                if( i.rec == selecionada && i.sit == situacao::pode ) {
                    pedido = pedido_fabricacao{ tipo_pedido::fabricar, selecionada, i.treino ? 1 : lote };
                }
            }
        }

        // Abre na aba certa com `r` marcada (fabricar de novo, "fabricar isto"…).
        void escolher_receita( const recipe *r ) {
            selecionada = r;
            const auto it = std::find_if( receitas.begin(), receitas.end(), [r]( const info_receita & i ) {
                return i.rec == r;
            } );
            aba = 2;
            if( it != receitas.end() ) {
                aba = it->treino ? 3 : it->sit == situacao::pode ? 0 : it->sit == situacao::pouco ? 1 : 2;
            }
            escolher_aba = true;
            rolar_para_selecionada = true;
        }
        bool rolar_para_selecionada = false;

        void draw() override {
            const ui_estilo::escopo estilo( tema_fab );
            cataimgui::window::draw();
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.92f, 0.88f };
        }

        void draw_controls() override {
            if( componente ) {
                ImGui::PushStyleColor( ImGuiCol_Text, tema_fab.texto_claro );
                ImGui::Text( _d( "Receitas que usam %s" ), item::nname( *componente ).c_str() );
                ImGui::PopStyleColor();
                ImGui::SameLine();
                if( ImGui::SmallButton( _d( "Ver todas as receitas" ) ) ) {
                    componente.reset();
                    calcular_receitas();
                    aba_calculada = -1;
                    detalhes_de = nullptr;
                }
                ImGui::Spacing();
            }
            ImGui::PushStyleColor( ImGuiCol_Text, tema_fab.texto_claro );
            ImGui::TextUnformatted( _d( "O que você quer fazer?" ) );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            if( bancada ) {
                const std::string onde = _d( "fabricando em: " ) + remove_color_tags( get_map().name( *bancada ) );
                ui_estilo::suave( onde.c_str() );
            } else {
                ui_estilo::suave( _d( "busque pelo nome do item ou da receita" ) );
            }
            draw_filter( ctxt, filtrando );
            ImGui::SameLine();
            ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0, 0, 0, 0 ) );
            ImGui::PushStyleColor( ImGuiCol_Border, ui_estilo::cor_borda );
            ImGui::PushStyleVar( ImGuiStyleVar_FrameBorderSize, 1.0f );
            if( ImGui::Button( _d( "Fabricação clássica" ) ) ) {
                pedido = pedido_fabricacao{ tipo_pedido::classico, nullptr };
            }
            ImGui::PopStyleVar();
            ImGui::PopStyleColor( 2 );
            ImGui::Spacing();

            if( ImGui::BeginTabBar( "abas" ) ) {
                aba_item( _d( "Posso fazer agora" ), situacao::pode, 0 );
                aba_item( _d( "Falta pouco" ), situacao::pouco, 1 );
                aba_item( _d( "Todas" ), situacao::longe, 2 );
                aba_item( _d( "Treinos" ), situacao::longe, 3 );
                ImGui::EndTabBar();
            }
            {
                // Ordem da lista: a normal, ou pela dificuldade (nível de habilidade pedido).
                // (Botões em vez de lista suspensa: a lista suspensa não abria nesta tela.)
                ui_estilo::suave( _d( "Ordem:" ) );
                const char *ordens[] = { _d( "padrão" ), _d( "mais fácil primeiro" ), _d( "mais difícil primeiro" ) };
                for( int k = 0; k < 3; ++k ) {
                    ImGui::SameLine( 0.0f, k == 0 ? 8.0f : 4.0f );
                    if( ui_dialogos::pilula( ordens[k], ordem == k, tema_fab ) ) {
                        ordem = k;
                    }
                }
                ImGui::SameLine( 0.0f, 10.0f );
                ui_estilo::suave( _d( "(tecla o)" ) );
            }
            atualizar_lista_visivel();
            // Sempre tem uma receita marcada, para dar para usar só o teclado.
            if( !visiveis.empty() ) {
                bool ainda_visivel = false;
                for( const size_t i : visiveis ) {
                    if( receitas[i].rec == selecionada ) {
                        ainda_visivel = true;
                    }
                }
                if( !ainda_visivel ) {
                    selecionada = receitas[visiveis.front()].rec;
                    rolar_para_selecionada = true;
                }
            }

            ImGui::Spacing();
            const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 1.8f;
            ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, ImVec2( 10.0f, 0.0f ) );
            if( ImGui::BeginTable( "colunas", 2, ImGuiTableFlags_Resizable ) ) {
                ImGui::TableSetupColumn( _d( "Receitas" ), ImGuiTableColumnFlags_WidthStretch, 0.42f );
                ImGui::TableSetupColumn( _d( "Detalhes" ), ImGuiTableColumnFlags_WidthStretch, 0.58f );
                ImGui::TableNextRow();
                ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 10.0f, 10.0f ) );
                ImGui::TableSetColumnIndex( 0 );
                if( ImGui::BeginChild( "lista", ImVec2( 0, altura ),
                                       ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
                    desenhar_lista();
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 20.0f, 18.0f ) );
                ImGui::TableSetColumnIndex( 1 );
                if( ImGui::BeginChild( "detalhes", ImVec2( 0, altura ),
                                       ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
                    desenhar_detalhes();
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
                ImGui::EndTable();
            }
            ImGui::PopStyleVar();
            ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
            ImGui::TextWrapped( _d( "8/2: escolher  ·  4/6 ou Q/E: aba  ·  5, Enter ou Espaço: fabricar  ·  - e +: quantidade  ·  "
                                "o: ordem  ·  %s busca  ·  clique duplo: fabricar  ·  Esc fecha" ), ctxt.get_desc( "FILTER" ).c_str() );
            ImGui::PopStyleColor();
        }

    private:
        avatar &u;
        // Quando aberta por "Ver receitas que usam…" no inventário.
        std::optional<itype_id> componente;
        bool escolher_aba = false;
    public:
        // Bancada ou local de artesanato onde o item será feito (vazio = nas mãos).
        std::optional<tripoint_bub_ms> bancada;
    private:
        std::vector<info_receita> receitas;
        std::vector<size_t> visiveis;
        int contagem[4] = { 0, 0, 0, 0 };
        int aba = 0;
        int aba_calculada = -1;
        int ordem = 0;            // 0: padrão; 1: mais fácil primeiro; 2: mais difícil primeiro
        int ordem_calculada = -1;
        std::string filtro_calculado = "\x01";
        const recipe *selecionada = nullptr;
        const recipe *detalhes_de = nullptr;
        std::vector<linha_req> det_ferramentas;
        std::vector<linha_req> det_qualidades;
        std::vector<linha_req> det_materiais;

        // ---------- dados ----------

        void calcular_receitas() {
            receitas.clear();
            u.invalidate_crafting_inventory();
            const inventory &inv = u.crafting_inventory();
            const recipe_subset &conhecidas = u.get_group_available_recipes();
            const std::set<const recipe *> *usam = componente ? &conhecidas.of_component( *componente ) : nullptr;
            for( const recipe *r : conhecidas ) {
                if( r == nullptr || r->obsolete || r->is_nested() || r->is_blueprint() ||
                    // Algumas receitas (de mods) vêm sem categoria: ler a categoria vazia dava
                    // "invalid recipe_category id" ao abrir a tela.
                    ( !r->category.str().empty() && r->category.is_valid() && r->category->is_building ) ) {
                    continue;
                }
                if( usam != nullptr && usam->count( r ) == 0 ) {
                    continue;
                }
                info_receita info;
                info.rec = r;
                info.nome = remove_color_tags( r->result_name() );
                info.treino = r->is_practice();
                const auto filtro = r->get_component_filter( recipe_filter_flags::none );
                const bool tem_habilidades = r->skill_used.is_null() ||
                                             u.get_skill_level( r->skill_used ) >= r->get_difficulty( u );
                const bool tem_proficiencias = r->character_has_required_proficiencies( u );
                const bool da_para_fazer = ( !r->is_practice() || tem_habilidades ) && tem_proficiencias &&
                                           r->deduped_requirements().can_make_with_inventory( inv, filtro, 1,
                                                   craft_flags::start_only );
                if( da_para_fazer ) {
                    info.sit = situacao::pode;
                } else {
                    const requirement_data &req = r->simple_requirements();
                    info.faltando = grupos_faltando( req.get_tools(), inv, filtro ) +
                                    grupos_faltando( req.get_qualities(), inv, filtro ) +
                                    grupos_faltando( req.get_components(), inv, filtro ) +
                                    ( tem_proficiencias ? 0 : 1 );
                    info.sit = info.faltando <= 2 ? situacao::pouco : situacao::longe;
                }
                receitas.push_back( info );
            }
            std::sort( receitas.begin(), receitas.end(), []( const info_receita & a, const info_receita & b ) {
                if( a.sit != b.sit ) {
                    return static_cast<int>( a.sit ) < static_cast<int>( b.sit );
                }
                if( a.faltando != b.faltando ) {
                    return a.faltando < b.faltando;
                }
                return localized_compare( a.nome, b.nome );
            } );
            diferenciar_nomes_repetidos();
        }

        // Receitas diferentes com o mesmo resultado ("corda curta" duas vezes)
        // ganham o primeiro material de cada uma no nome: "corda curta (com barbante)".
        void diferenciar_nomes_repetidos() {
            std::map<std::string, int> vezes;
            for( const info_receita &info : receitas ) {
                ++vezes[info.nome];
            }
            for( info_receita &info : receitas ) {
                if( vezes[info.nome] < 2 ) {
                    continue;
                }
                const auto &materiais = info.rec->simple_requirements().get_components();
                if( !materiais.empty() && !materiais.front().empty() ) {
                    info.nome += _d( " (com " ) + item::nname( materiais.front().front().type ) + ")";
                }
            }
        }

        static bool na_aba( const info_receita &info, int qual ) {
            switch( qual ) {
                case 0:
                    return !info.treino && info.sit == situacao::pode;
                case 1:
                    return !info.treino && info.sit == situacao::pouco;
                case 2:
                    return !info.treino;
                default:
                    return info.treino;
            }
        }

        void atualizar_lista_visivel() {
            const std::string filtro = get_filter();
            if( filtro == filtro_calculado && aba == aba_calculada && ordem == ordem_calculada ) {
                return;
            }
            filtro_calculado = filtro;
            aba_calculada = aba;
            ordem_calculada = ordem;
            visiveis.clear();
            contagem[0] = contagem[1] = contagem[2] = contagem[3] = 0;
            for( size_t i = 0; i < receitas.size(); ++i ) {
                const info_receita &info = receitas[i];
                if( !filtro.empty() && !lcmatch( info.nome, filtro ) ) {
                    continue;
                }
                for( int a = 0; a < 4; ++a ) {
                    if( na_aba( info, a ) ) {
                        ++contagem[a];
                    }
                }
                if( na_aba( info, aba ) ) {
                    visiveis.push_back( i );
                }
            }
            if( ordem != 0 ) {
                const bool crescente = ordem == 1;
                std::stable_sort( visiveis.begin(), visiveis.end(), [&]( size_t a, size_t b ) {
                    const int da = receitas[a].rec->difficulty;
                    const int db = receitas[b].rec->difficulty;
                    if( da != db ) {
                        return crescente ? da < db : da > db;
                    }
                    return localized_compare( receitas[a].nome, receitas[b].nome );
                } );
            }
        }

        void carregar_detalhes( const recipe *r ) {
            if( detalhes_de == r ) {
                return;
            }
            detalhes_de = r;
            det_ferramentas.clear();
            det_qualidades.clear();
            det_materiais.clear();
            if( r == nullptr ) {
                return;
            }
            const inventory &inv = u.crafting_inventory();
            const auto filtro = r->get_component_filter( recipe_filter_flags::none );
            const requirement_data &req = r->simple_requirements();
            montar_linhas( req.get_tools(), inv, filtro, det_ferramentas );
            montar_linhas( req.get_qualities(), inv, filtro, det_qualidades );
            montar_linhas( req.get_components(), inv, filtro, det_materiais );
        }

        // ---------- partes da tela ----------

        void aba_item( const char *titulo, situacao, int indice ) {
            const std::string rotulo = string_format( "%s (%d)###aba%d", titulo, contagem[indice], indice );
            ImGuiTabItemFlags flags = ImGuiTabItemFlags_None;
            if( escolher_aba && indice == aba ) {
                flags |= ImGuiTabItemFlags_SetSelected;
                escolher_aba = false;
            }
            if( ImGui::BeginTabItem( rotulo.c_str(), nullptr, flags ) ) {
                aba = indice;
                ImGui::EndTabItem();
            }
        }

        void desenhar_lista() {
            if( visiveis.empty() ) {
                ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
                ImGui::TextWrapped( "%s", aba == 0 ?
                                    _d( "Nada que dê para fazer agora com o que você tem por perto. Veja a aba \"Falta pouco\"." ) :
                                    _d( "Nenhuma receita encontrada." ) );
                ImGui::PopStyleColor();
                return;
            }
            // Largura da pílula mais larga ("pode treinar"), mais a folga da pílula.
            const float largura_situacao = ImGui::CalcTextSize( _d( "pode treinar" ) ).x + 22.0f;
            ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( 10.0f, 4.0f ) );
            ImGui::PushStyleVar( ImGuiStyleVar_SelectableTextAlign, ImVec2( 0.0f, 0.5f ) );
            const float altura_linha = std::max( ImGui::GetTextLineHeight() + 12.0f, lado_icone + 8.0f );
            // Quantos espaços cabem na largura do ícone + folga.
            const float espaco = std::max( 1.0f, ImGui::CalcTextSize( " " ).x );
            const std::string recuo_icone( static_cast<size_t>( ( lado_icone + 16.0f ) / espaco ) + 1, ' ' );
            ImGuiListClipper clipper;
            clipper.Begin( static_cast<int>( visiveis.size() ) );
            int indice_sel = -1;
            if( rolar_para_selecionada ) {
                for( size_t k = 0; k < visiveis.size(); ++k ) {
                    if( receitas[visiveis[k]].rec == selecionada ) {
                        indice_sel = static_cast<int>( k );
                    }
                }
                if( indice_sel >= 0 ) {
                    clipper.IncludeItemByIndex( indice_sel );
                }
            }
            while( clipper.Step() ) {
                for( int linha = clipper.DisplayStart; linha < clipper.DisplayEnd; ++linha ) {
                    const info_receita &info = receitas[visiveis[static_cast<size_t>( linha )]];
                    ImGui::PushID( linha );
                    const bool sel = info.rec == selecionada;
                    // Espaços abrem lugar para o ícone (sprite ou "?") à esquerda do nome.
                    const std::string rotulo = ( info.treino ? "  " : recuo_icone ) + info.nome;
                    if( ImGui::Selectable( rotulo.c_str(), sel, ImGuiSelectableFlags_AllowDoubleClick,
                                           ImVec2( 0.0f, altura_linha ) ) ) {
                        rolar_para_selecionada = false;
                        selecionada = info.rec;
                        if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) && info.sit == situacao::pode ) {
                            pedido = pedido_fabricacao{ tipo_pedido::fabricar, info.rec };
                        }
                    }
                    if( linha == indice_sel ) {
                        ImGui::SetScrollHereY( 0.4f );
                        rolar_para_selecionada = false;
                    }
                    {
                        const ImVec2 a = ImGui::GetItemRectMin();
                        const ImVec2 b = ImGui::GetItemRectMax();
                        icone_receita( *info.rec, ImVec2( a.x + 6.0f + lado_icone * 0.5f, ( a.y + b.y ) * 0.5f ), lado_icone );
                    }
                    ImGui::SameLine( ImGui::GetWindowWidth() - largura_situacao -
                                     ImGui::GetStyle().WindowPadding.x - ImGui::GetStyle().ScrollbarSize );
                    ImGui::SetCursorPosY( ImGui::GetCursorPosY() + 6.0f );
                    pilula_situacao( info );
                    ImGui::PopID();
                }
            }
            ImGui::PopStyleVar( 2 );
        }

        static void pilula_situacao( const info_receita &info ) {
            switch( info.sit ) {
                case situacao::pode:
                    ui_estilo::pilula( info.treino ? _d( "pode treinar" ) : _d( "pode fazer" ), ui_estilo::cor_tem_fundo,
                                       ui_estilo::cor_tem );
                    break;
                case situacao::pouco:
                    ui_estilo::pilula( string_format( _d( "falta %d" ), info.faltando ).c_str(), ui_estilo::cor_falta_fundo,
                                       ui_estilo::cor_falta );
                    break;
                case situacao::longe:
                    ui_estilo::pilula( _d( "falta mais" ), ui_estilo::cor_cartao_claro, ui_estilo::cor_suave );
                    break;
            }
        }

        // Listas compridas de alternativas ficam resumidas; "+N outras" abre a lista toda.
        const recipe *expandidos_de = nullptr;
        std::set<std::string> expandidos;

        // Texto resumido de uma linha: mostra primeiro o que você tem (até 3), ou as 4
        // primeiras alternativas; o resto vira "+N outras".
        static std::string resumo( const linha_req &l, int &escondidas ) {
            constexpr size_t max_tem = 3;
            constexpr size_t max_falta = 4;
            std::vector<std::string> mostrar;
            if( l.tem ) {
                for( const auto &a : l.alternativas ) {
                    if( a.second && mostrar.size() < max_tem ) {
                        mostrar.push_back( a.first );
                    }
                }
            } else {
                for( const auto &a : l.alternativas ) {
                    if( mostrar.size() < max_falta ) {
                        mostrar.push_back( a.first );
                    }
                }
            }
            escondidas = static_cast<int>( l.alternativas.size() ) - static_cast<int>( mostrar.size() );
            std::string t;
            for( size_t i = 0; i < mostrar.size(); ++i ) {
                t += ( i == 0 ? "" : _d( " ou " ) ) + mostrar[i];
            }
            return t;
        }

        void secao( const char *titulo, const std::vector<linha_req> &linhas ) {
            if( linhas.empty() ) {
                return;
            }
            if( expandidos_de != selecionada ) {
                expandidos.clear();
                expandidos_de = selecionada;
            }
            ImGui::Spacing();
            ui_estilo::suave( titulo );
            const float largura_pilula = ImGui::CalcTextSize( _d( "falta" ) ).x + 22.0f;
            for( const linha_req &l : linhas ) {
                const float x0 = ImGui::GetCursorPosX();
                if( l.tem ) {
                    ui_estilo::pilula( _d( "tem" ), ui_estilo::cor_tem_fundo, ui_estilo::cor_tem );
                } else {
                    ui_estilo::pilula( _d( "falta" ), ui_estilo::cor_falta_fundo, ui_estilo::cor_falta );
                }
                ImGui::SameLine( x0 + largura_pilula );
                const std::string chave = std::string( titulo ) + "#" + std::to_string( &l - linhas.data() );
                const bool aberto = expandidos.count( chave ) > 0;
                int escondidas = 0;
                const std::string texto = aberto ? l.texto : resumo( l, escondidas );
                ImGui::BeginGroup();
                ImGui::PushStyleColor( ImGuiCol_Text, l.tem ? ui_estilo::cor_texto : ui_estilo::cor_falta );
                ImGui::TextWrapped( "%s", texto.c_str() );
                ImGui::PopStyleColor();
                if( escondidas > 0 || aberto ) {
                    const std::string rot = aberto ? std::string( _d( "mostrar menos" ) ) :
                                            string_format( l.tem ? _d( "+%d outras que também servem" ) : _d( "+%d outras opções" ),
                                                    escondidas );
                    ImGui::PushID( chave.c_str() );
                    ImGui::PushStyleColor( ImGuiCol_Text, tema_fab.destaque_claro );
                    if( ImGui::Selectable( rot.c_str(), false, ImGuiSelectableFlags_None,
                                           ImVec2( ImGui::CalcTextSize( rot.c_str() ).x, 0.0f ) ) ) {
                        if( aberto ) {
                            expandidos.erase( chave );
                        } else {
                            expandidos.insert( chave );
                        }
                    }
                    ImGui::PopStyleColor();
                    ImGui::PopID();
                }
                ImGui::EndGroup();
            }
        }

        void desenhar_detalhes() {
            if( selecionada == nullptr ) {
                ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
                ImGui::TextWrapped( "%s", _d( "Clique numa receita para ver o que ela precisa e o que está faltando." ) );
                ImGui::PopStyleColor();
                return;
            }
            carregar_detalhes( selecionada );
            const recipe &r = *selecionada;
            const auto it = std::find_if( receitas.begin(), receitas.end(), [&r]( const info_receita & i ) {
                return i.rec == &r;
            } );
            const situacao sit = it != receitas.end() ? it->sit : situacao::longe;

            const bool eh_treino = it != receitas.end() && it->treino;
            if( !eh_treino ) {
                const ImVec2 c = ImGui::GetCursorScreenPos();
                icone_receita( r, ImVec2( c.x + 20.0f, c.y + 18.0f ), 40.0f );
                ImGui::Indent( 52.0f );
            }
            ImGui::PushStyleColor( ImGuiCol_Text, tema_fab.texto_claro );
            ImGui::SetWindowFontScale( 1.3f );
            ImGui::TextWrapped( "%s", remove_color_tags( r.result_name() ).c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            if( !eh_treino ) {
                if( !ja_fabricou( r ) ) {
                    ui_estilo::suave( _d( "Você ainda não fabricou isto: o desenho aparece depois da primeira vez." ) );
                }
                ImGui::Unindent( 52.0f );
            }
            if( it != receitas.end() ) {
                pilula_situacao( *it );
            }
            // O botão fica em cima, para não precisar rolar até o fim da lista de ferramentas.
            ImGui::SameLine( 0.0f, 16.0f );
            ImGui::BeginDisabled( sit != situacao::pode );
            if( lote_de != &r ) {
                lote_de = &r;
                lote = 1;
                aviso_lote.clear();
            }
            const std::string rot_botao = eh_treino ? std::string( _d( "Treinar" ) ) : fabricar_tudo ?
                                          std::string( _d( "Fabricar o máximo" ) ) : lote > 1 ? string_format( _d( "Fabricar %d" ), lote ) :
                                          std::string( _d( "Fabricar" ) );
            if( ui_estilo::botao_principal( rot_botao.c_str(), tema_fab, ImVec2( 200.0f, 0.0f ) ) ) {
                pedido = pedido_fabricacao{ tipo_pedido::fabricar, &r, eh_treino ? 1 : lote };
            }
            ImGui::EndDisabled();
            if( !eh_treino && !fabricar_tudo && sit == situacao::pode ) {
                // Quantidade: o jogo faz todas de uma vez (fabricação em lote), se der material.
                ImGui::SameLine( 0.0f, 10.0f );
                ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 8.0f, 4.0f ) );
                if( ImGui::Button( "−##lote" ) && lote > 1 ) {
                    lote--;
                    aviso_lote.clear();
                }
                ImGui::SameLine( 0.0f, 4.0f );
                ImGui::Text( "%d", lote );
                ImGui::SameLine( 0.0f, 4.0f );
                if( ImGui::Button( "+##lote" ) ) {
                    aumentar_lote();
                }
                ImGui::PopStyleVar();
                if( ImGui::IsItemHovered() ) {
                    ImGui::SetTooltip( "%s", _d( "Quantas fazer de uma vez (também: - e + no teclado)." ) );
                }
                if( !aviso_lote.empty() ) {
                    ImGui::SameLine( 0.0f, 10.0f );
                    ImGui::AlignTextToFramePadding();
                    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                    ImGui::TextUnformatted( aviso_lote.c_str() );
                    ImGui::PopStyleColor();
                }
            }
            ImGui::Spacing();
            if( eh_treino ) {
                ImGui::PushStyleColor( ImGuiCol_Text, tema_fab.destaque_claro );
                ImGui::TextWrapped( "%s", _d( "Receita de treino: você pratica a habilidade durante o tempo indicado "
                                    "e não fabrica nenhum item." ) );
                ImGui::PopStyleColor();
            }
            ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
            if( !r.description.empty() ) {
                ImGui::TextWrapped( "%s", r.description.translated().c_str() );
            } else if( !eh_treino ) {
                const itype *tipo = item::find_type( r.result() );
                if( tipo != nullptr ) {
                    ImGui::TextWrapped( "%s", tipo->description.translated().c_str() );
                }
            }
            ImGui::PopStyleColor();

            ImGui::Spacing();
            ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
            ImGui::Text( _d( "Tempo: cerca de %s" ),
                         to_string( time_duration::from_moves( u.expected_time_to_craft( r, 1 ) ) ).c_str() );
            ImGui::PopStyleColor();

            if( !r.skill_used.is_null() ) {
                const int precisa = r.get_difficulty( u );
                const int tem = static_cast<int>( u.get_skill_level( r.skill_used ) );
                ImGui::PushStyleColor( ImGuiCol_Text, tem >= precisa ? cor_tem : cor_falta );
                ImGui::Text( _d( "Habilidade: %s %d  (você tem %d)%s" ), r.skill_used->name().c_str(), precisa, tem,
                             tem >= precisa ? "" : _d( "  · dá para tentar, mas pode falhar" ) );
                ImGui::PopStyleColor();
            }
            const std::string profs = r.required_proficiencies_string( &u );
            if( !profs.empty() ) {
                ImGui::TextWrapped( _d( "Proficiências: %s" ), remove_color_tags( profs ).c_str() );
            }

            secao( _d( "Ferramentas" ), det_ferramentas );
            secao( _d( "Qualidades de ferramenta" ), det_qualidades );
            secao( _d( "Materiais" ), det_materiais );

            ImGui::Spacing();
            ImGui::Spacing();
            if( ui_estilo::botao_secundario( _d( "Abrir esta receita na fabricação clássica" ) ) ) {
                pedido = pedido_fabricacao{ tipo_pedido::classico_na_receita, &r };
            }
        }
};

// Mesmas verificações que o jogo faz antes de fabricar (crafting.cpp).
bool pode_comecar( avatar &u, const recipe &r )
{
    if( u.morale_crafting_speed_multiplier( r ) <= 0.0f ) {
        add_msg( m_info, _d( "Seu humor está baixo demais para fabricar algo tão difícil…" ) );
        return false;
    }
    if( u.lighting_craft_speed_multiplier( r ) <= 0.0f ) {
        add_msg( m_info, _d( "Está escuro demais para fabricar!" ) );
        return false;
    }
    if( u.is_driving() ) {
        add_msg( m_info, _d( "Não dá para fabricar enquanto dirige!" ) );
        return false;
    }
    return true;
}

} // namespace

namespace
{
void abrir_tela( const std::optional<itype_id> &componente, const std::optional<tripoint_bub_ms> &bancada,
                 const recipe_id &inicial = recipe_id(), bool tudo = false );
} // namespace

void fabricacao_ui::abrir()
{
    abrir_tela( std::nullopt, std::nullopt );
}

void fabricacao_ui::abrir_usando( const itype_id &componente )
{
    abrir_tela( componente, std::nullopt );
}

void fabricacao_ui::abrir_na_bancada( const tripoint_bub_ms &bancada )
{
    abrir_tela( std::nullopt, bancada );
}

bool fabricacao_ui::classico_pedido = false;

void fabricacao_ui::abrir_com( const recipe_id &receita, const std::optional<tripoint_bub_ms> &onde, bool tudo )
{
    abrir_tela( std::nullopt, onde, receita, tudo );
}

namespace
{
void abrir_tela( const std::optional<itype_id> &componente, const std::optional<tripoint_bub_ms> &bancada,
                 const recipe_id &inicial, bool tudo )
{
    avatar &u = get_avatar();
    std::optional<pedido_fabricacao> pedido;
    {
        fabricacao_janela janela( u, componente, bancada );
        if( !inicial.str().empty() && inicial.is_valid() ) {
            janela.escolher_receita( &inicial.obj() );
        }
        janela.fabricar_tudo = tudo;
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
            } else if( acao == "TEXT.CONFIRM" ) {
                janela.confirmar();
            } else if( acao == "ANY_INPUT" ) {
                const int ch = janela.ctxt.get_raw_input().get_first_input();
                const int np = ui_dialogos::tecla_numpad( ch );
                if( ch == '+' || ch == '=' ) {
                    janela.aumentar_lote();
                } else if( ch == '-' && janela.lote > 1 ) {
                    janela.lote--;
                    janela.aviso_lote.clear();
                } else if( ch == KEY_UP || np == '8' ) {
                    janela.mover_selecao( -1 );
                } else if( ch == KEY_DOWN || np == '2' ) {
                    janela.mover_selecao( 1 );
                } else if( ch == KEY_PPAGE || np == '9' ) {
                    janela.mover_selecao( -10 );
                } else if( ch == KEY_NPAGE || np == '3' ) {
                    janela.mover_selecao( 10 );
                } else if( ch == KEY_LEFT || np == '4' || ch == 'q' || np == '7' ) {
                    janela.trocar_aba( -1 );
                } else if( ch == KEY_RIGHT || np == '6' || ch == 'e' || ch == '\t' ) {
                    janela.trocar_aba( 1 );
                } else if( ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ' || np == '5' ) {
                    janela.confirmar();
                } else if( ch == 'o' ) {
                    janela.proxima_ordem();
                }
            }
        }
    }
    if( !pedido ) {
        return;
    }
    switch( pedido->tipo ) {
        case tipo_pedido::fabricar:
            if( pedido->rec != nullptr && pode_comecar( u, *pedido->rec ) ) {
                if( tudo ) {
                    u.make_all_craft( pedido->rec->ident(), 1, bancada );
                } else {
                    // Garantia: nunca pedir mais do que o material dá (o jogo reclamava
                    // "Tried to start craft without sufficient charges").
                    int lote = std::max( 1, pedido->lote );
                    while( lote > 1 && !u.can_start_craft( pedido->rec, recipe_filter_flags::none, lote ) ) {
                        lote--;
                    }
                    u.make_craft( pedido->rec->ident(), lote, bancada );
                }
                if( !u.activity.is_null() ) {
                    // Terminou de fabricar: a tela volta, na mesma receita.
                    const recipe_id feita = pedido->rec->ident();
                    const std::optional<tripoint_bub_ms> onde = bancada;
                    ui_dialogos::reabrir_depois( [feita, onde]() {
                        abrir_tela( std::nullopt, onde, feita, false );
                    } );
                }
            }
            break;
        case tipo_pedido::classico_na_receita:
            fabricacao_ui::classico_pedido = true;
            u.craft( bancada, pedido->rec != nullptr ? pedido->rec->ident() : recipe_id() );
            fabricacao_ui::classico_pedido = false;
            break;
        case tipo_pedido::classico:
            fabricacao_ui::classico_pedido = true;
            u.craft( bancada );
            fabricacao_ui::classico_pedido = false;
            break;
    }
}
} // namespace
