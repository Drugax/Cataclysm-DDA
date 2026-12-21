#include "ui_construcao.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <climits>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "construction.h"
#include "construction_category.h"
#include "construction_group.h"
#include "game.h"
#include "input_context.h"
#include "inventory.h"
#include "item.h"
#include "localized_comparator.h"
#include "map.h"
#include "mapdata.h"
#include "messages.h"
#include "output.h"
#include "requirements.h"
#include "skill.h"
#include "string_formatter.h"
#include "translation.h"
#include "ui_estilo.h"
#include "ui_dialogos.h"
#include "input.h"
#include "ui_manager.h"
#include "uistate.h"

static const construction_group_str_id
construction_group_deconstruct_simple_furniture( "deconstruct_simple_furniture" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

namespace
{

// Cor do modo construção: verde (inventário turquesa, fabricação laranja). Ver ui_estilo.
const ui_estilo::tema &tema_con = ui_estilo::verde;

enum class situacao { pode, pouco, longe };

constexpr float lado_icone = 24.0f;

// O que falta para uma construção (uma "opção" de um grupo).
struct avaliacao {
    bool habilidade = false;
    bool materiais = false;
    bool lugar = false;
    int faltando = 0;   // requisitos que faltam (cada grupo de ferramenta/material conta 1)
};

struct info_grupo {
    construction_group_str_id grupo;
    construction_category_id categoria;
    std::string nome;
    std::vector<const construction *> opcoes;
    situacao sit = situacao::longe;
    int faltando = 0;
    bool so_falta_lugar = false;   // tem tudo, mas nenhuma casa ao lado serve
};

struct linha_req {
    std::string texto;
    bool tem = false;
};

enum class tipo_pedido { construir, classico_no_grupo, classico };

struct pedido_construcao {
    tipo_pedido tipo;
    construction_group_str_id grupo;
};

std::function<bool( const item & )> filtro_componentes()
{
    return []( const item & it ) {
        return is_crafting_component( it );
    };
}

template<typename T>
int grupos_faltando( const std::vector<std::vector<T>> &grupos, const inventory &inv )
{
    const auto filtro = filtro_componentes();
    int n = 0;
    for( const std::vector<T> &grupo : grupos ) {
        bool ok = grupo.empty();
        for( const T &alternativa : grupo ) {
            if( alternativa.has( inv, filtro, 1, craft_flags::none ) ) {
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

template<typename T>
void montar_linhas( const std::vector<std::vector<T>> &grupos, const inventory &inv,
                    std::vector<linha_req> &saida )
{
    const auto filtro = filtro_componentes();
    for( const std::vector<T> &grupo : grupos ) {
        linha_req linha;
        for( size_t i = 0; i < grupo.size(); ++i ) {
            if( i > 0 ) {
                linha.texto += _d( " ou " );
            }
            linha.texto += remove_color_tags( grupo[i].to_string( 1 ) );
            if( grupo[i].has( inv, filtro, 1, craft_flags::none ) ) {
                linha.tem = true;
            }
        }
        if( !grupo.empty() ) {
            saida.push_back( linha );
        }
    }
}

// Alguma das 8 casas em volta do personagem serve para esta construção?
bool tem_lugar_ao_lado( const construction &con )
{
    const tripoint_bub_ms eu = get_player_character().pos_bub();
    for( const tripoint_bub_ms &p : get_map().points_in_radius( eu, 1 ) ) {
        if( p != eu && can_construct( con, p ) ) {
            return true;
        }
    }
    return false;
}

avaliacao avaliar( Character &u, const inventory &inv, const construction &con,
                   const std::optional<tripoint_bub_ms> &alvo )
{
    avaliacao a;
    if( u.has_trait( trait_DEBUG_HS ) ) {
        a.habilidade = a.materiais = a.lugar = true;
        return a;
    }
    a.habilidade = u.meets_skill_requirements( con );
    a.materiais = con.requirements->can_make_with_inventory( inv, is_crafting_component, 1,
                  craft_flags::none, false );
    a.lugar = alvo ? can_construct( con, *alvo ) : tem_lugar_ao_lado( con );
    if( !a.materiais ) {
        const requirement_data &req = *con.requirements;
        a.faltando += std::max( 1, grupos_faltando( req.get_tools(), inv ) +
                                grupos_faltando( req.get_qualities(), inv ) +
                                grupos_faltando( req.get_components(), inv ) );
    }
    if( !a.habilidade ) {
        for( const auto &pr : con.required_skills ) {
            if( u.get_skill_level( pr.first ) < pr.second ) {
                ++a.faltando;
            }
        }
    }
    if( !a.lugar ) {
        ++a.faltando;
    }
    return a;
}

std::string nome_resultado( const construction &con )
{
    if( con.post_terrain.empty() ) {
        return std::string();
    }
    return con.post_is_furniture ? furn_str_id( con.post_terrain )->name() :
           ter_str_id( con.post_terrain )->name();
}

std::string descricao_resultado( const construction &con )
{
    if( con.post_terrain.empty() ) {
        return std::string();
    }
    return con.post_is_furniture ? furn_str_id( con.post_terrain )->description.translated() :
           ter_str_id( con.post_terrain )->description.translated();
}

// Primeira letra (UTF-8) de um texto, em maiúscula se for ASCII.
std::string primeira_letra( const std::string &s )
{
    if( s.empty() ) {
        return "·";
    }
    size_t n = 1;
    while( n < s.size() && ( static_cast<unsigned char>( s[n] ) & 0xC0 ) == 0x80 ) {
        ++n;
    }
    std::string r = s.substr( 0, n );
    if( n == 1 && r[0] >= 'a' && r[0] <= 'z' ) {
        r[0] = static_cast<char>( r[0] - 'a' + 'A' );
    }
    return r;
}

// O jogador já terminou esta construção alguma vez? (O desenho só aparece depois.)
bool ja_construiu( const info_grupo &g )
{
    return uistate.construcoes_feitas.count( g.grupo ) > 0;
}

// Ícone: "?" até a primeira vez; depois, o desenho do resultado no tileset ou,
// sem desenho, a inicial do nome num quadrado.
void icone_construcao( const info_grupo &g, const ImVec2 &centro, float lado )
{
    if( !ja_construiu( g ) ) {
        ui_estilo::interrogacao( centro, lado * 0.85f );
        return;
    }
    for( const construction *con : g.opcoes ) {
        if( !con->post_terrain.empty() &&
            ui_estilo::sprite_do_mapa( con->post_terrain, con->post_is_furniture, centro, lado ) ) {
            return;
        }
    }
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const float l = lado * 0.85f;
    const ImVec2 a( centro.x - l * 0.5f, centro.y - l * 0.5f );
    const ImVec2 b( centro.x + l * 0.5f, centro.y + l * 0.5f );
    dl->AddRectFilled( a, b, ImGui::GetColorU32( tema_con.fundo_suave ), l * 0.25f );
    const std::string letra = primeira_letra( g.nome );
    const ImVec2 t = ImGui::CalcTextSize( letra.c_str() );
    dl->AddText( ImVec2( centro.x - t.x * 0.5f, centro.y - t.y * 0.5f ),
                 ImGui::GetColorU32( tema_con.texto_claro ), letra.c_str() );
}

class construcao_janela : public cataimgui::window
{
    public:
        construcao_janela( avatar &personagem, const std::optional<tripoint_bub_ms> &onde ) :
            cataimgui::window( _d( "Construção" ), ImGuiWindowFlags_NoCollapse ), u( personagem ), alvo( onde ) {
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
            calcular();
        }

        input_context ctxt;
        bool filtrando = false;
        std::optional<pedido_construcao> pedido;

        void draw() override {
            const ui_estilo::escopo estilo( tema_con );
            cataimgui::window::draw();
        }

        bool vazio() const {
            return grupos.empty();
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.92f, 0.88f };
        }

        void draw_controls() override {
            ImGui::PushStyleColor( ImGuiCol_Text, tema_con.texto_claro );
            ImGui::TextUnformatted( _d( "O que você quer construir?" ) );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            if( alvo ) {
                const std::string onde = _d( "na casa que você clicou: " ) + remove_color_tags( get_map().name( *alvo ) );
                ui_estilo::suave( onde.c_str() );
            } else {
                ui_estilo::suave( _d( "a construção é feita numa das 8 casas ao seu lado" ) );
            }
            draw_filter( ctxt, filtrando );
            ImGui::SameLine();
            ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0, 0, 0, 0 ) );
            ImGui::PushStyleColor( ImGuiCol_Border, ui_estilo::cor_borda );
            ImGui::PushStyleVar( ImGuiStyleVar_FrameBorderSize, 1.0f );
            if( ImGui::Button( _d( "Construção clássica" ) ) ) {
                pedido = pedido_construcao{ tipo_pedido::classico, construction_group_str_id::NULL_ID() };
            }
            ImGui::PopStyleVar();
            ImGui::PopStyleColor( 2 );
            ImGui::Spacing();

            desenhar_categorias();
            ImGui::Spacing();

            if( ImGui::BeginTabBar( "abas" ) ) {
                aba_item( alvo ? _d( "Posso construir ali" ) : _d( "Posso construir aqui" ), 0 );
                aba_item( _d( "Falta pouco" ), 1 );
                aba_item( _d( "Todas" ), 2 );
                ImGui::EndTabBar();
            }
            aba_forcada = -1;
            {
                ui_estilo::suave( _d( "Ordem:" ) );
                const char *ordens[] = { _d( "padrão" ), _d( "mais fácil primeiro" ), _d( "mais difícil primeiro" ) };
                for( int k = 0; k < 3; ++k ) {
                    ImGui::SameLine( 0.0f, k == 0 ? 8.0f : 4.0f );
                    if( ui_dialogos::pilula( ordens[k], ordem == k, tema_con ) ) {
                        ordem = k;
                    }
                }
                ImGui::SameLine( 0.0f, 10.0f );
                ui_estilo::suave( _d( "(tecla o)" ) );
            }
            atualizar_lista_visivel();
            // Sempre tem uma construção marcada, para dar para usar só o teclado.
            if( !visiveis.empty() ) {
                bool ainda = false;
                for( const size_t i : visiveis ) {
                    if( selecionado && grupos[i].grupo == *selecionado ) {
                        ainda = true;
                    }
                }
                if( !ainda ) {
                    selecionado = grupos[visiveis.front()].grupo;
                    rolar_sel = true;
                }
            }

            ImGui::Spacing();
            const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 1.8f;
            ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, ImVec2( 10.0f, 0.0f ) );
            if( ImGui::BeginTable( "colunas", 2, ImGuiTableFlags_Resizable ) ) {
                ImGui::TableSetupColumn( _d( "Construções" ), ImGuiTableColumnFlags_WidthStretch, 0.42f );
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
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( _d( "8/2: escolher  ·  4/6 ou Q/E: aba  ·  5, Enter ou Espaço: construir  ·  o: ordem  ·  "
                                "%s busca  ·  clique duplo: construir  ·  Esc fecha" ), ctxt.get_desc( "FILTER" ).c_str() );
            ImGui::PopStyleColor();
        }

    private:
        avatar &u;
        // Casa escolhida no mapa (botão direito → "Construir aqui…"); vazio = qualquer casa ao lado.
        std::optional<tripoint_bub_ms> alvo;
        std::vector<info_grupo> grupos;
        std::vector<construction_category_id> categorias;   // só as que têm alguma construção
        std::vector<size_t> visiveis;
        int contagem[3] = { 0, 0, 0 };
        int aba = 0;
        // Categoria escolhida; nula = todas. Fica guardada entre aberturas da tela.
        static construction_category_id &categoria_escolhida() {
            static construction_category_id c = construction_category_id::NULL_ID();
            return c;
        }
        int aba_calculada = -1;
        int ordem = 0;            // 0: padrão; 1: mais fácil primeiro; 2: mais difícil primeiro
        int ordem_calculada = -1;
        construction_category_id categoria_calculada = construction_category_id( "\x01" );
        std::string filtro_calculado = "\x01";
        std::optional<construction_group_str_id> selecionado;
        bool rolar_sel = false;
        int aba_forcada = -1;
    public:
        // ---------- teclado ----------
        void mover_selecao( int delta ) {
            if( visiveis.empty() ) {
                return;
            }
            int k = -1;
            for( size_t i = 0; i < visiveis.size(); ++i ) {
                if( selecionado && grupos[visiveis[i]].grupo == *selecionado ) {
                    k = static_cast<int>( i );
                }
            }
            const int n = static_cast<int>( visiveis.size() );
            k = k < 0 ? 0 : std::clamp( k + delta, 0, n - 1 );
            selecionado = grupos[visiveis[k]].grupo;
            rolar_sel = true;
        }
        void trocar_aba( int delta ) {
            aba_forcada = ( aba + delta + 3 ) % 3;
            selecionado.reset();
        }
        void proxima_ordem() {
            ordem = ( ordem + 1 ) % 3;
        }
        void confirmar() {
            const info_grupo *g = grupo_selecionado();
            if( g != nullptr && g->sit == situacao::pode ) {
                pedido = pedido_construcao{ tipo_pedido::construir, g->grupo };
            }
        }
    private:

        // ---------- dados ----------

        void calcular() {
            grupos.clear();
            categorias.clear();
            u.invalidate_crafting_inventory();
            const inventory &inv = u.crafting_inventory();
            std::map<construction_group_str_id, size_t> indice;
            std::set<construction_category_id> cats_usadas;
            for( const construction &con : get_constructions() ) {
                if( !con.on_display ) {
                    continue;
                }
                auto achado = indice.find( con.group );
                if( achado == indice.end() ) {
                    info_grupo g;
                    g.grupo = con.group;
                    g.categoria = con.category;
                    g.nome = con.group->name();
                    g.faltando = INT_MAX;
                    indice[con.group] = grupos.size();
                    grupos.push_back( g );
                    cats_usadas.insert( con.category );
                    achado = indice.find( con.group );
                }
                grupos[achado->second].opcoes.push_back( &con );
            }
            for( info_grupo &g : grupos ) {
                for( const construction *con : g.opcoes ) {
                    const avaliacao a = avaliar( u, inv, *con, alvo );
                    if( a.habilidade && a.materiais && a.lugar ) {
                        g.sit = situacao::pode;
                        g.faltando = 0;
                        g.so_falta_lugar = false;
                        break;
                    }
                    if( a.faltando < g.faltando ) {
                        g.faltando = a.faltando;
                        g.so_falta_lugar = a.habilidade && a.materiais && !a.lugar;
                    }
                }
                if( g.sit != situacao::pode ) {
                    g.sit = g.faltando <= 2 ? situacao::pouco : situacao::longe;
                }
            }
            std::sort( grupos.begin(), grupos.end(), []( const info_grupo & a, const info_grupo & b ) {
                if( a.sit != b.sit ) {
                    return static_cast<int>( a.sit ) < static_cast<int>( b.sit );
                }
                if( a.faltando != b.faltando ) {
                    return a.faltando < b.faltando;
                }
                return localized_compare( a.nome, b.nome );
            } );
            for( const construction_category &c : construction_categories::get_all() ) {
                if( cats_usadas.count( c.id ) > 0 && c.id.str() != "ALL" && c.id.str() != "FILTER" ) {
                    categorias.push_back( c.id );
                }
            }
            aba_calculada = -1;
        }

        const info_grupo *grupo_selecionado() const {
            if( !selecionado ) {
                return nullptr;
            }
            for( const info_grupo &g : grupos ) {
                if( g.grupo == *selecionado ) {
                    return &g;
                }
            }
            return nullptr;
        }

        static bool na_aba( const info_grupo &g, int qual ) {
            switch( qual ) {
                case 0:
                    return g.sit == situacao::pode;
                case 1:
                    return g.sit == situacao::pouco;
                default:
                    return true;
            }
        }

        void atualizar_lista_visivel() {
            const std::string filtro = get_filter();
            const construction_category_id cat = categoria_escolhida();
            if( filtro == filtro_calculado && aba == aba_calculada && cat == categoria_calculada &&
                ordem == ordem_calculada ) {
                return;
            }
            ordem_calculada = ordem;
            filtro_calculado = filtro;
            aba_calculada = aba;
            categoria_calculada = cat;
            visiveis.clear();
            contagem[0] = contagem[1] = contagem[2] = 0;
            for( size_t i = 0; i < grupos.size(); ++i ) {
                const info_grupo &g = grupos[i];
                if( !cat.is_null() && g.categoria != cat ) {
                    continue;
                }
                if( !filtro.empty() && !lcmatch( g.nome, filtro ) ) {
                    bool achou = false;
                    for( const construction *con : g.opcoes ) {
                        if( lcmatch( nome_resultado( *con ), filtro ) ) {
                            achou = true;
                            break;
                        }
                    }
                    if( !achou ) {
                        continue;
                    }
                }
                for( int a = 0; a < 3; ++a ) {
                    if( na_aba( g, a ) ) {
                        ++contagem[a];
                    }
                }
                if( na_aba( g, aba ) ) {
                    visiveis.push_back( i );
                }
            }
            if( ordem != 0 ) {
                // Dificuldade = soma dos níveis de habilidade pedidos pela opção mais fácil do grupo.
                const auto dificuldade = [&]( size_t k ) {
                    int menor = INT_MAX;
                    for( const construction *con : grupos[k].opcoes ) {
                        int soma = 0;
                        for( const auto &pr : con->required_skills ) {
                            soma += pr.second;
                        }
                        menor = std::min( menor, soma );
                    }
                    return menor == INT_MAX ? 0 : menor;
                };
                const bool crescente = ordem == 1;
                std::stable_sort( visiveis.begin(), visiveis.end(), [&]( size_t a, size_t b ) {
                    const int da = dificuldade( a );
                    const int db = dificuldade( b );
                    if( da != db ) {
                        return crescente ? da < db : da > db;
                    }
                    return localized_compare( grupos[a].nome, grupos[b].nome );
                } );
            }
        }

        // ---------- partes da tela ----------

        // Uma fileira de pílulas clicáveis: "Todas" e uma por categoria.
        void desenhar_categorias() {
            const auto botao = [this]( const std::string & rotulo, const construction_category_id & id ) {
                const bool ativa = categoria_escolhida() == id;
                ImGui::PushStyleColor( ImGuiCol_Button, ativa ? tema_con.destaque : ui_estilo::cor_cartao_claro );
                ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ativa ? tema_con.destaque_hover :
                                       tema_con.fundo_suave );
                ImGui::PushStyleColor( ImGuiCol_Text, ativa ? ImVec4( 1, 1, 1, 1 ) : ui_estilo::cor_texto );
                ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, 999.0f );
                ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 10.0f, 3.0f ) );
                const float largura = ImGui::CalcTextSize( rotulo.c_str() ).x + 20.0f;
                const float sobra = ImGui::GetContentRegionAvail().x;
                if( sobra < largura ) {
                    ImGui::NewLine();
                }
                if( ImGui::Button( rotulo.c_str() ) ) {
                    categoria_escolhida() = id;
                }
                ImGui::PopStyleVar( 2 );
                ImGui::PopStyleColor( 3 );
                ImGui::SameLine( 0.0f, 6.0f );
            };
            botao( "Todas###cat_todas", construction_category_id::NULL_ID() );
            for( const construction_category_id &id : categorias ) {
                botao( id->name() + "###cat_" + id.str(), id );
            }
            ImGui::NewLine();
        }

        void aba_item( const char *titulo, int indice ) {
            const std::string rotulo = string_format( "%s (%d)###aba%d", titulo, contagem[indice], indice );
            if( ImGui::BeginTabItem( rotulo.c_str(), nullptr,
                                     aba_forcada == indice ? ImGuiTabItemFlags_SetSelected : 0 ) ) {
                aba = indice;
                ImGui::EndTabItem();
            }
        }

        void desenhar_lista() {
            if( visiveis.empty() ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextWrapped( "%s", aba == 0 ?
                                    ( alvo ? _d( "Nada que dê para construir na casa que você clicou agora. Veja a aba "
                                      "\"Falta pouco\"." ) :
                                      _d( "Nada que dê para construir aqui agora. Veja a aba \"Falta pouco\": às vezes "
                                      "só falta ficar ao lado do lugar certo (terra para cavar, uma parede para "
                                      "consertar…)." ) ) :
                                    _d( "Nenhuma construção encontrada." ) );
                ImGui::PopStyleColor();
                return;
            }
            const float largura_situacao = ImGui::CalcTextSize( _d( "pode construir" ) ).x + 22.0f;
            ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( 10.0f, 4.0f ) );
            ImGui::PushStyleVar( ImGuiStyleVar_SelectableTextAlign, ImVec2( 0.0f, 0.5f ) );
            const float altura_linha = std::max( ImGui::GetTextLineHeight() + 12.0f, lado_icone + 8.0f );
            ImGuiListClipper clipper;
            clipper.Begin( static_cast<int>( visiveis.size() ) );
            int indice_sel = -1;
            if( rolar_sel ) {
                for( size_t k = 0; k < visiveis.size(); ++k ) {
                    if( selecionado && grupos[visiveis[k]].grupo == *selecionado ) {
                        indice_sel = static_cast<int>( k );
                    }
                }
                if( indice_sel >= 0 ) {
                    clipper.IncludeItemByIndex( indice_sel );
                }
            }
            while( clipper.Step() ) {
                for( int linha = clipper.DisplayStart; linha < clipper.DisplayEnd; ++linha ) {
                    const info_grupo &g = grupos[visiveis[static_cast<size_t>( linha )]];
                    ImGui::PushID( linha );
                    const bool sel = selecionado && *selecionado == g.grupo;
                    if( linha == indice_sel ) {
                        ImGui::SetScrollHereY( 0.4f );
                        rolar_sel = false;
                    }
                    // O nome é desenhado à parte, cortado com "…" antes da pílula.
                    if( ImGui::Selectable( "##linha", sel, ImGuiSelectableFlags_AllowDoubleClick,
                                           ImVec2( 0.0f, altura_linha ) ) ) {
                        selecionado = g.grupo;
                        if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) && g.sit == situacao::pode ) {
                            pedido = pedido_construcao{ tipo_pedido::construir, g.grupo };
                        }
                    }
                    {
                        const ImVec2 a = ImGui::GetItemRectMin();
                        const ImVec2 b = ImGui::GetItemRectMax();
                        icone_construcao( g, ImVec2( a.x + 6.0f + lado_icone * 0.5f, ( a.y + b.y ) * 0.5f ), lado_icone );
                        const float x_nome = a.x + lado_icone + 16.0f;
                        const float limite = std::max( x_nome + 20.0f, b.x - largura_situacao - 8.0f );
                        const float y_texto = a.y + ( b.y - a.y - ImGui::GetTextLineHeight() ) * 0.5f;
                        ImGui::RenderTextEllipsis( ImGui::GetWindowDrawList(), ImVec2( x_nome, y_texto ),
                                                   ImVec2( limite, y_texto + ImGui::GetTextLineHeight() ), limite, limite,
                                                   g.nome.c_str(), nullptr, nullptr );
                    }
                    ImGui::SameLine( ImGui::GetWindowWidth() - largura_situacao -
                                     ImGui::GetStyle().WindowPadding.x - ImGui::GetStyle().ScrollbarSize );
                    ImGui::SetCursorPosY( ImGui::GetCursorPosY() + 6.0f );
                    pilula_situacao( g );
                    ImGui::PopID();
                }
            }
            ImGui::PopStyleVar( 2 );
        }

        void pilula_situacao( const info_grupo &g ) const {
            switch( g.sit ) {
                case situacao::pode:
                    ui_estilo::pilula( _d( "pode construir" ), ui_estilo::cor_tem_fundo, ui_estilo::cor_tem );
                    break;
                case situacao::pouco:
                    if( g.so_falta_lugar ) {
                        ui_estilo::pilula( alvo ? _d( "não dá ali" ) : _d( "falta lugar" ), ui_estilo::cor_falta_fundo,
                                           ui_estilo::cor_falta );
                    } else {
                        ui_estilo::pilula( string_format( _d( "falta %d" ), g.faltando ).c_str(), ui_estilo::cor_falta_fundo,
                                           ui_estilo::cor_falta );
                    }
                    break;
                case situacao::longe:
                    ui_estilo::pilula( _d( "falta mais" ), ui_estilo::cor_cartao_claro, ui_estilo::cor_suave );
                    break;
            }
        }

        static void linha_com_pilula( bool tem, const std::string &texto ) {
            const float largura_pilula = ImGui::CalcTextSize( _d( "falta" ) ).x + 22.0f;
            const float x0 = ImGui::GetCursorPosX();
            if( tem ) {
                ui_estilo::pilula( _d( "tem" ), ui_estilo::cor_tem_fundo, ui_estilo::cor_tem );
            } else {
                ui_estilo::pilula( _d( "falta" ), ui_estilo::cor_falta_fundo, ui_estilo::cor_falta );
            }
            ImGui::SameLine( x0 + largura_pilula );
            ImGui::PushStyleColor( ImGuiCol_Text, tem ? ui_estilo::cor_texto : ui_estilo::cor_falta );
            ImGui::TextWrapped( "%s", texto.c_str() );
            ImGui::PopStyleColor();
        }

        static void secao( const char *titulo, const std::vector<linha_req> &linhas ) {
            if( linhas.empty() ) {
                return;
            }
            ImGui::Spacing();
            ui_estilo::suave( titulo );
            for( const linha_req &l : linhas ) {
                linha_com_pilula( l.tem, l.texto );
            }
        }

        // Um cartão por opção do grupo (ex.: parede de madeira com tábuas ou com troncos).
        void desenhar_opcao( const construction &con, int numero, int total ) {
            const inventory &inv = u.crafting_inventory();
            const avaliacao a = avaliar( u, inv, con, alvo );
            const std::string id_cartao = string_format( "opcao%d", numero );
            ui_estilo::comecar_cartao( id_cartao.c_str(), a.habilidade && a.materiais && a.lugar, tema_con );

            const std::string resultado = nome_resultado( con );
            if( total > 1 ) {
                ImGui::PushStyleColor( ImGuiCol_Text, tema_con.texto_claro );
                ImGui::Text( _d( "Opção %d de %d" ), numero, total );
                ImGui::PopStyleColor();
            }
            if( !resultado.empty() ) {
                const ImVec2 c = ImGui::GetCursorScreenPos();
                const bool desenhou = ja_construiu( *grupo_selecionado() ) &&
                                      ui_estilo::sprite_do_mapa( con.post_terrain, con.post_is_furniture,
                                              ImVec2( c.x + 16.0f, c.y + 16.0f ), 32.0f );
                if( desenhou ) {
                    ImGui::Indent( 42.0f );
                }
                ImGui::Text( _d( "Resultado: %s" ), resultado.c_str() );
                const std::string desc = descricao_resultado( con );
                if( !desc.empty() ) {
                    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                    ImGui::TextWrapped( "%s", desc.c_str() );
                    ImGui::PopStyleColor();
                }
                if( desenhou ) {
                    ImGui::Unindent( 42.0f );
                    ImGui::Dummy( ImVec2( 0.0f, std::max( 0.0f, c.y + 34.0f - ImGui::GetCursorScreenPos().y ) ) );
                }
            }

            // Onde: o que precisa existir na casa ao lado.
            ImGui::Spacing();
            ui_estilo::suave( _d( "Onde" ) );
            std::string onde;
            if( !con.pre_terrain.empty() ) {
                std::vector<std::string> nomes;
                for( const std::string &pre : con.pre_terrain ) {
                    nomes.push_back( con.pre_is_furniture ? furn_str_id( pre )->name() : ter_str_id( pre )->name() );
                }
                onde = _d( "Em cima de: " ) + enumerate_as_string( nomes, enumeration_conjunction::or_ );
            } else {
                onde = _d( "Numa casa ao seu lado" );
            }
            if( alvo ) {
                onde += a.lugar ? _d( "  (a casa que você clicou serve)" ) : _d( "  (a casa que você clicou não serve)" );
            } else {
                onde += a.lugar ? _d( "  (há um lugar assim ao seu lado)" ) : _d( "  (nenhuma casa ao seu lado serve)" );
            }
            linha_com_pilula( a.lugar, onde );
            if( !con.pre_note.empty() ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextWrapped( _d( "Observação: %s" ), con.pre_note.translated().c_str() );
                ImGui::PopStyleColor();
            }

            ImGui::Spacing();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::Text( _d( "Tempo: cerca de %s" ), to_string( time_duration::from_moves( con.adjusted_time() ) ).c_str() );
            ImGui::PopStyleColor();

            if( !con.required_skills.empty() ) {
                ImGui::Spacing();
                ui_estilo::suave( _d( "Habilidades" ) );
                for( const auto &pr : con.required_skills ) {
                    const int tem = static_cast<int>( u.get_skill_level( pr.first ) );
                    linha_com_pilula( tem >= pr.second, string_format( _d( "%s %d  (você tem %d)" ),
                                      pr.first->name(), pr.second, tem ) );
                }
            }

            std::vector<linha_req> ferramentas;
            std::vector<linha_req> qualidades;
            std::vector<linha_req> materiais;
            const requirement_data &req = *con.requirements;
            montar_linhas( req.get_tools(), inv, ferramentas );
            montar_linhas( req.get_qualities(), inv, qualidades );
            montar_linhas( req.get_components(), inv, materiais );
            secao( _d( "Ferramentas" ), ferramentas );
            secao( _d( "Qualidades de ferramenta" ), qualidades );
            secao( _d( "Materiais" ), materiais );
            if( ferramentas.empty() && qualidades.empty() && materiais.empty() ) {
                ImGui::Spacing();
                ui_estilo::suave( _d( "Não precisa de ferramentas nem materiais." ) );
            }
            ui_estilo::terminar_cartao();
        }

        void desenhar_detalhes() {
            const info_grupo *g = grupo_selecionado();
            if( g == nullptr ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextWrapped( "%s", _d( "Clique numa construção para ver o que ela precisa e o que está faltando." ) );
                ImGui::Spacing();
                ImGui::PushStyleColor( ImGuiCol_Text, tema_con.texto_claro );
                ImGui::TextWrapped( "%s", _d( "Como funciona" ) );
                ImGui::PopStyleColor();
                ImGui::TextWrapped( "%s", _d( "1. Escolha uma construção e clique em Construir." ) );
                if( alvo ) {
                    ImGui::TextWrapped( "%s", _d( "2. A obra começa na casa que você clicou com o botão direito." ) );
                } else {
                    ImGui::TextWrapped( "%s", _d( "2. No mapa, as casas ao seu lado onde dá para construir ficam destacadas. "
                                        "Escolha uma com as setas (ou o clique) e confirme." ) );
                }
                ImGui::TextWrapped( "%s", _d( "3. O personagem trabalha sozinho até terminar. Se for interrompido, "
                                    "examine a obra pela metade para continuar." ) );
                ImGui::PopStyleColor();
                return;
            }
            const ImVec2 c = ImGui::GetCursorScreenPos();
            icone_construcao( *g, ImVec2( c.x + 20.0f, c.y + 18.0f ), 40.0f );
            ImGui::Indent( 52.0f );
            ImGui::PushStyleColor( ImGuiCol_Text, tema_con.texto_claro );
            ImGui::SetWindowFontScale( 1.3f );
            ImGui::TextWrapped( "%s", g->nome.c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            ui_estilo::suave( g->categoria.is_valid() ? g->categoria->name().c_str() : "" );
            if( !ja_construiu( *g ) ) {
                ui_estilo::suave( _d( "Você ainda não construiu isto: o desenho aparece depois da primeira vez." ) );
            }
            ImGui::Unindent( 52.0f );
            pilula_situacao( *g );
            if( g->so_falta_lugar ) {
                ImGui::SameLine();
                ui_estilo::suave( alvo ? _d( "você tem tudo, mas não dá para fazer isto na casa que você clicou" ) :
                                  _d( "você tem tudo; só precisa ficar ao lado de um lugar que sirva" ) );
            }
            ImGui::Spacing();

            const int total = static_cast<int>( g->opcoes.size() );
            for( int i = 0; i < total; ++i ) {
                ImGui::PushID( i );
                desenhar_opcao( *g->opcoes[static_cast<size_t>( i )], i + 1, total );
                ImGui::PopID();
                ImGui::Spacing();
            }

            ImGui::Spacing();
            ImGui::BeginDisabled( g->sit != situacao::pode );
            if( ui_estilo::botao_principal( _d( "Construir" ), tema_con ) ) {
                pedido = pedido_construcao{ tipo_pedido::construir, g->grupo };
            }
            ImGui::EndDisabled();
            if( ui_estilo::botao_secundario( _d( "Abrir esta construção na construção clássica" ) ) ) {
                pedido = pedido_construcao{ tipo_pedido::classico_no_grupo, g->grupo };
            }
        }
};

// O personagem enxerga o bastante para construir algo deste grupo? (Igual ao menu original.)
bool enxerga_para_construir( Character &u, const construction_group_str_id &grupo )
{
    if( u.fine_detail_vision_mod() < 4 || u.has_trait( trait_DEBUG_HS ) ) {
        return true;
    }
    for( const construction *con : constructions_by_group( grupo ) ) {
        if( con->dark_craftable ) {
            return true;
        }
    }
    return false;
}

// Primeira opção do grupo que dá para começar na casa `p` agora.
const construction *opcao_em( avatar &u, const construction_group_str_id &grupo, const tripoint_bub_ms &p )
{
    u.invalidate_crafting_inventory();
    const inventory &inv = u.crafting_inventory();
    for( const construction *con : constructions_by_group( grupo ) ) {
        if( con->on_display && can_construct( *con, p ) && player_can_build( u, inv, *con, true ) ) {
            return con;
        }
    }
    return nullptr;
}

// Começa a construir: na casa `alvo`, se houver; senão o jogo pergunta onde.
void comecar( avatar &u, const construction_group_str_id &grupo, const std::optional<tripoint_bub_ms> &alvo )
{
    if( grupo != construction_group_deconstruct_simple_furniture && !enxerga_para_construir( u, grupo ) ) {
        add_msg( m_info, _d( "Está escuro demais para construir agora." ) );
        return;
    }
    if( !g->warn_player_maybe_anger_local_faction( true ) ) {
        return;
    }
    uistate.last_construction = grupo;
    if( !alvo ) {
        place_construction( { grupo } );
        return;
    }
    const construction *con = opcao_em( u, grupo, *alvo );
    if( con == nullptr ) {
        add_msg( m_info, _d( "Não dá para construir isso ali." ) );
        return;
    }
    place_construction_at( *con, *alvo );
}

void abrir_tela( const std::optional<tripoint_bub_ms> &alvo )
{
    avatar &u = get_avatar();
    std::optional<pedido_construcao> pedido;
    {
        construcao_janela janela( u, alvo );
        if( janela.vazio() ) {
            popup( _d( "Não há nada que você saiba construir." ) );
            return;
        }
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
                if( ch == KEY_UP || np == '8' ) {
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
        case tipo_pedido::construir:
            comecar( u, pedido->grupo, alvo );
            break;
        case tipo_pedido::classico_no_grupo: {
            uistate.last_construction = pedido->grupo;
            const std::vector<construction *> cons = constructions_by_group( pedido->grupo );
            if( !cons.empty() ) {
                uistate.construction_tab = cons.front()->category;
            }
            uistate.construction_filter.clear();
            construction_menu( false );
            break;
        }
        case tipo_pedido::classico:
            construction_menu( false );
            break;
    }
}

// Construção de cavar que dá para começar em `p` agora: buraco raso primeiro, depois o fundo.
const construction *construcao_de_cavar( avatar &u, const tripoint_bub_ms &p, bool atualizar = true )
{
    if( atualizar ) {
        u.invalidate_crafting_inventory();
    }
    const inventory &inv = u.crafting_inventory();
    for( const char *resultado : { "t_pit_shallow", "t_pit" } ) {
        for( const construction &con : get_constructions() ) {
            if( con.on_display && !con.post_is_furniture && con.post_terrain == resultado &&
                can_construct( con, p ) && player_can_build( u, inv, con, true ) ) {
                return &con;
            }
        }
    }
    return nullptr;
}

} // namespace

void construcao_ui::abrir()
{
    abrir_tela( std::nullopt );
}

void construcao_ui::abrir_em( const tripoint_bub_ms &alvo )
{
    abrir_tela( alvo );
}

std::optional<std::string> construcao_ui::cavar_possivel( const tripoint_bub_ms &alvo,
        bool atualizar_inventario )
{
    avatar &u = get_avatar();
    if( u.in_vehicle || u.is_mounted() ) {
        return std::nullopt;
    }
    const construction *con = construcao_de_cavar( u, alvo, atualizar_inventario );
    if( con == nullptr ) {
        return std::nullopt;
    }
    return con->post_terrain == "t_pit" ? std::string( _d( "Cavar mais fundo" ) ) :
           std::string( _d( "Cavar buraco" ) );
}

void construcao_ui::cavar( const tripoint_bub_ms &alvo )
{
    avatar &u = get_avatar();
    const construction *con = construcao_de_cavar( u, alvo );
    if( con == nullptr ) {
        add_msg( m_info, _d( "Não dá para cavar ali agora." ) );
        return;
    }
    if( !enxerga_para_construir( u, con->group ) ) {
        add_msg( m_info, _d( "Está escuro demais para cavar agora." ) );
        return;
    }
    if( !g->warn_player_maybe_anger_local_faction( true ) ) {
        return;
    }
    place_construction_at( *con, alvo );
}
