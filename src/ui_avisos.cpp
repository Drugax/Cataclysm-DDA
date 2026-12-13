#include "ui_avisos.h"

#include <imgui/imgui.h>
#include <algorithm>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "iexamine.h"
#include "item.h"
#include "map.h"
#include "mapdata.h"
#include "npc.h"
#include "string_formatter.h"
#include "ui_menu_mapa.h"
#include "ui_estilo.h"

namespace
{

using relogio = std::chrono::steady_clock;

// Quanto tempo cada aviso fica na tela (e o tempo de aparecer/sumir).
constexpr std::chrono::milliseconds duracao_aviso( 2800 );
constexpr float tempo_transicao = 0.25f;

// Quantos avisos por vez e quanto tempo cada leva fica na tela.
constexpr size_t por_vez = 2;

struct estado_avisos {
    std::vector<std::string> lote;           // todos os avisos da casa onde você está
    size_t pagina = 0;                       // leva sendo mostrada (0 = primeira)
    bool mostrando = false;
    bool terminou = true;                    // já mostrou todas as levas desta casa
    relogio::time_point inicio;
    std::optional<tripoint_abs_ms> lugar_calculado;
    ImVec2 botao_mais_min, botao_mais_max, botao_menos_min, botao_menos_max;
    bool botoes_desenhados = false;
};

estado_avisos &estado()
{
    static estado_avisos e;
    return e;
}

std::string direcao( const point &d )
{
    if( d.y < 0 ) {
        return d.x < 0 ? "noroeste" : d.x > 0 ? "nordeste" : "norte";
    }
    if( d.y > 0 ) {
        return d.x < 0 ? "sudoeste" : d.x > 0 ? "sudeste" : "sul";
    }
    return d.x < 0 ? "oeste" : "leste";
}

// Ações do quadro que valem um aviso (andar, olhar, inventário etc. ficam de fora).
bool vale_aviso( const menu_mapa_ui::acao_disponivel &a )
{
    using menu_mapa_ui::escolha;
    switch( a.qual ) {
        case escolha::descer:
        case escolha::subir:
        case escolha::esmagar:
        case escolha::abrir_porta:
        case escolha::fechar_porta:
        case escolha::fabricar:
        case escolha::pegar:
        case escolha::cavar:
        case escolha::interagir:
            return true;
        case escolha::examinar:
            // Só "Examinar e usar fogão…" e afins, não o "Examinar" genérico.
            return a.rotulo != "Examinar" && a.rotulo != "Examinar este lugar";
        default:
            return false;
    }
}

// Tudo o que o quadro ofereceria na sua casa e nas 8 em volta.
std::vector<std::string> acoes_perto()
{
    std::vector<std::string> r;
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms eu = u.pos_bub();
    u.invalidate_crafting_inventory();
    for( const tripoint_bub_ms &p : here.points_in_radius( eu, 1 ) ) {
        const bool aqui = p == eu;
        for( const menu_mapa_ui::acao_disponivel &a : menu_mapa_ui::acoes_em( p, false ) ) {
            if( !vale_aviso( a ) ) {
                continue;
            }
            std::string texto = a.rotulo;
            if( aqui ) {
                texto += " (aqui)";
            } else {
                // "Abrir · porta de madeira (norte)"
                if( !a.titulo.empty() && a.qual != menu_mapa_ui::escolha::interagir ) {
                    texto += " · " + a.titulo;
                } else if( a.qual == menu_mapa_ui::escolha::interagir ) {
                    texto = "Conversar com " + a.titulo;
                }
                texto += " (" + direcao( ( p - eu ).xy().raw() ) + ")";
            }
            r.push_back( texto );
        }
    }
    return r;
}

// Quando você muda de casa, os avisos da casa anterior somem e começam os da nova.
void atualizar()
{
    estado_avisos &e = estado();
    const tripoint_abs_ms lugar = get_avatar().pos_abs();
    if( e.lugar_calculado && *e.lugar_calculado == lugar ) {
        return;
    }
    e.lugar_calculado = lugar;
    e.lote = acoes_perto();
    e.pagina = 0;
    e.mostrando = false;
    e.terminou = e.lote.empty();
}

size_t total_paginas( const estado_avisos &e )
{
    return ( e.lote.size() + por_vez - 1 ) / por_vez;
}

void desenhar_aviso( ImDrawList *dl, const ImVec2 &tela )
{
    estado_avisos &e = estado();
    if( e.terminou ) {
        return;
    }
    const relogio::time_point agora = relogio::now();
    if( !e.mostrando ) {
        e.mostrando = true;
        e.inicio = agora;
    } else if( agora - e.inicio > duracao_aviso ) {
        ++e.pagina;
        if( e.pagina >= total_paginas( e ) ) {
            e.terminou = true;
            e.mostrando = false;
            return;
        }
        e.inicio = agora;
    }
    const float passado = std::chrono::duration<float>( agora - e.inicio ).count();
    const float total = std::chrono::duration<float>( duracao_aviso ).count();
    const float alfa = std::clamp( std::min( passado, total - passado ) / tempo_transicao, 0.0f, 1.0f );

    std::vector<std::string> linhas;
    for( size_t i = e.pagina * por_vez; i < std::min( e.lote.size(), ( e.pagina + 1 ) * por_vez ); ++i ) {
        linhas.push_back( "+ " + e.lote[i] );
    }
    const size_t paginas = total_paginas( e );
    const std::string contador = paginas > 1 ? string_format( "%d de %d", static_cast<int>( e.pagina + 1 ),
                                 static_cast<int>( paginas ) ) : std::string();
    const char *dica = "Espaço";

    const float pad_x = 14.0f;
    const float pad_y = 8.0f;
    const float sep = 12.0f;
    const float alt_linha = ImGui::GetTextLineHeight();
    const float esp_linha = 4.0f;
    float larg_texto = 0.0f;
    for( const std::string &l : linhas ) {
        larg_texto = std::max( larg_texto, ImGui::CalcTextSize( l.c_str() ).x );
    }
    const ImVec2 td = ImGui::CalcTextSize( dica );
    const ImVec2 tc = ImGui::CalcTextSize( contador.c_str() );
    const float larg_direita = std::max( td.x + 12.0f, tc.x );
    const float largura = pad_x + larg_texto + sep + larg_direita + pad_x;
    const float n = static_cast<float>( std::max<size_t>( linhas.size(), contador.empty() ? 1 : 2 ) );
    const float altura = pad_y * 2.0f + alt_linha * n + esp_linha * ( n - 1.0f );
    // Um pouco abaixo do meio da área do mapa (a barra lateral fica à direita).
    const float centro_x = tela.x * 0.38f;
    const float y = tela.y * 0.70f - ( 1.0f - alfa ) * 8.0f;
    const ImVec2 a( centro_x - largura * 0.5f, y );
    const ImVec2 b( a.x + largura, a.y + altura );
    const auto cor = [alfa]( const ImVec4 & c, float mult = 1.0f ) {
        return ImGui::GetColorU32( ImVec4( c.x, c.y, c.z, c.w * alfa * mult ) );
    };
    dl->AddRectFilled( a, b, cor( ui_estilo::cor_cartao, 0.94f ), 12.0f );
    dl->AddRect( a, b, cor( ui_estilo::cor_tem, 0.55f ), 12.0f, 0, 1.0f );
    for( size_t i = 0; i < linhas.size(); ++i ) {
        dl->AddText( ImVec2( a.x + pad_x, a.y + pad_y + static_cast<float>( i ) * ( alt_linha + esp_linha ) ),
                     cor( ui_estilo::cor_texto ), linhas[i].c_str() );
    }
    // À direita: a tecla numa pílula e, embaixo, "1 de 3".
    const float x_dir = b.x - pad_x - larg_direita;
    const ImVec2 pa( x_dir, a.y + pad_y - 2.0f );
    const ImVec2 pb( pa.x + td.x + 12.0f, pa.y + alt_linha + 4.0f );
    dl->AddRectFilled( pa, pb, cor( ui_estilo::cor_tem_fundo ), ( pb.y - pa.y ) * 0.5f );
    dl->AddText( ImVec2( pa.x + 6.0f, a.y + pad_y ), cor( ui_estilo::cor_tem ), dica );
    if( !contador.empty() ) {
        dl->AddText( ImVec2( x_dir, a.y + pad_y + alt_linha + esp_linha ), cor( ui_estilo::cor_suave ),
                     contador.c_str() );
    }
}

void desenhar_botoes( ImDrawList *dl )
{
    estado_avisos &e = estado();
    const float lado = 30.0f;
    const ImVec2 origem( 12.0f, 12.0f );
    e.botao_mais_min = origem;
    e.botao_mais_max = ImVec2( origem.x + lado, origem.y + lado );
    e.botao_menos_min = ImVec2( origem.x, origem.y + lado + 6.0f );
    e.botao_menos_max = ImVec2( origem.x + lado, origem.y + lado * 2.0f + 6.0f );
    e.botoes_desenhados = true;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const auto botao = [&]( const ImVec2 & a, const ImVec2 & b, bool mais ) {
        const bool em_cima = mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y;
        dl->AddRectFilled( a, b, ImGui::GetColorU32( em_cima ? ui_estilo::cor_cartao_claro :
                           ImVec4( ui_estilo::cor_cartao.x, ui_estilo::cor_cartao.y, ui_estilo::cor_cartao.z, 0.85f ) ),
                           8.0f );
        dl->AddRect( a, b, ImGui::GetColorU32( ui_estilo::cor_borda ), 8.0f );
        // + e − desenhados com linhas, para não depender da fonte.
        const ImVec2 c( ( a.x + b.x ) * 0.5f, ( a.y + b.y ) * 0.5f );
        const float r = lado * 0.22f;
        const ImU32 cor = ImGui::GetColorU32( ui_estilo::cor_texto );
        dl->AddLine( ImVec2( c.x - r, c.y ), ImVec2( c.x + r, c.y ), cor, 2.0f );
        if( mais ) {
            dl->AddLine( ImVec2( c.x, c.y - r ), ImVec2( c.x, c.y + r ), cor, 2.0f );
        }
    };
    botao( e.botao_mais_min, e.botao_mais_max, true );
    botao( e.botao_menos_min, e.botao_menos_max, false );
}

bool dentro( const point &p, const ImVec2 &a, const ImVec2 &b )
{
    return p.x >= a.x && p.x < b.x && p.y >= a.y && p.y < b.y;
}

} // namespace

void avisos_ui::desenhar()
{
#if defined(TILES)
    if( ImGui::GetCurrentContext() == nullptr ) {
        return;
    }
    atualizar();
    // Lista de fundo: fica por cima do mapa e por baixo das janelas (inventário etc.).
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    const ImVec2 tela = ImGui::GetIO().DisplaySize;
    desenhar_aviso( dl, tela );
    desenhar_botoes( dl );
#endif
}

int avisos_ui::botao_zoom_em( const point &clique )
{
    const estado_avisos &e = estado();
    if( !e.botoes_desenhados ) {
        return 0;
    }
    if( dentro( clique, e.botao_mais_min, e.botao_mais_max ) ) {
        return 1;
    }
    if( dentro( clique, e.botao_menos_min, e.botao_menos_max ) ) {
        return -1;
    }
    return 0;
}

bool avisos_ui::precisa_redesenhar()
{
#if defined(TILES)
    const estado_avisos &e = estado();
    return !e.terminou;
#else
    return false;
#endif
}
