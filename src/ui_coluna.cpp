#include "ui_coluna.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "color.h"
#include "coordinates.h"
#include "display.h"
#include "input_context.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "line.h"
#include "messages.h"
#include "move_mode.h"
#include "omdata.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "panels.h"
#include "path_info.h"
#include "sounds.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_atalhos.h"
#include "ui_manager.h"
#include "weather.h"
#include "weather_type.h"

static const efftype_id effect_bandaged( "bandaged" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_disinfected( "disinfected" );
static const efftype_id effect_infected( "infected" );

namespace
{

// ---------- Preferências (o que mostrar) ----------

enum class modo_cartao : int { sempre = 0, importa = 1, nunca = 2 };

struct def_cartao {
    const char *id;
    const char *nome;
    modo_cartao padrao;
    bool tem_importa;   // "só quando importa" faz sentido para este cartão?
};

const std::array<def_cartao, 10> cartoes = { {
        { "alertas", "Alertas (fome, sede, dor, frio…)", modo_cartao::importa, true },
        { "corpo", "Corpo, vigor e humor", modo_cartao::sempre, true },
        { "movimento", "Postura e movimento", modo_cartao::sempre, true },
        { "arma", "Arma na mão", modo_cartao::sempre, false },
        { "ambiente", "Hora, clima e lugar", modo_cartao::sempre, false },
        { "atributos", "Atributos (Força, Destreza, Inteligência, Percepção)", modo_cartao::importa, true },
        { "inimigos", "Inimigos à vista", modo_cartao::importa, true },
        { "sons", "Sons ouvidos (com a direção)", modo_cartao::importa, true },
        { "minimapa", "Minimapa", modo_cartao::sempre, false },
        { "mensagens", "Mensagens", modo_cartao::sempre, false },
    }
};

struct preferencias {
    bool ligada = true;
    std::map<std::string, modo_cartao> modos;
    bool carregadas = false;
};

preferencias &prefs()
{
    static preferencias p;
    return p;
}

std::string arquivo_prefs()
{
    return PATH_INFO::config_dir() + "nova_coluna.txt";
}

void carregar_prefs()
{
    preferencias &p = prefs();
    if( p.carregadas ) {
        return;
    }
    p.carregadas = true;
    for( const def_cartao &c : cartoes ) {
        p.modos[c.id] = c.padrao;
    }
    // Formato: uma linha "chave=valor" por preferência.
    read_from_file_optional( arquivo_prefs(), [&p]( std::istream & in ) {
        std::string linha;
        while( std::getline( in, linha ) ) {
            const size_t igual = linha.find( '=' );
            if( igual == std::string::npos ) {
                continue;
            }
            const std::string chave = linha.substr( 0, igual );
            const int valor = std::atoi( linha.substr( igual + 1 ).c_str() );
            if( chave == "ligada" ) {
                p.ligada = valor != 0;
            } else if( p.modos.count( chave ) > 0 && valor >= 0 && valor <= 2 ) {
                p.modos[chave] = static_cast<modo_cartao>( valor );
            }
        }
    } );
}

void salvar_prefs()
{
    const preferencias &p = prefs();
    write_to_file( arquivo_prefs(), [&p]( std::ostream & out ) {
        out << "ligada=" << ( p.ligada ? 1 : 0 ) << "\n";
        for( const auto &m : p.modos ) {
            out << m.first << "=" << static_cast<int>( m.second ) << "\n";
        }
    }, nullptr );
}

modo_cartao modo_de( const char *id )
{
    carregar_prefs();
    const auto it = prefs().modos.find( id );
    return it == prefs().modos.end() ? modo_cartao::sempre : it->second;
}

// Mostra o cartão? `importa` diz se ele tem algo relevante agora.
bool mostrar( const char *id, bool importa )
{
    const modo_cartao m = modo_de( id );
    return m == modo_cartao::sempre || ( m == modo_cartao::importa && importa );
}

// ---------- Estado da tela ----------

struct retangulo {
    ImVec2 a;
    ImVec2 b;
    bool contem( const ImVec2 &p ) const {
        return p.x >= a.x && p.x < b.x && p.y >= a.y && p.y < b.y;
    }
};

struct estado_coluna {
    retangulo area;
    retangulo botao_personalizar;
    std::vector<std::pair<retangulo, move_mode_id>> botoes_modo;
    retangulo botao_guardar;   // "Guardar" no cartão "Na mão" (deixar as mãos livres)
    bool desenhada = false;
    // Para saber se o personagem está andando ou parado.
    std::optional<tripoint_abs_ms> ultimo_lugar;
    time_point ultimo_turno = calendar::before_time_starts;
    bool andando = false;
};

estado_coluna &estado()
{
    static estado_coluna e;
    return e;
}

ImVec4 cor_de( nc_color c )
{
    return cataimgui::imvec4_from_color( c );
}

ImU32 u32( const ImVec4 &c, float alfa = 1.0f )
{
    return ImGui::GetColorU32( ImVec4( c.x, c.y, c.z, c.w * alfa ) );
}

const ImVec4 verde( 0.59f, 0.77f, 0.35f, 1.0f );
const ImVec4 amarelo( 0.94f, 0.62f, 0.15f, 1.0f );
const ImVec4 vermelho( 0.89f, 0.29f, 0.29f, 1.0f );

// Cor de 0 (péssimo) a 1 (ótimo): vermelho → amarelo → verde.
ImVec4 cor_saude( float f )
{
    f = std::clamp( f, 0.0f, 1.0f );
    if( f > 0.66f ) {
        return verde;
    }
    return f > 0.33f ? amarelo : vermelho;
}

// Escreve texto com quebra de linha; devolve a altura usada.
float texto( ImDrawList *dl, const ImVec2 &p, const ImVec4 &cor, const std::string &s, float largura )
{
    dl->AddText( ImGui::GetFont(), ImGui::GetFontSize(), p, u32( cor ), s.c_str(), nullptr, largura );
    return ImGui::CalcTextSize( s.c_str(), nullptr, false, largura ).y;
}

// Pílula colorida; devolve a largura.
float pilula( ImDrawList *dl, const ImVec2 &p, const std::string &s, const ImVec4 &cor )
{
    const ImVec2 t = ImGui::CalcTextSize( s.c_str() );
    const ImVec2 b( p.x + t.x + 16.0f, p.y + t.y + 4.0f );
    dl->AddRectFilled( p, b, u32( cor, 0.18f ), ( b.y - p.y ) * 0.5f );
    dl->AddText( ImVec2( p.x + 8.0f, p.y + 2.0f ), u32( cor ), s.c_str() );
    return b.x - p.x;
}

// Um cartão: fundo arredondado; o conteúdo é desenhado por `corpo`, que recebe
// o canto de cima à esquerda e a largura útil e devolve a altura usada.
template<typename F>
float cartao( ImDrawList *dl, float x, float y, float largura, F corpo )
{
    const float pad = 10.0f;
    dl->ChannelsSplit( 2 );
    dl->ChannelsSetCurrent( 1 );
    const float h = corpo( ImVec2( x + pad, y + pad ), largura - pad * 2.0f );
    dl->ChannelsSetCurrent( 0 );
    const ImVec2 a( x, y );
    const ImVec2 b( x + largura, y + h + pad * 2.0f );
    dl->AddRectFilled( a, b, u32( ui_estilo::cor_cartao ), 10.0f );
    dl->AddRect( a, b, u32( ui_estilo::cor_borda ), 10.0f );
    dl->ChannelsMerge();
    return h + pad * 2.0f;
}

// ---------- Figura do personagem (postura) ----------

enum class pose { parado, andando, correndo, agachado, sorrateiro, deitado, rastejando };

// Bonequinho de palitos (c = centro, h = altura). Coordenadas em frações de h:
// x para a direita (para onde ele anda), y para baixo; o chão fica em y = 0.44.
void figura( ImDrawList *dl, const ImVec2 &c, float h, pose p, const ImVec4 &cor )
{
    const ImU32 k = u32( cor );
    const ImU32 k_fraco = u32( cor, 0.45f );
    const float e = std::max( 2.0f, h * 0.06f );    // espessura
    const float r = h * 0.10f;                      // cabeça
    const auto P = [&]( float x, float y ) {
        return ImVec2( c.x + x * h, c.y + y * h );
    };
    // Linha com 2 ou 3 pontos (braço/perna com cotovelo/joelho).
    const auto L = [&]( std::initializer_list<ImVec2> pts ) {
        std::vector<ImVec2> v;
        for( const ImVec2 &q : pts ) {
            v.push_back( P( q.x, q.y ) );
        }
        dl->AddPolyline( v.data(), static_cast<int>( v.size() ), k, ImDrawFlags_None, e );
        for( const ImVec2 &q : v ) {
            dl->AddCircleFilled( q, e * 0.5f, k );   // juntas arredondadas
        }
    };
    const auto cabeca = [&]( float x, float y ) {
        dl->AddCircleFilled( P( x, y ), r, k );
    };
    // Risquinhos de movimento atrás do corpo.
    const auto rastro = [&]( float x, float y, int n ) {
        for( int i = 0; i < n; ++i ) {
            const float yy = y + static_cast<float>( i ) * 0.08f;
            dl->AddLine( P( x - 0.10f - i * 0.03f, yy ), P( x, yy ), k_fraco, e * 0.6f );
        }
    };
    switch( p ) {
        case pose::parado:
            // Em pé, reto, braços junto ao corpo, pés juntos.
            cabeca( 0.0f, -0.36f );
            L( { { 0.0f, -0.25f }, { 0.0f, 0.06f } } );
            L( { { 0.0f, -0.21f }, { -0.11f, -0.05f }, { -0.12f, 0.08f } } );
            L( { { 0.0f, -0.21f }, { 0.11f, -0.05f }, { 0.12f, 0.08f } } );
            L( { { 0.0f, 0.06f }, { -0.06f, 0.26f }, { -0.07f, 0.44f } } );
            L( { { 0.0f, 0.06f }, { 0.06f, 0.26f }, { 0.07f, 0.44f } } );
            break;
        case pose::andando:
            // Passo largo, braços balançando ao contrário das pernas.
            cabeca( 0.03f, -0.36f );
            L( { { 0.02f, -0.25f }, { 0.0f, 0.06f } } );
            L( { { 0.02f, -0.20f }, { 0.10f, -0.06f }, { 0.17f, 0.0f } } );
            L( { { 0.02f, -0.20f }, { -0.07f, -0.06f }, { -0.11f, 0.05f } } );
            L( { { 0.0f, 0.06f }, { 0.08f, 0.25f }, { 0.15f, 0.44f } } );
            L( { { 0.0f, 0.06f }, { -0.08f, 0.26f }, { -0.18f, 0.40f }, { -0.14f, 0.44f } } );
            break;
        case pose::correndo:
            // Inclinado para a frente, joelho da frente alto, perna de trás esticada.
            cabeca( 0.15f, -0.33f );
            L( { { 0.11f, -0.22f }, { -0.02f, 0.06f } } );
            L( { { 0.09f, -0.18f }, { 0.20f, -0.10f }, { 0.27f, -0.21f } } );
            L( { { 0.09f, -0.18f }, { -0.03f, -0.07f }, { -0.15f, -0.14f } } );
            L( { { -0.02f, 0.06f }, { 0.16f, 0.10f }, { 0.12f, 0.30f } } );
            L( { { -0.02f, 0.06f }, { -0.12f, 0.25f }, { -0.32f, 0.30f } } );
            rastro( -0.30f, -0.16f, 3 );
            break;
        case pose::agachado:
            // Abaixado no lugar: costas curvadas, joelhos dobrados, mãos nos joelhos.
            cabeca( 0.06f, -0.06f );
            L( { { 0.04f, 0.05f }, { -0.06f, 0.22f } } );
            L( { { 0.03f, 0.08f }, { 0.10f, 0.18f }, { 0.12f, 0.24f } } );
            L( { { -0.06f, 0.22f }, { 0.12f, 0.26f }, { 0.10f, 0.44f } } );
            L( { { -0.06f, 0.22f }, { 0.02f, 0.32f }, { -0.04f, 0.44f } } );
            break;
        case pose::sorrateiro:
            // Andando agachado, na ponta dos pés, braços à frente.
            cabeca( 0.13f, -0.08f );
            L( { { 0.10f, 0.03f }, { -0.06f, 0.20f } } );
            L( { { 0.08f, 0.06f }, { 0.20f, 0.10f }, { 0.27f, 0.05f } } );
            L( { { 0.06f, 0.07f }, { 0.12f, 0.18f }, { 0.20f, 0.18f } } );
            L( { { -0.06f, 0.20f }, { 0.12f, 0.27f }, { 0.16f, 0.43f } } );
            L( { { -0.06f, 0.20f }, { -0.18f, 0.32f }, { -0.27f, 0.42f } } );
            break;
        case pose::deitado:
            // Deitado de bruços, parado.
            cabeca( 0.34f, 0.32f );
            L( { { 0.22f, 0.37f }, { -0.10f, 0.39f } } );
            L( { { 0.18f, 0.38f }, { 0.28f, 0.44f } } );
            L( { { -0.10f, 0.39f }, { -0.44f, 0.38f } } );
            L( { { -0.10f, 0.39f }, { -0.42f, 0.44f } } );
            break;
        case pose::rastejando:
            // Se arrastando: cabeça erguida, um braço puxando à frente, um joelho dobrado.
            cabeca( 0.32f, 0.24f );
            L( { { 0.22f, 0.32f }, { -0.10f, 0.38f } } );
            L( { { 0.19f, 0.33f }, { 0.31f, 0.38f }, { 0.45f, 0.43f } } );
            L( { { 0.17f, 0.34f }, { 0.12f, 0.44f } } );
            L( { { -0.10f, 0.38f }, { -0.44f, 0.42f } } );
            L( { { -0.10f, 0.38f }, { -0.22f, 0.28f }, { -0.34f, 0.40f } } );
            rastro( -0.40f, 0.20f, 2 );
            break;
    }
}

// ---------- Cartões ----------

std::vector<std::pair<std::string, ImVec4>> alertas( const avatar &u )
{
    std::vector<std::pair<std::string, ImVec4>> r;
    const auto juntar = [&r]( const std::pair<std::string, nc_color> &tc ) {
        const std::string s = remove_color_tags( tc.first );
        // Verde quer dizer "tudo bem": não vira alerta.
        if( !s.empty() && tc.second != c_green && tc.second != c_light_green && tc.second != c_white ) {
            r.emplace_back( s, cor_de( tc.second ) );
        }
    };
    juntar( display::pain_text_color( u ) );
    juntar( display::hunger_text_color( u ) );
    juntar( display::thirst_text_color( u ) );
    juntar( display::sleepiness_text_color( u ) );
    juntar( display::temp_text_color( u, bodypart_str_id::NULL_ID() ) );
    if( u.weight_carried() > u.weight_capacity() ) {
        r.emplace_back( _d( "Carregando peso demais" ), vermelho );
    }
    return r;
}

float cartao_alertas( ImDrawList *dl, const ImVec2 &p, float largura, const avatar &u )
{
    const std::vector<std::pair<std::string, ImVec4>> lista = alertas( u );
    if( lista.empty() ) {
        texto( dl, p, ui_estilo::cor_suave, _d( "Tudo bem com você." ), largura );
        return ImGui::GetTextLineHeight();
    }
    float x = p.x;
    float y = p.y;
    const float alt = ImGui::GetTextLineHeight() + 4.0f;
    for( const auto &a : lista ) {
        const float w = ImGui::CalcTextSize( a.first.c_str() ).x + 16.0f;
        if( x > p.x && x + w > p.x + largura ) {
            x = p.x;
            y += alt + 6.0f;
        }
        x += pilula( dl, ImVec2( x, y ), a.first, a.second ) + 6.0f;
    }
    return y + alt - p.y;
}

struct parte_corpo {
    const char *id;
    float x, y, w, h;   // retângulo na silhueta (frações da altura)
};

const std::array<parte_corpo, 6> partes = { {
        { "head", -0.09f, 0.0f, 0.18f, 0.18f },
        { "torso", -0.12f, 0.20f, 0.24f, 0.34f },
        { "arm_r", -0.25f, 0.21f, 0.11f, 0.32f },   // direita do personagem = esquerda da tela
        { "arm_l", 0.14f, 0.21f, 0.11f, 0.32f },
        { "leg_r", -0.12f, 0.56f, 0.11f, 0.44f },
        { "leg_l", 0.01f, 0.56f, 0.11f, 0.44f },
    }
};

std::string estado_parte( const avatar &u, const bodypart_id &bp )
{
    std::vector<std::string> s;
    if( u.get_part_hp_cur( bp ) <= 0 ) {
        s.emplace_back( _d( "quebrado" ) );
    }
    if( u.has_effect( effect_bleed, bp.id() ) ) {
        s.emplace_back( _d( "sangrando" ) );
    }
    if( u.has_effect( effect_infected, bp.id() ) ) {
        s.emplace_back( _d( "infeccionado" ) );
    }
    if( u.has_effect( effect_bandaged, bp.id() ) ) {
        s.emplace_back( _d( "enfaixado" ) );
    }
    if( u.has_effect( effect_disinfected, bp.id() ) ) {
        s.emplace_back( _d( "desinfetado" ) );
    }
    std::string r;
    for( size_t i = 0; i < s.size(); ++i ) {
        r += ( i == 0 ? "" : ", " ) + s[i];
    }
    return r;
}

std::string humor_texto( int moral, ImVec4 &cor )
{
    if( moral >= 50 ) {
        cor = verde;
        return _d( "ótimo" );
    } else if( moral >= 10 ) {
        cor = verde;
        return _d( "bem" );
    } else if( moral > -10 ) {
        cor = ui_estilo::cor_texto;
        return "normal";
    } else if( moral > -50 ) {
        cor = amarelo;
        return _d( "triste" );
    }
    cor = vermelho;
    return _d( "péssimo" );
}

float barra( ImDrawList *dl, const ImVec2 &p, float largura, float f, const ImVec4 &cor )
{
    const float h = 6.0f;
    dl->AddRectFilled( p, ImVec2( p.x + largura, p.y + h ), u32( ui_estilo::cor_cartao_claro ), 3.0f );
    dl->AddRectFilled( p, ImVec2( p.x + largura * std::clamp( f, 0.0f, 1.0f ), p.y + h ), u32( cor ), 3.0f );
    return h;
}

float cartao_corpo( ImDrawList *dl, const ImVec2 &p, float largura, const avatar &u,
                    std::string &dica )
{
    const float h = 92.0f;
    const ImVec2 topo( p.x + 30.0f, p.y );
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    std::vector<std::string> feridas;
    for( const parte_corpo &pc : partes ) {
        const bodypart_id bp( pc.id );
        if( !bp.is_valid() || !u.has_part( bp ) ) {
            continue;
        }
        const int cur = u.get_part_hp_cur( bp );
        const int max = std::max( 1, u.get_part_hp_max( bp ) );
        const float f = static_cast<float>( cur ) / static_cast<float>( max );
        const ImVec2 a( topo.x + pc.x * h, topo.y + pc.y * h );
        const ImVec2 b( a.x + pc.w * h, a.y + pc.h * h - 2.0f );
        const std::string est = estado_parte( u, bp );
        const bool eh_cabeca = std::string( pc.id ) == "head";
        if( eh_cabeca ) {
            // Cabeça redonda; o resto em "cápsulas" arredondadas.
            const ImVec2 cc( ( a.x + b.x ) * 0.5f, ( a.y + b.y ) * 0.5f );
            const float raio = ( b.x - a.x ) * 0.5f;
            dl->AddCircleFilled( cc, raio, u32( cor_saude( f ) ) );
            if( !est.empty() ) {
                dl->AddCircle( cc, raio, u32( vermelho ), 0, 2.0f );
            }
        } else {
            const float arred = std::min( b.x - a.x, b.y - a.y ) * 0.45f;
            dl->AddRectFilled( a, b, u32( cor_saude( f ) ), arred );
            if( !est.empty() ) {
                // Lesão: contorno vermelho na parte.
                dl->AddRect( a, b, u32( vermelho ), arred, 0, 2.0f );
            }
        }
        const std::string nome = body_part_name_as_heading( bp, 1 );
        if( f < 0.999f || !est.empty() ) {
            feridas.push_back( string_format( "%s %d%%%s", nome, static_cast<int>( f * 100.0f ),
                                              est.empty() ? "" : " · " + est ) );
        }
        if( mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y ) {
            dica = string_format( _d( "%s: %d de %d%s" ), nome, cur, max, est.empty() ? "" : " (" + est + ")" );
        }
    }
    // À direita da silhueta: vigor, humor, velocidade e as partes feridas.
    const float x = p.x + 70.0f;
    const float w = largura - 70.0f;
    float y = p.y;
    const float lh = ImGui::GetTextLineHeight();
    const float vig = static_cast<float>( u.get_stamina() ) / std::max( 1, u.get_stamina_max() );
    texto( dl, ImVec2( x, y ), ui_estilo::cor_suave, _d( "Vigor" ), w );
    const std::string vp = string_format( "%d%%", static_cast<int>( vig * 100.0f ) );
    dl->AddText( ImVec2( x + w - ImGui::CalcTextSize( vp.c_str() ).x, y ), u32( ui_estilo::cor_texto ), vp.c_str() );
    y += lh + 2.0f;
    y += barra( dl, ImVec2( x, y ), w, vig, cor_saude( vig ) ) + 6.0f;
    ImVec4 cor_humor;
    const std::string humor = humor_texto( u.get_morale_level(), cor_humor );
    texto( dl, ImVec2( x, y ), ui_estilo::cor_suave, _d( "Humor" ), w );
    dl->AddText( ImVec2( x + w - ImGui::CalcTextSize( humor.c_str() ).x, y ), u32( cor_humor ), humor.c_str() );
    y += lh + 4.0f;
    const std::string vel = std::to_string( u.get_speed() );
    texto( dl, ImVec2( x, y ), ui_estilo::cor_suave, _d( "Velocidade" ), w );
    dl->AddText( ImVec2( x + w - ImGui::CalcTextSize( vel.c_str() ).x, y ),
                 u32( u.get_speed() < 100 ? amarelo : ui_estilo::cor_texto ), vel.c_str() );
    y += lh + 4.0f;
    // Partes feridas: as simples em duas colunas; as com lesão, uma por linha, em vermelho.
    std::vector<std::string> simples;
    std::vector<std::string> com_lesao;
    for( const std::string &f : feridas ) {
        ( f.find( " · " ) != std::string::npos ? com_lesao : simples ).push_back( f );
    }
    for( size_t i = 0; i < simples.size(); ++i ) {
        const bool duas = simples.size() > 2;
        const float cx = x + ( duas && i % 2 == 1 ? w * 0.5f : 0.0f );
        texto( dl, ImVec2( cx, y ), amarelo, simples[i], duas ? w * 0.5f - 4.0f : w );
        if( !duas || i % 2 == 1 || i + 1 == simples.size() ) {
            y += lh + 2.0f;
        }
    }
    for( const std::string &f : com_lesao ) {
        y += texto( dl, ImVec2( x, y ), vermelho, f, w ) + 2.0f;
    }
    return std::max( h, y - p.y );
}

float cartao_movimento( ImDrawList *dl, const ImVec2 &p, float largura, const avatar &u )
{
    estado_coluna &e = estado();
    const move_mode_id modo = u.current_movement_mode();
    const std::string id = modo.str();
    pose ps = pose::parado;
    std::string acao;
    if( id == "prone" ) {
        ps = e.andando ? pose::rastejando : pose::deitado;
        acao = e.andando ? _d( "Se arrastando" ) : _d( "Deitado" );
    } else if( id == "crouch" ) {
        ps = e.andando ? pose::sorrateiro : pose::agachado;
        acao = e.andando ? _d( "Andando agachado (sorrateiro)" ) : _d( "Agachado" );
    } else if( id == "run" ) {
        ps = e.andando ? pose::correndo : pose::parado;
        acao = e.andando ? _d( "Correndo" ) : _d( "Parado (pronto para correr)" );
    } else {
        ps = e.andando ? pose::andando : pose::parado;
        acao = e.andando ? _d( "Andando" ) : _d( "Parado" );
    }
    // Cor: correndo gasta vigor (laranja); vigor baixo fica vermelho.
    const float vig = static_cast<float>( u.get_stamina() ) / std::max( 1, u.get_stamina_max() );
    ImVec4 cor = ui_estilo::turquesa.destaque_claro;
    std::string aviso;
    if( vig < 0.25f ) {
        cor = vermelho;
        aviso = _d( "Sem fôlego: descanse ou ande mais devagar" );
    } else if( id == "run" ) {
        cor = amarelo;
        aviso = _d( "Correr gasta vigor rápido" );
    } else if( id == "crouch" || id == "prone" ) {
        aviso = _d( "Mais difícil de ser visto, porém mais lento" );
    }
    const float lado = 56.0f;
    dl->AddRectFilled( p, ImVec2( p.x + lado, p.y + lado ), u32( ui_estilo::cor_cartao_claro ), 8.0f );
    figura( dl, ImVec2( p.x + lado * 0.5f, p.y + lado * 0.48f ), lado * 0.86f, ps, cor );
    const float x = p.x + lado + 10.0f;
    const float w = largura - lado - 10.0f;
    float y = p.y;
    y += texto( dl, ImVec2( x, y ), cor, acao, w ) + 2.0f;
    if( !aviso.empty() ) {
        y += texto( dl, ImVec2( x, y ), ui_estilo::cor_suave, aviso, w ) + 2.0f;
    }
    y = std::max( y, p.y + lado ) + 8.0f;
    // Botões de modo: clicáveis; mostram a letra do menu de movimento.
    e.botoes_modo.clear();
    const std::array<std::pair<const char *, const char *>, 4> modos = { {
            { "walk", _d( "Andar" ) }, { "run", _d( "Correr" ) }, { "crouch", _d( "Agachar" ) }, { "prone", _d( "Deitar" ) }
        }
    };
    float bx = p.x;
    const float alt = ImGui::GetTextLineHeight() + 8.0f;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    for( const auto &m : modos ) {
        const move_mode_id mid( m.first );
        if( !mid.is_valid() ) {
            continue;
        }
        const std::string rot = string_format( "%s  %c", m.second, mid->letter() );
        const float bw = ImGui::CalcTextSize( rot.c_str() ).x + 16.0f;
        if( bx > p.x && bx + bw > p.x + largura ) {
            bx = p.x;
            y += alt + 4.0f;
        }
        const retangulo r{ ImVec2( bx, y ), ImVec2( bx + bw, y + alt ) };
        const bool atual = mid == modo;
        const bool sobre = r.contem( mouse );
        dl->AddRectFilled( r.a, r.b, u32( atual ? ui_estilo::turquesa.destaque :
                                          sobre ? ui_estilo::cor_cartao_claro : ui_estilo::cor_cartao ), alt * 0.5f );
        dl->AddRect( r.a, r.b, u32( ui_estilo::cor_borda ), alt * 0.5f );
        dl->AddText( ImVec2( bx + 8.0f, y + 4.0f ), u32( atual ? ImVec4( 1, 1, 1, 1 ) : ui_estilo::cor_texto ),
                     rot.c_str() );
        e.botoes_modo.emplace_back( r, mid );
        bx += bw + 6.0f;
    }
    y += alt + 6.0f;
    y += texto( dl, ImVec2( p.x, y ), ui_estilo::cor_suave,
                _d( "Teclado: \" abre o menu de movimento; depois a letra." ), largura );
    return y - p.y;
}

float cartao_arma( ImDrawList *dl, const ImVec2 &p, float largura, const avatar &u )
{
    const item_location arma = const_cast<avatar &>( u ).get_wielded_item();
    const float lado = 24.0f;
    std::string nome = _d( "mãos vazias" );
    if( arma ) {
        nome = remove_color_tags( arma->tname() );
        const std::string variante = arma->has_itype_variant() ? arma->itype_variant().id : std::string();
        ui_estilo::sprite_do_tipo( arma->typeId().str(), variante, ImVec2( p.x + lado * 0.5f,
                                   p.y + lado * 0.5f ), lado, dl );
    }
    texto( dl, ImVec2( p.x + lado + 8.0f, p.y ), ui_estilo::cor_suave, _d( "Na mão" ), largura );
    const float lh = ImGui::GetTextLineHeight();
    float larg_nome = largura - lado - 8.0f;
    estado().botao_guardar = retangulo{ ImVec2( -1, -1 ), ImVec2( -1, -1 ) };
    if( arma ) {
        // Botão para deixar as mãos livres (guarda numa bolsa; se não couber, o jogo pergunta).
        const char *rot = _d( "Guardar" );
        const ImVec2 t = ImGui::CalcTextSize( rot );
        const ImVec2 a( p.x + largura - t.x - 16.0f, p.y + 2.0f );
        const retangulo r{ a, ImVec2( a.x + t.x + 16.0f, a.y + t.y + 8.0f ) };
        const bool sobre = r.contem( ImGui::GetIO().MousePos );
        dl->AddRectFilled( r.a, r.b, u32( sobre ? ui_estilo::cor_cartao_claro : ui_estilo::cor_cartao ),
                           ( r.b.y - r.a.y ) * 0.5f );
        dl->AddRect( r.a, r.b, u32( ui_estilo::cor_borda ), ( r.b.y - r.a.y ) * 0.5f );
        dl->AddText( ImVec2( a.x + 8.0f, a.y + 4.0f ), u32( ui_estilo::cor_texto ), rot );
        estado().botao_guardar = r;
        larg_nome -= t.x + 22.0f;
    }
    const float h = texto( dl, ImVec2( p.x + lado + 8.0f, p.y + lh ), ui_estilo::cor_texto, nome,
                           larg_nome );
    return std::max( lado, lh + h );
}

float cartao_ambiente( ImDrawList *dl, const ImVec2 &p, float largura, const avatar &u )
{
    float y = p.y;
    const std::string hora = remove_color_tags( display::time_string( u ) );
    const std::string data = remove_color_tags( display::date_string() );
    y += texto( dl, ImVec2( p.x, y ), ui_estilo::cor_texto, hora + "  ·  " + data, largura ) + 3.0f;
    const weather_manager &clima = get_weather();
    std::string linha = clima.weather_id.is_valid() ? clima.weather_id->name.translated() : std::string();
    const std::string temp = remove_color_tags( display::get_temp( u ) );
    // Sem termômetro o jogo mostra "-": aí não mostramos nada.
    if( !temp.empty() && temp.find_first_not_of( " -" ) != std::string::npos ) {
        linha += "  ·  " + temp;
    }
    if( !linha.empty() ) {
        y += texto( dl, ImVec2( p.x, y ), cor_de( clima.weather_id.is_valid() ? clima.weather_id->color : c_white ),
                    linha, largura ) + 3.0f;
    }
    const tripoint_abs_omt omt = u.pos_abs_omt();
    const std::string lugar = remove_color_tags( overmap_buffer.ter( omt )->get_name(
                                  om_vision_level::full ) );
    y += texto( dl, ImVec2( p.x, y ), ui_estilo::cor_suave, lugar, largura );
    return y - p.y;
}

bool atributos_alterados( const avatar &u )
{
    return u.get_str() != u.get_str_base() || u.get_dex() != u.get_dex_base() ||
           u.get_int() != u.get_int_base() || u.get_per() != u.get_per_base();
}

float cartao_atributos( ImDrawList *dl, const ImVec2 &p, float largura, const avatar &u )
{
    const std::array<std::tuple<const char *, int, int>, 4> at = { {
            { _d( "Força" ), u.get_str(), u.get_str_base() }, { _d( "Destreza" ), u.get_dex(), u.get_dex_base() },
            { _d( "Inteligência" ), u.get_int(), u.get_int_base() }, { _d( "Percepção" ), u.get_per(), u.get_per_base() }
        }
    };
    const float col = largura * 0.5f;
    const float lh = ImGui::GetTextLineHeight() + 3.0f;
    for( size_t i = 0; i < at.size(); ++i ) {
        const float x = p.x + ( i % 2 ) * col;
        const float y = p.y + static_cast<float>( i / 2 ) * lh;
        const int atual = std::get<1>( at[i] );
        const int base = std::get<2>( at[i] );
        dl->AddText( ImVec2( x, y ), u32( ui_estilo::cor_suave ), std::get<0>( at[i] ) );
        std::string v = std::to_string( atual );
        if( atual != base ) {
            v += string_format( " (%+d)", atual - base );
        }
        const ImVec4 c = atual < base ? vermelho : atual > base ? verde : ui_estilo::cor_texto;
        dl->AddText( ImVec2( x + col - 12.0f - ImGui::CalcTextSize( v.c_str() ).x, y ), u32( c ), v.c_str() );
    }
    return lh * 2.0f;
}

std::vector<Creature *> inimigos( const avatar &u )
{
    std::vector<Creature *> r;
    for( Creature *c : u.get_visible_creatures( 60 ) ) {
        if( c != nullptr && c->attitude_to( u ) == Creature::Attitude::HOSTILE ) {
            r.push_back( c );
        }
    }
    std::sort( r.begin(), r.end(), [&u]( const Creature * a, const Creature * b ) {
        return rl_dist( u.pos_bub(), a->pos_bub() ) < rl_dist( u.pos_bub(), b->pos_bub() );
    } );
    return r;
}

float cartao_inimigos( ImDrawList *dl, const ImVec2 &p, float largura, const avatar &u )
{
    const std::vector<Creature *> lista = inimigos( u );
    if( lista.empty() ) {
        texto( dl, p, ui_estilo::cor_suave, _d( "Nenhum inimigo à vista." ), largura );
        return ImGui::GetTextLineHeight();
    }
    float y = p.y;
    texto( dl, ImVec2( p.x, y ), vermelho, string_format( _d( "Inimigos à vista: %d" ), static_cast<int>( lista.size() ) ),
           largura );
    y += ImGui::GetTextLineHeight() + 4.0f;
    for( size_t i = 0; i < std::min<size_t>( lista.size(), 4 ); ++i ) {
        const Creature *c = lista[i];
        const int dist = rl_dist( u.pos_bub(), c->pos_bub() );
        const std::string dir = direction_name( direction_from( u.pos_bub().raw(), c->pos_bub().raw() ) );
        const std::string s = string_format( _d( "%s  ·  %d casas, %s" ), remove_color_tags( c->get_name() ), dist, dir );
        y += texto( dl, ImVec2( p.x, y ), ui_estilo::cor_texto, s, largura ) + 2.0f;
    }
    return y - p.y;
}

float cartao_minimapa( ImDrawList *dl, const ImVec2 &p, float largura, const avatar &u )
{
    // Cada quadradinho é um "pedaço" do mapa-múndi; cor do terreno, você no meio.
    const int raio = 5;
    const float lado = std::floor( std::min( 20.0f, largura / ( raio * 2 + 1 ) ) );
    const float total = lado * ( raio * 2 + 1 );
    const float x0 = p.x + ( largura - total ) * 0.5f;
    const tripoint_abs_omt centro = u.pos_abs_omt();
    for( int dy = -raio; dy <= raio; ++dy ) {
        for( int dx = -raio; dx <= raio; ++dx ) {
            const tripoint_abs_omt q = centro + tripoint_rel_omt( dx, dy, 0 );
            const ImVec2 a( x0 + ( dx + raio ) * lado, p.y + ( dy + raio ) * lado );
            const ImVec2 b( a.x + lado - 1.0f, a.y + lado - 1.0f );
            const om_vision_level visto = overmap_buffer.seen( q );
            if( visto == om_vision_level::unseen ) {
                dl->AddRectFilled( a, b, u32( ui_estilo::cor_cartao_claro, 0.5f ) );
                continue;
            }
            // Desenho do mapa-múndi do tileset (UltiCa); sem desenho, a cor do terreno.
            if( !ui_estilo::sprite_do_mapa_mundi( q, a, ImVec2( b.x + 1.0f, b.y + 1.0f ), dl ) ) {
                const nc_color cor = overmap_buffer.ter( q )->get_color( visto );
                dl->AddRectFilled( a, b, u32( cor_de( cor ), 0.85f ) );
            }
        }
    }
    // Você.
    const ImVec2 c( x0 + ( raio + 0.5f ) * lado, p.y + ( raio + 0.5f ) * lado );
    dl->AddCircleFilled( c, lado * 0.38f, u32( ImVec4( 1, 1, 1, 1 ) ) );
    dl->AddCircle( c, lado * 0.38f, u32( ui_estilo::turquesa.destaque ), 0, 2.0f );
    return total;
}

// Sons ouvidos há pouco, com uma setinha apontando de onde vieram.
std::vector<const sounds::som_ouvido *> sons_recentes( const avatar &u )
{
    std::vector<const sounds::som_ouvido *> r;
    const std::vector<sounds::som_ouvido> &todos = sounds::sons_ouvidos();
    for( auto it = todos.rbegin(); it != todos.rend() && r.size() < 5; ++it ) {
        if( calendar::turn - it->quando <= 5_minutes && it->onde.z() == u.pos_abs().z() ) {
            r.push_back( &*it );
        }
    }
    return r;
}

float cartao_sons( ImDrawList *dl, const ImVec2 &p, float largura, const avatar &u )
{
    const std::vector<const sounds::som_ouvido *> lista = sons_recentes( u );
    if( lista.empty() ) {
        texto( dl, p, ui_estilo::cor_suave, _d( "Nenhum som por perto." ), largura );
        return ImGui::GetTextLineHeight();
    }
    float y = p.y;
    texto( dl, ImVec2( p.x, y ), ui_estilo::cor_suave, _d( "Sons" ), largura );
    y += ImGui::GetTextLineHeight() + 4.0f;
    const float lh = ImGui::GetTextLineHeight();
    for( const sounds::som_ouvido *s : lista ) {
        const tripoint_abs_ms eu = u.pos_abs();
        const float dx = static_cast<float>( s->onde.x() - eu.x() );
        const float dy = static_cast<float>( s->onde.y() - eu.y() );
        const int dist = rl_dist( eu, s->onde );
        const int idade = to_turns<int>( calendar::turn - s->quando );
        // Recentes em destaque; os antigos vão apagando.
        const float forca = idade <= 2 ? 1.0f : idade <= 30 ? 0.8f : 0.55f;
        const ImVec4 cor_base = s->alerta ? ImVec4( 1.0f, 0.62f, 0.35f, 1.0f ) : ui_estilo::cor_texto;
        const ImVec4 cor( cor_base.x, cor_base.y, cor_base.z, forca );
        // Bússola: círculo com a seta para o lado do som.
        const float r = lh * 0.55f;
        const ImVec2 c( p.x + r + 1.0f, y + lh * 0.5f + 1.0f );
        dl->AddCircleFilled( c, r, u32( ui_estilo::cor_cartao_claro ) );
        if( dist > 0 ) {
            const float len = std::sqrt( dx * dx + dy * dy );
            const ImVec2 d( dx / len, dy / len );
            const ImVec2 n( -d.y, d.x );
            const ImVec2 ponta( c.x + d.x * r * 0.85f, c.y + d.y * r * 0.85f );
            const ImVec2 base( c.x - d.x * r * 0.45f, c.y - d.y * r * 0.45f );
            dl->AddTriangleFilled( ponta, ImVec2( base.x + n.x * r * 0.5f, base.y + n.y * r * 0.5f ),
                                   ImVec2( base.x - n.x * r * 0.5f, base.y - n.y * r * 0.5f ), u32( cor ) );
        } else {
            dl->AddCircleFilled( c, r * 0.3f, u32( cor ) );
        }
        const float tx = p.x + r * 2.0f + 8.0f;
        std::string desc = remove_color_tags( s->descricao );
        while( !desc.empty() && ( desc.back() == '.' || desc.back() == '!' ) ) {
            desc.pop_back();
        }
        if( !desc.empty() ) {
            desc = uppercase_first_letter( desc );
        }
        if( s->vezes > 1 ) {
            desc += string_format( "  ×%d", s->vezes );
        }
        const float h1 = texto( dl, ImVec2( tx, y ), cor, desc, largura - ( tx - p.x ) );
        std::string quando = idade <= 1 ? std::string( _d( "agora" ) ) : idade < 60 ? string_format( _d( "há %ds" ), idade ) :
                             string_format( _d( "há %d min" ), idade / 60 );
        std::string onde = dist == 0 ? std::string( _d( "aqui" ) ) : string_format( _d( "%d casas, %s" ), dist,
                           direction_name( direction_from( eu.raw(), s->onde.raw() ) ) );
        const float h2 = texto( dl, ImVec2( tx, y + h1 ), ui_estilo::cor_suave, onde + "  ·  " + quando,
                                largura - ( tx - p.x ) );
        y += h1 + h2 + 4.0f;
    }
    return y - p.y;
}

// Mensagens recentes (as repetidas viram uma só, com ×N), de baixo para cima.
float cartao_mensagens( ImDrawList *dl, const ImVec2 &p, float largura, float altura_max )
{
    const std::vector<std::pair<std::string, std::string>> msgs = Messages::recent_messages( 40 );
    std::vector<std::pair<std::string, int>> juntas;
    for( const auto &m : msgs ) {
        const std::string s = remove_color_tags( m.second );
        if( !juntas.empty() && juntas.back().first == s ) {
            ++juntas.back().second;
        } else {
            juntas.emplace_back( s, 1 );
        }
    }
    // Do fim para o começo, até encher a altura.
    std::vector<std::pair<std::string, float>> mostrar_lista;
    float usado = ImGui::GetTextLineHeight() + 4.0f;
    for( auto it = juntas.rbegin(); it != juntas.rend(); ++it ) {
        const std::string s = it->second > 1 ? string_format( "%s  ×%d", it->first, it->second ) : it->first;
        const float h = ImGui::CalcTextSize( s.c_str(), nullptr, false, largura ).y + 3.0f;
        if( usado + h > altura_max ) {
            break;
        }
        usado += h;
        mostrar_lista.emplace_back( s, h );
    }
    float y = p.y;
    texto( dl, ImVec2( p.x, y ), ui_estilo::cor_suave, _d( "Mensagens" ), largura );
    y += ImGui::GetTextLineHeight() + 4.0f;
    for( auto it = mostrar_lista.rbegin(); it != mostrar_lista.rend(); ++it ) {
        // A mais nova em destaque; as antigas mais apagadas.
        const bool nova = it == mostrar_lista.rbegin() + ( mostrar_lista.size() - 1 );
        texto( dl, ImVec2( p.x, y ), nova ? ui_estilo::cor_texto : ui_estilo::cor_suave, it->first, largura );
        y += it->second;
    }
    return y - p.y;
}

// ---------- Janela "Personalizar" ----------

class janela_personalizar : public cataimgui::window
{
    public:
        janela_personalizar() : cataimgui::window( _d( "Personalizar a coluna" ), ImGuiWindowFlags_NoCollapse |
                    ImGuiWindowFlags_AlwaysAutoResize ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "QUIT" );
            ctxt.register_action( "CONFIRM" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
        }
        input_context ctxt;
        bool fechar = false;

        void draw() override {
            const ui_estilo::escopo estilo( ui_estilo::turquesa );
            cataimgui::window::draw();
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, -1.0f, -1.0f };
        }

        void draw_controls() override {
            preferencias &p = prefs();
            ui_estilo::suave( _d( "Escolha o que aparece na coluna da direita." ) );
            ImGui::Spacing();
            if( ImGui::Checkbox( _d( "Usar a coluna nova (desligue para voltar à barra antiga)" ), &p.ligada ) ) {
                salvar_prefs();
            }
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            if( ImGui::BeginTable( "cartoes", 4, ImGuiTableFlags_SizingFixedFit ) ) {
                ImGui::TableSetupColumn( _d( "Cartão" ) );
                ImGui::TableSetupColumn( _d( "Sempre" ) );
                ImGui::TableSetupColumn( _d( "Só quando importa" ) );
                ImGui::TableSetupColumn( _d( "Nunca" ) );
                ImGui::TableHeadersRow();
                for( const def_cartao &c : cartoes ) {
                    ImGui::PushID( c.id );
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex( 0 );
                    ImGui::TextUnformatted( _d( c.nome ) );
                    int atual = static_cast<int>( p.modos[c.id] );
                    for( int m = 0; m < 3; ++m ) {
                        ImGui::TableSetColumnIndex( m + 1 );
                        ImGui::PushID( m );
                        if( m == 1 && !c.tem_importa ) {
                            ImGui::TextDisabled( "—" );
                        } else if( ImGui::RadioButton( "##m", atual == m ) ) {
                            p.modos[c.id] = static_cast<modo_cartao>( m );
                            salvar_prefs();
                        }
                        ImGui::PopID();
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::Spacing();
            ui_estilo::suave( _d( "\"Só quando importa\": o cartão aparece só quando há algo para ver" ) );
            ui_estilo::suave( _d( "(um alerta, uma lesão, um inimigo, um atributo alterado…)." ) );
            ImGui::Spacing();
            if( ui_estilo::botao_principal( _d( "Pronto" ), ui_estilo::turquesa ) ) {
                fechar = true;
            }
        }
};

void abrir_personalizar()
{
    carregar_prefs();
    janela_personalizar janela;
    while( true ) {
        ui_manager::redraw();
        if( janela.fechar ) {
            break;
        }
        const std::string acao = janela.ctxt.handle_input();
        if( janela.fechar || !janela.get_is_open() || acao == "QUIT" ) {
            break;
        }
    }
}

} // namespace

bool coluna_ui::ativa()
{
#if defined(TILES)
    carregar_prefs();
    return prefs().ligada;
#else
    return false;
#endif
}

bool coluna_ui::area_livre( float &x0, float &x1 )
{
#if defined(TILES)
    if( !ativa() || ImGui::GetCurrentContext() == nullptr || TERMX <= 0 ) {
        return false;
    }
    panel_manager &mgr = panel_manager::get_manager();
    const bool direita = get_option<std::string>( "SIDEBAR_POSITION" ) == "right";
    const int largura_cols = direita ? mgr.get_width_right() : mgr.get_width_left();
    if( largura_cols <= 0 ) {
        return false;
    }
    const float tela = ImGui::GetIO().DisplaySize.x;
    const float coluna = largura_cols * tela / static_cast<float>( TERMX );
    x0 = direita ? 0.0f : coluna;
    x1 = direita ? tela - coluna : tela;
    return x1 - x0 > 200.0f;
#else
    static_cast<void>( x0 );
    static_cast<void>( x1 );
    return false;
#endif
}

void coluna_ui::desenhar()
{
#if defined(TILES)
    estado_coluna &e = estado();
    e.desenhada = false;
    if( !ativa() || ImGui::GetCurrentContext() == nullptr ) {
        return;
    }
    panel_manager &mgr = panel_manager::get_manager();
    const bool direita = get_option<std::string>( "SIDEBAR_POSITION" ) == "right";
    const int largura_cols = direita ? mgr.get_width_right() : mgr.get_width_left();
    if( largura_cols <= 0 || TERMX <= 0 ) {
        return;
    }
    const ImVec2 tela = ImGui::GetIO().DisplaySize;
    const float px_por_col = tela.x / static_cast<float>( TERMX );
    const float x0 = direita ? tela.x - largura_cols * px_por_col : 0.0f;
    const float x1 = direita ? tela.x : largura_cols * px_por_col;
    e.area = { ImVec2( x0, 0.0f ), ImVec2( x1, tela.y ) };
    e.desenhada = true;

    avatar &u = get_avatar();
    // Andando ou parado: compara o lugar a cada turno novo.
    if( calendar::turn != e.ultimo_turno ) {
        e.andando = e.ultimo_lugar && *e.ultimo_lugar != u.pos_abs();
        e.ultimo_lugar = u.pos_abs();
        e.ultimo_turno = calendar::turn;
    }

    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    dl->AddRectFilled( e.area.a, e.area.b, u32( ImVec4( 0.09f, 0.10f, 0.11f, 1.0f ) ) );
    const float margem = 8.0f;
    const float x = x0 + margem;
    const float w = ( x1 - x0 ) - margem * 2.0f;
    float y = margem;
    std::string dica;

    // Cabeçalho: nome e "Personalizar".
    {
        const std::string nome = u.get_name();
        dl->AddText( ImVec2( x + 4.0f, y + 4.0f ), u32( ui_estilo::turquesa.texto_claro ), nome.c_str() );
        const char *rot = _d( "Personalizar" );
        const ImVec2 t = ImGui::CalcTextSize( rot );
        const retangulo r{ ImVec2( x + w - t.x - 16.0f, y ), ImVec2( x + w, y + t.y + 8.0f ) };
        const bool sobre = r.contem( ImGui::GetIO().MousePos );
        dl->AddRectFilled( r.a, r.b, u32( sobre ? ui_estilo::cor_cartao_claro : ui_estilo::cor_cartao ),
                           ( r.b.y - r.a.y ) * 0.5f );
        dl->AddRect( r.a, r.b, u32( ui_estilo::cor_borda ), ( r.b.y - r.a.y ) * 0.5f );
        dl->AddText( ImVec2( r.a.x + 8.0f, r.a.y + 4.0f ), u32( ui_estilo::cor_suave ), rot );
        e.botao_personalizar = r;
        y += t.y + 16.0f;
    }
    const float vao = 8.0f;
    if( mostrar( "alertas", !alertas( u ).empty() ) ) {
        y += cartao( dl, x, y, w, [&]( const ImVec2 & p, float lw ) {
            return cartao_alertas( dl, p, lw, u );
        } ) + vao;
    }
    bool corpo_importa = false;
    for( const parte_corpo &pc : partes ) {
        const bodypart_id bp( pc.id );
        if( bp.is_valid() && u.has_part( bp ) &&
            ( u.get_part_hp_cur( bp ) < u.get_part_hp_max( bp ) || !estado_parte( u, bp ).empty() ) ) {
            corpo_importa = true;
        }
    }
    corpo_importa = corpo_importa || u.get_stamina() < u.get_stamina_max() || u.get_morale_level() < -10;
    if( mostrar( "corpo", corpo_importa ) ) {
        y += cartao( dl, x, y, w, [&]( const ImVec2 & p, float lw ) {
            return cartao_corpo( dl, p, lw, u, dica );
        } ) + vao;
    }
    if( mostrar( "movimento", u.current_movement_mode().str() != "walk" || e.andando ) ) {
        y += cartao( dl, x, y, w, [&]( const ImVec2 & p, float lw ) {
            return cartao_movimento( dl, p, lw, u );
        } ) + vao;
    } else {
        e.botoes_modo.clear();
    }
    if( mostrar( "arma", true ) ) {
        y += cartao( dl, x, y, w, [&]( const ImVec2 & p, float lw ) {
            return cartao_arma( dl, p, lw, u );
        } ) + vao;
    }
    if( mostrar( "ambiente", true ) ) {
        y += cartao( dl, x, y, w, [&]( const ImVec2 & p, float lw ) {
            return cartao_ambiente( dl, p, lw, u );
        } ) + vao;
    }
    if( mostrar( "atributos", atributos_alterados( u ) ) ) {
        y += cartao( dl, x, y, w, [&]( const ImVec2 & p, float lw ) {
            return cartao_atributos( dl, p, lw, u );
        } ) + vao;
    }
    if( mostrar( "minimapa", true ) ) {
        y += cartao( dl, x, y, w, [&]( const ImVec2 & p, float lw ) {
            return cartao_minimapa( dl, p, lw, u );
        } ) + vao;
    }
    // Sons ouvidos (setinha para o lado de onde vieram).
    {
        bool som_recente = false;
        for( const sounds::som_ouvido *so : sons_recentes( u ) ) {
            som_recente = som_recente || calendar::turn - so->quando <= 1_minutes;
        }
        if( mostrar( "sons", som_recente ) ) {
            y += cartao( dl, x, y, w, [&]( const ImVec2 & p, float lw ) {
                return cartao_sons( dl, p, lw, u );
            } ) + vao;
        }
    }
    // Inimigos logo acima das mensagens: quando o cartão aparece ou cresce, só as
    // mensagens encolhem; os cartões de cima não saem do lugar.
    if( mostrar( "inimigos", !inimigos( u ).empty() ) ) {
        y += cartao( dl, x, y, w, [&]( const ImVec2 & p, float lw ) {
            return cartao_inimigos( dl, p, lw, u );
        } ) + vao;
    }
    // Mensagens: ocupam o que sobrar até o fim da tela.
    const float sobra = tela.y - y - margem - 20.0f;
    if( mostrar( "mensagens", true ) && sobra > ImGui::GetTextLineHeight() * 3.0f ) {
        cartao( dl, x, y, w, [&]( const ImVec2 & p, float lw ) {
            return cartao_mensagens( dl, p, lw, sobra );
        } );
    }

    // Dica ao passar o mouse sobre uma parte do corpo.
    if( !dica.empty() ) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        const ImVec2 t = ImGui::CalcTextSize( dica.c_str() );
        ImVec2 a( m.x - t.x - 20.0f, m.y + 14.0f );
        a.x = std::max( a.x, x0 + 4.0f );
        const ImVec2 b( a.x + t.x + 16.0f, a.y + t.y + 10.0f );
        ImDrawList *fg = ImGui::GetForegroundDrawList();
        fg->AddRectFilled( a, b, u32( ui_estilo::cor_cartao_claro ), 6.0f );
        fg->AddRect( a, b, u32( ui_estilo::cor_borda ), 6.0f );
        fg->AddText( ImVec2( a.x + 8.0f, a.y + 5.0f ), u32( ui_estilo::cor_texto ), dica.c_str() );
    }
#endif
}

bool coluna_ui::clique( const point &pt )
{
#if defined(TILES)
    estado_coluna &e = estado();
    if( !e.desenhada ) {
        return false;
    }
    const ImVec2 p( static_cast<float>( pt.x ), static_cast<float>( pt.y ) );
    if( !e.area.contem( p ) ) {
        return false;
    }
    if( e.botao_personalizar.contem( p ) ) {
        abrir_personalizar();
        return true;
    }
    for( const auto &b : e.botoes_modo ) {
        if( b.first.contem( p ) ) {
            get_avatar().set_movement_mode( b.second );
            return true;
        }
    }
    if( e.botao_guardar.contem( p ) ) {
        atalhos_ui::guardar_na_mao();
        return true;
    }
    // Clique em qualquer outro lugar da coluna não faz nada (e não vai para o mapa).
    return true;
#else
    ( void )pt;
    return false;
#endif
}

bool coluna_ui::mouse_sobre()
{
#if defined(TILES)
    const estado_coluna &e = estado();
    return e.desenhada && ImGui::GetCurrentContext() != nullptr && e.area.contem( ImGui::GetIO().MousePos );
#else
    return false;
#endif
}
