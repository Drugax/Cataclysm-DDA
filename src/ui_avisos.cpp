#include "ui_avisos.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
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
#include "itype.h"
#include "output.h"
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
    // Quadro "Ao redor".
    struct linha_chao {
        std::string nome;
        std::string tipo;        // id do item, para o desenho
        std::string variante;
        int quantidade = 0;
        std::string onde;        // "aqui", "norte"…
    };
    std::vector<linha_chao> chao;
    int total_chao = 0;
    time_point turno_chao = calendar::before_time_starts;
    std::optional<tripoint_abs_ms> lugar_chao;
    bool recolhido = false;
    bool quadro_desenhado = false;
    ImVec2 quadro_min, quadro_max, recolher_min, recolher_max;
    std::string alerta;                      // aviso de perigo na tela (vazio = nenhum)
    relogio::time_point inicio_alerta;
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

constexpr std::chrono::milliseconds duracao_alerta( 4500 );

void desenhar_alerta( ImDrawList *dl, const ImVec2 &tela )
{
    estado_avisos &e = estado();
    if( e.alerta.empty() ) {
        return;
    }
    const relogio::time_point agora = relogio::now();
    if( agora - e.inicio_alerta > duracao_alerta ) {
        e.alerta.clear();
        return;
    }
    const float passado = std::chrono::duration<float>( agora - e.inicio_alerta ).count();
    const float total = std::chrono::duration<float>( duracao_alerta ).count();
    const float alfa = std::clamp( std::min( passado, total - passado ) / tempo_transicao, 0.0f, 1.0f );
    const ImVec4 vermelho( 0.91f, 0.36f, 0.33f, 1.0f );
    const auto cor = [alfa]( const ImVec4 & c, float mult = 1.0f ) {
        return ImGui::GetColorU32( ImVec4( c.x, c.y, c.z, c.w * alfa * mult ) );
    };
    // Quebra o texto se for largo demais para a área do mapa.
    const float largura_max = tela.x * 0.6f;
    const ImVec2 t = ImGui::CalcTextSize( e.alerta.c_str(), nullptr, false, largura_max );
    const float pad_x = 16.0f;
    const float pad_y = 10.0f;
    const float circulo = ImGui::GetTextLineHeight() + 4.0f;
    const float largura = pad_x + circulo + 10.0f + t.x + pad_x;
    const float altura = std::max( t.y, circulo ) + pad_y * 2.0f;
    const float centro_x = tela.x * 0.38f;
    const ImVec2 a( centro_x - largura * 0.5f, 54.0f - ( 1.0f - alfa ) * 8.0f );
    const ImVec2 b( a.x + largura, a.y + altura );
    dl->AddRectFilled( a, b, cor( ImVec4( 0.20f, 0.09f, 0.09f, 1.0f ), 0.95f ), 12.0f );
    dl->AddRect( a, b, cor( vermelho ), 12.0f, 0, 1.5f );
    // Um "!" num círculo vermelho.
    const ImVec2 c( a.x + pad_x + circulo * 0.5f, a.y + altura * 0.5f );
    dl->AddCircleFilled( c, circulo * 0.5f, cor( vermelho ) );
    const ImVec2 te = ImGui::CalcTextSize( "!" );
    dl->AddText( ImVec2( c.x - te.x * 0.5f, c.y - te.y * 0.5f ), cor( ImVec4( 1, 1, 1, 1 ) ), "!" );
    dl->AddText( ImGui::GetFont(), ImGui::GetFontSize(), ImVec2( a.x + pad_x + circulo + 10.0f,
                 a.y + ( altura - t.y ) * 0.5f ), cor( ImVec4( 1.0f, 0.88f, 0.86f, 1.0f ) ), e.alerta.c_str(),
                 nullptr, largura_max );
}

// ---------- Quadro "Ao redor" ----------

constexpr size_t linhas_max = 7;

// Junta os itens da sua casa e das 8 em volta (iguais na mesma casa viram uma linha).
void atualizar_chao()
{
    estado_avisos &e = estado();
    avatar &u = get_avatar();
    const tripoint_abs_ms lugar = u.pos_abs();
    if( e.turno_chao == calendar::turn && e.lugar_chao && *e.lugar_chao == lugar ) {
        return;
    }
    e.turno_chao = calendar::turn;
    e.lugar_chao = lugar;
    e.chao.clear();
    e.total_chao = 0;
    map &here = get_map();
    const tripoint_bub_ms eu = u.pos_bub();
    // Aqui primeiro, depois em volta no sentido do relógio a partir do norte.
    static const point ordem[] = { point::zero, point::north, point::north_east, point::east,
                                   point::south_east, point::south, point::south_west, point::west,
                                   point::north_west
                                 };
    for( const point &d : ordem ) {
        const tripoint_bub_ms p = eu + tripoint_rel_ms( d.x, d.y, 0 );
        if( !here.inbounds( p ) || !u.sees( here, p ) ) {
            continue;
        }
        const std::string onde = d == point::zero ? std::string( "aqui" ) : direcao( d );
        for( const item &it : here.i_at( p ) ) {
            const std::string nome = remove_color_tags( it.tname( 1, false ) );
            const int qtd = std::max( 1, it.count() );
            e.total_chao += 1;
            bool juntou = false;
            for( estado_avisos::linha_chao &l : e.chao ) {
                if( l.onde == onde && l.nome == nome ) {
                    l.quantidade += qtd;
                    juntou = true;
                    break;
                }
            }
            if( !juntou ) {
                e.chao.push_back( { nome, it.typeId().str(), it.has_itype_variant() ? it.itype_variant().id :
                                    std::string(), qtd, onde } );
            }
        }
    }
}

void desenhar_ao_redor( ImDrawList *dl, const ImVec2 &tela )
{
    estado_avisos &e = estado();
    atualizar_chao();
    e.quadro_desenhado = false;
    if( e.chao.empty() ) {
        return;
    }
    const float alt_linha = std::max( ImGui::GetTextLineHeight() + 6.0f, 22.0f );
    const float pad = 10.0f;
    const ImU32 cor_fundo = ImGui::GetColorU32( ImVec4( ui_estilo::cor_cartao.x, ui_estilo::cor_cartao.y,
                            ui_estilo::cor_cartao.z, 0.92f ) );
    const std::string titulo = "Ao redor";
    const std::string contagem = string_format( "%d %s", e.total_chao, e.total_chao == 1 ? "item" : "itens" );

    if( e.recolhido ) {
        // Só uma pílula "Ao redor · 12 itens" (clique para abrir de novo).
        const std::string texto = titulo + "  ·  " + contagem + "  +";
        const ImVec2 t = ImGui::CalcTextSize( texto.c_str() );
        const ImVec2 a( 12.0f, tela.y - t.y - 16.0f - 12.0f );
        const ImVec2 b( a.x + t.x + 24.0f, a.y + t.y + 16.0f );
        dl->AddRectFilled( a, b, cor_fundo, ( b.y - a.y ) * 0.5f );
        dl->AddRect( a, b, ImGui::GetColorU32( ui_estilo::cor_borda ), ( b.y - a.y ) * 0.5f );
        dl->AddText( ImVec2( a.x + 12.0f, a.y + 8.0f ), ImGui::GetColorU32( ui_estilo::cor_texto ), texto.c_str() );
        e.quadro_min = a;
        e.quadro_max = b;
        e.recolher_min = a;
        e.recolher_max = b;
        e.quadro_desenhado = true;
        return;
    }

    const size_t mostrar = std::min( e.chao.size(), linhas_max );
    const bool sobra = e.chao.size() > linhas_max;
    const float largura = 330.0f;
    const float alt_titulo = ImGui::GetTextLineHeight() + 8.0f;
    const float altura = pad + alt_titulo + alt_linha * static_cast<float>( mostrar ) +
                         ( sobra ? alt_linha : 0.0f ) + pad * 0.5f;
    const ImVec2 a( 12.0f, tela.y - altura - 12.0f );
    const ImVec2 b( a.x + largura, a.y + altura );
    dl->AddRectFilled( a, b, cor_fundo, 12.0f );
    dl->AddRect( a, b, ImGui::GetColorU32( ui_estilo::cor_borda ), 12.0f );

    // Título, contagem e o "–" para recolher.
    dl->AddText( ImVec2( a.x + pad + 2.0f, a.y + pad ), ImGui::GetColorU32( ui_estilo::turquesa.texto_claro ),
                 titulo.c_str() );
    const float x_cont = a.x + pad + 2.0f + ImGui::CalcTextSize( titulo.c_str() ).x + 10.0f;
    dl->AddText( ImVec2( x_cont, a.y + pad ), ImGui::GetColorU32( ui_estilo::cor_suave ), contagem.c_str() );
    const float lado_x = alt_titulo - 4.0f;
    e.recolher_min = ImVec2( b.x - pad - lado_x, a.y + pad - 3.0f );
    e.recolher_max = ImVec2( b.x - pad, a.y + pad - 3.0f + lado_x );
    {
        const ImVec2 m = ImGui::GetIO().MousePos;
        const bool em_cima = m.x >= e.recolher_min.x && m.x < e.recolher_max.x && m.y >= e.recolher_min.y &&
                             m.y < e.recolher_max.y;
        if( em_cima ) {
            dl->AddRectFilled( e.recolher_min, e.recolher_max, ImGui::GetColorU32( ui_estilo::cor_cartao_claro ),
                               6.0f );
        }
        const ImVec2 c( ( e.recolher_min.x + e.recolher_max.x ) * 0.5f, ( e.recolher_min.y + e.recolher_max.y ) * 0.5f );
        dl->AddLine( ImVec2( c.x - 5.0f, c.y ), ImVec2( c.x + 5.0f, c.y ), ImGui::GetColorU32( ui_estilo::cor_suave ),
                     2.0f );
    }

    // Uma linha por item: desenho, nome (cortado com …), ×N e onde está.
    const float lado_icone = alt_linha - 4.0f;
    float y = a.y + pad + alt_titulo;
    for( size_t i = 0; i < mostrar; ++i ) {
        const estado_avisos::linha_chao &l = e.chao[i];
        const ImVec2 centro( a.x + pad + lado_icone * 0.5f, y + alt_linha * 0.5f );
        if( !ui_estilo::sprite_do_tipo( l.tipo, l.variante, centro, lado_icone, dl ) ) {
            const float q = 10.0f;
            dl->AddRectFilled( ImVec2( centro.x - q * 0.5f, centro.y - q * 0.5f ),
                               ImVec2( centro.x + q * 0.5f, centro.y + q * 0.5f ),
                               ImGui::GetColorU32( ui_estilo::cor_suave ), 3.0f );
        }
        const float y_texto = y + ( alt_linha - ImGui::GetTextLineHeight() ) * 0.5f;
        const ImVec2 t_onde = ImGui::CalcTextSize( l.onde.c_str() );
        const float x_onde = b.x - pad - t_onde.x;
        dl->AddText( ImVec2( x_onde, y_texto ), ImGui::GetColorU32( l.onde == "aqui" ? ui_estilo::turquesa.destaque_claro :
                     ui_estilo::cor_suave ), l.onde.c_str() );
        std::string qtd;
        if( l.quantidade > 1 ) {
            qtd = string_format( "×%d", l.quantidade );
        }
        const float larg_qtd = qtd.empty() ? 0.0f : ImGui::CalcTextSize( qtd.c_str() ).x + 8.0f;
        const float x_nome = a.x + pad + lado_icone + 8.0f;
        const float limite = std::max( x_nome + 20.0f, x_onde - 10.0f - larg_qtd );
        ImGui::RenderTextEllipsis( dl, ImVec2( x_nome, y_texto ), ImVec2( limite, y_texto + ImGui::GetTextLineHeight() ),
                                   limite, limite, l.nome.c_str(), nullptr, nullptr );
        if( !qtd.empty() ) {
            const float x_q = std::min( x_nome + ImGui::CalcTextSize( l.nome.c_str() ).x + 8.0f, limite + 8.0f );
            dl->AddText( ImVec2( x_q, y_texto ), ImGui::GetColorU32( ui_estilo::cor_suave ), qtd.c_str() );
        }
        y += alt_linha;
    }
    if( sobra ) {
        const std::string mais = string_format( "+%d mais  ·  clique para ver tudo",
                                                static_cast<int>( e.chao.size() - mostrar ) );
        dl->AddText( ImVec2( a.x + pad + 2.0f, y + ( alt_linha - ImGui::GetTextLineHeight() ) * 0.5f ),
                     ImGui::GetColorU32( ui_estilo::cor_suave ), mais.c_str() );
    }
    e.quadro_min = a;
    e.quadro_max = b;
    e.quadro_desenhado = true;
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
    desenhar_ao_redor( dl, tela );
    desenhar_aviso( dl, tela );
    desenhar_alerta( dl, tela );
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
    return !e.terminou || !e.alerta.empty();
#else
    return false;
#endif
}

void avisos_ui::alerta_inimigo( const std::string &texto )
{
    estado_avisos &e = estado();
    e.alerta = texto;
    e.inicio_alerta = relogio::now();
}

avisos_ui::clique_quadro avisos_ui::clique_ao_redor( const point &clique )
{
    estado_avisos &e = estado();
    if( !e.quadro_desenhado || !dentro( clique, e.quadro_min, e.quadro_max ) ) {
        return clique_quadro::nada;
    }
    if( e.recolhido ) {
        e.recolhido = false;
        return clique_quadro::recolher;
    }
    if( dentro( clique, e.recolher_min, e.recolher_max ) ) {
        e.recolhido = true;
        return clique_quadro::recolher;
    }
    return clique_quadro::abrir_inventario;
}
