#include "ui_corpo.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <algorithm>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "bodygraph.h"
#include "bodypart.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "character_attire.h"
#include "damage.h"
#include "effect.h"
#include "effect_source.h"
#include "flag.h"
#include "input.h"
#include "localized_comparator.h"
#include "input_context.h"
#include "output.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_manager.h"
#include "units.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

const ui_estilo::tema &tema_corpo = ui_estilo::coral;
constexpr int max_linhas = 20;    // mesmo tamanho do desenho antigo
constexpr int max_colunas = 40;

// Uma linha da lista: a parte, a sub-parte (ou nada), o pedaço do desenho e se você tem.
struct parte {
    bodypart_id bp;
    const sub_body_part_type *sub = nullptr;
    const bodygraph_part *pedaco = nullptr;
    bool tem = true;
    std::string nome;
};

const bodygraph_id &linhas_de( const bodygraph_id &id )
{
    if( !!id->mirror ) {
        return linhas_de( id->mirror.value() );
    }
    return id;
}

ImVec4 cor_saude( float f )
{
    // verde (cheio) → amarelo → vermelho (quase nada)
    f = std::clamp( f, 0.0f, 1.0f );
    if( f > 0.5f ) {
        const float t = ( f - 0.5f ) * 2.0f;
        return ImVec4( 0.95f - 0.55f * t, 0.80f + 0.05f * t, 0.25f, 1.0f );
    }
    const float t = f * 2.0f;
    return ImVec4( 0.90f + 0.05f * t, 0.25f + 0.55f * t, 0.22f, 1.0f );
}

class corpo_janela : public cataimgui::window
{
    public:
        corpo_janela( const Character &quem, const bodygraph_id &inicio ) :
            cataimgui::window( _d( "Status do corpo" ), ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                               ImGuiWindowFlags_NoNavFocus ), u( quem ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
            entrar( inicio );
        }

        input_context ctxt;
        bool fechar = false;

        void draw() override {
            const ui_estilo::escopo estilo( tema_corpo );
            cataimgui::window::draw();
        }

        void tecla( int ch ) {
            int numpad = 0;
#if defined(TILES)
            if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
                numpad = ch;
            }
#endif
            const float linha = ImGui::GetTextLineHeightWithSpacing();
            const int n = static_cast<int>( partes.size() );
            if( ch == KEY_ESCAPE ) {
                voltar_ou_fechar();
            } else if( ch == KEY_LEFT || numpad == '4' ) {
                if( pilha.size() > 1 ) {
                    voltar_ou_fechar();
                }
            } else if( ch == KEY_RIGHT || numpad == '6' || ch == '\n' || ch == KEY_ENTER || numpad == '5' ) {
                abrir_detalhe();
            } else if( ( ch == KEY_UP || numpad == '8' ) && n > 0 ) {
                escolher( ( sel + n - 1 ) % n );
            } else if( ( ch == KEY_DOWN || numpad == '2' ) && n > 0 ) {
                escolher( ( sel + 1 ) % n );
            } else if( ch == KEY_PPAGE || numpad == '9' ) {
                rolar_info = -linha * 4.0f;
            } else if( ch == KEY_NPAGE || numpad == '3' ) {
                rolar_info = linha * 4.0f;
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.82f, 0.82f };
        }

        void draw_controls() override {
            const bodygraph_id &id = pilha.back();
            ImGui::PushStyleColor( ImGuiCol_Text, tema_corpo.texto_claro );
            ImGui::SetWindowFontScale( 1.3f );
            ImGui::TextUnformatted( id->parent_bp ? uppercase_first_letter(
                                        id->parent_bp.value()->name.translated() ).c_str() : _d( "Corpo inteiro" ) );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            if( pilha.size() > 1 ) {
                ImGui::SameLine( 0.0f, 16.0f );
                if( ui_estilo::botao_secundario( _d( "Voltar ao corpo inteiro" ) ) ) {
                    while( pilha.size() > 1 ) {
                        pilha.pop_back();
                    }
                    montar_partes();
                }
            }
            const float rodape = ImGui::GetTextLineHeightWithSpacing() * 1.6f;
            const float altura = ImGui::GetContentRegionAvail().y - rodape;
            const float largura = ImGui::GetContentRegionAvail().x;
            const float l_lista = std::max( 200.0f, largura * 0.22f );
            const float l_info = std::max( 300.0f, largura * 0.36f );
            const float l_desenho = std::max( 200.0f, largura - l_lista - l_info - 24.0f );

            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 12.0f, 10.0f ) );
            if( ImGui::BeginChild( "lista", ImVec2( l_lista, altura ), ImGuiChildFlags_Borders |
                                   ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                lista();
            }
            ImGui::EndChild();
            ImGui::SameLine( 0.0f, 12.0f );
            if( ImGui::BeginChild( "desenho", ImVec2( l_desenho, altura ), ImGuiChildFlags_Borders,
                                   ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoScrollbar ) ) {
                desenho();
            }
            ImGui::EndChild();
            ImGui::SameLine( 0.0f, 12.0f );
            if( ImGui::BeginChild( "info", ImVec2( 0.0f, altura ), ImGuiChildFlags_Borders |
                                   ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                detalhes();
                if( rolar_info != 0.0f ) {
                    ImGui::SetScrollY( ImGui::GetScrollY() + rolar_info );
                    rolar_info = 0.0f;
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( "%s", _d( "8/2: escolher a parte  ·  6 ou Enter: ver em detalhe (partes com ›)  ·  4: voltar  ·  9/3: rolar os detalhes  ·  Esc: fechar" ) );
            ImGui::PopStyleColor();
        }

    private:
        const Character &u;
        std::vector<bodygraph_id> pilha;
        std::vector<parte> partes;
        int sel = 0;
        bool rolar_lista = false;
        float rolar_info = 0.0f;
        bodygraph_info info;

        void entrar( const bodygraph_id &id ) {
            pilha.push_back( id.is_null() ? bodygraph_id( "full_body" ) : id );
            montar_partes();
        }

        void voltar_ou_fechar() {
            if( pilha.size() > 1 ) {
                pilha.pop_back();
                montar_partes();
            } else {
                fechar = true;
            }
        }

        void abrir_detalhe() {
            if( sel < 0 || sel >= static_cast<int>( partes.size() ) || partes[sel].pedaco == nullptr ) {
                return;
            }
            const bodygraph_id prox = partes[sel].pedaco->nested_graph;
            if( !prox.is_null() ) {
                entrar( prox );
            }
        }

        void montar_partes() {
            partes.clear();
            const bodygraph_id &id = pilha.back();
            for( const auto &bgp : id->parts ) {
                for( const bodypart_id &bid : bgp.second.bodyparts ) {
                    parte p;
                    p.bp = bid;
                    p.pedaco = &bgp.second;
                    p.tem = u.has_part( bid, body_part_filter::equivalent );
                    p.nome = uppercase_first_letter( bid->name.translated() );
                    partes.push_back( p );
                }
                for( const sub_bodypart_id &sid : bgp.second.sub_bodyparts ) {
                    parte p;
                    p.bp = sid->parent.id();
                    p.sub = &*sid;
                    p.pedaco = &bgp.second;
                    p.tem = u.has_part( p.bp, body_part_filter::equivalent );
                    p.nome = uppercase_first_letter( sid->name.translated() );
                    partes.push_back( p );
                }
            }
            std::stable_sort( partes.begin(), partes.end(), []( const parte & a, const parte & b ) {
                return localized_compare( a.nome, b.nome );
            } );
            sel = 0;
            preparar_info();
        }

        void escolher( int i ) {
            if( i != sel ) {
                sel = i;
                rolar_lista = true;
                preparar_info();
            }
        }

        void preparar_info() {
            info = bodygraph_info();
            if( sel < 0 || sel >= static_cast<int>( partes.size() ) || !partes[sel].tem ) {
                return;
            }
            const parte &p = partes[sel];
            std::set<sub_bodypart_id> subs;
            if( p.sub != nullptr ) {
                subs.emplace( p.sub->id );
            } else {
                for( const sub_bodypart_str_id &s : p.bp->sub_parts ) {
                    if( !s->secondary ) {
                        subs.emplace( s.id() );
                    }
                }
            }
            u.worn.prepare_bodymap_info( info, p.bp, subs, u );
        }

        // Saúde (0..1) de um pedaço do desenho: a pior das partes dele.
        float saude_do_pedaco( const bodygraph_part *bgp ) const {
            float pior = 1.0f;
            bool achou = false;
            const auto conta = [&]( const bodypart_id & bp ) {
                if( !u.has_part( bp, body_part_filter::equivalent ) ) {
                    return;
                }
                const int mx = u.get_part_hp_max( bp );
                if( mx > 0 ) {
                    pior = std::min( pior, static_cast<float>( u.get_part_hp_cur( bp ) ) / mx );
                    achou = true;
                }
            };
            for( const bodypart_id &bp : bgp->bodyparts ) {
                conta( bp );
            }
            for( const sub_bodypart_id &sp : bgp->sub_bodyparts ) {
                conta( sp->parent.id() );
            }
            return achou ? pior : -1.0f;
        }

        void lista() {
            for( int i = 0; i < static_cast<int>( partes.size() ); ++i ) {
                const parte &p = partes[i];
                ImGui::PushID( i );
                const bool tem_detalhe = p.pedaco != nullptr && !p.pedaco->nested_graph.is_null();
                std::string rot = p.nome;
                if( tem_detalhe ) {
                    rot += "  ›";
                }
                if( !p.tem ) {
                    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_apagado );
                }
                if( ImGui::Selectable( rot.c_str(), i == sel, ImGuiSelectableFlags_AllowDoubleClick ) ) {
                    escolher( i );
                    if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) && tem_detalhe ) {
                        abrir_detalhe();
                        ImGui::PopID();
                        if( !p.tem ) {
                            ImGui::PopStyleColor();
                        }
                        return;
                    }
                }
                if( !p.tem ) {
                    ImGui::PopStyleColor();
                }
                if( i == sel && rolar_lista ) {
                    ImGui::SetScrollHereY( 0.5f );
                    rolar_lista = false;
                }
                ImGui::PopID();
            }
            if( sel >= 0 && sel < static_cast<int>( partes.size() ) && partes[sel].pedaco != nullptr &&
                !partes[sel].pedaco->nested_graph.is_null() ) {
                ImGui::Spacing();
                if( ui_estilo::botao_secundario( _d( "Ver em detalhe  ›" ) ) ) {
                    abrir_detalhe();
                }
            }
        }

        // O desenho do corpo: cada "letra" do desenho antigo vira um quadradinho,
        // pintado pela saúde da parte; a parte escolhida fica destacada.
        void desenho() {
            const bodygraph_id &id = pilha.back();
            const bodygraph_id &rid = linhas_de( id );
            const bool espelho = !!id->mirror;
            const ImVec2 area = ImGui::GetContentRegionAvail();
            const ImVec2 origem = ImGui::GetCursorScreenPos();
            // Células mais altas que largas, como as letras do desenho original.
            const float cw = std::max( 4.0f, std::min( area.x / max_colunas, area.y / max_linhas * 0.55f ) );
            const float ch = cw / 0.55f;
            int ncol = 0;
            for( const std::vector<std::string> &r : rid->rows ) {
                ncol = std::max( ncol, static_cast<int>( r.size() ) );
            }
            const int nlin = static_cast<int>( rid->rows.size() );
            const float x0 = origem.x + ( area.x - cw * ncol ) * 0.5f;
            const float y0 = origem.y + ( area.y - ch * nlin ) * 0.5f;
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const bodygraph_part *escolhido = sel >= 0 && sel < static_cast<int>( partes.size() ) ?
                                              partes[sel].pedaco : nullptr;
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            const bodygraph_part *sob_mouse = nullptr;
            for( int i = 0; i < nlin && i < max_linhas; ++i ) {
                const std::vector<std::string> &linha = rid->rows[i];
                const int w = static_cast<int>( linha.size() );
                for( int x = 0; x < w && x < max_colunas; ++x ) {
                    const int j = espelho ? w - 1 - x : x;
                    const std::string &sym = linha[j];
                    if( sym == " " ) {
                        continue;
                    }
                    const auto it = id->parts.find( sym );
                    if( it == id->parts.end() ) {
                        continue;
                    }
                    const bodygraph_part *bgp = &it->second;
                    const float s = saude_do_pedaco( bgp );
                    if( s < 0.0f ) {
                        continue;   // parte que você não tem
                    }
                    const ImVec2 a( x0 + x * cw, y0 + i * ch );
                    const ImVec2 b( a.x + cw - 1.0f, a.y + ch - 1.0f );
                    ImVec4 c = cor_saude( s );
                    if( bgp != escolhido ) {
                        c = ImVec4( c.x * 0.55f, c.y * 0.55f, c.z * 0.55f, 1.0f );
                    }
                    dl->AddRectFilled( a, b, ImGui::GetColorU32( c ), 2.0f );
                    if( bgp == escolhido ) {
                        dl->AddRect( a, b, IM_COL32( 255, 255, 255, 200 ), 2.0f );
                    }
                    if( ImGui::IsWindowHovered() && mouse.x >= a.x && mouse.x < b.x + 1.0f && mouse.y >= a.y &&
                        mouse.y < b.y + 1.0f ) {
                        sob_mouse = bgp;
                    }
                }
            }
            // Passar o mouse mostra a parte; clicar escolhe (duplo clique abre o detalhe).
            if( sob_mouse != nullptr ) {
                for( int k = 0; k < static_cast<int>( partes.size() ); ++k ) {
                    if( partes[k].pedaco == sob_mouse ) {
                        ImGui::SetTooltip( "%s", partes[k].nome.c_str() );
                        if( ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) {
                            escolher( k );
                        }
                        if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) ) {
                            abrir_detalhe();
                        }
                        break;
                    }
                }
            }
            // Legenda das cores.
            ImGui::SetCursorScreenPos( ImVec2( origem.x + 8.0f, origem.y + area.y - ImGui::GetTextLineHeight() - 6.0f ) );
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextUnformatted( _d( "Cor: saúde da parte (verde = boa, vermelho = ferida)" ) );
            ImGui::PopStyleColor();
        }

        void titulo( const char *t ) {
            ImGui::Spacing();
            ImGui::PushStyleColor( ImGuiCol_Text, tema_corpo.texto_claro );
            ImGui::TextUnformatted( t );
            ImGui::PopStyleColor();
        }

        void detalhes() {
            if( sel < 0 || sel >= static_cast<int>( partes.size() ) ) {
                return;
            }
            const parte &p = partes[sel];
            ImGui::PushStyleColor( ImGuiCol_Text, tema_corpo.texto_claro );
            ImGui::SetWindowFontScale( 1.2f );
            ImGui::TextUnformatted( p.nome.c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            if( !p.tem ) {
                ui_estilo::suave( _d( "Você não tem esta parte." ) );
                return;
            }
            if( info.specific_sublimb && !info.parent_bp_name.empty() ) {
                ui_estilo::suave( string_format( _d( "Faz parte de: %s" ), info.parent_bp_name ).c_str() );
            }
            // Saúde
            const float f = info.part_hp_max > 0 ? static_cast<float>( info.part_hp_cur ) / info.part_hp_max : 0.0f;
            ImGui::TextUnformatted( _d( "Saúde" ) );
            ImGui::SameLine( 120.0f );
            ui_estilo::barra( f, 160.0f, cor_saude( f ) );
            ImGui::SameLine();
            ImGui::Text( "%d/%d", info.part_hp_cur, info.part_hp_max );
            // Umidade
            ImGui::TextUnformatted( _d( "Umidade" ) );
            ImGui::SameLine( 120.0f );
            ImGui::Text( "%d%%", static_cast<int>( info.wetness * 100.0f ) );
            // Temperatura
            ImGui::TextUnformatted( _d( "Temperatura" ) );
            ImGui::SameLine( 120.0f );
            const bool preciso = u.cache_has_item_with( flag_THERMOMETER ) ||
                                 u.has_flag( json_character_flag( "THERMOMETER" ) );
            nc_color ct = info.temperature.second;
            ImGui::PushStyleColor( ImGuiCol_Text, cataimgui::imvec4_from_color( ct ) );
            ImGui::TextUnformatted( remove_color_tags( preciso ? print_temperature( units::from_fahrenheit(
                                        info.temperature.first / 50.0 ) ) : info.temp_approx ).c_str() );
            ImGui::PopStyleColor();

            titulo( _d( "Efeitos" ) );
            bool algum = false;
            for( const effect &eff : info.effects ) {
                if( !eff.get_id()->is_show_in_info() ) {
                    continue;
                }
                algum = true;
                const game_message_type rt = eff.get_id()->get_rating( eff.get_intensity() );
                ImGui::PushStyleColor( ImGuiCol_Text, rt == m_good ? ImVec4( 0.5f, 0.85f, 0.45f, 1.0f ) :
                                       rt == m_bad ? ImVec4( 0.95f, 0.45f, 0.40f, 1.0f ) : ImVec4( 0.95f, 0.85f, 0.4f, 1.0f ) );
                ImGui::BulletText( "%s", remove_color_tags( eff.disp_name() ).c_str() );
                ImGui::PopStyleColor();
            }
            if( !algum ) {
                ui_estilo::suave( _d( "Nenhum." ) );
            }

            titulo( _d( "Vestindo" ) );
            if( info.worn_names.empty() ) {
                ui_estilo::suave( _d( "Nada." ) );
            }
            for( const std::string &w : info.worn_names ) {
                ImGui::BulletText( "%s", remove_color_tags( w ).c_str() );
            }

            titulo( _d( "Roupa e proteção" ) );
            ImGui::TextUnformatted( info.specific_sublimb ? _d( "Cobertura" ) : _d( "Cobertura (média)" ) );
            ImGui::SameLine( 170.0f );
            ImGui::Text( "%d%%", info.avg_coverage );
            ImGui::TextUnformatted( _d( "Sobrecarga" ) );
            ImGui::SameLine( 170.0f );
            ImGui::Text( "%d", info.total_encumbrance );

            bool tabela = false;
            for( const damage_type &dt : damage_type::get_all() ) {
                if( info.best_case.type_resist( dt.id ) > 1 ) {
                    tabela = true;
                }
            }
            if( tabela && ImGui::BeginTable( "protecao", 4, ImGuiTableFlags_SizingStretchProp |
                                             ImGuiTableFlags_RowBg ) ) {
                ImGui::TableSetupColumn( _d( "Proteção" ), ImGuiTableColumnFlags_WidthStretch, 2.0f );
                ImGui::TableSetupColumn( _d( "pior" ), ImGuiTableColumnFlags_WidthStretch, 1.0f );
                ImGui::TableSetupColumn( _d( "média" ), ImGuiTableColumnFlags_WidthStretch, 1.0f );
                ImGui::TableSetupColumn( _d( "melhor" ), ImGuiTableColumnFlags_WidthStretch, 1.0f );
                ImGui::TableHeadersRow();
                for( const damage_type &dt : damage_type::get_all() ) {
                    if( info.best_case.type_resist( dt.id ) <= 1 ) {
                        continue;
                    }
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted( uppercase_first_letter( dt.name.translated() ).c_str() );
                    if( dt.env ) {
                        ImGui::TableNextColumn();
                        ImGui::TableNextColumn();
                        ImGui::TableNextColumn();
                        ImGui::Text( "%.2f", info.best_case.type_resist( dt.id ) );
                        continue;
                    }
                    ImGui::TableNextColumn();
                    ImGui::TextColored( ImVec4( 0.95f, 0.45f, 0.40f, 1.0f ), "%.2f", info.worst_case.type_resist( dt.id ) );
                    ImGui::TableNextColumn();
                    ImGui::TextColored( ImVec4( 0.95f, 0.85f, 0.40f, 1.0f ), "%.2f", info.median_case.type_resist( dt.id ) );
                    ImGui::TableNextColumn();
                    ImGui::TextColored( ImVec4( 0.55f, 0.88f, 0.45f, 1.0f ), "%.2f", info.best_case.type_resist( dt.id ) );
                }
                ImGui::EndTable();
            }
        }
};

} // namespace

void corpo_ui::abrir( const Character &u, const bodygraph_id &id )
{
    corpo_janela janela( u, id );
    while( true ) {
        ui_manager::redraw();
        if( janela.fechar ) {
            break;
        }
        const std::string acao = janela.ctxt.handle_input();
        if( janela.fechar || !janela.get_is_open() ) {
            break;
        }
        if( acao == "ANY_INPUT" ) {
            janela.tecla( janela.ctxt.get_raw_input().get_first_input() );
        }
    }
}
