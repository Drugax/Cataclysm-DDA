#include "help.h"
#include "traducao_doug.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <iterator>
#include <numeric>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "action.h"
#include "cata_path.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "color.h"
#include "cursesdef.h"
#include "debug.h"
#include "flexbuffer_json.h"
#include "input_context.h"
#include "input_enums.h"
#include "output.h"
#include "path_info.h"
#include "point.h"
#include "string_formatter.h"
#include "text_snippets.h"
#include "translations.h"
#include "ui_manager.h"
#if defined(TILES)
#include <imgui/imgui.h>
#include "cata_imgui.h"
#include "input.h"
#include "ui_dialogos.h"
#include "ui_estilo.h"
#endif

help &get_help()
{
    static help single_instance;
    return single_instance;
}

void help::load( const JsonObject &jo, const std::string &src )
{
    get_help().load_object( jo, src );
}

void help::reset()
{
    get_help().reset_instance();
}

void help::reset_instance()
{
    current_order_start = 0;
    current_src = "";
    help_texts.clear();
}

void help::load_object( const JsonObject &jo, const std::string &src )
{
    if( src == "dda" ) {
        jo.throw_error( string_format( "Vanilla help must be located in %s",
                                       PATH_INFO::jsondir().generic_u8string() ) );
    }
    if( src != current_src ) {
        current_order_start = help_texts.empty() ? 0 : help_texts.crbegin()->first + 1;
        current_src = src;
    }
    std::vector<translation> messages;
    jo.read( "messages", messages );

    translation name;
    jo.read( "name", name );
    const int modified_order = jo.get_int( "order" ) + current_order_start;
    if( !help_texts.try_emplace( modified_order, std::make_pair( name, messages ) ).second ) {
        jo.throw_error_at( "order", "\"order\" must be unique (per src)" );
    }
}

std::string help::get_dir_grid()
{
    static const std::array<action_id, 9> movearray = {{
            ACTION_MOVE_FORTH_LEFT, ACTION_MOVE_FORTH, ACTION_MOVE_FORTH_RIGHT,
            ACTION_MOVE_LEFT,  ACTION_PAUSE,  ACTION_MOVE_RIGHT,
            ACTION_MOVE_BACK_LEFT, ACTION_MOVE_BACK, ACTION_MOVE_BACK_RIGHT
        }
    };

    std::string movement = "<LEFTUP_0>  <UP_0>  <RIGHTUP_0>   <LEFTUP_1>  <UP_1>  <RIGHTUP_1>\n"
                           " \\ | /     \\ | /\n"
                           "  \\|/       \\|/\n"
                           "<LEFT_0>--<pause_0>--<RIGHT_0>   <LEFT_1>--<pause_1>--<RIGHT_1>\n"
                           "  /|\\       /|\\\n"
                           " / | \\     / | \\\n"
                           "<LEFTDOWN_0>  <DOWN_0>  <RIGHTDOWN_0>   <LEFTDOWN_1>  <DOWN_1>  <RIGHTDOWN_1>";

    for( action_id dir : movearray ) {
        std::vector<input_event> keys = keys_bound_to( dir, /*maximum_modifier_count=*/0 );
        for( size_t i = 0; i < 2; i++ ) {
            movement = string_replace( movement, "<" + action_ident( dir ) + string_format( "_%d>", i ),
                                       i < keys.size()
                                       ? string_format( "<color_light_blue>%s</color>",
                                               keys[i].short_description() )
                                       : "<color_red>?</color>" );
        }
    }

    return movement;
}

std::map<int, inclusive_rectangle<point>> help::draw_menu( const catacurses::window &win,
                                       int selected, std::map<int, input_event> &hotkeys ) const
{
    std::map<int, inclusive_rectangle<point>> opt_map;

    werase( win );
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    int y = fold_and_print( win, point( 1, 0 ), getmaxx( win ) - 2, c_white,
                            _( "Please press one of the following for help on that topic:\n"
                               "Press ESC to return to the game." ) ) + 1;

    size_t half_size = help_texts.size() / 2 + 1;
    int second_column = divide_round_up( getmaxx( win ), 2 );
    size_t i = 0;
    for( const auto &text : help_texts ) {
        std::string cat_name;
        auto hotkey_it = hotkeys.find( text.first );
        if( hotkey_it != hotkeys.end() ) {
            cat_name = colorize( hotkey_it->second.short_description(),
                                 selected == text.first ? hilite( c_light_blue ) : c_light_blue );
            cat_name += ": ";
        }
        cat_name += text.second.first.translated();
        const int cat_width = utf8_width( remove_color_tags( cat_name ) );
        if( i < half_size ) {
            second_column = std::max( second_column, cat_width + 4 );
        }

        const point sc_start( i < half_size ? 1 : second_column, y + i % half_size );
        fold_and_print( win, sc_start, getmaxx( win ) - 2,
                        selected == text.first ? hilite( c_white ) : c_white, cat_name );
        ++i;

        opt_map.emplace( text.first,
                         inclusive_rectangle<point>( sc_start, sc_start + point( cat_width - 1, 0 ) ) );
    }

    wnoutrefresh( win );

    return opt_map;
}

std::string help::get_note_colors()
{
    std::string text = _( "Note colors: " );
    for( const auto &color_pair : get_note_color_names() ) {
        // The color index is not translatable, but the name is.
        //~ %1$s: note color abbreviation, %2$s: note color name
        text += string_format( pgettext( "note color", "%1$s:%2$s, " ),
                               colorize( color_pair.first, color_pair.second.color ),
                               color_pair.second.name );
    }

    return text;
}

void help::display_help() const
{
    // Texto de um tópico (com as cores e as teclas do jogador já trocadas).
    const auto textos_do_topico = [&]( const std::vector<translation> &linhas ) {
        std::vector<std::string> saida;
        for( const translation &line : linhas ) {
            std::string line_proc = line.translated();
            if( line_proc == "<DRAW_NOTE_COLORS>" ) {
                line_proc = get_note_colors();
            } else if( line_proc == "<HELP_DRAW_DIRECTIONS>" ) {
                line_proc = get_dir_grid();
            }
            size_t pos = line_proc.find( "<press_", 0, 7 );
            while( pos != std::string::npos ) {
                size_t pos2 = line_proc.find( ">", pos, 1 );
                std::string action = line_proc.substr( pos + 7, pos2 - pos - 7 );
                std::string replace = "<color_light_blue>" +
                                      press_x( look_up_action( action ), "", "" ) + "</color>";
                line_proc = string_replace( line_proc, "<press_" + std::move( action ) + ">", replace );
                pos = line_proc.find( "<press_", pos2, 7 );
            }
            saida.push_back( line_proc );
        }
        return saida;
    };
#if defined(TILES)
    if( ui_dialogos::ativo() ) {
        // Nova interface: tópicos à esquerda, texto à direita, busca em tudo.
        struct topico {
            std::string nome;
            std::vector<std::string> paragrafos;
            std::string busca;   // texto sem cores, para a busca
        };
        std::vector<topico> topicos;
        for( const auto &t : help_texts ) {
            topico novo;
            novo.nome = remove_color_tags( t.second.first.translated() );
            novo.paragrafos = textos_do_topico( t.second.second );
            novo.busca = novo.nome;
            for( const std::string &par : novo.paragrafos ) {
                novo.busca += "\n" + remove_color_tags( par );
            }
            topicos.push_back( std::move( novo ) );
        }
        if( topicos.empty() ) {
            return;
        }
        const ui_estilo::tema &tema = ui_estilo::azul;
        ui_dialogos::janela_livre j( "##ajuda", tema, 1180.0f, 0.9f );
        size_t sel = 0;
        bool rolar_lista = true;
        bool topo_texto = true;
        float rolar_texto = 0.0f;
        bool fechar = false;
        std::vector<size_t> visiveis;
        j.corpo = [&]() {
            ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
            ImGui::SetWindowFontScale( 1.3f );
            ImGui::TextUnformatted( _d( "Ajuda" ) );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ui_estilo::suave( _d( "   o manual do jogo, por assunto" ) );
            j.desenhar_filtro();
            const std::string filtro = j.get_filter();
            visiveis.clear();
            for( size_t i = 0; i < topicos.size(); ++i ) {
                if( filtro.empty() || lcmatch( topicos[i].busca, filtro ) ) {
                    visiveis.push_back( i );
                }
            }
            if( !visiveis.empty() && std::find( visiveis.begin(), visiveis.end(), sel ) == visiveis.end() ) {
                sel = visiveis.front();
                topo_texto = true;
            }
            const float alt = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() - 6.0f;
            // Lista de tópicos.
            ImGui::BeginChild( "##topicos", ImVec2( 300.0f, alt ), true );
            for( const size_t i : visiveis ) {
                ImGui::PushID( static_cast<int>( i ) );
                if( ImGui::Selectable( topicos[i].nome.c_str(), i == sel, 0,
                                       ImVec2( 0.0f, ImGui::GetTextLineHeight() + 8.0f ) ) ) {
                    if( sel != i ) {
                        topo_texto = true;
                    }
                    sel = i;
                }
                if( rolar_lista && i == sel ) {
                    ImGui::SetScrollHereY( 0.5f );
                }
                ImGui::PopID();
            }
            if( visiveis.empty() ) {
                ui_estilo::suave( _d( "Nada encontrado." ) );
            }
            rolar_lista = false;
            ImGui::EndChild();
            ImGui::SameLine();
            // Texto do tópico.
            ImGui::BeginChild( "##texto", ImVec2( 0.0f, alt ), true );
            if( topo_texto ) {
                ImGui::SetScrollY( 0.0f );
                topo_texto = false;
            }
            if( rolar_texto != 0.0f ) {
                ImGui::SetScrollY( std::max( 0.0f, ImGui::GetScrollY() + rolar_texto ) );
                rolar_texto = 0.0f;
            }
            if( !visiveis.empty() && sel < topicos.size() ) {
                ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
                ImGui::SetWindowFontScale( 1.15f );
                ImGui::TextUnformatted( topicos[sel].nome.c_str() );
                ImGui::SetWindowFontScale( 1.0f );
                ImGui::PopStyleColor();
                ImGui::Spacing();
                const float larg = ImGui::GetContentRegionAvail().x - 8.0f;
                for( const std::string &par : topicos[sel].paragrafos ) {
                    size_t ini = 0;
                    while( ini <= par.size() ) {
                        size_t fim = par.find( '\n', ini );
                        if( fim == std::string::npos ) {
                            fim = par.size();
                        }
                        const std::string linha = par.substr( ini, fim - ini );
                        if( linha.empty() ) {
                            ImGui::Dummy( ImVec2( 1.0f, ImGui::GetTextLineHeight() * 0.5f ) );
                        } else {
                            cataimgui::draw_colored_text( linha, c_light_gray, larg );
                        }
                        ini = fim + 1;
                    }
                    ImGui::Dummy( ImVec2( 1.0f, ImGui::GetTextLineHeight() * 0.6f ) );
                }
            }
            ImGui::EndChild();
            ui_estilo::suave( _d( "8/2: assunto · 9/3 ou PgUp/PgDn: rolar o texto · / : buscar em tudo · Esc: fechar" ) );
        };
        while( !fechar ) {
            const int ch = j.proxima_tecla();
            j.pegar_acao();
            if( ch == KEY_ESCAPE ) {
                fechar = true;
                continue;
            }
            if( ch == 0 || visiveis.empty() ) {
                continue;
            }
            const int np = ui_dialogos::tecla_numpad( ch );
            auto pos = std::find( visiveis.begin(), visiveis.end(), sel );
            const size_t k = pos == visiveis.end() ? 0 : static_cast<size_t>( pos - visiveis.begin() );
            if( ch == KEY_UP || np == '8' ) {
                sel = visiveis[k == 0 ? visiveis.size() - 1 : k - 1];
                rolar_lista = topo_texto = true;
            } else if( ch == KEY_DOWN || np == '2' ) {
                sel = visiveis[( k + 1 ) % visiveis.size()];
                rolar_lista = topo_texto = true;
            } else if( ch == KEY_PPAGE || np == '9' ) {
                rolar_texto = -400.0f;
            } else if( ch == KEY_NPAGE || np == '3' ) {
                rolar_texto = 400.0f;
            }
        }
        return;
    }
#endif
    catacurses::window w_help_border;
    catacurses::window w_help;

    ui_adaptor ui;
    const auto init_windows = [&]( ui_adaptor & ui ) {
        w_help_border = catacurses::newwin( FULL_SCREEN_HEIGHT, FULL_SCREEN_WIDTH,
                                            point( TERMX > FULL_SCREEN_WIDTH ? ( TERMX - FULL_SCREEN_WIDTH ) / 2 : 0,
                                                    TERMY > FULL_SCREEN_HEIGHT ? ( TERMY - FULL_SCREEN_HEIGHT ) / 2 : 0 ) );
        w_help = catacurses::newwin( FULL_SCREEN_HEIGHT - 2, FULL_SCREEN_WIDTH - 2,
                                     point( 1 + static_cast<int>( TERMX > FULL_SCREEN_WIDTH ? ( TERMX - FULL_SCREEN_WIDTH ) / 2 : 0 ),
                                            1 + static_cast<int>( TERMY > FULL_SCREEN_HEIGHT ? ( TERMY - FULL_SCREEN_HEIGHT ) / 2 : 0 ) ) );
        ui.position_from_window( w_help_border );
    };
    init_windows( ui );
    ui.on_screen_resize( init_windows );

    input_context ctxt( "DISPLAY_HELP", keyboard_mode::keychar );
    ctxt.register_cardinal();
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "CONFIRM" );
    // for mouse selection
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );
    // for the menu shortcuts
    ctxt.register_action( "ANY_INPUT" );

    std::string action;
    std::map<int, inclusive_rectangle<point>> opt_map;
    int sel = -1;

    const hotkey_queue &hkq = hotkey_queue::alphabets();
    input_event next_hotkey = ctxt.first_unassigned_hotkey( hkq );
    std::map<int, input_event> hotkeys;
    for( const auto &text : help_texts ) {
        hotkeys.emplace( text.first, next_hotkey );
        next_hotkey = ctxt.next_unassigned_hotkey( hkq, next_hotkey );
    }

    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_border( w_help_border, BORDER_COLOR, _( "Help" ) );
        wnoutrefresh( w_help_border );
        opt_map = draw_menu( w_help, sel, hotkeys );
    } );

    do {
        ui_manager::redraw();

        sel = -1;
        action = ctxt.handle_input();
        input_event input = ctxt.get_raw_input();

        // Mouse selection
        if( action == "MOUSE_MOVE" || action == "SELECT" ) {
            std::optional<point> coord = ctxt.get_coordinates_text( w_help );
            if( !!coord ) {
                int cnt = run_for_point_in<int, point>( opt_map, *coord,
                [&sel]( const std::pair<int, inclusive_rectangle<point>> &p ) {
                    sel = p.first;
                } );
                if( cnt > 0 && action == "SELECT" ) {
                    auto iter = hotkeys.find( sel );
                    if( iter != hotkeys.end() ) {
                        input = iter->second;
                        action = "CONFIRM";
                    }
                }
            }
        }

        for( const auto &hotkey_entry : hotkeys ) {
            auto help_text_it = help_texts.find( hotkey_entry.first );
            if( help_text_it == help_texts.end() ) {
                continue;
            }
            if( input == hotkey_entry.second ) {
                std::vector<std::string> i18n_help_texts = textos_do_topico( help_text_it->second.second );

                if( !i18n_help_texts.empty() ) {
                    ui.on_screen_resize( nullptr );

                    const auto get_w_help_border = [&]() {
                        init_windows( ui );
                        return w_help_border;
                    };

                    scrollable_text( get_w_help_border, _( "Help" ),
                                     std::accumulate( i18n_help_texts.begin() + 1, i18n_help_texts.end(),
                                                      i18n_help_texts.front(),
                    []( std::string lhs, const std::string & rhs ) {
                        return std::move( lhs ) + "\n\n" + rhs;
                    } ) );

                    ui.on_screen_resize( init_windows );
                }
                action = "CONFIRM";
                break;

            }
        }
    } while( action != "QUIT" );
}

std::string get_hint()
{
    return SNIPPET.random_from_category( "hint" ).value_or( translation() ).translated();
}
