#include "ui_mapa.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "coordinates.h"
#include "display.h"
#include "input_context.h"
#include "map.h"
#include "mission.h"
#include "omdata.h"
#include "output.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "uistate.h"
#include "units_utility.h"

namespace
{

const ui_estilo::tema &tema_mapa = ui_estilo::areia;

mapa_ui::janela_mapa *painel_aberto = nullptr;

std::string direcao( int dx, int dy )
{
    if( dx == 0 && dy == 0 ) {
        return _d( "aqui" );
    }
    const double ang = std::atan2( static_cast<double>( -dy ), static_cast<double>( dx ) ) * 180.0 / M_PI;
    static const char *nomes[] = { "leste", "nordeste", "norte", "noroeste", "oeste", "sudoeste", "sul", "sudeste" };
    int i = static_cast<int>( std::lround( ang / 45.0 ) );
    i = ( ( i % 8 ) + 8 ) % 8;
    return _d( nomes[i] );
}

std::string nome_nivel( int z )
{
    if( z == 0 ) {
        return _d( "nível do chão" );
    }
    if( z > 0 ) {
        return z == 1 ? _d( "1 nível acima do chão" ) : string_format( _d( "%d níveis acima do chão" ), z );
    }
    return z == -1 ? _d( "1 nível abaixo do chão" ) : string_format( _d( "%d níveis abaixo do chão" ), -z );
}

std::string texto_visao( om_vision_level v )
{
    switch( v ) {
        case om_vision_level::vague:
            return _d( "Você só distingue detalhes vagos daqui." );
        case om_vision_level::outlines:
            return _d( "Você só distingue os contornos daqui." );
        case om_vision_level::details:
            return _d( "Você distingue alguns detalhes daqui." );
        default:
            return std::string();
    }
}

// Interruptor liga/desliga desenhado à mão. Devolve true se clicado.
bool interruptor( const char *id, bool ligado )
{
    const float h = ImGui::GetTextLineHeight();
    const float w = h * 1.8f;
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool clicou = ImGui::InvisibleButton( id, ImVec2( w, h ) );
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const ImVec2 b( a.x + w, a.y + h );
    dl->AddRectFilled( a, b, ImGui::GetColorU32( ligado ? tema_mapa.destaque : ui_estilo::cor_cartao_claro ),
                       h * 0.5f );
    const float r = h * 0.5f - 2.0f;
    const ImVec2 c( ligado ? b.x - r - 2.0f : a.x + r + 2.0f, a.y + h * 0.5f );
    dl->AddCircleFilled( c, r, ImGui::GetColorU32( ligado ? tema_mapa.texto_claro : ui_estilo::cor_suave ), 16 );
    return clicou;
}

} // namespace

namespace mapa_ui
{

class janela_mapa : public cataimgui::window
{
    public:
        explicit janela_mapa( overmap_ui::overmap_draw_data_t &d ) :
            cataimgui::window( "Mapa-múndi##painel", ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                               ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoSavedSettings ), dados( d ) {
        }

        std::string acao;
        bool abrir_menu = false;
        ImVec2 ponto_menu;
        bool menu_estava_aberto = false;
        bool redesenhar_mapa = false;   // o menu abriu, fechou ou mudou de lugar

        void draw() override {
            const ui_estilo::escopo estilo( tema_mapa );
            cataimgui::window::draw();
        }

    protected:
        cataimgui::bounds get_bounds() override {
            const ImVec2 tela = ImGui::GetMainViewport()->Size;
            const float px_col = TERMX > 0 ? tela.x / static_cast<float>( TERMX ) : 8.0f;
            const float x = std::clamp( OVERMAP_WINDOW_TERM_WIDTH * px_col, tela.x * 0.4f, tela.x - 200.0f );
            return { x, 0.0f, tela.x - x, tela.y };
        }

        void draw_controls() override {
            avatar &u = get_avatar();
            const tripoint_abs_omt &curs = dados.cursor_pos;
            const tripoint_abs_omt &orig = dados.origin_pos;

            // Título e, se for para escolher um ponto, o pedido.
            ImGui::PushStyleColor( ImGuiCol_Text, tema_mapa.texto_claro );
            ImGui::SetWindowFontScale( 1.2f );
            ImGui::TextUnformatted( _d( "Mapa-múndi" ) );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ui_estilo::suave( nome_nivel( curs.z() ).c_str() );
            if( !dados.message.empty() ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                ImGui::TextWrapped( "%s", remove_color_tags( dados.message ).c_str() );
                ImGui::PopStyleColor();
                if( ui_estilo::botao_principal( _d( "Escolher este lugar" ), tema_mapa ) ) {
                    acao = "CONFIRM";
                }
            }
            ImGui::Spacing();

            const float alt_rodape = ImGui::GetTextLineHeightWithSpacing() * 2.6f;
            if( ImGui::BeginChild( "corpo", ImVec2( 0, ImGui::GetContentRegionAvail().y - alt_rodape ),
                                   ImGuiChildFlags_None, ImGuiWindowFlags_NoNavInputs ) ) {
                cartao_lugar( u, curs, orig );
                cartao_rota( u, curs );
                cartao_acoes( curs );
                cartao_camadas( u );
            }
            ImGui::EndChild();

            // Rodapé: coordenadas e teclas.
            ImGui::Separator();
            ui_estilo::suave( remove_color_tags( display::overmap_position_text( curs ) ).c_str() );
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( "%s", _d( "Setas ou numpad: mover  ·  clique: marcar  ·  botão direito: ações  ·  roda: zoom  ·  "
                                "Esc: fechar" ) );
            ImGui::PopStyleColor();

            desenhar_menu( curs );

            // Roda do mouse sobre o mapa (fora de qualquer janela): zoom.
            const float roda = ImGui::GetIO().MouseWheel;
            if( roda != 0.0f && acao.empty() && GImGui->HoveredWindow == nullptr ) {
                acao = roda > 0.0f ? "zoom_in" : "zoom_out";
            }
        }

    private:
        overmap_ui::overmap_draw_data_t &dados;

        std::string tecla( const std::string &a ) const {
            const std::string t = dados.ictxt.get_desc( a, 1 );
            return t.empty() || t == "Desvinculado!" || t == "Unbound!" ? std::string() : t;
        }

        // Botão secundário com a tecla em cinza à direita.
        bool botao( const char *rotulo, const std::string &acao_do_botao, float largura ) {
            const std::string t = tecla( acao_do_botao );
            const bool r = ui_estilo::botao_secundario( rotulo, ImVec2( largura, 0.0f ) );
            if( !t.empty() ) {
                const ImVec2 b = ImGui::GetItemRectMax();
                const ImVec2 a = ImGui::GetItemRectMin();
                const ImVec2 tt = ImGui::CalcTextSize( t.c_str() );
                const float l_rotulo = ImGui::CalcTextSize( rotulo ).x;
                // Só escreve a tecla dentro do botão se couber sem encostar no texto;
                // senão ela aparece ao passar o mouse.
                if( ( b.x - a.x - l_rotulo ) * 0.5f > tt.x + 14.0f ) {
                    ImGui::GetWindowDrawList()->AddText( ImVec2( b.x - tt.x - 8.0f, ( a.y + b.y - tt.y ) * 0.5f ),
                                                         ImGui::GetColorU32( ui_estilo::cor_suave ), t.c_str() );
                } else if( ImGui::IsItemHovered() ) {
                    ImGui::SetTooltip( _d( "Tecla: %s" ), t.c_str() );
                }
            }
            if( r ) {
                acao = acao_do_botao;
            }
            return r;
        }

        void titulo_cartao( const char *t ) {
            ImGui::PushStyleColor( ImGuiCol_Text, tema_mapa.destaque_claro );
            ImGui::TextUnformatted( t );
            ImGui::PopStyleColor();
        }

        void cartao_lugar( avatar &u, const tripoint_abs_omt &curs, const tripoint_abs_omt &orig ) {
            ui_estilo::comecar_cartao( "lugar", false, tema_mapa );
            const om_vision_level visao = overmap_buffer.seen( curs );
            std::string nome;
            if( visao == om_vision_level::unseen ) {
                nome = _d( "Lugar não explorado" );
            } else {
                const oter_t &ter = overmap_buffer.ter( curs ).obj();
                if( ter.blends_adjacent( visao ) ) {
                    nome = oter_vision::get_blended_omt_info( curs, visao ).name;
                } else {
                    nome = ter.get_name( visao );
                }
            }
            // Desenho do lugar, do tileset do mapa-múndi.
            const float lado = 56.0f;
            const ImVec2 a = ImGui::GetCursorScreenPos();
            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled( a, ImVec2( a.x + lado, a.y + lado ), ImGui::GetColorU32( ui_estilo::cor_cartao_claro ),
                               6.0f );
            if( visao == om_vision_level::unseen ||
                !ui_estilo::sprite_do_mapa_mundi( curs, ImVec2( a.x + 4.0f, a.y + 4.0f ),
                                                  ImVec2( a.x + lado - 4.0f, a.y + lado - 4.0f ), dl ) ) {
                const ImVec2 t = ImGui::CalcTextSize( "?" );
                dl->AddText( ImVec2( a.x + ( lado - t.x ) * 0.5f, a.y + ( lado - t.y ) * 0.5f ),
                             ImGui::GetColorU32( ui_estilo::cor_suave ), "?" );
            }
            ImGui::Dummy( ImVec2( lado, lado ) );
            ImGui::SameLine( 0.0f, 12.0f );
            ImGui::BeginGroup();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_texto );
            ImGui::SetWindowFontScale( 1.15f );
            ImGui::TextWrapped( "%s", remove_color_tags( nome ).c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            const int dist = rl_dist( curs.xy(), orig.xy() );
            if( dist == 0 && curs.z() == orig.z() ) {
                ui_estilo::suave( _d( "Você está aqui." ) );
            } else {
                const std::string longe = dist == 0 ? std::string( _d( "bem aqui" ) ) :
                                          string_format( "%d %s · %s · %s", dist, dist == 1 ? _d( "quadrado" ) : _d( "quadrados" ),
                                                  length_to_string_approx( dist * 24_meter ),
                                                  direcao( curs.x() - orig.x(), curs.y() - orig.y() ) );
                ui_estilo::suave( ( _d( "De você: " ) + longe ).c_str() );
            }
            ImGui::EndGroup();
            const std::string vis = texto_visao( visao );
            if( !vis.empty() ) {
                ui_estilo::suave( vis.c_str() );
            }
            if( visao != om_vision_level::unseen ) {
                const std::string desc = remove_color_tags( overmap_buffer.get_description_at(
                                             project_to<coords::sm>( curs ) ) );
                if( !desc.empty() && desc != remove_color_tags( nome ) ) {
                    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                    ImGui::TextWrapped( "%s", desc.c_str() );
                    ImGui::PopStyleColor();
                }
            }
            // Nota e perigo.
            if( overmap_buffer.has_note( curs ) ) {
                ImGui::Spacing();
                const bool perigo = overmap_buffer.is_marked_dangerous( curs );
                ImGui::PushStyleColor( ImGuiCol_Text, perigo ? ui_estilo::cor_falta : tema_mapa.texto_claro );
                ImGui::TextWrapped( "%s %s", perigo ? _d( "Perigo:" ) : _d( "Nota:" ),
                                    remove_color_tags( overmap_buffer.note( curs ) ).c_str() );
                ImGui::PopStyleColor();
                if( perigo ) {
                    ui_estilo::suave( string_format( _d( "raio de perigo: %d" ), overmap_buffer.note_danger_radius( curs ) ).c_str() );
                }
            }
            // Missões com alvo aqui, e distância até o objetivo.
            for( mission *m : u.get_active_missions() ) {
                if( m != nullptr && m->get_target() == curs ) {
                    ImGui::PushStyleColor( ImGuiCol_Text, tema_mapa.texto_claro );
                    ImGui::TextWrapped( _d( "Missão: %s" ), remove_color_tags( m->name() ).c_str() );
                    ImGui::PopStyleColor();
                }
            }
            const tripoint_abs_omt alvo = u.get_active_mission_target();
            if( !alvo.is_invalid() && alvo != curs ) {
                const int d = rl_dist( curs, alvo );
                std::string t = string_format( _d( "Até o objetivo da missão: %d quadrados (%s)" ), d,
                                               length_to_string_approx( d * 24_meter ) );
                if( alvo.z() > orig.z() ) {
                    t += _d( ", acima" );
                } else if( alvo.z() < orig.z() ) {
                    t += _d( ", abaixo" );
                }
                ui_estilo::suave( t.c_str() );
            }
            ui_estilo::terminar_cartao();
        }

        void cartao_rota( avatar &u, const tripoint_abs_omt &curs ) {
            ui_estilo::comecar_cartao( "rota", !u.omt_path.empty(), tema_mapa );
            titulo_cartao( _d( "Rota" ) );
            if( u.omt_path.empty() ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextWrapped( "%s", _d( "Nenhuma rota. Marque um lugar no mapa e toque em \"Traçar rota até aqui\"." ) );
                ImGui::PopStyleColor();
                if( ui_estilo::botao_principal( _d( "Traçar rota até aqui" ), tema_mapa ) ) {
                    acao = "CHOOSE_DESTINATION";
                }
            } else {
                const tripoint_abs_omt destino = u.omt_path.front();
                const int passos = static_cast<int>( u.omt_path.size() );
                ImGui::Text( _d( "Destino a %d %s pelo caminho (%s)" ), passos, passos == 1 ? _d( "quadrado" ) : _d( "quadrados" ),
                             length_to_string_approx( passos * 24_meter ).c_str() );
                if( destino == curs ) {
                    if( ui_estilo::botao_principal( _d( "Viajar até aqui" ), tema_mapa ) ) {
                        acao = "CHOOSE_DESTINATION";   // de novo no mesmo lugar = confirmar
                    }
                } else {
                    if( ui_estilo::botao_principal( _d( "Ir para o destino" ), tema_mapa ) ) {
                        acao = "GO_TO_DESTINATION";
                    }
                    const float meia = ( ImGui::GetContentRegionAvail().x - 6.0f ) * 0.5f;
                    botao( _d( "Ver o destino" ), "CENTER_ON_DESTINATION", meia );
                    ImGui::SameLine( 0.0f, 6.0f );
                    botao( _d( "Nova rota até aqui" ), "CHOOSE_DESTINATION", meia );
                }
            }
            ui_estilo::terminar_cartao();
        }

        void cartao_acoes( const tripoint_abs_omt &curs ) {
            ui_estilo::comecar_cartao( "acoes", false, tema_mapa );
            titulo_cartao( _d( "Ações" ) );
            const float meia = ( ImGui::GetContentRegionAvail().x - 6.0f ) * 0.5f;
            const bool tem_nota = overmap_buffer.has_note( curs );
            botao( _d( "Voltar para você" ), "CENTER", meia );
            ImGui::SameLine( 0.0f, 6.0f );
            botao( _d( "Olhar de perto" ), "look", meia );
            botao( tem_nota ? _d( "Editar nota" ) : _d( "Nova nota" ), "CREATE_NOTE", meia );
            ImGui::SameLine( 0.0f, 6.0f );
            ImGui::BeginDisabled( !tem_nota );
            botao( _d( "Apagar nota" ), "DELETE_NOTE", meia );
            ImGui::EndDisabled();
            botao( _d( "Marcar perigo" ), "MARK_DANGER", meia );
            ImGui::SameLine( 0.0f, 6.0f );
            botao( _d( "Lista de notas" ), "LIST_NOTES", meia );
            botao( _d( "Buscar lugar" ), "SEARCH", meia );
            ImGui::SameLine( 0.0f, 6.0f );
            botao( _d( "Missões" ), "MISSIONS", meia );
            // Nível e zoom.
            ImGui::Spacing();
            const float terco = ( ImGui::GetContentRegionAvail().x - 18.0f ) * 0.25f;
            botao( _d( "Subir" ), "LEVEL_UP", terco );
            ImGui::SameLine( 0.0f, 6.0f );
            botao( _d( "Descer" ), "LEVEL_DOWN", terco );
            ImGui::SameLine( 0.0f, 6.0f );
            botao( _d( "Zoom +" ), "zoom_in", terco );
            ImGui::SameLine( 0.0f, 6.0f );
            botao( _d( "Zoom -" ), "zoom_out", terco );
            ui_estilo::terminar_cartao();
        }

        void linha_camada( const char *rotulo, const char *dica, bool ligado, const std::string &acao_da_camada,
                           bool pode = true ) {
            ImGui::PushID( acao_da_camada.c_str() );
            ImGui::BeginDisabled( !pode );
            if( interruptor( "sw", ligado ) ) {
                acao = acao_da_camada;
            }
            ImGui::SameLine( 0.0f, 10.0f );
            ImGui::TextUnformatted( rotulo );
            if( dica != nullptr && ImGui::IsItemHovered() ) {
                ImGui::SetTooltip( "%s", dica );
            }
            const std::string t = tecla( acao_da_camada );
            if( !t.empty() ) {
                ImGui::SameLine( ImGui::GetContentRegionMax().x - ImGui::CalcTextSize( t.c_str() ).x - 4.0f );
                ui_estilo::suave( t.c_str() );
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }

        void cartao_camadas( avatar &u ) {
            ui_estilo::comecar_cartao( "camadas", false, tema_mapa );
            titulo_cartao( _d( "O que mostrar" ) );
            const bool ao_ar_livre = get_map().is_outside( u.pos_bub() );
            linha_camada( _d( "Notas" ), nullptr, uistate.overmap_show_map_notes, "TOGGLE_MAP_NOTES" );
            linha_camada( _d( "Nomes das cidades" ), nullptr, uistate.overmap_show_city_labels, "TOGGLE_CITY_LABELS" );
            linha_camada( _d( "Hordas de zumbis" ), _d( "Só as que você já viu." ), uistate.overmap_show_hordes,
                          "TOGGLE_HORDES" );
            linha_camada( _d( "Sinais no mapa" ), _d( "Rota, missões, você e outros marcadores." ),
                          uistate.overmap_show_overlays || uistate.overmap_blinking, "TOGGLE_OVERLAYS" );
            linha_camada( _d( "Piscar os sinais" ), nullptr, uistate.overmap_blinking, "TOGGLE_BLINKING" );
            linha_camada( _d( "Trilhas na floresta" ), nullptr, uistate.overmap_show_forest_trails,
                          "TOGGLE_FOREST_TRAILS" );
            linha_camada( _d( "Clima" ), _d( "Só ao ar livre." ), uistate.overmap_visible_weather, "TOGGLE_OVERMAP_WEATHER",
                          ao_ar_livre );
            linha_camada( _d( "Lugares revelados por mapas" ), nullptr, uistate.overmap_show_revealed_omts,
                          "TOGGLE_MAP_REVEALS" );
            linha_camada( _d( "Códigos de uso do terreno" ), nullptr, uistate.overmap_show_land_use_codes,
                          "TOGGLE_LAND_USE_CODES" );
            linha_camada( _d( "Marcar este lugar como explorado" ), nullptr,
                          overmap_buffer.is_explored( dados.cursor_pos ), "TOGGLE_EXPLORED" );
            ImGui::Spacing();
            linha_camada( _d( "Rolagem rápida" ), _d( "Mover o cursor vários quadrados por vez." ), uistate.overmap_fast_scroll,
                          "TOGGLE_FAST_SCROLL" );
            linha_camada( _d( "Viagem rápida" ), _d( "Continua no mapa enquanto viaja." ), uistate.overmap_fast_travel,
                          "TOGGLE_FAST_TRAVEL" );
            ui_estilo::terminar_cartao();
        }

        // Menu do botão direito no mapa.
        void desenhar_menu( const tripoint_abs_omt &curs ) {
            if( abrir_menu ) {
                ImGui::OpenPopup( "menu_lugar" );
                ImGui::SetNextWindowPos( ponto_menu );
                abrir_menu = false;
            }
            const bool aberto = ImGui::IsPopupOpen( "menu_lugar" );
            if( aberto || menu_estava_aberto ) {
                // O menu flutua por cima do mapa: quando ele some ou muda de lugar,
                // o mapa precisa ser redesenhado embaixo, senão ficam "fantasmas".
                redesenhar_mapa = true;
            }
            menu_estava_aberto = aberto;
            if( ImGui::BeginPopup( "menu_lugar" ) ) {
                avatar &u = get_avatar();
                const bool rota_aqui = !u.omt_path.empty() && u.omt_path.front() == curs;
                const auto item = [&]( const char *rot, const char *a ) {
                    if( ImGui::Selectable( rot ) ) {
                        acao = a;
                        ImGui::CloseCurrentPopup();
                    }
                };
                if( !dados.message.empty() ) {
                    item( _d( "Escolher este lugar" ), "CONFIRM" );
                }
                item( rota_aqui ? _d( "Viajar até aqui" ) : _d( "Traçar rota até aqui" ), "CHOOSE_DESTINATION" );
                item( overmap_buffer.has_note( curs ) ? _d( "Editar nota" ) : _d( "Nova nota" ), "CREATE_NOTE" );
                item( _d( "Marcar perigo" ), "MARK_DANGER" );
                item( _d( "Olhar de perto" ), "look" );
                item( _d( "Voltar para você" ), "CENTER" );
                ImGui::EndPopup();
            }
        }
};

sessao::sessao( overmap_ui::overmap_draw_data_t &dados ) : janela( std::make_unique<janela_mapa>( dados ) )
{
    painel_aberto = janela.get();
}

sessao::~sessao()
{
    painel_aberto = nullptr;
}

std::string sessao::pegar_acao()
{
    std::string r;
    std::swap( r, janela->acao );
    return r;
}

bool sessao::mapa_precisa_redesenhar()
{
    const bool r = janela->redesenhar_mapa;
    janela->redesenhar_mapa = false;
    return r;
}

void sessao::abrir_menu_no_mouse()
{
    janela->abrir_menu = true;
    janela->ponto_menu = ImGui::GetIO().MousePos;
}

bool ativo()
{
    return painel_aberto != nullptr;
}

} // namespace mapa_ui
