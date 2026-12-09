#include "ui_fabricacao.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <functional>
#include <map>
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
#include "localized_comparator.h"
#include "messages.h"
#include "output.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "skill.h"
#include "string_formatter.h"
#include "translation.h"
#include "ui_manager.h"

namespace
{

// Cor do modo fabricação: laranja (o inventário usa turquesa).
const ImVec4 cor_fundo_titulo( 0.18f, 0.11f, 0.07f, 1.0f );
const ImVec4 cor_principal( 0.79f, 0.29f, 0.08f, 1.0f );
const ImVec4 cor_principal_clara( 0.94f, 0.54f, 0.36f, 1.0f );
const ImVec4 cor_hover( 0.89f, 0.34f, 0.11f, 1.0f );
const ImVec4 cor_texto_suave( 0.64f, 0.66f, 0.68f, 1.0f );
const ImVec4 cor_tem( 0.56f, 0.86f, 0.90f, 1.0f );      // azul-claro: você tem
const ImVec4 cor_falta( 1.0f, 0.69f, 0.56f, 1.0f );     // laranja-claro: falta

enum class situacao { pode, pouco, longe };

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
};

enum class tipo_pedido { fabricar, classico_na_receita, classico };

struct pedido_fabricacao {
    tipo_pedido tipo;
    const recipe *rec;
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
                linha.texto += " ou ";
            }
            linha.texto += remove_color_tags( grupo[i].to_string( 1 ) );
            if( grupo[i].has( inv, filtro, 1, craft_flags::start_only ) ) {
                linha.tem = true;
            }
        }
        if( !grupo.empty() ) {
            saida.push_back( linha );
        }
    }
}

const char *nome_situacao( situacao s )
{
    switch( s ) {
        case situacao::pode:
            return "pode fazer";
        case situacao::pouco:
            return "falta pouco";
        case situacao::longe:
            return "falta mais";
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
        explicit fabricacao_janela( avatar &personagem ) :
            cataimgui::window( "Fabricação", ImGuiWindowFlags_NoCollapse ), u( personagem ) {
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

        void draw() override {
            ImGui::PushStyleColor( ImGuiCol_TitleBg, cor_fundo_titulo );
            ImGui::PushStyleColor( ImGuiCol_TitleBgActive, cor_fundo_titulo );
            ImGui::PushStyleColor( ImGuiCol_Border, cor_principal );
            ImGui::PushStyleColor( ImGuiCol_Header, cor_principal );
            ImGui::PushStyleColor( ImGuiCol_HeaderHovered, cor_hover );
            ImGui::PushStyleColor( ImGuiCol_HeaderActive, cor_principal_clara );
            ImGui::PushStyleColor( ImGuiCol_Button, cor_principal );
            ImGui::PushStyleColor( ImGuiCol_ButtonHovered, cor_hover );
            ImGui::PushStyleColor( ImGuiCol_Tab, cor_fundo_titulo );
            ImGui::PushStyleColor( ImGuiCol_TabHovered, cor_hover );
            ImGui::PushStyleColor( ImGuiCol_TabSelected, cor_principal );
            cataimgui::window::draw();
            ImGui::PopStyleColor( 11 );
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.92f, 0.88f };
        }

        void draw_controls() override {
            if( ImGui::Button( "Fabricação clássica" ) ) {
                pedido = pedido_fabricacao{ tipo_pedido::classico, nullptr };
            }
            ImGui::SameLine();
            ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
            ImGui::TextUnformatted( "Busque pelo nome do que quer fazer." );
            ImGui::PopStyleColor();
            draw_filter( ctxt, filtrando );
            ImGui::Spacing();

            if( ImGui::BeginTabBar( "abas" ) ) {
                aba_item( "Posso fazer agora", situacao::pode, 0 );
                aba_item( "Falta pouco", situacao::pouco, 1 );
                aba_item( "Todas", situacao::longe, 2 );
                aba_item( "Treinos", situacao::longe, 3 );
                ImGui::EndTabBar();
            }
            atualizar_lista_visivel();

            const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 1.8f;
            if( ImGui::BeginTable( "colunas", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV ) ) {
                ImGui::TableSetupColumn( "Receitas", ImGuiTableColumnFlags_WidthStretch, 0.45f );
                ImGui::TableSetupColumn( "Detalhes", ImGuiTableColumnFlags_WidthStretch, 0.55f );
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex( 0 );
                if( ImGui::BeginChild( "lista", ImVec2( 0, altura ) ) ) {
                    desenhar_lista();
                }
                ImGui::EndChild();
                ImGui::TableSetColumnIndex( 1 );
                if( ImGui::BeginChild( "detalhes", ImVec2( 0, altura ) ) ) {
                    desenhar_detalhes();
                }
                ImGui::EndChild();
                ImGui::EndTable();
            }
            ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
            ImGui::TextWrapped( "Clique numa receita para ver o que precisa  ·  clique duplo: fabricar  ·  "
                                "%s busca  ·  Esc fecha", ctxt.get_desc( "FILTER" ).c_str() );
            ImGui::PopStyleColor();
        }

    private:
        avatar &u;
        std::vector<info_receita> receitas;
        std::vector<size_t> visiveis;
        int contagem[4] = { 0, 0, 0, 0 };
        int aba = 0;
        int aba_calculada = -1;
        std::string filtro_calculado = "\x01";
        const recipe *selecionada = nullptr;
        const recipe *detalhes_de = nullptr;
        std::vector<linha_req> det_ferramentas;
        std::vector<linha_req> det_qualidades;
        std::vector<linha_req> det_materiais;

        // ---------- dados ----------

        void calcular_receitas() {
            u.invalidate_crafting_inventory();
            const inventory &inv = u.crafting_inventory();
            for( const recipe *r : u.get_group_available_recipes() ) {
                if( r == nullptr || r->obsolete || r->is_nested() || r->is_blueprint() ||
                    r->category->is_building ) {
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
                    info.nome += " (com " + item::nname( materiais.front().front().type ) + ")";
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
            if( filtro == filtro_calculado && aba == aba_calculada ) {
                return;
            }
            filtro_calculado = filtro;
            aba_calculada = aba;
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
            if( ImGui::BeginTabItem( rotulo.c_str() ) ) {
                aba = indice;
                ImGui::EndTabItem();
            }
        }

        void desenhar_lista() {
            if( visiveis.empty() ) {
                ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
                ImGui::TextWrapped( "%s", aba == 0 ?
                                    "Nada que dê para fazer agora com o que você tem por perto. Veja a aba \"Falta pouco\"." :
                                    "Nenhuma receita encontrada." );
                ImGui::PopStyleColor();
                return;
            }
            const float largura_situacao = ImGui::CalcTextSize( "falta pouco (2)" ).x;
            ImGuiListClipper clipper;
            clipper.Begin( static_cast<int>( visiveis.size() ) );
            while( clipper.Step() ) {
                for( int linha = clipper.DisplayStart; linha < clipper.DisplayEnd; ++linha ) {
                    const info_receita &info = receitas[visiveis[static_cast<size_t>( linha )]];
                    ImGui::PushID( linha );
                    const bool sel = info.rec == selecionada;
                    if( ImGui::Selectable( info.nome.c_str(), sel, ImGuiSelectableFlags_AllowDoubleClick ) ) {
                        selecionada = info.rec;
                        if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) && info.sit == situacao::pode ) {
                            pedido = pedido_fabricacao{ tipo_pedido::fabricar, info.rec };
                        }
                    }
                    ImGui::SameLine( ImGui::GetWindowWidth() - largura_situacao -
                                     ImGui::GetStyle().WindowPadding.x * 2.0f );
                    ImGui::PushStyleColor( ImGuiCol_Text, cor_situacao( info.sit ) );
                    if( info.sit == situacao::pouco ) {
                        ImGui::Text( "falta %d", info.faltando );
                    } else {
                        ImGui::TextUnformatted( nome_situacao( info.sit ) );
                    }
                    ImGui::PopStyleColor();
                    ImGui::PopID();
                }
            }
        }

        void secao( const char *titulo, const std::vector<linha_req> &linhas ) {
            if( linhas.empty() ) {
                return;
            }
            ImGui::Spacing();
            ImGui::TextUnformatted( titulo );
            for( const linha_req &l : linhas ) {
                ImGui::PushStyleColor( ImGuiCol_Text, l.tem ? cor_tem : cor_falta );
                ImGui::TextUnformatted( l.tem ? "  tem   " : "  falta " );
                ImGui::PopStyleColor();
                ImGui::SameLine();
                ImGui::TextWrapped( "%s", l.texto.c_str() );
            }
        }

        void desenhar_detalhes() {
            if( selecionada == nullptr ) {
                ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
                ImGui::TextWrapped( "Clique numa receita para ver o que ela precisa e o que está faltando." );
                ImGui::PopStyleColor();
                return;
            }
            carregar_detalhes( selecionada );
            const recipe &r = *selecionada;
            const auto it = std::find_if( receitas.begin(), receitas.end(), [&r]( const info_receita & i ) {
                return i.rec == &r;
            } );
            const situacao sit = it != receitas.end() ? it->sit : situacao::longe;

            cataimgui::draw_colored_text( r.result_name(), c_white );
            ImGui::PushStyleColor( ImGuiCol_Text, cor_situacao( sit ) );
            ImGui::TextUnformatted( nome_situacao( sit ) );
            ImGui::PopStyleColor();

            const bool eh_treino = it != receitas.end() && it->treino;
            ImGui::Spacing();
            if( eh_treino ) {
                ImGui::PushStyleColor( ImGuiCol_Text, cor_principal_clara );
                ImGui::TextWrapped( "Receita de treino: você pratica a habilidade durante o tempo indicado "
                                    "e não fabrica nenhum item." );
                ImGui::PopStyleColor();
            }
            if( !r.description.empty() ) {
                ImGui::TextWrapped( "%s", r.description.translated().c_str() );
            } else if( !eh_treino ) {
                const itype *tipo = item::find_type( r.result() );
                if( tipo != nullptr ) {
                    ImGui::TextWrapped( "%s", tipo->description.translated().c_str() );
                }
            }

            ImGui::Spacing();
            ImGui::PushStyleColor( ImGuiCol_Text, cor_texto_suave );
            ImGui::Text( "Tempo: cerca de %s",
                         to_string( time_duration::from_moves( u.expected_time_to_craft( r, 1 ) ) ).c_str() );
            ImGui::PopStyleColor();

            if( !r.skill_used.is_null() ) {
                const int precisa = r.get_difficulty( u );
                const int tem = static_cast<int>( u.get_skill_level( r.skill_used ) );
                ImGui::PushStyleColor( ImGuiCol_Text, tem >= precisa ? cor_tem : cor_falta );
                ImGui::Text( "Habilidade: %s %d  (você tem %d)%s", r.skill_used->name().c_str(), precisa, tem,
                             tem >= precisa ? "" : "  · dá para tentar, mas pode falhar" );
                ImGui::PopStyleColor();
            }
            const std::string profs = r.required_proficiencies_string( &u );
            if( !profs.empty() ) {
                ImGui::TextWrapped( "Proficiências: %s", remove_color_tags( profs ).c_str() );
            }

            secao( "Ferramentas", det_ferramentas );
            secao( "Qualidades de ferramenta", det_qualidades );
            secao( "Materiais", det_materiais );

            ImGui::Spacing();
            ImGui::Separator();
            const ImVec2 largura( -FLT_MIN, 0 );
            ImGui::BeginDisabled( sit != situacao::pode );
            if( ImGui::Button( eh_treino ? "Treinar" : "Fabricar", largura ) ) {
                pedido = pedido_fabricacao{ tipo_pedido::fabricar, &r };
            }
            ImGui::EndDisabled();
            if( ImGui::Button( "Abrir esta receita na fabricação clássica", largura ) ) {
                pedido = pedido_fabricacao{ tipo_pedido::classico_na_receita, &r };
            }
        }
};

// Mesmas verificações que o jogo faz antes de fabricar (crafting.cpp).
bool pode_comecar( avatar &u, const recipe &r )
{
    if( u.morale_crafting_speed_multiplier( r ) <= 0.0f ) {
        add_msg( m_info, "Seu humor está baixo demais para fabricar algo tão difícil…" );
        return false;
    }
    if( u.lighting_craft_speed_multiplier( r ) <= 0.0f ) {
        add_msg( m_info, "Está escuro demais para fabricar!" );
        return false;
    }
    if( u.is_driving() ) {
        add_msg( m_info, "Não dá para fabricar enquanto dirige!" );
        return false;
    }
    return true;
}

} // namespace

void fabricacao_ui::abrir()
{
    avatar &u = get_avatar();
    std::optional<pedido_fabricacao> pedido;
    {
        fabricacao_janela janela( u );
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
    if( !pedido ) {
        return;
    }
    switch( pedido->tipo ) {
        case tipo_pedido::fabricar:
            if( pedido->rec != nullptr && pode_comecar( u, *pedido->rec ) ) {
                u.make_craft( pedido->rec->ident(), 1 );
            }
            break;
        case tipo_pedido::classico_na_receita:
            u.craft( std::nullopt, pedido->rec != nullptr ? pedido->rec->ident() : recipe_id() );
            break;
        case tipo_pedido::classico:
            u.craft();
            break;
    }
}
