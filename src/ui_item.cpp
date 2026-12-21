#include "ui_item.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <algorithm>

#include "cata_imgui.h"
#include "color.h"
#include "input.h"
#include "string_formatter.h"
#include "ui_dialogos.h"
#include "ui_estilo.h"
#include "ui_manager.h"

namespace ui_item
{

// Nomes das ações em português claro (a tradução do jogo às vezes é seca).
static std::string grupo_da_tecla( int t )
{
    switch( t ) {
        case 'a':
        case 'R':
        case 'E':
            return _d( "Usar" );
        case 'W':
        case 'w':
        case 'T':
        case 'c':
        case 't':
            return _d( "Vestir e empunhar" );
        case 'U':
        case 'r':
        case 'p':
        case 'i':
        case 'o':
        case 'v':
            return _d( "Recipiente e munição" );
        case 'm':
        case 'D':
        case 'V':
            return _d( "Consertar e fabricar" );
        case 'd':
            return _d( "Largar" );
        default:
            return _d( "Organizar" );
    }
}

int ficha( const std::string &nome, const std::string &tipo_nome, const std::string &tipo_id,
           const std::string &variante, const std::vector<iteminfo> &info,
           const std::vector<opcao> &opcoes )
{
    const ui_estilo::tema &tema = ui_estilo::turquesa;
    ui_dialogos::janela_livre j( "##ficha_item", tema, 1260.0f, 0.94f );
    int escolhida = -2;
    int sel = 0;
    bool rolar_info = false;
    float rolagem = 0.0f;   // pedido de rolagem da descrição (em pixels)
    int ultimo_hover = -1;
    bool rolar_acoes = true;

    // Ordem: agrupa as ações, mantendo a ordem da tela antiga dentro de cada grupo.
    const std::vector<std::string> ordem_grupos = {
        _d( "Usar" ), _d( "Vestir e empunhar" ), _d( "Recipiente e munição" ), _d( "Consertar e fabricar" ), _d( "Organizar" ), _d( "Largar" )
    };
    std::vector<int> ordem;
    for( const std::string &g : ordem_grupos ) {
        for( int i = 0; i < static_cast<int>( opcoes.size() ); ++i ) {
            if( grupo_da_tecla( opcoes[i].tecla ) == g ) {
                ordem.push_back( i );
            }
        }
    }
    // começa na primeira ação "boa"
    for( int k = 0; k < static_cast<int>( ordem.size() ); ++k ) {
        if( opcoes[ordem[k]].dica == 2 ) {
            sel = k;
            break;
        }
    }

    j.corpo = [&]() {
        const float rodape = ImGui::GetTextLineHeightWithSpacing() + 6.0f;
        const float alt = ImGui::GetContentRegionAvail().y - rodape;
        const float dir = std::clamp( ImGui::GetContentRegionAvail().x * 0.30f, 260.0f, 380.0f );
        // ---- Esquerda: o item ----
        ImGui::BeginGroup();
        {
            // Cabeçalho com o desenho do item
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float lado = 64.0f;
            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled( p, ImVec2( p.x + lado + 12.0f, p.y + lado + 12.0f ),
                               ImGui::GetColorU32( ui_estilo::cor_cartao ), 10.0f );
            ui_estilo::sprite_do_tipo( tipo_id, variante, ImVec2( p.x + ( lado + 12.0f ) * 0.5f, p.y + ( lado + 12.0f ) * 0.5f ),
                                       lado, dl );
            ImGui::Dummy( ImVec2( lado + 12.0f, lado + 12.0f ) );
            ImGui::SameLine( 0.0f, 14.0f );
            ImGui::BeginGroup();
            ImGui::Dummy( ImVec2( 1.0f, 6.0f ) );
            ImGui::SetWindowFontScale( 1.45f );
            cataimgui::draw_colored_text( nome, c_white );
            ImGui::SetWindowFontScale( 1.0f );
            if( !tipo_nome.empty() && nome.find( tipo_nome ) == std::string::npos ) {
                ui_estilo::suave( remove_color_tags( tipo_nome ).c_str() );
            }
            ImGui::EndGroup();
        }
        ImGui::Spacing();
        const float larg_esq = ImGui::GetContentRegionAvail().x - dir - 12.0f;
        ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
        ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 18.0f, 14.0f ) );
        if( ImGui::BeginChild( "info", ImVec2( larg_esq, alt - ( ImGui::GetCursorPosY() - ImGui::GetCursorStartPos().y ) ),
                               ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
            if( rolar_info ) {
                ImGui::SetScrollY( std::max( 0.0f, ImGui::GetScrollY() + rolagem ) );
                rolar_info = false;
            }
            display_item_info( info, {} );
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        ImGui::EndGroup();
        // ---- Direita: ações ----
        ImGui::SameLine( 0.0f, 12.0f );
        ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
        ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 10.0f, 10.0f ) );
        if( ImGui::BeginChild( "acoes", ImVec2( 0.0f, alt ), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
                               ImGuiWindowFlags_NoNavInputs ) ) {
            std::string grupo;
            for( int k = 0; k < static_cast<int>( ordem.size() ); ++k ) {
                const opcao &o = opcoes[ordem[k]];
                const std::string g = grupo_da_tecla( o.tecla );
                if( g != grupo ) {
                    grupo = g;
                    ImGui::Dummy( ImVec2( 1.0f, 4.0f ) );
                    ImGui::PushStyleColor( ImGuiCol_Text, tema.destaque_claro );
                    ImGui::TextUnformatted( grupo.c_str() );
                    ImGui::PopStyleColor();
                }
                const bool eh = k == sel;
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float w = ImGui::GetContentRegionAvail().x;
                const float h = ImGui::GetFrameHeight() + 2.0f;
                ImGui::PushID( k );
                if( ImGui::InvisibleButton( "b", ImVec2( w, h ) ) ) {
                    escolhida = o.tecla;
                }
                const bool hv = ImGui::IsItemHovered();
                ImGui::PopID();
                if( hv && ui_dialogos::mouse_mexeu() && ultimo_hover != k ) {
                    ultimo_hover = k;
                    sel = k;
                }
                ImDrawList *dl = ImGui::GetWindowDrawList();
                const ImVec2 b( a.x + w, a.y + h );
                if( eh || hv ) {
                    dl->AddRectFilled( a, b, ImGui::GetColorU32( eh ? tema.fundo_suave : ui_estilo::cor_cartao_claro ), 6.0f );
                }
                if( eh ) {
                    dl->AddRect( a, b, ImGui::GetColorU32( tema.destaque_claro ), 6.0f, 0, 1.5f );
                }
                // tecla
                char kb[8];
                snprintf( kb, sizeof( kb ), "%c", static_cast<char>( o.tecla ) );
                const ImVec2 tk = ImGui::CalcTextSize( kb );
                const ImVec2 pa( a.x + 6.0f, a.y + ( h - tk.y - 4.0f ) * 0.5f );
                dl->AddRectFilled( pa, ImVec2( pa.x + std::max( 20.0f, tk.x + 10.0f ), pa.y + tk.y + 4.0f ),
                                   ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 4.0f );
                dl->AddText( ImVec2( pa.x + ( std::max( 20.0f, tk.x + 10.0f ) - tk.x ) * 0.5f, pa.y + 2.0f ),
                             ImGui::GetColorU32( ui_estilo::cor_suave ), kb );
                const ImVec4 cor = o.dica == 2 ? ui_estilo::cor_texto : o.dica == 1 ? ImVec4( 0.95f, 0.65f, 0.45f, 1.0f ) :
                                   ui_estilo::cor_apagado;
                const ImVec2 tt = ImGui::CalcTextSize( o.texto.c_str() );
                dl->AddText( ImVec2( a.x + 36.0f, a.y + ( h - tt.y ) * 0.5f ), ImGui::GetColorU32( cor ), o.texto.c_str() );
                if( o.dica == 0 && hv ) {
                    ImGui::SetTooltip( "%s", _d( "Não dá para fazer isso com este item agora" ) );
                } else if( o.dica == 1 && hv ) {
                    ImGui::SetTooltip( "%s", _d( "Dá, mas talvez não seja uma boa ideia" ) );
                }
                if( eh && rolar_acoes ) {
                    ImGui::SetScrollHereY( 0.5f );
                    rolar_acoes = false;
                }
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
        ImGui::TextUnformatted( _d( "8/2: ação  ·  Enter, Espaço ou 5: fazer  ·  a letra da ação: fazer direto  ·  "
                                "PgUp/PgDn ou 7/9/1/3: rolar a descrição  ·  Esc: fechar" ) );
        ImGui::PopStyleColor();
    };

    while( escolhida == -2 ) {
        const int ch = j.proxima_tecla();
        j.pegar_acao();
        if( escolhida != -2 || ch == 0 ) {
            continue;
        }
        const int np = ui_dialogos::tecla_numpad( ch );
        const int total = static_cast<int>( ordem.size() );
        if( ch == KEY_ESCAPE ) {
            escolhida = -1;
        } else if( total > 0 && ( ch == KEY_UP || np == '8' ) ) {
            sel = ( sel + total - 1 ) % total;
            rolar_acoes = true;
        } else if( total > 0 && ( ch == KEY_DOWN || np == '2' ) ) {
            sel = ( sel + 1 ) % total;
            rolar_acoes = true;
        } else if( ch == KEY_PPAGE || np == '9' || np == '7' ) {
            rolagem = -ImGui::GetMainViewport()->Size.y * 0.4f;
            rolar_info = true;
        } else if( ch == KEY_NPAGE || np == '3' || np == '1' ) {
            rolagem = ImGui::GetMainViewport()->Size.y * 0.4f;
            rolar_info = true;
        } else if( total > 0 && ( ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ' || np == '5' ||
                                  ch == KEY_RIGHT || np == '6' ) ) {
            escolhida = opcoes[ordem[sel]].tecla;
        } else if( np == 0 ) {
            for( const opcao &o : opcoes ) {
                if( o.tecla == ch ) {
                    escolhida = ch;
                }
            }
        }
    }
    return escolhida;
}

} // namespace ui_item
