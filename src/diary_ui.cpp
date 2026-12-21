#include "game.h" // IWYU pragma: associated
#include "traducao_doug.h"

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "catacharset.h"
#include "color.h"
#include "cursesdef.h"
#include "diary.h"
#include "input_context.h"
#include "output.h"
#include "point.h"
#include "scores_ui.h"
#include "string_editor_window.h"
#include "string_formatter.h"
#include "translations.h"
#include "uilist.h"
#include "ui_manager.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "input.h"
#include "ui_dialogos.h"
#include "ui_estilo.h"
#include <functional>
#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

namespace
{
/**print list scrollable, printed std::vector<std::string> as list with scrollbar*/
void print_list_scrollable( catacurses::window *win, const std::vector<std::string> &list,
                            int *selection, int entries_per_page, int xoffset, int width,
                            bool active, bool border, const report_color_error color_error )
{
    if( *selection < 0 && !list.empty() ) {
        *selection = static_cast<int>( list.size() ) - 1;
    } else if( *selection >= static_cast<int>( list.size() ) ) {
        *selection = 0;
    }
    const int borderspace = border ? 1 : 0;
    entries_per_page = entries_per_page - borderspace * 2;

    const int top_of_page = entries_per_page * ( *selection / entries_per_page );

    const int bottom_of_page = std::min<int>( top_of_page + entries_per_page, list.size() );

    const int line_width = width - 1 - borderspace;

    for( int i = top_of_page; i < bottom_of_page; i++ ) {

        const nc_color col = c_white;
        const int y = i - top_of_page;
        const bool highlight = *selection == i && active;
        const nc_color line_color = highlight ? hilite( col ) : col;
        std::string line_str = list[i];
        if( highlight ) {
            line_str = left_justify( remove_color_tags( line_str ), line_width );
        }
        trim_and_print( *win, point( xoffset + 1, y + borderspace ), line_width,
                        line_color, line_str, color_error );
    }
    if( border ) {
        draw_border( *win );
    }
    if( active && entries_per_page < static_cast<int>( list.size() ) ) {
        draw_scrollbar( *win, *selection, entries_per_page, list.size(), point( xoffset,
                        0 + borderspace ) );
    }

}

void print_list_scrollable( catacurses::window *win, const std::vector<std::string> &list,
                            int *selection, bool active, bool border,
                            const report_color_error color_error )
{
    print_list_scrollable( win, list, selection, getmaxy( *win ), 0, getmaxx( *win ),
                           active, border,
                           color_error );
}

std::vector<std::string>
text_to_list_scrollable( catacurses::window &win, const std::string &text, const bool border )
{
    const int width = getmaxx( win );
    const int borderspace = border ? 1 : 0;
    // -1 on the left for scroll bar and another -1 on the right reserved for cursor
    return foldstring( text, width - 2 - borderspace * 2 );
}

void print_list_scrollable( catacurses::window *win, const std::string &text, int *selection,
                            bool active,
                            bool border, const report_color_error color_error )
{
    std::vector<std::string> list = text_to_list_scrollable( *win, text, border );
    print_list_scrollable( win, list, selection, active, border, color_error );
}

// Print multiple strings, stacked vertically downwards from the specified point
template<typename ...Ts>
void mvwprintwa( const catacurses::window &win, point p, Ts... args )
{
    for( auto string : {
             args...
         } ) {
        mvwprintw( win, p, string );
        p += point::south;
    }
}

void draw_diary_border( catacurses::window &win )
{
    const point max( getmaxx( win ) - 1, getmaxy( win ) - 1 );
    const point mid = max / 2;

    wattron( win, BORDER_COLOR );

    // left, right vertical lines
    for( int i = 0; i < 4; i++ ) {
        mvwvline( win, point( 0     + i, 4 ), '|', max.y - 4 - 4 + 1 );
        mvwvline( win, point( max.x - i, 4 ), '|', max.y - 4 - 4 + 1 );
    }
    // middle vertical line
    mvwvline( win,     point( mid.x,     4 ), '|', max.y - 4 - 4 + 1 );
    // top horizontal line
    mvwhline( win,     point( 4,         0 ), '_', max.x - 4 - 4 + 1 );
    // bottom horizontal lines
    mvwhline( win,     point( 4, max.y - 2 ), '_', max.x - 4 - 4 + 1 );
    mvwhline( win,     point( 4, max.y - 1 ), '=', max.x - 4 - 4 + 1 );
    mvwhline( win,     point( 4, max.y - 0 ), '-', max.x - 4 - 4 + 1 );

    //top left corner
    mvwprintwa( win, point::zero,
                "    ",
                ".-/|",
                "||||",
                "||||" );
    // bottom left corner
    mvwprintwa( win, point( 0, max.y - 3 ),
                "||||",
                "||||",
                "||/=",
                "`'--" );
    // top right corner
    mvwprintwa( win, point( max.x - 3, 0 ),
                "    ",
                "|\\-.",
                "||||",
                "||||" );
    // bottom right corner
    mvwprintwa( win, max + point( -3, -3 ),
                "||||",
                "||||",
                "=\\||",
                "--''" );
    // top middle
    mvwprintwa( win, point( mid.x - 1, 0 ),
                "   ",
                "\\ /",
                " | ",
                " | " );
    // bottom middle
    mvwprintwa( win, point( mid.x - 1, max.y - 3 ),
                " | ",
                " | ",
                "\\|/",
                "___" );

    wattroff( win, BORDER_COLOR );
}
} // namespace

static std::pair<point, point> diary_window_position()
{
    return {
        point( TERMX / 4, TERMY / 4 ),
        point( TERMX / 2, TERMY / 2 )
    };
}

// ---------------------------------------------------------------------------
// Nova interface: o diário em ImGui (páginas à esquerda, o que mudou no meio,
// o texto da página à direita, que dá para escrever ali mesmo).
// ---------------------------------------------------------------------------
static void mostrar_diario_novo( diary *d, int &pagina, std::string &texto_edicao, bool &editando,
                                 int &sel_mudanca, const std::function<void( const std::string & )> &acao,
                                 const ui_estilo::tema &tema, const std::vector<std::string> &paginas,
                                 const std::vector<std::string> &mudancas, const std::map<int, std::string> &descs,
                                 const std::string &cabecalho, const std::string &dono, const std::string &texto_pagina )
{
    ImGui::SetWindowFontScale( 1.4f );
    ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
    ImGui::TextUnformatted( string_format( _d( "Diário de %s" ), dono ).c_str() );
    ImGui::PopStyleColor();
    ImGui::SetWindowFontScale( 1.0f );
    ui_estilo::suave( _d( "Cada página guarda o que mudou desde a anterior (habilidades, abates, missões…) e o que você escreveu." ) );
    ImGui::Spacing();
    const float rodape = ImGui::GetFrameHeightWithSpacing() * 2.0f + 10.0f;
    const float alt = ImGui::GetContentRegionAvail().y - rodape;
    const float total = ImGui::GetContentRegionAvail().x;
    const float l_pag = std::clamp( total * 0.2f, 180.0f, 260.0f );
    const float l_mud = ( total - l_pag - 24.0f ) * 0.45f;
    ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 10.0f, 10.0f ) );
    // ---- Páginas ----
    if( ImGui::BeginChild( "paginas", ImVec2( l_pag, alt ), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
                           ImGuiWindowFlags_NoNavInputs ) ) {
        ui_estilo::suave( string_format( _d( "Páginas (%d)" ), static_cast<int>( paginas.size() ) ).c_str() );
        if( paginas.empty() ) {
            ui_estilo::suave( _d( "Nenhuma ainda. Use \"Nova página\"." ) );
        }
        for( int i = 0; i < static_cast<int>( paginas.size() ); ++i ) {
            ImGui::PushID( i );
            const bool eh = i == pagina;
            const bool h = ui_dialogos::cartao( "p", eh, tema, [&]() {
                ImGui::PushTextWrapPos( ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x );
                ImGui::TextWrapped( "%s", remove_color_tags( paginas[i] ).c_str() );
                ImGui::PopTextWrapPos();
            } );
            ImGui::PopID();
            if( h && ImGui::IsMouseClicked( ImGuiMouseButton_Left ) && !editando ) {
                acao( string_format( "PAGINA:%d", i ) );
            }
            if( eh && ImGui::IsWindowAppearing() ) {
                ImGui::SetScrollHereY( 1.0f );
            }
            ImGui::Dummy( ImVec2( 0.0f, 1.0f ) );
        }
    }
    ImGui::EndChild();
    ImGui::SameLine( 0.0f, 12.0f );
    // ---- O que mudou ----
    if( ImGui::BeginChild( "mudou", ImVec2( l_mud, alt ), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
        cataimgui::draw_colored_text( cabecalho, c_white, ui_dialogos::largura_dobra( ImGui::GetContentRegionAvail().x ) );
        ImGui::Spacing();
        ImGui::PushStyleColor( ImGuiCol_Text, tema.destaque_claro );
        ImGui::TextUnformatted( _d( "O que mudou desde a página anterior" ) );
        ImGui::PopStyleColor();
        if( mudancas.empty() ) {
            ui_estilo::suave( _d( "Nada." ) );
        }
        const float lw = ui_dialogos::largura_dobra( ImGui::GetContentRegionAvail().x );
        for( int i = 0; i < static_cast<int>( mudancas.size() ); ++i ) {
            const auto it = descs.find( i );
            const bool tem_desc = it != descs.end() && !it->second.empty();
            const ImVec2 a = ImGui::GetCursorScreenPos();
            ImGui::BeginGroup();
            if( mudancas[i].empty() ) {
                ImGui::Spacing();
            } else {
                cataimgui::draw_colored_text( mudancas[i], c_light_gray, lw );
            }
            ImGui::EndGroup();
            if( tem_desc && ImGui::IsItemHovered() ) {
                sel_mudanca = i;
            }
            if( tem_desc && i == sel_mudanca ) {
                ImGui::GetWindowDrawList()->AddRect( ImVec2( a.x - 4.0f, a.y - 1.0f ),
                                                     ImVec2( a.x + ImGui::GetContentRegionAvail().x + 4.0f, ImGui::GetItemRectMax().y + 1.0f ),
                                                     ImGui::GetColorU32( tema.destaque_claro ), 4.0f );
            }
        }
        const auto it = descs.find( sel_mudanca );
        if( it != descs.end() && !it->second.empty() ) {
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            cataimgui::draw_colored_text( it->second, c_white, lw );
        }
    }
    ImGui::EndChild();
    ImGui::SameLine( 0.0f, 12.0f );
    // ---- Texto da página ----
    if( ImGui::BeginChild( "texto", ImVec2( 0.0f, alt ), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
        ImGui::PushStyleColor( ImGuiCol_Text, tema.destaque_claro );
        ImGui::TextUnformatted( editando ? _d( "Escrevendo nesta página" ) : _d( "O que você escreveu" ) );
        ImGui::PopStyleColor();
        ImGui::Spacing();
        if( paginas.empty() ) {
            ui_estilo::suave( _d( "Crie uma página para escrever." ) );
        } else if( editando ) {
            ImGui::InputTextMultiline( "##texto", &texto_edicao, ImVec2( -FLT_MIN, ImGui::GetContentRegionAvail().y -
                                       ImGui::GetFrameHeightWithSpacing() - 4.0f ) );
            if( ImGui::IsWindowAppearing() || !ImGui::IsAnyItemActive() ) {
                ImGui::SetKeyboardFocusHere( -1 );
            }
            if( ui_estilo::botao_principal( _d( "Salvar" ), tema, ImVec2( 110.0f, 0.0f ) ) ) {
                acao( "SALVAR" );
            }
            ImGui::SameLine( 0.0f, 6.0f );
            if( ui_estilo::botao_secundario( _d( "Cancelar" ), ImVec2( 110.0f, 0.0f ) ) ) {
                acao( "CANCELAR" );
            }
        } else {
            if( texto_pagina.empty() ) {
                ui_estilo::suave( _d( "(página em branco)" ) );
            } else {
                const float lw = ui_dialogos::largura_dobra( ImGui::GetContentRegionAvail().x );
                for( const std::string &par : string_split( texto_pagina, '\n' ) ) {
                    if( par.empty() ) {
                        ImGui::Spacing();
                    } else {
                        cataimgui::draw_colored_text( par, c_light_gray, lw );
                    }
                }
            }
            ImGui::Spacing();
            if( ui_estilo::botao_secundario( _d( "Escrever nesta página" ), ImVec2( 0.0f, 0.0f ) ) ) {
                acao( "EDITAR" );
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::Spacing();
    ImGui::BeginDisabled( editando );
    if( ui_estilo::botao_principal( _d( "Nova página" ), tema, ImVec2( 0.0f, 0.0f ) ) ) {
        acao( "NOVA" );
    }
    ImGui::SameLine( 0.0f, 6.0f );
    ImGui::BeginDisabled( paginas.empty() );
    ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.55f, 0.16f, 0.14f, 1.0f ) );
    if( ui_estilo::botao_secundario( _d( "Apagar página" ), ImVec2( 0.0f, 0.0f ) ) ) {
        acao( "APAGAR" );
    }
    ImGui::PopStyleColor();
    ImGui::EndDisabled();
    ImGui::SameLine( 0.0f, 6.0f );
    if( ui_estilo::botao_secundario( "Exportar como .txt", ImVec2( 0.0f, 0.0f ) ) ) {
        acao( "EXPORTAR" );
    }
    ImGui::SameLine( 0.0f, 6.0f );
    if( ui_estilo::botao_secundario( _d( "Conquistas e pontuação" ), ImVec2( 0.0f, 0.0f ) ) ) {
        acao( "PONTOS" );
    }
    ImGui::EndDisabled();
    ImGui::SameLine( ImGui::GetWindowContentRegionMax().x - 120.0f );
    if( ui_estilo::botao_principal( _d( "Fechar" ), tema, ImVec2( 120.0f, 0.0f ) ) ) {
        acao( "FECHAR" );
    }
    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
    ImGui::TextUnformatted( editando ? _d( "Escrevendo: use os botões Salvar ou Cancelar (Esc também cancela)" ) :
                            _d( "8/2: página  ·  Enter ou 5: escrever  ·  N: nova  ·  Del: apagar  ·  Esc: fechar" ) );
    ImGui::PopStyleColor();
    ( void )d;
}

void diary::show_diary_ui( diary *c_diary )
{
    if( ui_dialogos::ativo() ) {
        const ui_estilo::tema &tema = ui_estilo::ambar;
        ui_dialogos::janela_livre j( "##diario", tema, 1300.0f, 0.92f );
        int pagina = c_diary->pages.empty() ? 0 : static_cast<int>( c_diary->pages.size() ) - 1;
        std::string texto_edicao;
        bool editando = false;
        int sel_mudanca = -1;
        std::vector<std::string> paginas;
        std::vector<std::string> mudancas;
        std::map<int, std::string> descs;
        std::string cabecalho;
        std::string texto_pagina;
        const auto atualizar = [&]() {
            if( c_diary->pages.empty() ) {
                pagina = 0;
            } else {
                pagina = std::clamp( pagina, 0, static_cast<int>( c_diary->pages.size() ) - 1 );
            }
            pagina = c_diary->set_opened_page( pagina );
            paginas = c_diary->get_pages_list();
            mudancas = c_diary->get_change_list();
            descs = c_diary->get_desc_map();
            cabecalho = c_diary->get_head_text();
            texto_pagina = c_diary->get_page_text();
            sel_mudanca = -1;
        };
        atualizar();
        const std::function<void( const std::string & )> pedir = [&]( const std::string & a ) {
            j.acao = a;
        };
        j.corpo = [&]() {
            mostrar_diario_novo( c_diary, pagina, texto_edicao, editando, sel_mudanca, pedir, tema, paginas, mudancas,
                                 descs, cabecalho, c_diary->owner, texto_pagina );
        };
        while( true ) {
            const int ch = j.proxima_tecla();
            std::string acao = j.pegar_acao();
            if( acao.empty() && ch != 0 ) {
                const int np = ui_dialogos::tecla_numpad( ch );
                const int total = static_cast<int>( paginas.size() );
                if( editando ) {
                    if( ch == KEY_ESCAPE ) {
                        acao = "CANCELAR";
                    }
                } else if( ch == KEY_ESCAPE ) {
                    acao = "FECHAR";
                } else if( total > 0 && ( ch == KEY_UP || np == '8' ) ) {
                    acao = string_format( "PAGINA:%d", ( pagina + total - 1 ) % total );
                } else if( total > 0 && ( ch == KEY_DOWN || np == '2' ) ) {
                    acao = string_format( "PAGINA:%d", ( pagina + 1 ) % total );
                } else if( ch == '\n' || ch == '\r' || ch == KEY_ENTER || np == '5' ) {
                    acao = "EDITAR";
                } else if( ch == 'n' || ch == 'N' ) {
                    acao = "NOVA";
                } else if( ch == KEY_DC || ch == 127 ) {
                    acao = "APAGAR";
                }
            }
            if( acao.empty() ) {
                continue;
            }
            if( acao == "FECHAR" ) {
                break;
            }
            if( acao.rfind( "PAGINA:", 0 ) == 0 ) {
                pagina = std::stoi( acao.substr( 7 ) );
                atualizar();
            } else if( acao == "EDITAR" && !c_diary->pages.empty() ) {
                texto_edicao = c_diary->get_page_ptr()->m_text;
                editando = true;
            } else if( acao == "SALVAR" && editando ) {
                c_diary->get_page_ptr()->m_text = texto_edicao;
                editando = false;
                atualizar();
            } else if( acao == "CANCELAR" ) {
                editando = false;
            } else if( acao == "NOVA" ) {
                c_diary->new_page();
                pagina = static_cast<int>( c_diary->pages.size() ) - 1;
                atualizar();
            } else if( acao == "APAGAR" && !c_diary->pages.empty() ) {
                const ui_dialogos::oculta_livre o( j );
                if( query_yn( _( "Really delete Page?" ) ) ) {
                    c_diary->delete_page();
                    pagina = std::max( 0, pagina - 1 );
                    atualizar();
                }
            } else if( acao == "EXPORTAR" ) {
                const ui_dialogos::oculta_livre o( j );
                if( query_yn( _( "Export Diary as .txt?" ) ) ) {
                    c_diary->export_to_txt();
                }
            } else if( acao == "PONTOS" ) {
                const ui_dialogos::oculta_livre o( j );
                show_scores_ui();
            }
        }
        return;
    }

    catacurses::window w_diary;
    catacurses::window w_pages;
    catacurses::window w_text;
    catacurses::window w_changes;
    catacurses::window w_border;
    catacurses::window w_desc;
    catacurses::window w_head;
    catacurses::window w_info;
    enum class window_mode : int {PAGE_WIN = 0, CHANGE_WIN, TEXT_WIN, NUM_WIN, FIRST_WIN = 0, LAST_WIN = NUM_WIN - 1};
    window_mode currwin = window_mode::PAGE_WIN;

    const int diary_last_page = c_diary->pages.empty() ? 0 : ( c_diary->pages.size() - 1 );
    std::map<window_mode, int> selected = { {window_mode::PAGE_WIN, diary_last_page}, {window_mode::CHANGE_WIN, 0}, {window_mode::TEXT_WIN, 0} };

    input_context ctxt( "DIARY" );
    ctxt.register_navigate_ui_list();
    ctxt.register_leftright();
    ctxt.register_action( "PREV_TAB" );
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "NEW_PAGE" );
    ctxt.register_action( "DELETE PAGE" );
    ctxt.register_action( "EXPORT_DIARY" );
    ctxt.register_action( "VIEW_SCORES" );
    ctxt.register_action( "HELP_KEYBINDINGS" );

    ui_adaptor ui_diary;
    ui_diary.on_screen_resize( [&]( ui_adaptor & ui ) {
        const std::pair<point, point> beg_and_max = diary_window_position();
        const point &beg = beg_and_max.first;
        const point &max = beg_and_max.second;
        const int midx = max.x / 2;

        w_changes = catacurses::newwin( max.y - 3, midx - 1, beg + point( 0, 3 ) );
        w_text = catacurses::newwin( max.y - 3, max.x - midx - 1, beg + point( 2 + midx, 3 ) );
        w_border = catacurses::newwin( max.y + 5, max.x + 9, beg + point( -4, -2 ) );
        w_head = catacurses::newwin( 1, max.x, beg + point::south );

        ui.position_from_window( w_border );
    } );
    ui_diary.mark_resize();
    ui_diary.on_redraw( [&]( const ui_adaptor & ) {
        werase( w_changes );
        werase( w_text );
        werase( w_border );
        werase( w_head );

        draw_diary_border( w_border );

        print_list_scrollable( &w_changes, c_diary->get_change_list(), &selected[window_mode::CHANGE_WIN],
                               currwin == window_mode::CHANGE_WIN, false, report_color_error::yes );
        print_list_scrollable( &w_text, c_diary->get_page_text(), &selected[window_mode::TEXT_WIN],
                               currwin == window_mode::TEXT_WIN, false, report_color_error::no );

        trim_and_print( w_head, point::south_east, getmaxx( w_head ) - 2, c_white,
                        c_diary->get_head_text() );

        wnoutrefresh( w_border );
        wnoutrefresh( w_head );
        wnoutrefresh( w_changes );
        wnoutrefresh( w_text );
    } );

    ui_adaptor ui_pages;
    ui_pages.on_screen_resize( [&]( ui_adaptor & ui ) {
        const std::pair<point, point> beg_and_max = diary_window_position();
        const point &beg = beg_and_max.first;
        const point &max = beg_and_max.second;

        w_pages = catacurses::newwin( max.y + 5, max.x * 3 / 10 + 1, point( beg.x - 5 - max.x * 3 / 10,
                                      beg.y - 2 ) );

        ui.position_from_window( w_pages );
    } );
    ui_pages.mark_resize();
    ui_pages.on_redraw( [&]( const ui_adaptor & ) {
        werase( w_pages );

        print_list_scrollable( &w_pages, c_diary->get_pages_list(), &selected[window_mode::PAGE_WIN],
                               currwin == window_mode::PAGE_WIN, true, report_color_error::yes );
        center_print( w_pages, 0, c_light_gray, string_format( _( "pages: %d" ),
                      c_diary->get_pages_list().size() ) );

        wnoutrefresh( w_pages );
    } );

    ui_adaptor ui_desc;
    ui_desc.on_screen_resize( [&]( ui_adaptor & ui ) {
        const std::pair<point, point> beg_and_max = diary_window_position();
        const point &beg = beg_and_max.first;
        const point &max = beg_and_max.second;

        w_desc = catacurses::newwin( 4, max.x * 3 / 10 + max.x + 10, point( beg.x - 5 - max.x * 3 / 10,
                                     beg.y - 6 ) );

        ui.position_from_window( w_desc );
    } );
    ui_desc.mark_resize();
    ui_desc.on_redraw( [&]( const ui_adaptor & ) {
        werase( w_desc );

        draw_border( w_desc );
        center_print( w_desc, 0, c_light_gray, string_format( _( "%s's Diary" ), c_diary->owner ) );
        std::string desc = string_format( _( "%s, %s, %s, %s" ),
                                          ctxt.get_desc( "NEW_PAGE", _( "New page" ), input_context::allow_all_keys ),
                                          ctxt.get_desc( "CONFIRM", _( "Edit text" ), input_context::allow_all_keys ),
                                          ctxt.get_desc( "DELETE PAGE", _( "Delete page" ), input_context::allow_all_keys ),
                                          ctxt.get_desc( "EXPORT_DIARY", _( "Export diary" ), input_context::allow_all_keys )
                                        );
        center_print( w_desc, 1,  c_white, desc );
        center_print( w_desc, 2,  c_white, ctxt.get_desc( "VIEW_SCORES",
                      _( "View achievements, scores, and kills" ), input_context::allow_all_keys ) );

        wnoutrefresh( w_desc );
    } );

    ui_adaptor ui_info;
    ui_info.on_screen_resize( [&]( ui_adaptor & ui ) {
        const std::pair<point, point> beg_and_max = diary_window_position();
        const point &beg = beg_and_max.first;
        const point &max = beg_and_max.second;

        int lines = std::clamp( max.y / 2 - 4, 3, 7 );

        w_info = catacurses::newwin( lines, max.x + 9, beg + point( -4,
                                     3 + max.y + ( max.y > 12 ) ) );

        ui.position_from_window( w_info );
    } );
    ui_info.mark_resize();
    ui_info.on_redraw( [&]( const ui_adaptor & ) {
        werase( w_info );

        draw_border( w_info );
        center_print( w_info, 0, c_light_gray, string_format( _( "Info" ) ) );
        if( currwin == window_mode::CHANGE_WIN || currwin == window_mode::TEXT_WIN ) {
            fold_and_print( w_info, point::south_east, getmaxx( w_info ) - 2, c_white,
                            c_diary->get_desc_map()[selected[window_mode::CHANGE_WIN]] );
        }

        wnoutrefresh( w_info );
    } );

    while( true ) {

        if( ( !c_diary->pages.empty() &&
              selected[window_mode::PAGE_WIN] >= static_cast<int>( c_diary->pages.size() ) ) ||
            ( c_diary->pages.empty() && selected[window_mode::PAGE_WIN] != 0 ) ) {
            selected[window_mode::PAGE_WIN] = 0;
        }
        selected[window_mode::PAGE_WIN] = c_diary->set_opened_page( selected[window_mode::PAGE_WIN] );
        ui_diary.invalidate_ui();
        ui_pages.invalidate_ui();
        ui_desc.invalidate_ui();
        ui_info.invalidate_ui();
        ui_manager::redraw_invalidated();
        const std::string action = ctxt.handle_input();
        if( action == "LEFT" || action == "PREV_TAB" || action == "RIGHT" || action == "NEXT_TAB" ) {
            // necessary to use inc_clamp_wrap()
            static_assert( static_cast<int>( window_mode::FIRST_WIN ) == 0 );
            currwin = inc_clamp_wrap( currwin, action == "RIGHT" || action == "NEXT_TAB",
                                      window_mode::NUM_WIN );
            selected[window_mode::TEXT_WIN] = 0;
        } else if( navigate_ui_list( action, selected[currwin], 10,
                                     currwin == window_mode::PAGE_WIN ? c_diary->pages.size()
                                     : currwin == window_mode::CHANGE_WIN ? c_diary->change_list.size()
                                     : text_to_list_scrollable( w_text, c_diary->get_page_text(), false ).size(), true ) ) {
            // size in navigate_ui_list above is redundant with print_list_scrollable's wrapping effect during redraw
            if( currwin == window_mode::PAGE_WIN ) {
                selected[window_mode::CHANGE_WIN] = 0;
                selected[window_mode::TEXT_WIN] = 0;
            }
        } else if( action == "CONFIRM" ) {
            if( !c_diary->pages.empty() ) {
                c_diary->edit_page_ui( [&]() {
                    return w_text;
                } );
            }
        } else if( action == "NEW_PAGE" ) {
            c_diary->new_page();
            selected[window_mode::PAGE_WIN] = c_diary->pages.size() - 1;
            currwin = window_mode::PAGE_WIN;
        } else if( action == "VIEW_SCORES" ) {
            show_scores_ui();
        } else if( action == "DELETE PAGE" ) {
            if( !c_diary->pages.empty() ) {
                if( query_yn( _( "Really delete Page?" ) ) ) {
                    c_diary->delete_page();
                    if( selected[window_mode::PAGE_WIN] >= static_cast<int>( c_diary->pages.size() ) ) {
                        selected[window_mode::PAGE_WIN] --;
                    }
                }
            }
        } else if( action == "EXPORT_DIARY" ) {
            if( query_yn( _( "Export Diary as .txt?" ) ) ) {
                c_diary->export_to_txt();
            }

        } else if( action == "QUIT" ) {
            break;
        }

    }
}

void diary::edit_page_ui( const std::function<catacurses::window()> &create_window )
{
    // Modify the stored text so the new text is displayed after exiting from
    // the editor window and before confirming or canceling the y/n query.
    std::string &new_text = get_page_ptr()->m_text;
    const std::string old_text = new_text;

    string_editor_window ed( create_window, new_text );

    do {
        const std::pair<bool, std::string> result = ed.query_string();
        new_text = result.second;

        // Confirmed or unchanged
        if( result.first || old_text == new_text ) {
            break;
        }

        const query_ynq_result res = query_ynq( _( "Save entry?" ) );
        if( res == query_ynq_result::yes ) {
            break;
        } else if( res == query_ynq_result::no ) {
            new_text = old_text;
            break;
        }
    } while( true );
}
