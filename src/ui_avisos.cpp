#include "ui_avisos.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "auto_pickup.h"
#include "avatar.h"
#include "calendar.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "display.h"
#include "iexamine.h"
#include "item.h"
#include "itype.h"
#include "output.h"
#include "path_info.h"
#include "map.h"
#include "mapdata.h"
#include "npc.h"
#include "map_iterator.h"
#include "vpart_position.h"
#include "units_utility.h"
#include "vehicle.h"
#include "tileray.h"
#include "trap.h"
#include "mtype.h"
#include "monster.h"
#include "field.h"
#include "string_formatter.h"
#include "ui_menu_mapa.h"
#include "ui_atalhos.h"
#include "ui_estilo.h"
#include "ui_teclas.h"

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
        point d;                 // casa em relação a você
        int valor = 1;           // valor::util, comum ou lixo
    };
    // Útil vem primeiro (e com bolinha verde); lixo fica apagado, no fim.
    enum valor : int { util = 0, comum = 1, lixo = 2 };
    // Plantas em volta que dão para colher agora (cenoura selvagem, arbusto com fruta…).
    struct linha_colher {
        std::string nome;
        std::string id;          // id do móvel ou do terreno, para o desenho
        bool movel = true;
        point d;                 // a mais perto (a primeira achada)
        std::string onde;
        int vezes = 1;           // quantas iguais em volta
    };
    std::vector<linha_colher> colher;
    struct linha_tela {
        ImVec2 min;
        ImVec2 max;
        size_t indice;           // em `chao` (ou em `colher`, se `de_colher`)
        bool de_colher = false;
    };
    std::vector<linha_tela> linhas;
    ImVec2 mais_min, mais_max;
    point casa_clicada;
    std::vector<linha_chao> chao;
    int total_chao = 0;
    time_point turno_chao = calendar::before_time_starts;
    std::optional<tripoint_abs_ms> lugar_chao;
    bool recolhido = false;
    bool quadro_desenhado = false;
    ImVec2 quadro_min, quadro_max, recolher_min, recolher_max;
    // Cartão "o que tem nesta casa" perto do mouse (substitui a caixa ASCII "Visão com mouse").
    std::optional<tripoint_abs_ms> casa_mouse;
    // Painel "Dirigindo".
    bool dirigindo_desenhado = false;
    ImVec2 dirigindo_min, dirigindo_max, controles_min, controles_max;
    ImVec2 botao_olho_min, botao_olho_max;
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
        return d.x < 0 ? _d( "noroeste" ) : d.x > 0 ? _d( "nordeste" ) : _d( "norte" );
    }
    if( d.y > 0 ) {
        return d.x < 0 ? _d( "sudoeste" ) : d.x > 0 ? _d( "sudeste" ) : _d( "sul" );
    }
    return d.x < 0 ? _d( "oeste" ) : _d( "leste" );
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
                texto += _d( " (aqui)" );
            } else {
                // "Abrir · porta de madeira (norte)"
                if( !a.titulo.empty() && a.qual != menu_mapa_ui::escolha::interagir ) {
                    texto += " · " + a.titulo;
                } else if( a.qual == menu_mapa_ui::escolha::interagir ) {
                    texto = _d( "Conversar com " ) + a.titulo;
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
    // Dirigindo: a casa muda a cada turno e os avisos de "abrir porta" só atrapalham.
    if( display::vehicle_driven( get_avatar() ) != nullptr ) {
        e.lote.clear();
        e.pagina = 0;
        e.mostrando = false;
        e.terminou = true;
        return;
    }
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
    const std::string contador = paginas > 1 ? string_format( _d( "%d de %d" ), static_cast<int>( e.pagina + 1 ),
                                 static_cast<int>( paginas ) ) : std::string();
    const char *dica = _d( "Espaço" );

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

// Marcas do jogador: tipo de item → true (lixo) / false (útil). Valem para todos
// os personagens; ficam em config/nova_lixo.txt, uma linha "tipo|1" ou "tipo|0".
std::map<std::string, bool> &marcas()
{
    static std::map<std::string, bool> m;
    static bool carregado = false;
    if( !carregado ) {
        carregado = true;
        std::ifstream f( PATH_INFO::config_dir() + "nova_lixo.txt" );
        std::string linha;
        while( std::getline( f, linha ) ) {
            const size_t bar = linha.rfind( '|' );
            if( bar != std::string::npos && bar > 0 ) {
                m[linha.substr( 0, bar )] = linha.substr( bar + 1 ) == "1";
            }
        }
    }
    return m;
}

void salvar_marcas()
{
    std::ofstream f( PATH_INFO::config_dir() + "nova_lixo.txt" );
    for( const auto &par : marcas() ) {
        f << par.first << '|' << ( par.second ? "1" : "0" ) << '\n';
    }
}

// Quanto o item parece valer: útil vem primeiro e marcado; lixo fica apagado.
int avaliar( const item &it )
{
    using v = estado_avisos::valor;
    const auto marca = marcas().find( it.typeId().str() );
    if( marca != marcas().end() ) {
        return marca->second ? v::lixo : v::util;
    }
    // As regras do auto-pegar contam: na lista = útil; na lista de "não pegar" = lixo.
    const std::string nome = it.tname( 1, false );
    rule_state regra = get_auto_pickup().check_item( nome );
    if( regra == rule_state::NONE ) {
        get_auto_pickup().create_rule( &it );
        regra = get_auto_pickup().check_item( nome );
    }
    if( regra == rule_state::WHITELISTED ) {
        return v::util;
    }
    if( regra == rule_state::BLACKLISTED ) {
        return v::lixo;
    }
    if( it.is_corpse() ) {
        return v::comum;
    }
    if( it.max_damage() > 0 && it.damage() >= it.max_damage() ) {
        return v::lixo;                       // destruído
    }
    if( it.is_comestible() ) {
        return it.rotten() ? v::lixo : v::util;
    }
    if( it.is_medication() || it.is_gun() || it.is_magazine() || it.is_ammo() || it.is_book() ||
        it.type->has_use() ) {
        return v::util;
    }
    if( it.is_armor() ) {
        return v::comum;
    }
    if( !it.is_container() && it.price( false ) <= 0 ) {
        return v::lixo;                       // sem valor e sem uso (cacos, pedaços…)
    }
    return v::comum;
}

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
    e.colher.clear();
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
        const std::string onde = d == point::zero ? std::string( _d( "aqui" ) ) : direcao( d );
        // Dá para colher agora? (Planta silvestre, arbusto, árvore com fruta, horta madura.)
        const bool horta = here.has_flag_furn( ter_furn_flag::TFLAG_GROWTH_HARVEST, p );
        if( horta || ( here.is_harvestable( p ) && !here.has_flag( ter_furn_flag::TFLAG_HARVESTED, p ) ) ) {
            const bool do_movel = horta || !here.furn( p )->get_harvest().is_null();
            const std::string id = do_movel ? here.furn( p ).id().str() : here.ter( p ).id().str();
            const auto marca = marcas().find( "planta:" + id );
            const bool escondida = marca != marcas().end() && marca->second;
            bool juntou = false;
            for( estado_avisos::linha_colher &c : e.colher ) {
                if( c.id == id ) {
                    c.vezes += 1;
                    juntou = true;
                    break;
                }
            }
            if( !escondida && !juntou ) {
                estado_avisos::linha_colher c;
                c.movel = do_movel;
                c.id = id;
                c.nome = remove_color_tags( do_movel ? here.furn( p )->name() : here.ter( p )->name() );
                c.d = d;
                c.onde = onde;
                e.colher.push_back( c );
            }
        }
        // Cofre trancado e outros móveis lacrados: não dá para mexer no que está dentro.
        if( here.accessible_items( p ) ) {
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
                    estado_avisos::linha_chao l;
                    l.nome = nome;
                    l.tipo = it.typeId().str();
                    l.variante = it.has_itype_variant() ? it.itype_variant().id : std::string();
                    l.quantidade = qtd;
                    l.onde = onde;
                    l.d = d;
                    l.valor = avaliar( it );
                    e.chao.push_back( l );
                }
            }
        }
    }
    // Úteis primeiro, lixo por último (dentro de cada grupo, a ordem das casas).
    std::stable_sort( e.chao.begin(), e.chao.end(), []( const estado_avisos::linha_chao & a,
    const estado_avisos::linha_chao & b ) {
        return a.valor < b.valor;
    } );
}

ImVec4 com_alfa( const ImVec4 &c, float alfa )
{
    return ImVec4( c.x, c.y, c.z, c.w * alfa );
}

bool mouse_em( const ImVec2 &a, const ImVec2 &b )
{
    const ImVec2 m = ImGui::GetIO().MousePos;
    return m.x >= a.x && m.x < b.x && m.y >= a.y && m.y < b.y;
}

void desenhar_ao_redor( ImDrawList *dl, const ImVec2 &tela )
{
    estado_avisos &e = estado();
    atualizar_chao();
    e.quadro_desenhado = false;
    e.linhas.clear();
    e.mais_min = e.mais_max = ImVec2( -1.0f, -1.0f );
    if( e.chao.empty() && e.colher.empty() ) {
        return;
    }
    // Faixa do mapa (sem a coluna) e a barra de atalhos, para não ficar por cima delas.
    float x_ini = 0.0f;
    float x_fim = tela.x;
    atalhos_ui::faixa_do_mapa( x_ini, x_fim );
    ImVec2 barra_min;
    ImVec2 barra_max;
    atalhos_ui::area_da_barra( barra_min, barra_max );
    const float margem = 12.0f;
    const float x0 = x_ini + margem;
    const auto base_para = [&]( float largura ) {
        // Se encostaria na barra, fica logo acima dela.
        const bool bate = x0 + largura > barra_min.x - 8.0f && x0 < barra_max.x + 8.0f;
        return bate ? barra_min.y - 8.0f : tela.y - margem;
    };

    // Transparente enquanto o mouse não está em cima (para ver o mapa por baixo).
    const bool sobre = e.quadro_max.x > e.quadro_min.x && mouse_em( e.quadro_min, e.quadro_max );
    const float alfa = sobre ? 1.0f : 0.72f;
    const ImU32 cor_fundo = ImGui::GetColorU32( com_alfa( ImVec4( ui_estilo::cor_cartao.x, ui_estilo::cor_cartao.y,
                            ui_estilo::cor_cartao.z, 0.94f ), alfa ) );
    const ImU32 cor_borda = ImGui::GetColorU32( com_alfa( sobre ? ui_estilo::turquesa.destaque_claro :
                            ui_estilo::cor_borda, alfa ) );
    const std::string titulo = _d( "Ao redor" );
    std::string contagem;
    if( e.total_chao > 0 ) {
        contagem = string_format( "%d %s", e.total_chao, e.total_chao == 1 ? _d( "item" ) : _d( "itens" ) );
    }
    if( !e.colher.empty() ) {
        contagem += string_format( _d( "%s%d para colher" ), contagem.empty() ? "" : " · ",
                                   static_cast<int>( e.colher.size() ) );
    }
    const float alt_linha = std::max( ImGui::GetTextLineHeight() + 6.0f, 24.0f );
    const float pad = 10.0f;

    if( e.recolhido ) {
        // Só uma pílula "Ao redor · 12 itens" (clique para abrir de novo).
        const std::string texto = titulo + "  ·  " + contagem + "  +";
        const ImVec2 t = ImGui::CalcTextSize( texto.c_str() );
        const float largura = t.x + 24.0f;
        const float base = base_para( largura );
        const ImVec2 a( x0, base - t.y - 16.0f );
        const ImVec2 b( a.x + largura, base );
        dl->AddRectFilled( a, b, cor_fundo, ( b.y - a.y ) * 0.5f );
        dl->AddRect( a, b, cor_borda, ( b.y - a.y ) * 0.5f );
        dl->AddText( ImVec2( a.x + 12.0f, a.y + 8.0f ), ImGui::GetColorU32( com_alfa( ui_estilo::cor_texto, alfa ) ),
                     texto.c_str() );
        e.quadro_min = a;
        e.quadro_max = b;
        e.recolher_min = a;
        e.recolher_max = b;
        e.quadro_desenhado = true;
        return;
    }

    // Quais linhas mostrar: se não cabe tudo, o lixo vira uma linha só.
    size_t n_lixo = 0;
    int qtd_lixo = 0;
    for( const estado_avisos::linha_chao &l : e.chao ) {
        if( l.valor == estado_avisos::valor::lixo ) {
            ++n_lixo;
            qtd_lixo += l.quantidade;
        }
    }
    const size_t n_bons = e.chao.size() - n_lixo;
    const bool junta_lixo = e.chao.size() > linhas_max && n_lixo > 0;
    const size_t limite_bons = junta_lixo ? linhas_max - 1 : linhas_max;
    const size_t mostrar = junta_lixo ? std::min( n_bons, limite_bons ) : std::min( e.chao.size(), linhas_max );
    const size_t escondidos_bons = n_bons - std::min( n_bons, mostrar );
    const bool linha_extra = junta_lixo || e.chao.size() > linhas_max;
    const bool dica = sobre;

    const float largura = std::min( 340.0f, std::max( 200.0f, x_fim - x_ini - 2.0f * margem ) );
    const float alt_titulo = ImGui::GetTextLineHeight() + 8.0f;
    constexpr size_t colher_max = 3;
    const size_t n_colher = std::min( e.colher.size(), colher_max );
    const float alt_sub = ImGui::GetTextLineHeight() + 6.0f;
    const float alt_colher = n_colher == 0 ? 0.0f : alt_sub + alt_linha * static_cast<float>( n_colher ) +
                             ( e.colher.size() > colher_max ? alt_linha : 0.0f );
    const float altura = pad + alt_titulo + alt_linha * static_cast<float>( mostrar ) +
                         ( linha_extra ? alt_linha : 0.0f ) + alt_colher + ( dica ? alt_linha - 4.0f : 0.0f ) +
                         pad * 0.5f;
    const float base = base_para( largura );
    const ImVec2 a( x0, base - altura );
    const ImVec2 b( a.x + largura, base );
    dl->AddRectFilled( a, b, cor_fundo, 12.0f );
    dl->AddRect( a, b, cor_borda, 12.0f, 0, sobre ? 1.5f : 1.0f );

    // Título (clique = pegar daqui e de volta), contagem e o "–" para recolher.
    dl->AddText( ImVec2( a.x + pad + 2.0f, a.y + pad ),
                 ImGui::GetColorU32( com_alfa( ui_estilo::turquesa.texto_claro, alfa ) ), titulo.c_str() );
    const float x_cont = a.x + pad + 2.0f + ImGui::CalcTextSize( titulo.c_str() ).x + 10.0f;
    dl->AddText( ImVec2( x_cont, a.y + pad ), ImGui::GetColorU32( com_alfa( ui_estilo::cor_suave, alfa ) ),
                 contagem.c_str() );
    const float lado_x = alt_titulo - 4.0f;
    e.recolher_min = ImVec2( b.x - pad - lado_x, a.y + pad - 3.0f );
    e.recolher_max = ImVec2( b.x - pad, a.y + pad - 3.0f + lado_x );
    {
        if( mouse_em( e.recolher_min, e.recolher_max ) ) {
            dl->AddRectFilled( e.recolher_min, e.recolher_max, ImGui::GetColorU32( ui_estilo::cor_cartao_claro ),
                               6.0f );
        }
        const ImVec2 c( ( e.recolher_min.x + e.recolher_max.x ) * 0.5f, ( e.recolher_min.y + e.recolher_max.y ) * 0.5f );
        dl->AddLine( ImVec2( c.x - 5.0f, c.y ), ImVec2( c.x + 5.0f, c.y ),
                     ImGui::GetColorU32( com_alfa( ui_estilo::cor_suave, alfa ) ), 2.0f );
    }

    // Uma linha por item: desenho, nome (cortado com …), ×N e onde está.
    const float lado_icone = alt_linha - 4.0f;
    float y = a.y + pad + alt_titulo;
    size_t desenhadas = 0;
    for( size_t i = 0; i < e.chao.size() && desenhadas < mostrar; ++i ) {
        const estado_avisos::linha_chao &l = e.chao[i];
        const bool lixo = l.valor == estado_avisos::valor::lixo;
        if( lixo && junta_lixo ) {
            continue;
        }
        ++desenhadas;
        const ImVec2 la( a.x + 4.0f, y );
        const ImVec2 lb( b.x - 4.0f, y + alt_linha );
        e.linhas.push_back( { la, lb, i } );
        if( mouse_em( la, lb ) ) {
            dl->AddRectFilled( la, lb, ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 6.0f );
        }
        // Apagado: lixo bem fraco; útil com uma bolinha verde no canto do desenho.
        const float a_linha = alfa * ( lixo ? 0.45f : 1.0f );
        const ImVec2 centro( a.x + pad + lado_icone * 0.5f, y + alt_linha * 0.5f );
        if( !ui_estilo::sprite_do_tipo( l.tipo, l.variante, centro, lado_icone, dl ) ) {
            const float q = 10.0f;
            dl->AddRectFilled( ImVec2( centro.x - q * 0.5f, centro.y - q * 0.5f ),
                               ImVec2( centro.x + q * 0.5f, centro.y + q * 0.5f ),
                               ImGui::GetColorU32( ui_estilo::cor_suave ), 3.0f );
        }
        if( lixo ) {
            dl->AddRectFilled( ImVec2( centro.x - lado_icone * 0.5f, centro.y - lado_icone * 0.5f ),
                               ImVec2( centro.x + lado_icone * 0.5f, centro.y + lado_icone * 0.5f ),
                               ImGui::GetColorU32( ImVec4( ui_estilo::cor_cartao.x, ui_estilo::cor_cartao.y,
                                                   ui_estilo::cor_cartao.z, 0.62f ) ), 4.0f );
        } else if( l.valor == estado_avisos::valor::util ) {
            dl->AddCircleFilled( ImVec2( centro.x + lado_icone * 0.5f - 2.0f, centro.y - lado_icone * 0.5f + 2.0f ),
                                 3.5f, ImGui::GetColorU32( com_alfa( ui_estilo::verde.destaque_claro, alfa ) ), 12 );
        }
        const float y_texto = y + ( alt_linha - ImGui::GetTextLineHeight() ) * 0.5f;
        const ImVec2 t_onde = ImGui::CalcTextSize( l.onde.c_str() );
        const float x_onde = b.x - pad - t_onde.x;
        dl->AddText( ImVec2( x_onde, y_texto ), ImGui::GetColorU32( com_alfa( l.onde == _d( "aqui" ) ?
                     ui_estilo::turquesa.destaque_claro : ui_estilo::cor_suave, a_linha ) ), l.onde.c_str() );
        std::string qtd;
        if( l.quantidade > 1 ) {
            qtd = string_format( "×%d", l.quantidade );
        }
        const float larg_qtd = qtd.empty() ? 0.0f : ImGui::CalcTextSize( qtd.c_str() ).x + 8.0f;
        const float x_nome = a.x + pad + lado_icone + 8.0f;
        const float limite = std::max( x_nome + 20.0f, x_onde - 10.0f - larg_qtd );
        const ImVec4 cor_nome = l.valor == estado_avisos::valor::util ? ui_estilo::turquesa.texto_claro :
                                ui_estilo::cor_texto;
        dl->PushClipRect( ImVec2( x_nome, y ), ImVec2( limite, y + alt_linha ), true );
        ImGui::PushStyleColor( ImGuiCol_Text, com_alfa( cor_nome, a_linha ) );
        ImGui::RenderTextEllipsis( dl, ImVec2( x_nome, y_texto ), ImVec2( limite, y_texto + ImGui::GetTextLineHeight() ),
                                   limite, limite, l.nome.c_str(), nullptr, nullptr );
        ImGui::PopStyleColor();
        dl->PopClipRect();
        if( !qtd.empty() ) {
            const float x_q = std::min( x_nome + ImGui::CalcTextSize( l.nome.c_str() ).x + 8.0f, limite + 8.0f );
            dl->AddText( ImVec2( x_q, y_texto ), ImGui::GetColorU32( com_alfa( ui_estilo::cor_suave, a_linha ) ),
                         qtd.c_str() );
        }
        y += alt_linha;
    }
    if( linha_extra ) {
        std::string mais;
        if( junta_lixo ) {
            mais = string_format( _d( "+ %d %s apagados" ), qtd_lixo, qtd_lixo == 1 ? _d( "item" ) : _d( "itens" ) );
            if( escondidos_bons > 0 ) {
                mais += string_format( _d( "  ·  +%d mais" ), static_cast<int>( escondidos_bons ) );
            }
        } else {
            mais = string_format( _d( "+%d mais" ), static_cast<int>( e.chao.size() - mostrar ) );
        }
        e.mais_min = ImVec2( a.x + 4.0f, y );
        e.mais_max = ImVec2( b.x - 4.0f, y + alt_linha );
        if( mouse_em( e.mais_min, e.mais_max ) ) {
            dl->AddRectFilled( e.mais_min, e.mais_max, ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 6.0f );
        }
        dl->AddText( ImVec2( a.x + pad + 2.0f, y + ( alt_linha - ImGui::GetTextLineHeight() ) * 0.5f ),
                     ImGui::GetColorU32( com_alfa( ui_estilo::cor_suave, alfa * 0.8f ) ), mais.c_str() );
        y += alt_linha;
    }
    if( n_colher > 0 ) {
        // Separador fino e o subtítulo, em verde.
        if( mostrar > 0 || linha_extra ) {
            dl->AddLine( ImVec2( a.x + pad, y + 2.0f ), ImVec2( b.x - pad, y + 2.0f ),
                         ImGui::GetColorU32( com_alfa( ui_estilo::cor_borda, alfa ) ) );
        }
        dl->AddText( ImVec2( a.x + pad + 2.0f, y + 4.0f ),
                     ImGui::GetColorU32( com_alfa( ui_estilo::verde.texto_claro, alfa ) ), _d( "Para colher" ) );
        y += alt_sub;
        for( size_t i = 0; i < n_colher; ++i ) {
            const estado_avisos::linha_colher &c = e.colher[i];
            const ImVec2 la( a.x + 4.0f, y );
            const ImVec2 lb( b.x - 4.0f, y + alt_linha );
            e.linhas.push_back( { la, lb, i, true } );
            if( mouse_em( la, lb ) ) {
                dl->AddRectFilled( la, lb, ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 6.0f );
            }
            const ImVec2 centro( a.x + pad + lado_icone * 0.5f, y + alt_linha * 0.5f );
            if( !ui_estilo::sprite_do_mapa( c.id, c.movel, centro, lado_icone, dl ) ) {
                dl->AddCircleFilled( centro, 5.0f, ImGui::GetColorU32( ui_estilo::verde.destaque_claro ), 12 );
            }
            const float y_texto = y + ( alt_linha - ImGui::GetTextLineHeight() ) * 0.5f;
            const ImVec2 t_onde = ImGui::CalcTextSize( c.onde.c_str() );
            const float x_onde = b.x - pad - t_onde.x;
            dl->AddText( ImVec2( x_onde, y_texto ), ImGui::GetColorU32( com_alfa( c.onde == _d( "aqui" ) ?
                         ui_estilo::turquesa.destaque_claro : ui_estilo::cor_suave, alfa ) ), c.onde.c_str() );
            const float x_nome = a.x + pad + lado_icone + 8.0f;
            const float limite = std::max( x_nome + 20.0f, x_onde - 10.0f );
            dl->PushClipRect( ImVec2( x_nome, y ), ImVec2( limite, y + alt_linha ), true );
            ImGui::PushStyleColor( ImGuiCol_Text, com_alfa( ui_estilo::cor_texto, alfa ) );
            const std::string nome = c.vezes > 1 ? string_format( "%s ×%d", c.nome, c.vezes ) : c.nome;
            ImGui::RenderTextEllipsis( dl, ImVec2( x_nome, y_texto ), ImVec2( limite, y_texto + ImGui::GetTextLineHeight() ),
                                       limite, limite, nome.c_str(), nullptr, nullptr );
            ImGui::PopStyleColor();
            dl->PopClipRect();
            y += alt_linha;
        }
        if( e.colher.size() > colher_max ) {
            const std::string mais = string_format( "+%d %s", static_cast<int>( e.colher.size() - colher_max ),
                                                    e.colher.size() - colher_max == 1 ? _d( "planta" ) : _d( "plantas" ) );
            dl->AddText( ImVec2( a.x + pad + 2.0f, y + ( alt_linha - ImGui::GetTextLineHeight() ) * 0.5f ),
                         ImGui::GetColorU32( com_alfa( ui_estilo::cor_suave, alfa * 0.8f ) ), mais.c_str() );
            y += alt_linha;
        }
    }
    if( dica ) {
        const char *texto = e.chao.empty() ? _d( "clique: colher  ·  botão direito: esconder planta" ) :
                            e.colher.empty() ? _d( "clique: pegar  ·  botão direito: é lixo / não é" ) :
                            _d( "clique: pegar/colher  ·  direito: lixo / esconder" );
        dl->AddText( ImVec2( a.x + pad + 2.0f, y + 1.0f ), ImGui::GetColorU32( com_alfa( ui_estilo::cor_suave, 0.8f ) ),
                     texto );
    }
    e.quadro_min = a;
    e.quadro_max = b;
    e.quadro_desenhado = true;
}

// ---------- Painel "Dirigindo" ----------

// Velocímetro, alvo do piloto automático, rumo, motor, combustível e bateria.
// Aparece só enquanto você dirige, no canto de baixo à direita do mapa.
void desenhar_dirigindo( ImDrawList *dl, const ImVec2 &tela )
{
    estado_avisos &e = estado();
    e.dirigindo_desenhado = false;
    avatar &u = get_avatar();
    vehicle *veh = display::vehicle_driven( u );
    if( veh == nullptr ) {
        return;
    }
    map &here = get_map();
    const auto conv = []( int v ) {
        return static_cast<int>( std::lround( convert_velocity( v, VU_VEHICLE ) ) );
    };
    const int vel = conv( veh->velocity );
    const int alvo = conv( veh->cruise_velocity );
    const int segura = std::max( 1, conv( veh->safe_velocity( here ) ) );
    const int maxima = std::max( segura, conv( veh->max_velocity( here ) ) );
    const std::string unidade = velocity_units( VU_VEHICLE );
    const float esforco = veh->strain( here );
    const ImVec4 cor_vel = esforco <= 0.0f ? ui_estilo::aco.texto_claro : esforco <= 0.2f ?
                           ImVec4( 0.95f, 0.85f, 0.35f, 1.0f ) : esforco <= 0.4f ? ImVec4( 0.98f, 0.55f, 0.30f, 1.0f ) :
                           ImVec4( 0.95f, 0.30f, 0.28f, 1.0f );

    // Posição: canto de baixo à direita do mapa (acima da barra se encostar nela).
    float x_ini = 0.0f;
    float x_fim = tela.x;
    atalhos_ui::faixa_do_mapa( x_ini, x_fim );
    ImVec2 barra_min;
    ImVec2 barra_max;
    atalhos_ui::area_da_barra( barra_min, barra_max );
    const float largura = 430.0f;
    const float altura = 118.0f;
    const float x0 = std::max( x_ini + 12.0f, x_fim - 12.0f - largura );
    const bool bate = x0 < barra_max.x + 8.0f && x0 + largura > barra_min.x - 8.0f;
    const float base = bate ? barra_min.y - 8.0f : tela.y - 12.0f;
    const ImVec2 a( x0, base - altura );
    const ImVec2 b( a.x + largura, base );
    const bool sobre = mouse_em( a, b );
    const float alfa = sobre ? 1.0f : 0.86f;
    dl->AddRectFilled( a, b, ImGui::GetColorU32( com_alfa( ImVec4( ui_estilo::cor_cartao.x, ui_estilo::cor_cartao.y,
                       ui_estilo::cor_cartao.z, 0.95f ), alfa ) ), 12.0f );
    dl->AddRect( a, b, ImGui::GetColorU32( com_alfa( ui_estilo::aco.destaque_claro, alfa * 0.8f ) ), 12.0f );
    const float alt_txt = ImGui::GetTextLineHeight();

    // Velocímetro: meio círculo; trecho seguro em azul, acima disso em laranja.
    const ImVec2 c( a.x + 70.0f, a.y + 66.0f );
    const float r = 50.0f;
    const float ini = IM_PI;          // esquerda
    const float fim = 2.0f * IM_PI;   // direita (passando por cima)
    const auto ang = [&]( float frac ) {
        return ini + ( fim - ini ) * std::clamp( frac, 0.0f, 1.0f );
    };
    const float f_segura = static_cast<float>( segura ) / static_cast<float>( maxima );
    dl->PathArcTo( c, r, ini, fim, 40 );
    dl->PathStroke( ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 0, 8.0f );
    dl->PathArcTo( c, r, ini, ang( f_segura ), 40 );
    dl->PathStroke( ImGui::GetColorU32( com_alfa( ui_estilo::aco.destaque, alfa ) ), 0, 8.0f );
    dl->PathArcTo( c, r, ang( f_segura ), fim, 20 );
    dl->PathStroke( ImGui::GetColorU32( com_alfa( ImVec4( 0.60f, 0.30f, 0.20f, 1.0f ), alfa ) ), 0, 8.0f );
    // Marca do alvo (piloto automático).
    {
        const float t = ang( static_cast<float>( std::abs( alvo ) ) / static_cast<float>( maxima ) );
        const ImVec2 p1( c.x + std::cos( t ) * ( r - 9.0f ), c.y + std::sin( t ) * ( r - 9.0f ) );
        const ImVec2 p2( c.x + std::cos( t ) * ( r + 7.0f ), c.y + std::sin( t ) * ( r + 7.0f ) );
        dl->AddLine( p1, p2, ImGui::GetColorU32( ImVec4( 0.45f, 0.80f, 0.42f, alfa ) ), 3.0f );
    }
    // Ponteiro.
    {
        const float t = ang( static_cast<float>( std::abs( vel ) ) / static_cast<float>( maxima ) );
        const ImVec2 p( c.x + std::cos( t ) * ( r - 4.0f ), c.y + std::sin( t ) * ( r - 4.0f ) );
        dl->AddLine( c, p, ImGui::GetColorU32( com_alfa( cor_vel, alfa ) ), 2.5f );
        dl->AddCircleFilled( c, 4.0f, ImGui::GetColorU32( com_alfa( cor_vel, alfa ) ), 12 );
    }
    // Número grande da velocidade, embaixo do centro.
    {
        const std::string n = std::to_string( std::abs( vel ) );
        ImFont *fonte = ImGui::GetFont();
        const float tam = ImGui::GetFontSize() * 1.7f;
        const ImVec2 t = fonte->CalcTextSizeA( tam, FLT_MAX, 0.0f, n.c_str() );
        dl->AddText( fonte, tam, ImVec2( c.x - t.x * 0.5f, c.y + 4.0f ), ImGui::GetColorU32( com_alfa( cor_vel, alfa ) ),
                     n.c_str() );
        const std::string u2 = vel < 0 ? unidade + _d( " · ré" ) : unidade;
        const ImVec2 tu = ImGui::CalcTextSize( u2.c_str() );
        dl->AddText( ImVec2( c.x - tu.x * 0.5f, c.y + 4.0f + t.y ), ImGui::GetColorU32( com_alfa( ui_estilo::cor_suave,
                     alfa ) ), u2.c_str() );
    }

    // Coluna do meio: alvo, rumo e motor.
    float x = a.x + 140.0f;
    float y = a.y + 12.0f;
    const auto linha = [&]( const char *rot, const std::string & val, const ImVec4 & cor ) {
        dl->AddText( ImVec2( x, y ), ImGui::GetColorU32( com_alfa( ui_estilo::cor_suave, alfa ) ), rot );
        dl->AddText( ImVec2( x + 58.0f, y ), ImGui::GetColorU32( com_alfa( cor, alfa ) ), val.c_str() );
        y += alt_txt + 6.0f;
    };
    linha( _d( "Alvo" ), string_format( "%d %s", alvo, unidade ), ImVec4( 0.45f, 0.80f, 0.42f, 1.0f ) );
    linha( _d( "Segura" ), string_format( _d( "até %d %s" ), segura, unidade ), ui_estilo::cor_texto );
    // Rumo: seta girada + graus.
    {
        dl->AddText( ImVec2( x, y ), ImGui::GetColorU32( com_alfa( ui_estilo::cor_suave, alfa ) ), _d( "Rumo" ) );
        const float t = static_cast<float>( units::to_radians( veh->face.dir() ) );
        const ImVec2 cc( x + 66.0f, y + alt_txt * 0.5f );
        const ImVec2 d( std::cos( t ), std::sin( t ) );
        const ImVec2 n( -d.y, d.x );
        const ImU32 cor = ImGui::GetColorU32( com_alfa( ui_estilo::aco.texto_claro, alfa ) );
        dl->AddTriangleFilled( ImVec2( cc.x + d.x * 7.0f, cc.y + d.y * 7.0f ),
                               ImVec2( cc.x - d.x * 5.0f + n.x * 5.0f, cc.y - d.y * 5.0f + n.y * 5.0f ),
                               ImVec2( cc.x - d.x * 5.0f - n.x * 5.0f, cc.y - d.y * 5.0f - n.y * 5.0f ), cor );
        dl->AddText( ImVec2( x + 80.0f, y ), ImGui::GetColorU32( com_alfa( ui_estilo::cor_texto, alfa ) ),
                     veh->face.to_string_azimuth_from_north().c_str() );
        y += alt_txt + 6.0f;
    }
    linha( _d( "Motor" ), veh->engine_on ? std::string( _d( "ligado" ) ) : std::string( _d( "desligado" ) ),
           veh->engine_on ? ImVec4( 0.45f, 0.80f, 0.42f, 1.0f ) : ui_estilo::cor_falta );

    // Coluna da direita: combustível e bateria em barras.
    x = a.x + 285.0f;
    y = a.y + 12.0f;
    const float larg_barra = b.x - 14.0f - x;
    const auto barra = [&]( const char *rot, int pct, bool tem ) {
        dl->AddText( ImVec2( x, y ), ImGui::GetColorU32( com_alfa( ui_estilo::cor_suave, alfa ) ), rot );
        const std::string v = tem ? string_format( "%d%%", pct ) : std::string( "—" );
        const ImVec2 tv = ImGui::CalcTextSize( v.c_str() );
        const ImVec4 cor = !tem ? ui_estilo::cor_suave : pct < 10 ? ImVec4( 0.95f, 0.30f, 0.28f, 1.0f ) : pct < 25 ?
                           ui_estilo::cor_falta : ui_estilo::aco.destaque_claro;
        dl->AddText( ImVec2( b.x - 14.0f - tv.x, y ), ImGui::GetColorU32( com_alfa( cor, alfa ) ), v.c_str() );
        y += alt_txt + 3.0f;
        const ImVec2 ba( x, y );
        const ImVec2 bb( x + larg_barra, y + 6.0f );
        dl->AddRectFilled( ba, bb, ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 3.0f );
        if( tem && pct > 0 ) {
            dl->AddRectFilled( ba, ImVec2( x + larg_barra * std::min( 100, pct ) / 100.0f, bb.y ),
                               ImGui::GetColorU32( com_alfa( cor, alfa ) ), 3.0f );
        }
        y += 14.0f;
    };
    {
        const std::pair<std::string, nc_color> comb = display::vehicle_fuel_percent_text_color( u );
        int pct = 0;
        const bool tem = !comb.first.empty() && std::sscanf( comb.first.c_str(), "%d", &pct ) == 1;
        barra( _d( "Combustível" ), pct, tem );
        const std::pair<int, int> bat = veh->battery_power_level();
        const bool tem_bat = bat.second > 0;
        barra( _d( "Bateria" ), tem_bat ? static_cast<int>( 100LL * bat.first / bat.second ) : 0, tem_bat );
    }
    // Botão "Controles".
    {
        const char *texto = _d( "Controles  ^" );
        const ImVec2 t = ImGui::CalcTextSize( texto );
        e.controles_min = ImVec2( x, b.y - t.y - 16.0f );
        e.controles_max = ImVec2( b.x - 14.0f, b.y - 8.0f );
        const bool em_cima = mouse_em( e.controles_min, e.controles_max );
        dl->AddRectFilled( e.controles_min, e.controles_max, ImGui::GetColorU32( em_cima ? ui_estilo::aco.destaque_hover :
                           com_alfa( ui_estilo::aco.destaque, alfa ) ), ( e.controles_max.y - e.controles_min.y ) * 0.5f );
        dl->AddText( ImVec2( ( e.controles_min.x + e.controles_max.x - t.x ) * 0.5f, e.controles_min.y + 4.0f ),
                     ImGui::GetColorU32( ImVec4( 1.0f, 1.0f, 1.0f, alfa ) ), texto );
    }
    // Dica das teclas, embaixo do velocímetro.
    if( sobre ) {
        const char *dica = _d( "8 acelera · 2 freia · 4/6 vira" );
        dl->AddText( ImVec2( a.x + 12.0f, b.y - alt_txt - 4.0f ), ImGui::GetColorU32( ui_estilo::cor_suave ), dica );
    }
    e.dirigindo_min = a;
    e.dirigindo_max = b;
    e.dirigindo_desenhado = true;
}

// ---------- Cartão do mouse ----------

bool &visao_ligada_ref()
{
    static bool ligada = true;
    static bool carregado = false;
    if( !carregado ) {
        carregado = true;
        std::ifstream f( PATH_INFO::config_dir() + "nova_visao_mouse.txt" );
        std::string v;
        if( std::getline( f, v ) ) {
            ligada = v != "0";
        }
    }
    return ligada;
}

void desenhar_visao_mouse( ImDrawList *dl, const ImVec2 &tela )
{
    estado_avisos &e = estado();
    if( !e.casa_mouse || !visao_ligada_ref() ) {
        return;
    }
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    // Não aparece com o mouse em cima do quadro "Ao redor", da barra ou dos botões.
    if( ( e.quadro_desenhado && mouse_em( e.quadro_min, e.quadro_max ) ) ||
        ( e.dirigindo_desenhado && mouse_em( e.dirigindo_min, e.dirigindo_max ) ) ) {
        return;
    }
    {
        ImVec2 ba;
        ImVec2 bb;
        atalhos_ui::area_da_barra( ba, bb );
        if( mouse_em( ba, bb ) || mouse_em( e.botao_mais_min, e.botao_olho_max ) ) {
            return;
        }
    }
    map &here = get_map();
    avatar &u = get_avatar();
    const tripoint_bub_ms p = here.get_bub( *e.casa_mouse );
    if( !here.inbounds( p ) ) {
        return;
    }

    // Monta o conteúdo: título (o que mais importa), desenho e linhas "rótulo: valor".
    std::string titulo;
    ImVec4 cor_titulo = ui_estilo::cor_texto;
    std::string sprite_id;
    int sprite_tipo = 0;     // 0 nenhum, 1 monstro, 2 móvel, 3 terreno
    std::vector<std::pair<std::string, std::string>> linhas;
    std::string aviso;       // linha de destaque (perigo), em laranja

    if( !u.sees( here, p ) ) {
        titulo = _d( "Você não vê esta casa" );
        cor_titulo = ui_estilo::cor_suave;
    } else {
        const Creature *c = get_creature_tracker().creature_at( p, true );
        if( c != nullptr && u.sees( here, *c ) && c != &u ) {
            // Só o nome (sem o "O(A)" que a tradução põe na frente), com maiúscula.
            titulo = remove_color_tags( c->get_name() );
            if( !titulo.empty() && titulo[0] >= 'a' && titulo[0] <= 'z' ) {
                titulo[0] = static_cast<char>( titulo[0] - 'a' + 'A' );
            }
            const Creature::Attitude at = c->attitude_to( u );
            cor_titulo = at == Creature::Attitude::HOSTILE ? ui_estilo::cor_falta :
                         at == Creature::Attitude::FRIENDLY ? ui_estilo::verde.texto_claro : ui_estilo::cor_texto;
            if( const monster *m = c->as_monster() ) {
                sprite_id = m->type->id.str();
                sprite_tipo = 1;
            }
            linhas.emplace_back( _d( "Atitude" ), at == Creature::Attitude::HOSTILE ? _d( "hostil" ) :
                                 at == Creature::Attitude::FRIENDLY ? _d( "amigável" ) : _d( "neutro" ) );
        } else if( c == &u ) {
            titulo = _d( "Você" );
            cor_titulo = ui_estilo::turquesa.texto_claro;
        }
        if( here.has_furn( p ) ) {
            const std::string nome = remove_color_tags( here.furn( p )->name() );
            if( titulo.empty() ) {
                titulo = nome;
                sprite_id = here.furn( p ).id().str();
                sprite_tipo = 2;
            } else {
                linhas.emplace_back( _d( "Móvel" ), nome );
            }
        }
        const std::string chao = remove_color_tags( here.ter( p )->name() );
        if( titulo.empty() ) {
            titulo = chao;
            sprite_id = here.ter( p ).id().str();
            sprite_tipo = 3;
        } else {
            linhas.emplace_back( _d( "Chão" ), chao );
        }
        if( const optional_vpart_position vp = here.veh_at( p ) ) {
            linhas.emplace_back( _d( "Veículo" ), remove_color_tags( vp->vehicle().disp_name() ) );
        }
        const map_stack itens = here.i_at( p );
        if( !itens.empty() && here.accessible_items( p ) ) {
            const item &primeiro = *itens.begin();
            const int n = static_cast<int>( itens.size() );
            std::string v = remove_color_tags( primeiro.tname( 1, false ) );
            if( n > 1 ) {
                v += string_format( _d( " e mais %d" ), n - 1 );
            }
            linhas.emplace_back( _d( "Itens" ), v );
        }
        for( const auto &fd : here.field_at( p ) ) {
            if( fd.second.is_field_alive() ) {
                const std::string nome = remove_color_tags( fd.second.name() );
                if( !nome.empty() ) {
                    if( fd.second.is_dangerous() ) {
                        aviso = aviso.empty() ? nome : aviso + ", " + nome;
                    } else {
                        linhas.emplace_back( _d( "No ar" ), nome );
                    }
                }
            }
        }
        const trap &tr = here.tr_at( p );
        if( !tr.is_null() && tr.can_see( p, u ) && !tr.is_benign() ) {
            aviso = aviso.empty() ? _d( "armadilha: " ) + remove_color_tags( tr.name() ) :
                    aviso + _d( ", armadilha: " ) + remove_color_tags( tr.name() );
        }
        const int custo = here.move_cost( p );
        if( custo == 0 ) {
            linhas.emplace_back( _d( "Passagem" ), _d( "não dá para passar" ) );
        } else if( custo > 2 ) {
            // Custo normal é 2: 3 = 1,5× mais lento, 4 = 2×…
            std::string vezes = custo % 2 == 0 ? string_format( "%d", custo / 2 ) :
                                string_format( "%d,5", custo / 2 );
            linhas.emplace_back( _d( "Passagem" ), _d( "lenta (" ) + vezes + _d( "× o tempo)" ) );
        }
    }

    // Medidas.
    const float pad = 10.0f;
    const float lado_sprite = sprite_tipo != 0 ? 34.0f : 0.0f;
    const float largura = 270.0f;
    const float alt_txt = ImGui::GetTextLineHeight();
    const float x_texto_rel = pad + ( lado_sprite > 0.0f ? lado_sprite + 8.0f : 0.0f );
    const float larg_titulo = largura - x_texto_rel - pad;
    const ImVec2 t_titulo = ImGui::CalcTextSize( titulo.c_str(), nullptr, false, larg_titulo );
    float alt = pad + std::max( t_titulo.y, lado_sprite ) + 4.0f;
    alt += static_cast<float>( linhas.size() ) * ( alt_txt + 3.0f );
    const ImVec2 t_aviso = ImGui::CalcTextSize( aviso.c_str(), nullptr, false, largura - 2.0f * pad );
    if( !aviso.empty() ) {
        alt += t_aviso.y + 4.0f;
    }
    alt += pad;

    // Posição: ao lado do cursor, dentro do mapa (nunca por cima da coluna).
    float x_ini = 0.0f;
    float x_fim = tela.x;
    atalhos_ui::faixa_do_mapa( x_ini, x_fim );
    ImVec2 a( mouse.x + 22.0f, mouse.y + 18.0f );
    if( a.x + largura > x_fim - 8.0f ) {
        a.x = mouse.x - 22.0f - largura;
    }
    a.x = std::max( a.x, x_ini + 8.0f );
    if( a.y + alt > tela.y - 8.0f ) {
        a.y = mouse.y - 18.0f - alt;
    }
    a.y = std::max( a.y, 8.0f );
    const ImVec2 b( a.x + largura, a.y + alt );

    dl->AddRectFilled( a, b, ImGui::GetColorU32( ImVec4( ui_estilo::cor_cartao.x, ui_estilo::cor_cartao.y,
                       ui_estilo::cor_cartao.z, 0.95f ) ), 10.0f );
    dl->AddRect( a, b, ImGui::GetColorU32( ui_estilo::cor_borda ), 10.0f );
    float y = a.y + pad;
    if( sprite_tipo != 0 ) {
        const ImVec2 centro( a.x + pad + lado_sprite * 0.5f, y + lado_sprite * 0.5f );
        dl->AddRectFilled( ImVec2( centro.x - lado_sprite * 0.5f, centro.y - lado_sprite * 0.5f ),
                           ImVec2( centro.x + lado_sprite * 0.5f, centro.y + lado_sprite * 0.5f ),
                           ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 6.0f );
        if( sprite_tipo == 1 ) {
            ui_estilo::sprite_do_monstro( sprite_id, centro, lado_sprite - 4.0f, dl );
        } else {
            ui_estilo::sprite_do_mapa( sprite_id, sprite_tipo == 2, centro, lado_sprite - 4.0f, dl );
        }
    }
    const float y_titulo = y + std::max( 0.0f, ( lado_sprite - t_titulo.y ) * 0.5f );
    dl->AddText( nullptr, 0.0f, ImVec2( a.x + x_texto_rel, y_titulo ), ImGui::GetColorU32( cor_titulo ),
                 titulo.c_str(), nullptr, larg_titulo );
    y += std::max( t_titulo.y, lado_sprite ) + 4.0f;
    for( const auto &l : linhas ) {
        const std::string rot = l.first + ":";
        dl->AddText( ImVec2( a.x + pad, y ), ImGui::GetColorU32( ui_estilo::cor_suave ), rot.c_str() );
        const float x_val = a.x + pad + 70.0f;
        dl->PushClipRect( ImVec2( x_val, y ), ImVec2( b.x - pad, y + alt_txt + 2.0f ), true );
        ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_texto );
        ImGui::RenderTextEllipsis( dl, ImVec2( x_val, y ), ImVec2( b.x - pad, y + alt_txt ), b.x - pad, b.x - pad,
                                   l.second.c_str(), nullptr, nullptr );
        ImGui::PopStyleColor();
        dl->PopClipRect();
        y += alt_txt + 3.0f;
    }
    if( !aviso.empty() ) {
        dl->AddText( nullptr, 0.0f, ImVec2( a.x + pad, y + 2.0f ), ImGui::GetColorU32( ui_estilo::laranja.texto_claro ),
                     aviso.c_str(), nullptr, largura - 2.0f * pad );
    }
}

void desenhar_botoes( ImDrawList *dl )
{
    estado_avisos &e = estado();
    const float lado = 30.0f;
    float x_ini = 0.0f;
    float x_fim = 0.0f;
    atalhos_ui::faixa_do_mapa( x_ini, x_fim );
    const ImVec2 origem( x_ini + 12.0f, 12.0f );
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
    // Olho: liga/desliga o cartão do mouse. Riscado quando desligado.
    e.botao_olho_min = ImVec2( origem.x, origem.y + ( lado + 6.0f ) * 2.0f + 6.0f );
    e.botao_olho_max = ImVec2( origem.x + lado, e.botao_olho_min.y + lado );
    {
        const ImVec2 &a = e.botao_olho_min;
        const ImVec2 &b = e.botao_olho_max;
        const bool em_cima = mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y;
        dl->AddRectFilled( a, b, ImGui::GetColorU32( em_cima ? ui_estilo::cor_cartao_claro :
                           ImVec4( ui_estilo::cor_cartao.x, ui_estilo::cor_cartao.y, ui_estilo::cor_cartao.z, 0.85f ) ),
                           8.0f );
        dl->AddRect( a, b, ImGui::GetColorU32( ui_estilo::cor_borda ), 8.0f );
        const ImVec2 c( ( a.x + b.x ) * 0.5f, ( a.y + b.y ) * 0.5f );
        const bool ligado = visao_ligada_ref();
        const ImU32 cor = ImGui::GetColorU32( ligado ? ui_estilo::cor_texto : ui_estilo::cor_suave );
        const float rx = lado * 0.30f;
        const float ry = lado * 0.17f;
        dl->PathClear();
        for( int i = 0; i <= 24; ++i ) {
            const float t = static_cast<float>( i ) / 24.0f * 6.2831853f;
            dl->PathLineTo( ImVec2( c.x + rx * std::cos( t ), c.y + ry * std::sin( t ) ) );
        }
        dl->PathStroke( cor, ImDrawFlags_Closed, 1.6f );
        dl->AddCircleFilled( c, ry * 0.65f, cor, 12 );
        if( !ligado ) {
            dl->AddLine( ImVec2( c.x - rx, c.y + rx * 0.8f ), ImVec2( c.x + rx, c.y - rx * 0.8f ), cor, 2.0f );
        }
        if( em_cima ) {
            const char *dica = ligado ? _d( "Cartão do mouse: ligado (clique para desligar)" ) :
                               _d( "Cartão do mouse: desligado (clique para ligar)" );
            const ImVec2 t = ImGui::CalcTextSize( dica );
            const ImVec2 da( b.x + 8.0f, c.y - t.y * 0.5f - 5.0f );
            const ImVec2 db( da.x + t.x + 16.0f, da.y + t.y + 10.0f );
            dl->AddRectFilled( da, db, ImGui::GetColorU32( ui_estilo::cor_cartao ), 6.0f );
            dl->AddRect( da, db, ImGui::GetColorU32( ui_estilo::cor_borda ), 6.0f );
            dl->AddText( ImVec2( da.x + 8.0f, da.y + 5.0f ), ImGui::GetColorU32( ui_estilo::cor_texto ), dica );
        }
    }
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
    {
        // Quadro de teclas: abaixo do olho, acima do "Ao redor" (ou da barra / fim da tela).
        estado_avisos &e = estado();
        float x_ini = 0.0f;
        float x_fim = tela.x;
        atalhos_ui::faixa_do_mapa( x_ini, x_fim );
        const float x0 = x_ini + 12.0f;
        float base = tela.y - 12.0f;
        ImVec2 barra_min;
        ImVec2 barra_max;
        atalhos_ui::area_da_barra( barra_min, barra_max );
        if( barra_max.x > barra_min.x && x0 < barra_max.x + 8.0f && x0 + 260.0f > barra_min.x - 8.0f ) {
            base = barra_min.y - 8.0f;
        }
        if( e.quadro_desenhado ) {
            base = std::min( base, e.quadro_min.y - 10.0f );
        }
        teclas_ui::desenhar( dl, x0, e.botao_olho_max.y + 14.0f, base );
    }
    desenhar_dirigindo( dl, tela );
    desenhar_visao_mouse( dl, tela );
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

avisos_ui::clique_quadro avisos_ui::clique_ao_redor( const point &clique, bool direito )
{
    estado_avisos &e = estado();
    if( !e.quadro_desenhado || !dentro( clique, e.quadro_min, e.quadro_max ) ) {
        return clique_quadro::nada;
    }
    if( direito ) {
        // Botão direito numa linha: marca (ou desmarca) aquele tipo de item como lixo.
        for( const estado_avisos::linha_tela &l : e.linhas ) {
            if( l.de_colher && dentro( clique, l.min, l.max ) && l.indice < e.colher.size() ) {
                // Planta: esconde este tipo da seção "Para colher" (desfaz em config/nova_lixo.txt).
                marcas()["planta:" + e.colher[l.indice].id] = true;
                salvar_marcas();
                e.turno_chao = calendar::before_time_starts;
                return clique_quadro::recolher;
            }
            if( !l.de_colher && dentro( clique, l.min, l.max ) && l.indice < e.chao.size() ) {
                const estado_avisos::linha_chao &c = e.chao[l.indice];
                marcas()[c.tipo] = c.valor != estado_avisos::valor::lixo;
                salvar_marcas();
                e.turno_chao = calendar::before_time_starts;   // recalcula
                return clique_quadro::recolher;
            }
        }
        return clique_quadro::recolher;   // no quadro, mas fora das linhas: só engole o clique
    }
    if( e.recolhido ) {
        e.recolhido = false;
        return clique_quadro::recolher;
    }
    if( dentro( clique, e.recolher_min, e.recolher_max ) ) {
        e.recolhido = true;
        return clique_quadro::recolher;
    }
    for( const estado_avisos::linha_tela &l : e.linhas ) {
        if( !dentro( clique, l.min, l.max ) ) {
            continue;
        }
        if( l.de_colher && l.indice < e.colher.size() ) {
            e.casa_clicada = e.colher[l.indice].d;
            e.turno_chao = calendar::before_time_starts;   // a planta muda depois de colhida
            return clique_quadro::colher_na_casa;
        }
        if( !l.de_colher && l.indice < e.chao.size() ) {
            e.casa_clicada = e.chao[l.indice].d;
            return clique_quadro::pegar_na_casa;
        }
    }
    return clique_quadro::pegar_tudo;
}

point avisos_ui::casa_clicada()
{
    return estado().casa_clicada;
}

bool avisos_ui::mouse_sobre_quadro()
{
#if defined(TILES)
    // Também vale um quadro depois de sair, para ele voltar a ficar transparente.
    static bool antes = false;
    const estado_avisos &e = estado();
    const bool agora = ImGui::GetCurrentContext() != nullptr &&
                       ( ( e.quadro_desenhado && mouse_em( e.quadro_min, e.quadro_max ) ) ||
                         teclas_ui::mouse_sobre() ||
                         ( e.dirigindo_desenhado && mouse_em( e.dirigindo_min, e.dirigindo_max ) ) );
    const bool r = agora || antes;
    antes = agora;
    return r;
#else
    return false;
#endif
}

void avisos_ui::definir_casa_mouse( const std::optional<tripoint_bub_ms> &p )
{
    estado_avisos &e = estado();
    if( p ) {
        e.casa_mouse = get_map().get_abs( *p );
    } else {
        e.casa_mouse.reset();
    }
}

bool avisos_ui::visao_mouse_ligada()
{
    return visao_ligada_ref();
}

bool avisos_ui::clique_olho( const point &clique )
{
    const estado_avisos &e = estado();
    if( !e.botoes_desenhados || !dentro( clique, e.botao_olho_min, e.botao_olho_max ) ) {
        return false;
    }
    bool &ligada = visao_ligada_ref();
    ligada = !ligada;
    std::ofstream f( PATH_INFO::config_dir() + "nova_visao_mouse.txt" );
    f << ( ligada ? "1" : "0" ) << '\n';
    return true;
}

int avisos_ui::clique_dirigindo( const point &clique )
{
    const estado_avisos &e = estado();
    if( !e.dirigindo_desenhado || !dentro( clique, e.dirigindo_min, e.dirigindo_max ) ) {
        return 0;
    }
    return dentro( clique, e.controles_min, e.controles_max ) ? 2 : 1;
}
