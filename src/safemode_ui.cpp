#include "safemode_ui.h"
#include "traducao_doug.h"
#include "ui_dialogos.h"
#include "ui_estilo.h"
#include "cata_imgui.h"
#include "imgui/imgui.h"
#include "input.h"
#include <optional>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <utility>

#include "cata_path.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "color.h"
#include "cursesdef.h"
#include "debug.h"
#include "filesystem.h"
#include "flexbuffer_json.h"
#include "input_context.h"
#include "json.h"
#include "json_loader.h"
#include "monstergenerator.h"
#include "mtype.h"
#include "options.h"
#include "output.h"
#include "path_info.h"
#include "point.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "translation.h"
#include "translations.h"
#include "uilist.h"
#include "ui_manager.h"
#include "worldfactory.h"

safemode &get_safemode()
{
    static safemode single_instance;
    return single_instance;
}

void safemode::show()
{
    show( _( "Safe mode manager" ), true );
}

std::string safemode::npc_type_name()
{
    static std::string name = "human";
    return name;
}

void safemode::show( const std::string &custom_name_in, bool is_safemode_in )
{
    auto global_rules_old = global_rules;
    auto character_rules_old = character_rules;

    // ---------------------------------------------------------------------
    // Nova interface: regras do modo seguro em cartões (ImGui).
    // ---------------------------------------------------------------------
    if( ui_dialogos::ativo() ) {
        Character &pc = get_player_character();
        const ui_estilo::tema &tema = ui_estilo::rosa;
        ui_dialogos::janela_livre j( "##modoseguro", tema, 1200.0f, 0.9f );
        int aba = GLOBAL_TAB;
        int sel = 0;
        int campo = 0;   // 0 regra, 1 tipo, 2 ação, 3 atitude, 4 distância, 5 quando
        bool rolar = true;
        int ultimo_hover = -1;
        bool mudou = false;
        const auto regras_da_aba = [&]() -> std::vector<rules_class> & {
            return aba == GLOBAL_TAB ? global_rules : character_rules;
        };
        const auto nome_atitude = []( Creature::Attitude a ) -> std::string {
            switch( a )
            {
                case Creature::Attitude::HOSTILE:
                    return _d( "hostis" );
                case Creature::Attitude::NEUTRAL:
                    return _d( "neutros" );
                case Creature::Attitude::FRIENDLY:
                    return _d( "amigáveis" );
                default:
                    return _d( "qualquer um" );
            }
        };
        const auto tem_distancia = []( const rules_class & r ) {
            return r.category == Categories::SOUND || !r.whitelist;
        };
        const std::vector<std::pair<std::string, std::string>> exemplos_monstro = {
            { "", _d( "Monstros (o * vale por \"qualquer coisa\"):" ) },
            { "human", _d( "todos os NPCs (escreva assim, em inglês)" ) },
            { "zumbi", _d( "só o monstro com esse nome exato" ) },
            { _d( "zumbi a*" ), _d( "monstros que começam com \"zumbi a\"" ) },
            { "*zumbi", _d( "monstros que terminam com \"zumbi\"" ) },
            { "*zu*bi*", _d( "pode usar vários *" ) },
            { _d( "ZuMBi" ), _d( "maiúsculas e minúsculas tanto faz" ) }
        };
        const std::vector<std::pair<std::string, std::string>> exemplos_som = {
            { "", _d( "Sons (o * vale por \"qualquer coisa\"):" ) },
            { "passos", _d( "só o som com esse nome exato" ) },
            { _d( "um estr*" ), _d( "sons que começam com \"um estr\"" ) },
            { _d( "*explosão!" ), _d( "sons que terminam com \"explosão!\"" ) },
            { "*", _d( "qualquer som" ) }
        };
        const std::string ajuda_monstro = _d( "Nome do monstro. Exemplos: zumbi  ·  zumbi*  ·  *zumbi  ·  human (todos os NPCs)  ·  * (qualquer um)" );
        const std::string ajuda_som = _d( "Nome do som. Exemplos: passos  ·  um estr*  ·  *explosão!  ·  * (qualquer som)" );

        // Muda o campo `c` da regra (mesma lógica da tela antiga).
        const auto mudar_campo = [&]( rules_class & r, int c ) {
            mudou = true;
            if( c == 0 ) {
                const std::optional<std::string> t = ui_dialogos::digitar( _d( "Regra (nome do monstro ou do som, pode usar *)" ),
                                                     r.category == Categories::SOUND ? ajuda_som : ajuda_monstro, r.rule, 0, false );
                if( t ) {
                    r.rule = wildcard_trim_rule( *t );
                }
            } else if( c == 1 ) {
                r.category = r.category == Categories::HOSTILE_SPOTTED ? Categories::SOUND : Categories::HOSTILE_SPOTTED;
            } else if( c == 2 ) {
                r.whitelist = !r.whitelist;
            } else if( c == 3 && r.category == Categories::HOSTILE_SPOTTED ) {
                switch( r.attitude ) {
                    case Creature::Attitude::HOSTILE:
                        r.attitude = Creature::Attitude::NEUTRAL;
                        break;
                    case Creature::Attitude::NEUTRAL:
                        r.attitude = Creature::Attitude::FRIENDLY;
                        break;
                    case Creature::Attitude::FRIENDLY:
                        r.attitude = Creature::Attitude::ANY;
                        break;
                    default:
                        r.attitude = Creature::Attitude::HOSTILE;
                        break;
                }
            } else if( c == 4 && tem_distancia( r ) ) {
                const std::optional<std::string> t = ui_dialogos::digitar( _( "Proximity Distance (0=max view distance)" ),
                                                     string_format( _d( "Padrão das opções: %d" ), get_option<int>( "SAFEMODEPROXIMITY" ) ),
                                                     std::to_string( r.proximity ), 3, true );
                if( t ) {
                    if( t->empty() ) {
                        r.proximity = get_option<int>( "SAFEMODEPROXIMITY" );
                    } else {
                        options_manager::cOpt temp_option = get_options().get_option( "SAFEMODEPROXIMITY" );
                        temp_option.setValue( *t );
                        r.proximity = temp_option.value_as<int>();
                    }
                }
            } else if( c == 5 ) {
                r.movement_mode = r.movement_mode == MovementModes::WALKING ? MovementModes::DRIVING :
                                  r.movement_mode == MovementModes::DRIVING ? MovementModes::BOTH : MovementModes::WALKING;
            }
        };

        j.corpo = [&]() {
            std::vector<rules_class> &regras = regras_da_aba();
            const bool aba_bloqueada = aba == CHARACTER_TAB && pc.name.empty();
            ImGui::SetWindowFontScale( 1.4f );
            ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
            ImGui::TextUnformatted( is_safemode_in ? _d( "Modo seguro" ) : remove_color_tags( custom_name_in ).c_str() );
            ImGui::PopStyleColor();
            ImGui::SetWindowFontScale( 1.0f );
            ui_estilo::suave( _d( "O modo seguro para o que você está fazendo quando aparece algo perigoso. "
                              "As regras dizem o que deve (ou não) disparar o aviso." ) );
            ImGui::Spacing();
            if( is_safemode_in ) {
                const bool ligado = get_option<bool>( "SAFEMODE" );
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted( _d( "Modo seguro:" ) );
                ImGui::SameLine();
                ImGui::PushStyleColor( ImGuiCol_Button, ligado ? ImVec4( 0.18f, 0.45f, 0.25f, 1.0f ) : ui_estilo::cor_cartao_claro );
                ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, 12.0f );
                if( ImGui::Button( ligado ? _d( "Ligado" ) : _d( "Desligado" ), ImVec2( 110.0f, 0.0f ) ) ) {
                    j.acao = "LIGAR";
                }
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
                ImGui::SameLine( 0.0f, 30.0f );
            }
            if( ui_dialogos::pilula( _d( "Regras gerais" ), aba == GLOBAL_TAB, tema ) && aba != GLOBAL_TAB ) {
                j.acao = "ABA";
            }
            ImGui::SameLine( 0.0f, 4.0f );
            if( ui_dialogos::pilula( _d( "Só deste personagem" ), aba == CHARACTER_TAB, tema ) && aba != CHARACTER_TAB ) {
                j.acao = "ABA";
            }
            ImGui::Spacing();
            const float rodape = ImGui::GetFrameHeightWithSpacing() * 2.0f + 10.0f;
            const float alt = ImGui::GetContentRegionAvail().y - rodape;
            const float esq = ImGui::GetContentRegionAvail().x * 0.64f;
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 10.0f, 10.0f ) );
            if( ImGui::BeginChild( "lista", ImVec2( esq, alt ), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
                                   ImGuiWindowFlags_NoNavInputs ) ) {
                if( aba_bloqueada ) {
                    ui_estilo::suave( _d( "Comece ou carregue um jogo para ter regras só deste personagem." ) );
                } else if( regras.empty() ) {
                    ui_estilo::suave( _d( "Nenhuma regra ainda. Use \"Nova regra\" (A) ou \"Regras padrão\"." ) );
                }
                for( int i = 0; !aba_bloqueada && i < static_cast<int>( regras.size() ); ++i ) {
                    rules_class &r = regras[i];
                    const bool eh = i == sel;
                    ImGui::PushID( i );
                    const bool h = ui_dialogos::cartao( "r", eh, tema, [&]() {
                        ImGui::AlignTextToFramePadding();
                        ui_estilo::suave( string_format( "%d", i + 1 ).c_str() );
                        ImGui::SameLine( 30.0f );
                        bool ativa = r.active;
                        if( ImGui::Checkbox( "##ativa", &ativa ) ) {
                            sel = i;
                            j.acao = "ATIVAR";
                        }
                        ImGui::SameLine();
                        ImGui::PushStyleColor( ImGuiCol_Text, r.active ? ui_estilo::cor_texto : ui_estilo::cor_apagado );
                        ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0, 0, 0, 0 ) );
                        if( ImGui::Button( r.rule.empty() ? _d( "(regra vazia: clique para escrever)" ) : r.rule.c_str() ) ) {
                            sel = i;
                            j.acao = "CAMPO:0";
                        }
                        ImGui::PopStyleColor( 2 );
                        if( eh && campo == 0 ) {
                            ImGui::GetWindowDrawList()->AddRect( ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                                 ImGui::GetColorU32( tema.destaque_claro ), 6.0f, 0, 1.5f );
                        }
                        // Fichas que trocam ao clicar.
                        const auto ficha = [&]( int c, const std::string & texto, bool habilitada ) {
                            ImGui::SameLine( 0.0f, 6.0f );
                            ImGui::BeginDisabled( !habilitada );
                            ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, 12.0f );
                            ImGui::PushStyleColor( ImGuiCol_Button, ui_estilo::cor_cartao_claro );
                            ImGui::PushID( c );
                            if( ImGui::Button( texto.c_str() ) ) {
                                sel = i;
                                j.acao = string_format( "CAMPO:%d", c );
                            }
                            ImGui::PopID();
                            ImGui::PopStyleColor();
                            ImGui::PopStyleVar();
                            ImGui::EndDisabled();
                            if( eh && campo == c ) {
                                ImGui::GetWindowDrawList()->AddRect( ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                                     ImGui::GetColorU32( tema.destaque_claro ), 12.0f, 0, 1.5f );
                            }
                        };
                        // fichas logo abaixo do texto da regra (sem linha em branco no meio)
                        ImGui::SetCursorPosX( ImGui::GetCursorPosX() + 24.0f );
                        ImGui::Dummy( ImVec2( 0.0f, 0.0f ) );
                        ficha( 1, r.category == Categories::SOUND ? _d( "Som" ) : _d( "Monstro" ), true );
                        ficha( 2, r.whitelist ? _d( "Não avisar" ) : _d( "Avisar" ), true );
                        ficha( 3, r.category == Categories::HOSTILE_SPOTTED ? _d( "Quem: " ) + nome_atitude( r.attitude ) : _d( "Quem: ---" ),
                               r.category == Categories::HOSTILE_SPOTTED );
                        ficha( 4, tem_distancia( r ) ? ( r.proximity == 0 ? std::string( _d( "Distância: até onde vê" ) ) :
                                                         string_format( _d( "Distância: %d" ), r.proximity ) ) : _d( "Distância: ---" ), tem_distancia( r ) );
                        ficha( 5, r.movement_mode == MovementModes::WALKING ? _d( "A pé" ) :
                               r.movement_mode == MovementModes::DRIVING ? _d( "Dirigindo" ) : _d( "A pé e dirigindo" ), true );
                    } );
                    ImGui::PopID();
                    if( h && ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) {
                        sel = i;
                    }
                    if( h && ui_dialogos::mouse_mexeu() && ultimo_hover != i ) {
                        ultimo_hover = i;
                        sel = i;
                    }
                    if( eh && rolar ) {
                        ImGui::SetScrollHereY( 0.5f );
                        rolar = false;
                    }
                    ImGui::Dummy( ImVec2( 0.0f, 1.0f ) );
                }
            }
            ImGui::EndChild();
            ImGui::SameLine( 0.0f, 12.0f );
            if( ImGui::BeginChild( "ajuda", ImVec2( 0.0f, alt ), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
                const float lw = ui_dialogos::largura_dobra( ImGui::GetContentRegionAvail().x );
                ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
                ImGui::TextUnformatted( _d( "O que cada ficha quer dizer" ) );
                ImGui::PopStyleColor();
                ImGui::Spacing();
                cataimgui::draw_colored_text( _d( "<color_white>Monstro / Som</color>: a regra olha para monstros que aparecem "
                                              "ou para sons que você ouve." ), c_light_gray, lw );
                cataimgui::draw_colored_text( _d( "<color_white>Avisar / Não avisar</color>: \"Não avisar\" faz o que combina "
                                              "com a regra nunca interromper você." ), c_light_gray, lw );
                cataimgui::draw_colored_text( _d( "<color_white>Quem</color>: só para monstros: hostis, neutros, amigáveis "
                                              "ou qualquer um." ), c_light_gray, lw );
                cataimgui::draw_colored_text( _d( "<color_white>Distância</color>: a partir de quantas casas o aviso dispara "
                                              "(0 = até onde você enxerga)." ), c_light_gray, lw );
                cataimgui::draw_colored_text( _d( "<color_white>A pé / Dirigindo</color>: em que situação a regra vale." ),
                                              c_light_gray, lw );
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
                const std::vector<rules_class> &regras = regras_da_aba();
                const bool som = !regras.empty() && sel < static_cast<int>( regras.size() ) &&
                                 regras[sel].category == Categories::SOUND;
                ui_dialogos::tabela_exemplos( som ? exemplos_som : exemplos_monstro, tema.texto_claro );
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            ImGui::Spacing();
            const bool tem = !aba_bloqueada && !regras.empty();
            ImGui::BeginDisabled( aba_bloqueada );
            if( ui_estilo::botao_principal( _d( "Nova regra" ), tema, ImVec2( 0.0f, 0.0f ) ) ) {
                j.acao = "NOVA";
            }
            ImGui::SameLine( 0.0f, 6.0f );
            if( ui_estilo::botao_secundario( _d( "Regras padrão" ), ImVec2( 0.0f, 0.0f ) ) ) {
                j.acao = "PADRAO";
            }
            ImGui::EndDisabled();
            ImGui::SameLine( 0.0f, 6.0f );
            ImGui::BeginDisabled( !tem );
            if( ui_estilo::botao_secundario( _d( "Copiar" ), ImVec2( 0.0f, 0.0f ) ) ) {
                j.acao = "COPIAR";
            }
            ImGui::SameLine( 0.0f, 6.0f );
            if( ui_estilo::botao_secundario( _d( "Subir" ), ImVec2( 0.0f, 0.0f ) ) ) {
                j.acao = "SUBIR";
            }
            ImGui::SameLine( 0.0f, 6.0f );
            if( ui_estilo::botao_secundario( _d( "Descer" ), ImVec2( 0.0f, 0.0f ) ) ) {
                j.acao = "DESCER";
            }
            if( is_safemode_in && ( aba == CHARACTER_TAB || !pc.name.empty() ) ) {
                ImGui::SameLine( 0.0f, 6.0f );
                if( ui_estilo::botao_secundario( aba == GLOBAL_TAB ? _d( "Mover para o personagem" ) : _d( "Mover para as gerais" ), ImVec2( 0.0f, 0.0f ) ) ) {
                    j.acao = "MOVER";
                }
            }
            ImGui::SameLine( 0.0f, 6.0f );
            if( ui_estilo::botao_secundario( _d( "Testar" ), ImVec2( 0.0f, 0.0f ) ) ) {
                j.acao = "TESTAR";
            }
            ImGui::SameLine( 0.0f, 6.0f );
            ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.55f, 0.16f, 0.14f, 1.0f ) );
            if( ui_estilo::botao_secundario( _d( "Apagar" ), ImVec2( 0.0f, 0.0f ) ) ) {
                j.acao = "APAGAR";
            }
            ImGui::PopStyleColor();
            ImGui::EndDisabled();
            ImGui::SameLine( ImGui::GetWindowContentRegionMax().x - 120.0f );
            if( ui_estilo::botao_principal( _d( "Fechar" ), tema, ImVec2( 120.0f, 0.0f ) ) ) {
                j.acao = "FECHAR";
            }
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextUnformatted( _d( "8/2: regra  ·  4/6: ficha  ·  Enter ou 5: mudar a ficha  ·  A: nova  ·  Espaço: liga/desliga  ·  "
                                    "-/+: subir/descer  ·  C: copiar  ·  Del: apagar  ·  Q/E ou 7/9: aba  ·  Esc: fechar" ) );
            ImGui::PopStyleColor();
        };

        while( true ) {
            const int ch = j.proxima_tecla();
            std::string acao = j.pegar_acao();
            std::vector<rules_class> &regras = regras_da_aba();
            const bool aba_bloqueada = aba == CHARACTER_TAB && pc.name.empty();
            const int total = aba_bloqueada ? 0 : static_cast<int>( regras.size() );
            if( acao.empty() && ch != 0 ) {
                const int np = ui_dialogos::tecla_numpad( ch );
                if( ch == KEY_ESCAPE ) {
                    acao = "FECHAR";
                } else if( total > 0 && ( ch == KEY_UP || np == '8' ) ) {
                    sel = ( sel + total - 1 ) % total;
                    rolar = true;
                } else if( total > 0 && ( ch == KEY_DOWN || np == '2' ) ) {
                    sel = ( sel + 1 ) % total;
                    rolar = true;
                } else if( ch == KEY_LEFT || np == '4' ) {
                    campo = ( campo + 5 ) % 6;
                } else if( ch == KEY_RIGHT || np == '6' ) {
                    campo = ( campo + 1 ) % 6;
                } else if( ch == '\n' || ch == '\r' || ch == KEY_ENTER || np == '5' ) {
                    acao = string_format( "CAMPO:%d", campo );
                } else if( ch == 'a' || ch == 'A' ) {
                    acao = "NOVA";
                } else if( ch == ' ' ) {
                    acao = "ATIVAR";
                } else if( ch == '-' ) {
                    acao = "SUBIR";
                } else if( ch == '+' || ch == '=' ) {
                    acao = "DESCER";
                } else if( ch == 'c' || ch == 'C' ) {
                    acao = "COPIAR";
                } else if( ch == 't' || ch == 'T' ) {
                    acao = "TESTAR";
                } else if( ch == KEY_DC || ch == 127 ) {
                    acao = "APAGAR";
                } else if( np == '7' || np == '9' || ch == 'q' || ch == 'Q' || ch == 'e' || ch == 'E' || ch == '\t' ||
                           ch == KEY_BTAB ) {
                    acao = "ABA";
                }
            }
            if( acao.empty() ) {
                continue;
            }
            if( acao == "FECHAR" ) {
                break;
            }
            if( acao == "ABA" ) {
                aba = aba == GLOBAL_TAB ? CHARACTER_TAB : GLOBAL_TAB;
                sel = 0;
                rolar = true;
                continue;
            }
            if( acao == "LIGAR" ) {
                get_options().get_option( "SAFEMODE" ).setNext();
                get_options().save();
                continue;
            }
            if( aba_bloqueada ) {
                continue;
            }
            const ui_dialogos::oculta_livre o( j );
            if( acao == "NOVA" ) {
                regras.emplace_back( "", true, false, Creature::Attitude::HOSTILE,
                                     get_option<int>( "SAFEMODEPROXIMITY" ), Categories::HOSTILE_SPOTTED, MovementModes::BOTH );
                sel = static_cast<int>( regras.size() ) - 1;
                rolar = true;
                mudou = true;
                mudar_campo( regras[sel], 0 );
                continue;
            }
            if( acao == "PADRAO" ) {
                regras.emplace_back( "*", true, false, Creature::Attitude::HOSTILE,
                                     get_option<int>( "SAFEMODEPROXIMITY" ), Categories::HOSTILE_SPOTTED, MovementModes::BOTH );
                regras.emplace_back( "*", true, true, Creature::Attitude::HOSTILE, 5,
                                     Categories::SOUND, MovementModes::BOTH );
                sel = static_cast<int>( regras.size() ) - 1;
                rolar = true;
                mudou = true;
                continue;
            }
            if( total == 0 ) {
                continue;
            }
            sel = std::clamp( sel, 0, total - 1 );
            if( acao.rfind( "CAMPO:", 0 ) == 0 ) {
                campo = std::stoi( acao.substr( 6 ) );
                mudar_campo( regras[sel], campo );
            } else if( acao == "ATIVAR" ) {
                regras[sel].active = !regras[sel].active;
                mudou = true;
            } else if( acao == "COPIAR" ) {
                regras.push_back( regras[sel] );
                sel = static_cast<int>( regras.size() ) - 1;
                rolar = true;
                mudou = true;
            } else if( acao == "SUBIR" && sel > 0 ) {
                std::swap( regras[sel], regras[sel - 1] );
                sel--;
                rolar = true;
                mudou = true;
            } else if( acao == "DESCER" && sel + 1 < total ) {
                std::swap( regras[sel], regras[sel + 1] );
                sel++;
                rolar = true;
                mudou = true;
            } else if( acao == "MOVER" && is_safemode_in ) {
                std::vector<rules_class> &destino = aba == GLOBAL_TAB ? character_rules : global_rules;
                destino.push_back( regras[sel] );
                regras.erase( regras.begin() + sel );
                aba = aba == GLOBAL_TAB ? CHARACTER_TAB : GLOBAL_TAB;
                sel = static_cast<int>( destino.size() ) - 1;
                rolar = true;
                mudou = true;
            } else if( acao == "TESTAR" ) {
                test_pattern( aba, sel );
            } else if( acao == "APAGAR" ) {
                if( query_yn( string_format( _d( "Apagar a regra \"%s\"?" ), regras[sel].rule ) ) ) {
                    regras.erase( regras.begin() + sel );
                    sel = std::max( 0, std::min( sel, static_cast<int>( regras.size() ) - 1 ) );
                    mudou = true;
                }
            }
        }
        if( !mudou ) {
            return;
        }
        if( query_yn( _( "Save changes?" ) ) ) {
            if( is_safemode_in ) {
                save_global();
                if( !pc.name.empty() ) {
                    save_character();
                }
            } else {
                create_rules();
            }
        } else {
            global_rules = global_rules_old;
            character_rules = character_rules_old;
        }
        return;
    }


    const int header_height = 5;
    int content_height = 0;
    const int num_columns = 6;

    enum Columns : int {
        COLUMN_RULE,
        COLUMN_ATTITUDE,
        COLUMN_PROXIMITY,
        COLUMN_WHITE_BLACKLIST,
        COLUMN_CATEGORY,
        COLUMN_MOVEMENT_MODE
    };

    catacurses::window w_border;
    catacurses::window w_header;
    catacurses::window w;

    ui_adaptor ui;

    const auto init_windows = [&]( ui_adaptor & ui ) {
        content_height = TERMY - 2 - header_height;
        const int min_screen_width = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
        const int offset = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - min_screen_width ) / 2 : 0;

        w_border = catacurses::newwin( TERMY, min_screen_width, point( offset, 0 ) );
        w_header = catacurses::newwin( 10, min_screen_width - 2, point( 1 + offset, 1 ) );
        w = catacurses::newwin( content_height, min_screen_width - 2,
                                point( 1 + offset, header_height + 1 ) );

        ui.position_from_window( w_border );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    int tab = GLOBAL_TAB;
    int line = 0;
    int column = 0;
    int start_pos = 0;
    bool changes_made = false;
    input_context ctxt( "SAFEMODE" );
    ctxt.register_navigate_ui_list();
    ctxt.register_leftright();
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "PREV_TAB" );
    ctxt.register_action( "ADD_DEFAULT_RULESET" );
    ctxt.register_action( "ADD_RULE" );
    ctxt.register_action( "REMOVE_RULE" );
    ctxt.register_action( "COPY_RULE" );
    ctxt.register_action( "ENABLE_RULE" );
    ctxt.register_action( "DISABLE_RULE" );
    ctxt.register_action( "MOVE_RULE_UP" );
    ctxt.register_action( "MOVE_RULE_DOWN" );
    ctxt.register_action( "TEST_RULE" );
    ctxt.register_action( "HELP_KEYBINDINGS" );

    if( is_safemode_in ) {
        ctxt.register_action( "SWITCH_SAFEMODE_OPTION" );
        ctxt.register_action( "SWAP_RULE_GLOBAL_CHAR" );
    }

    Character &player_character = get_player_character();
    ui.on_redraw( [&]( const ui_adaptor & ) {

        int free_space = ( getmaxx( w_border ) - FULL_SCREEN_WIDTH ) / 5;

        std::map<int, int> column_width;
        column_width[COLUMN_RULE] = std::min( 30, 27 + free_space );
        column_width[COLUMN_ATTITUDE] = std::min( 15, 11 + free_space );
        column_width[COLUMN_PROXIMITY] = 6;
        column_width[COLUMN_WHITE_BLACKLIST] = std::min( 16, 11 + free_space );
        column_width[COLUMN_CATEGORY] = std::min( 15, 11 + free_space );

        std::map<int, int> column_pos;
        column_pos[COLUMN_RULE] = 4;
        column_pos[COLUMN_ATTITUDE] = column_pos[COLUMN_RULE] + column_width[COLUMN_RULE];
        column_pos[COLUMN_PROXIMITY] = column_pos[COLUMN_ATTITUDE] + column_width[COLUMN_ATTITUDE];
        column_pos[COLUMN_WHITE_BLACKLIST] = column_pos[COLUMN_PROXIMITY] + column_width[COLUMN_PROXIMITY];
        column_pos[COLUMN_CATEGORY] = column_pos[COLUMN_WHITE_BLACKLIST] +
                                      column_width[COLUMN_WHITE_BLACKLIST];
        column_pos[COLUMN_MOVEMENT_MODE] = column_pos[COLUMN_CATEGORY] + column_width[COLUMN_CATEGORY];

        column_width[COLUMN_MOVEMENT_MODE] = getmaxx( w_border ) - column_pos[COLUMN_MOVEMENT_MODE] - 2;

        draw_border( w_border, BORDER_COLOR, custom_name_in );

        wattron( w_border, c_light_gray );
        mvwaddch( w_border, point( 0, 4 ), LINE_XXXO ); // |-
        mvwaddch( w_border, point( getmaxx( w_border ) - 1, 4 ), LINE_XOXX ); // -|

        for( auto &column : column_pos ) {
            mvwaddch( w_border, point( column.second + 1, TERMY - 1 ), LINE_XXOX ); // _|_
        }
        wattroff( w_border, c_light_gray );

        wnoutrefresh( w_border );

        static const std::vector<std::string> hotkeys = {{
                translate_marker( "<A>dd" ), translate_marker( "<R>emove" ),
                translate_marker( "<C>opy" ), translate_marker( "<M>ove" ),
                translate_marker( "<E>nable" ), translate_marker( "<D>isable" ),
                translate_marker( "<T>est" )
            }
        };

        int tmpx = 0;
        for( const std::string &hotkey : hotkeys ) {
            tmpx += shortcut_print( w_header, point( tmpx, 0 ), c_white, c_light_green, _( hotkey ) ) + 2;
        }

        tmpx = 0;
        tmpx += shortcut_print( w_header, point( tmpx, 1 ), c_white, c_light_green,
                                _( "<+-> Move up/down" ) ) + 2;
        tmpx += shortcut_print( w_header, point( tmpx, 1 ), c_white, c_light_green,
                                _( "<Enter>-Edit" ) ) + 2;
        shortcut_print( w_header, point( tmpx, 1 ), c_white, c_light_green, _( "<Tab>-Switch Page" ) );

        mvwhline( w_header, point( 0, 3 ), c_light_gray, LINE_OXOX,
                  getmaxx( w_header ) ); // Draw line under header

        int locx = 0;
        const std::string safe_mode_enabled_text = _( "Safe mode enabled:" );
        mvwprintz( w_header, point( locx, 2 ), c_white, safe_mode_enabled_text );
        locx += utf8_width( safe_mode_enabled_text );
        locx += shortcut_print( w_header, point( locx + 1, 2 ),
                                ( get_option<bool>( "SAFEMODE" ) ? c_light_green : c_light_red ), c_white,
                                ( get_option<bool>( "SAFEMODE" ) ? _( "True" ) : _( "False" ) ) );
        locx += shortcut_print( w_header, point( locx + 1, 2 ), c_white, c_light_green, "  " );
        locx += shortcut_print( w_header, point( locx, 2 ), c_white, c_light_green, _( "<S>witch" ) );

        wattron( w_header, c_light_gray );
        for( auto &pos : column_pos ) {
            mvwaddch( w_header, point( pos.second, 3 ), LINE_OXXX ); // ^|^
            mvwaddch( w_header, point( pos.second, 4 ), LINE_XOXO ); // |
        }
        wattroff( w_header, c_light_gray );

        locx = getmaxx( w_header ) / 2 - 15;
        locx += shortcut_print( w_header, point( locx, 3 ), c_white,
                                ( tab == GLOBAL_TAB ) ? hilite( c_white ) : c_white, _( "[<Global>]" ) ) + 1;
        shortcut_print( w_header, point( locx, 3 ), c_white,
                        ( tab == CHARACTER_TAB ) ? hilite( c_white ) : c_white, _( "[<Character>]" ) );

        mvwprintz( w_header, point( 1, 4 ), c_white, " #" );
        mvwprintz( w_header, point( column_pos[COLUMN_RULE] + 4, 4 ), c_white, _( "Rules" ) );
        mvwprintz( w_header, point( column_pos[COLUMN_ATTITUDE] + 2, 4 ), c_white, _( "Attitude" ) );
        mvwprintz( w_header, point( column_pos[COLUMN_PROXIMITY] + 2, 4 ), c_white, _( "Dist" ) );
        mvwprintz( w_header, point( column_pos[COLUMN_WHITE_BLACKLIST] + 2, 4 ), c_white, _( "B/W" ) );
        mvwprintz( w_header, point( column_pos[COLUMN_CATEGORY] + 2, 4 ), c_white, _( "Category" ) );
        mvwprintz( w_header, point( column_pos[COLUMN_MOVEMENT_MODE] + 2, 4 ), c_white, _( "Mode" ) );

        wnoutrefresh( w_header );

        // Clear the lines
        mvwrectf( w, point::zero, c_black, ' ', getmaxx( w ) - 1, content_height );
        for( auto &pos : column_pos ) {
            mvwvline( w, point( pos.second, 0 ), c_light_gray, LINE_XOXO, content_height ); // |
        }

        auto &current_tab = tab == GLOBAL_TAB ? global_rules : character_rules;

        if( tab == CHARACTER_TAB && player_character.name.empty() ) {
            character_rules.clear();
            mvwprintz( w, point( 15, 8 ), c_white, _( "Please load a character first to use this page!" ) );
        } else if( empty() ) {
            mvwprintz( w, point( 15, 8 ), c_white, _( "Safe mode manager is currently inactive." ) );
            mvwprintz( w, point( 15, 9 ), c_white, _( "Default rules are used.  Add a rule to activate." ) );
            mvwprintz( w, point( 15, 10 ), c_white, _( "Press ~ to add a default ruleset to get started." ) );
        }

        draw_scrollbar( w_border, line, content_height, current_tab.size(), point( 0, 6 ) );
        wnoutrefresh( w_border );

        calcStartPos( start_pos, line, content_height, current_tab.size() );

        // display safe mode
        for( int i = start_pos; i < static_cast<int>( current_tab.size() ); i++ ) {
            if( i >= start_pos &&
                i < start_pos + std::min( content_height, static_cast<int>( current_tab.size() ) ) ) {

                safemode::rules_class rule = current_tab[i];

                nc_color line_color = ( rule.active ) ? c_white : c_light_gray;

                mvwprintz( w, point( 0, i - start_pos ), line_color, "%3d", i + 1 );
                mvwprintz( w, point( 5, i - start_pos ), c_yellow, line == i ? ">> " : "   " );

                auto draw_column = [&]( Columns column_in, const std::string & text_in ) {
                    trim_and_print( w, point( column_pos[column_in] + 2, i - start_pos ), column_width[column_in] - 2,
                                    ( line == i && column == column_in ) ? hilite( line_color ) : line_color, text_in );
                };

                draw_column( COLUMN_RULE, rule.rule.empty() ? _( "<empty rule>" ) : rule.rule );
                draw_column( COLUMN_ATTITUDE, ( rule.category == Categories::HOSTILE_SPOTTED ) ?
                             Creature::get_attitude_ui_data( rule.attitude ).first.translated() : "---" );
                draw_column( COLUMN_PROXIMITY, ( ( rule.category == Categories::SOUND ) ||
                                                 !rule.whitelist ) ? std::to_string( rule.proximity ) : "---" );
                draw_column( COLUMN_WHITE_BLACKLIST, rule.whitelist ? _( "Whitelist" ) : _( "Blacklist" ) );
                draw_column( COLUMN_CATEGORY, ( rule.category == Categories::SOUND ) ? _( "Sound" ) :
                             _( "Hostile" ) );
                draw_column( COLUMN_MOVEMENT_MODE,
                             ( rule.movement_mode == MovementModes::WALKING ) ? _( "Walking" ) :
                             ( ( rule.movement_mode == MovementModes::DRIVING ) ? _( "Driving" ) : _( "Both" ) ) );
            }
        }

        wnoutrefresh( w );
    } );

    while( true ) {
        auto &current_tab = tab == GLOBAL_TAB ? global_rules : character_rules;

        ui_manager::redraw();

        const std::string action = ctxt.handle_input();
        const int recmax = static_cast<int>( current_tab.size() );
        const int scroll_rate = recmax > 20 ? 10 : 3;

        if( action == "NEXT_TAB" ) {
            tab++;
            if( tab >= MAX_TAB ) {
                tab = 0;
            }
            line = 0;
        } else if( action == "PREV_TAB" ) {
            tab--;
            if( tab < 0 ) {
                tab = MAX_TAB - 1;
            }
            line = 0;
        } else if( action == "QUIT" ) {
            break;
        } else if( ( tab == CHARACTER_TAB && player_character.name.empty() )
                   || navigate_ui_list( action, line, scroll_rate, recmax, true ) ) {
            // NO FURTHER ACTION REQUIRED
        } else if( action == "ADD_DEFAULT_RULESET" ) {
            changes_made = true;
            current_tab.emplace_back( "*", true, false, Creature::Attitude::HOSTILE,
                                      get_option<int>( "SAFEMODEPROXIMITY" )
                                      , Categories::HOSTILE_SPOTTED, MovementModes::BOTH );
            current_tab.emplace_back( "*", true, true, Creature::Attitude::HOSTILE, 5,
                                      Categories::SOUND, MovementModes::BOTH );
            line = current_tab.size() - 1;
        } else if( action == "ADD_RULE" ) {
            changes_made = true;
            current_tab.emplace_back( "", true, false, Creature::Attitude::HOSTILE,
                                      get_option<int>( "SAFEMODEPROXIMITY" ), Categories::HOSTILE_SPOTTED, MovementModes::BOTH );
            line = current_tab.size() - 1;
        } else if( action == "REMOVE_RULE" && !current_tab.empty() ) {
            changes_made = true;
            current_tab.erase( current_tab.begin() + line );
            if( line > static_cast<int>( current_tab.size() ) - 1 ) {
                line--;
            }
            if( line < 0 ) {
                line = 0;
            }
        } else if( action == "COPY_RULE" && !current_tab.empty() ) {
            changes_made = true;
            current_tab.push_back( current_tab[line] );
            line = current_tab.size() - 1;
        } else if( action == "SWAP_RULE_GLOBAL_CHAR" && !current_tab.empty() ) {
            if( ( tab == GLOBAL_TAB && !player_character.name.empty() ) || tab == CHARACTER_TAB ) {
                changes_made = true;
                //copy over
                auto &temp_rules_from = ( tab == GLOBAL_TAB ) ? global_rules : character_rules;
                auto &temp_rules_to = ( tab == GLOBAL_TAB ) ? character_rules : global_rules;

                temp_rules_to.push_back( temp_rules_from[line] );

                //remove old
                temp_rules_from.erase( temp_rules_from.begin() + line );
                line = temp_rules_to.size() - 1;
                tab = ( tab == GLOBAL_TAB ) ? CHARACTER_TAB : GLOBAL_TAB;
            }
        } else if( action == "CONFIRM" && !current_tab.empty() ) {
            changes_made = true;
            if( column == COLUMN_RULE ) {
                catacurses::window w_help;
                ui_adaptor help_ui;
                const auto init_help_window = [&]( ui_adaptor & help_ui ) {
                    const point offset( TERMX > FULL_SCREEN_WIDTH ? ( TERMX - FULL_SCREEN_WIDTH ) / 2 : 0,
                                        TERMY > FULL_SCREEN_HEIGHT ? ( TERMY - FULL_SCREEN_HEIGHT ) / 2 : 0 );

                    w_help = catacurses::newwin( FULL_SCREEN_HEIGHT / 2 - 2, FULL_SCREEN_WIDTH * 3 / 4,
                                                 offset + point( 19 / 2, 7 + FULL_SCREEN_HEIGHT / 2 / 2 ) );

                    help_ui.position_from_window( w_help );
                };
                init_help_window( help_ui );
                help_ui.on_screen_resize( init_help_window );

                help_ui.on_redraw( [&]( const ui_adaptor & ) {
                    switch( current_tab[line].category ) {
                        case Categories::HOSTILE_SPOTTED:
                            // NOLINTNEXTLINE(cata-use-named-point-constants)
                            fold_and_print( w_help, point( 1, 1 ), 999, c_white,
                                            _(
                                                "* is used as a Wildcard.  A few Examples:\n"
                                                "\n"
                                                "human          matches every NPC\n"
                                                "zombie         matches the monster name exactly\n"
                                                "acidic zo*     matches monsters beginning with 'acidic zo'\n"
                                                "*mbie          matches monsters ending with 'mbie'\n"
                                                "*cid*zo*ie     multiple * are allowed\n"
                                                "AcI*zO*iE      case insensitive search" )
                                          );
                            break;
                        case Categories::SOUND:
                            // NOLINTNEXTLINE(cata-use-named-point-constants)
                            fold_and_print( w_help, point( 1, 1 ), 999, c_white,
                                            _(
                                                "* is used as a Wildcard.  A few Examples:\n"
                                                "\n"
                                                "footsteps      matches the sound name exactly\n"
                                                "a loud ba*     matches sounds beginning with 'a loud ba'\n"
                                                "*losion!       matches sounds ending with 'losion!'\n"
                                                "a *oud*ba*     multiple * are allowed\n"
                                                "*LoU*bA*       case insensitive search" )
                                          );
                            break;
                        default:
                            break;
                    }
                    draw_border( w_help );
                    wnoutrefresh( w_help );
                } );

                current_tab[line].rule = wildcard_trim_rule( string_input_popup()
                                         .title( _( "Safe Mode Rule:" ) )
                                         .width( 30 )
                                         .text( current_tab[line].rule )
                                         .query_string() );
            } else if( column == COLUMN_WHITE_BLACKLIST ) {
                current_tab[line].whitelist = !current_tab[line].whitelist;
            } else if( column == COLUMN_CATEGORY ) {
                if( current_tab[line].category == Categories::HOSTILE_SPOTTED ) {
                    current_tab[line].category = Categories::SOUND;
                } else if( current_tab[line].category == Categories::SOUND ) {
                    current_tab[line].category = Categories::HOSTILE_SPOTTED;
                }
            } else if( column == COLUMN_ATTITUDE ) {
                Creature::Attitude &attitude = current_tab[line].attitude;
                switch( attitude ) {
                    case Creature::Attitude::HOSTILE:
                        attitude = Creature::Attitude::NEUTRAL;
                        break;
                    case Creature::Attitude::NEUTRAL:
                        attitude = Creature::Attitude::FRIENDLY;
                        break;
                    case Creature::Attitude::FRIENDLY:
                        attitude = Creature::Attitude::ANY;
                        break;
                    case Creature::Attitude::ANY:
                        attitude = Creature::Attitude::HOSTILE;
                }
            } else if( column == COLUMN_PROXIMITY && ( current_tab[line].category == Categories::SOUND ||
                       !current_tab[line].whitelist ) ) {
                const std::string text = string_input_popup()
                                         .title( _( "Proximity Distance (0=max view distance)" ) )
                                         .width( 4 )
                                         .text( std::to_string( current_tab[line].proximity ) )
                                         .description( _( "Option: " ) + std::to_string( get_option<int>( "SAFEMODEPROXIMITY" ) ) +
                                                       " " + get_options().get_option( "SAFEMODEPROXIMITY" ).getDefaultText() )
                                         .max_length( 3 )
                                         .only_digits( true )
                                         .query_string();
                if( text.empty() ) {
                    current_tab[line].proximity = get_option<int>( "SAFEMODEPROXIMITY" );
                } else {
                    //Let the options class handle the validity of the new value
                    options_manager::cOpt temp_option = get_options().get_option( "SAFEMODEPROXIMITY" );
                    temp_option.setValue( text );
                    current_tab[line].proximity = temp_option.value_as<int>();
                }
            } else if( column == COLUMN_MOVEMENT_MODE ) {
                safemode::MovementModes &mode = current_tab[line].movement_mode;
                switch( mode ) {
                    case MovementModes::WALKING:
                        mode = MovementModes::DRIVING;
                        break;
                    default:
                    case MovementModes::DRIVING:
                        mode = MovementModes::BOTH;
                        break;
                    case MovementModes::BOTH:
                        mode = MovementModes::WALKING;
                        break;
                }
            }
        } else if( action == "ENABLE_RULE" && !current_tab.empty() ) {
            changes_made = true;
            current_tab[line].active = true;
        } else if( action == "DISABLE_RULE" && !current_tab.empty() ) {
            changes_made = true;
            current_tab[line].active = false;
        } else if( action == "LEFT" || action == "RIGHT" ) {
            column = inc_clamp_wrap( column, action == "RIGHT", num_columns );
        } else if( action == "MOVE_RULE_UP" && !current_tab.empty() ) {
            changes_made = true;
            if( line < static_cast<int>( current_tab.size() ) - 1 ) {
                std::swap( current_tab[line], current_tab[line + 1] );
                line++;
                column = 0;
            }
        } else if( action == "MOVE_RULE_DOWN" && !current_tab.empty() ) {
            changes_made = true;
            if( line > 0 ) {
                std::swap( current_tab[line],  current_tab[line - 1] );
                line--;
                column = 0;
            }
        } else if( action == "TEST_RULE" && !current_tab.empty() ) {
            test_pattern( tab, line );
        } else if( action == "SWITCH_SAFEMODE_OPTION" ) {
            get_options().get_option( "SAFEMODE" ).setNext();
            get_options().save();
        }
    }

    if( !changes_made ) {
        return;
    }

    if( query_yn( _( "Save changes?" ) ) ) {
        if( is_safemode_in ) {
            save_global();
            if( !player_character.name.empty() ) {
                save_character();
            }
        } else {
            create_rules();
        }
    } else {
        global_rules = global_rules_old;
        character_rules = character_rules_old;
    }
}

void safemode::test_pattern( const int tab_in, const int row_in )
{
    std::vector<std::string> creature_list;

    auto &temp_rules = ( tab_in == GLOBAL_TAB ) ? global_rules : character_rules;

    if( temp_rules[row_in].rule.empty() ) {
        return;
    }

    Character &player_character = get_player_character();
    if( player_character.name.empty() ) {
        popup( _( "No monsters loaded.  Please start a game first." ) );
        return;
    }

    //Loop through all monster mtypes
    for( const mtype &mtype : MonsterGenerator::generator().get_all_mtypes() ) {
        std::string creature_name = mtype.nname();
        if( wildcard_match( creature_name, temp_rules[row_in].rule ) ) {
            creature_list.push_back( creature_name );
        }
    }

    int start_pos = 0;
    int content_height = 0;
    int content_width = 0;

    catacurses::window w_test_rule_border;
    catacurses::window w_test_rule_content;

    ui_adaptor ui;
    const auto init_windows = [&]( ui_adaptor & ui ) {
        const point offset( 15 + ( TERMX > FULL_SCREEN_WIDTH ? ( TERMX - FULL_SCREEN_WIDTH ) / 2 : 0 ),
                            5 + ( TERMY > FULL_SCREEN_HEIGHT ? ( TERMY - FULL_SCREEN_HEIGHT ) / 2 :
                                  0 ) );

        content_height = FULL_SCREEN_HEIGHT - 8;
        content_width = FULL_SCREEN_WIDTH - 30;

        w_test_rule_border = catacurses::newwin( content_height + 2, content_width,
                             offset );
        w_test_rule_content = catacurses::newwin( content_height, content_width - 2,
                              offset + point::south_east );

        ui.position_from_window( w_test_rule_border );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    int nmatch = creature_list.size();
    const std::string buf = string_format( n_gettext( "%1$d monster matches: %2$s",
                                           "%1$d monsters match: %2$s",
                                           nmatch ), nmatch, temp_rules[row_in].rule.c_str() );

    int line = 0;

    input_context ctxt( "SAFEMODE_TEST" );
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );

    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_border( w_test_rule_border, BORDER_COLOR, buf, hilite( c_white ) );
        center_print( w_test_rule_border, content_height + 1, red_background( c_white ),
                      _( "Lists monsters regardless of their attitude." ) );

        wnoutrefresh( w_test_rule_border );

        // Clear the lines
        mvwrectf( w_test_rule_content, point::zero, c_black, ' ', 79, content_height );

        calcStartPos( start_pos, line, content_height, creature_list.size() );

        // display safe mode
        for( int i = start_pos; i < static_cast<int>( creature_list.size() ); i++ ) {
            if( i >= start_pos &&
                i < start_pos + std::min( content_height, static_cast<int>( creature_list.size() ) ) ) {
                nc_color line_color = c_white;

                mvwprintz( w_test_rule_content, point( 0, i - start_pos ), line_color, "%d", i + 1 );
                mvwprintz( w_test_rule_content, point( 4, i - start_pos ), line_color, "" );

                wprintz( w_test_rule_content, c_yellow, ( line == i ) ? ">> " : "   " );

                wprintz( w_test_rule_content, ( line == i ) ? hilite( line_color ) : line_color,
                         creature_list[i] );
            }
        }

        wnoutrefresh( w_test_rule_content );
    } );

    while( true ) {
        ui_manager::redraw();

        const int recmax = static_cast<int>( creature_list.size() );
        const int scroll_rate = recmax > 20 ? 10 : 3;
        const std::string action = ctxt.handle_input();
        if( navigate_ui_list( action, line, scroll_rate, recmax, true ) ) {
        } else if( action == "QUIT" ) {
            break;
        }
    }
}

void safemode::add_rule( const std::string &rule_in, const Creature::Attitude attitude_in,
                         const int proximity_in,
                         const rule_state state_in )
{
    character_rules.emplace_back( rule_in, true, ( state_in == rule_state::WHITELISTED ),
                                  attitude_in, proximity_in, Categories::HOSTILE_SPOTTED, MovementModes::BOTH );
    create_rules();

    if( !get_option<bool>( "SAFEMODE" ) &&
        query_yn( _( "Safe mode is not enabled in the options.  Enable it now?" ) ) ) {
        get_options().get_option( "SAFEMODE" ).setNext();
        get_options().save();
    }
}

bool safemode::has_rule( std::string_view rule_in, const Creature::Attitude attitude_in )
{
    for( safemode::rules_class &elem : character_rules ) {
        if( rule_in.length() == elem.rule.length()
            && ci_find_substr( rule_in, elem.rule ) != -1
            && elem.attitude == attitude_in ) {
            return true;
        }
    }
    return false;
}

void safemode::remove_rule( std::string_view rule_in, const Creature::Attitude attitude_in )
{
    for( auto it = character_rules.begin();
         it != character_rules.end(); ++it ) {
        if( rule_in.length() == it->rule.length()
            && ci_find_substr( rule_in, it->rule ) != -1
            && it->attitude == attitude_in ) {
            character_rules.erase( it );
            create_rules();
            break;
        }
    }
}

bool safemode::empty() const
{
    return global_rules.empty() && character_rules.empty();
}

void safemode::create_rules()
{
    safemode_rules_hostile.clear();
    for( auto &rules_sound : safemode_rules_sound ) {
        rules_sound.clear();
    }
    //process include/exclude in order of rules, global first, then character specific
    add_rules( global_rules );
    add_rules( character_rules );
}

void safemode::add_rules( const std::vector<rules_class> &rules_in )
{
    //if a specific monster is being added, all the rules need to be checked now
    //may have some performance issues since exclusion needs to check all monsters also
    for( const rules_class &rule : rules_in ) {
        switch( rule.category ) {
            case Categories::HOSTILE_SPOTTED:
                if( !rule.whitelist ) {
                    //Check include patterns against all monster mtypes
                    for( const mtype &mtype : MonsterGenerator::generator().get_all_mtypes() ) {
                        set_rule( rule, mtype.nname(), rule_state::BLACKLISTED );
                    }
                } else {
                    //exclude monsters from the existing mapping
                    for( const auto &safemode_rule : safemode_rules_hostile ) {
                        set_rule( rule, safemode_rule.first, rule_state::WHITELISTED );
                    }
                }
                break;
            case Categories::SOUND:
                set_rule( rule, rule.rule, rule.whitelist ? rule_state::WHITELISTED : rule_state::BLACKLISTED );
                break;
            default:
                break;
        }
    }
}

void safemode::set_rule( const rules_class &rule_in, const std::string &name_in, rule_state rs_in )
{
    static std::vector<Creature::Attitude> attitude_any = { {Creature::Attitude::HOSTILE, Creature::Attitude::NEUTRAL, Creature::Attitude::FRIENDLY} };
    std::vector<MovementModes> movement_modes;
    if( rule_in.movement_mode == MovementModes::BOTH ) {
        movement_modes = { MovementModes::WALKING, MovementModes::DRIVING };
    } else {
        movement_modes.push_back( rule_in.movement_mode );
    }
    switch( rule_in.category ) {
        case Categories::HOSTILE_SPOTTED:
            if( !rule_in.rule.empty() && rule_in.active && wildcard_match( name_in, rule_in.rule ) ) {
                for( MovementModes mode : movement_modes ) {
                    if( rule_in.attitude == Creature::Attitude::ANY ) {
                        for( Creature::Attitude &att : attitude_any ) {
                            safemode_rules_hostile[name_in][static_cast<int>( mode )][static_cast<int>
                                    ( att )] = rule_state_class( rs_in,
                                                                 rule_in.proximity, Categories::HOSTILE_SPOTTED );
                        }
                    } else {
                        safemode_rules_hostile[name_in][static_cast<int>( mode )][static_cast<int>
                                ( rule_in.attitude )] = rule_state_class( rs_in,
                                                        rule_in.proximity, Categories::HOSTILE_SPOTTED );
                    }
                }
            }
            break;
        case Categories::SOUND:
            for( MovementModes mode : movement_modes ) {
                safemode_rules_sound[static_cast<int>( mode )].push_back( rule_in );
            }
            break;
        default:
            break;
    }
}

rule_state safemode::check_monster( const std::string &creature_name_in,
                                    const Creature::Attitude attitude_in,
                                    const int proximity_in,
                                    const bool driving ) const
{
    const auto iter = safemode_rules_hostile.find( creature_name_in );
    const int movement_mode = static_cast<int>( driving ? MovementModes::DRIVING :
                              MovementModes::WALKING );
    if( iter != safemode_rules_hostile.end() ) {
        const auto &tmp = ( iter->second )[movement_mode][static_cast<int>( attitude_in )];
        if( tmp.state == rule_state::BLACKLISTED ) {
            if( tmp.proximity == 0 || proximity_in <= tmp.proximity ) {
                return rule_state::BLACKLISTED;
            }

        } else if( tmp.state == rule_state::WHITELISTED ) {
            return rule_state::WHITELISTED;
        }
    }

    return rule_state::NONE;
}

bool safemode::is_sound_safe( const std::string &sound_name_in,
                              const int proximity_in,
                              const bool driving ) const
{
    bool sound_safe = false;
    const int movement_mode = static_cast<int>( driving ? MovementModes::DRIVING :
                              MovementModes::WALKING );
    for( const rules_class &rule : safemode_rules_sound[movement_mode] ) {
        if( wildcard_match( sound_name_in, rule.rule ) &&
            proximity_in >= rule.proximity ) {
            if( rule.whitelist ) {
                sound_safe = true;
            } else {
                return false;
            }
        }
    }
    return sound_safe;
}

void safemode::clear_character_rules()
{
    character_rules.clear();
}

bool safemode::save_character()
{
    return save( true );
}

bool safemode::save_global()
{
    return save( false );
}

bool safemode::save( const bool is_character_in )
{
    is_character = is_character_in;
    cata_path file = PATH_INFO::safemode();

    if( is_character ) {
        file = PATH_INFO::player_base_save_path() + ".sfm.json";
        if( !file_exist( PATH_INFO::player_base_save_path() + ".sav" ) ||
            !file_exist( PATH_INFO::player_base_save_path() + ".sav" + zzip_suffix ) ) {
            return true; //Character not saved yet.
        }
    }

    return write_to_file( file, [&]( std::ostream & fout ) {
        JsonOut jout( fout, true );
        serialize( jout );

        if( !is_character ) {
            create_rules();
        }
    }, _( "safe mode configuration" ) );
}

void safemode::load_character()
{
    load( true );
}

void safemode::load_global()
{
    load( false );
}

void safemode::load( const bool is_character_in )
{
    is_character = is_character_in;

    std::ifstream fin;
    cata_path file = PATH_INFO::safemode();
    if( is_character ) {
        file = PATH_INFO::player_base_save_path() + ".sfm.json";
    }

    std::filesystem::path file_path = file.get_unrelative_path();
    fin.open( file_path, std::ifstream::in | std::ifstream::binary );

    if( fin.good() ) {
        try {
            JsonValue jsin = json_loader::from_path( file );
            deserialize( jsin.get_array() );
        } catch( const JsonError &e ) {
            debugmsg( "Error while loading safemode settings: %s", e.what() );
        }
    }

    fin.close();
    create_rules();
}

void safemode::serialize( JsonOut &json ) const
{
    json.start_array();

    const std::vector<rules_class> &temp_rules = is_character ? character_rules : global_rules;
    for( const rules_class &elem : temp_rules ) {
        json.start_object();

        json.member( "rule", elem.rule );
        json.member( "active", elem.active );
        json.member( "whitelist", elem.whitelist );
        json.member( "attitude", elem.attitude );
        json.member( "proximity", elem.proximity );
        json.member( "category", elem.category );
        json.member( "movement_mode", elem.movement_mode );

        json.end_object();
    }

    json.end_array();
}

void safemode::deserialize( const JsonArray &ja )
{
    auto &temp_rules = ( is_character ) ? character_rules : global_rules;
    temp_rules.clear();

    for( JsonObject jo : ja ) {
        const std::string rule = jo.get_string( "rule" );
        const bool active = jo.get_bool( "active" );
        const bool whitelist = jo.get_bool( "whitelist" );
        const Creature::Attitude attitude = static_cast<Creature::Attitude>( jo.get_int( "attitude" ) );
        const int proximity = jo.get_int( "proximity" );
        const Categories cat = jo.has_member( "category" ) ? static_cast<Categories>
                               ( jo.get_int( "category" ) ) : Categories::HOSTILE_SPOTTED;
        const MovementModes movement_mode = jo.has_member( "movement_mode" ) ? static_cast<MovementModes>
                                            ( jo.get_int( "movement_mode" ) ) : MovementModes::BOTH;

        temp_rules.emplace_back( rule, active, whitelist, attitude, proximity, cat, movement_mode );
    }
}
