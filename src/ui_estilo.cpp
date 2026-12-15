#include "ui_estilo.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <tuple>
#include <vector>

#if defined(TILES)
#include "cached_options.h"
#include "cata_tiles.h"
#include "sdltiles.h"
#endif

namespace
{
ImVec4 rgb( int r, int g, int b, float a = 1.0f )
{
    return ImVec4( static_cast<float>( r ) / 255.0f, static_cast<float>( g ) / 255.0f,
                   static_cast<float>( b ) / 255.0f, a );
}
} // namespace

namespace ui_estilo
{

const tema turquesa = { rgb( 23, 112, 124 ), rgb( 31, 138, 152 ), rgb( 43, 179, 195 ),
                        rgb( 143, 219, 230 ), rgb( 15, 46, 51 ), rgb( 18, 52, 58 )
                      };
const tema laranja = { rgb( 201, 74, 20 ), rgb( 226, 86, 27 ), rgb( 240, 138, 93 ),
                       rgb( 255, 176, 143 ), rgb( 46, 28, 18 ), rgb( 58, 34, 23 )
                     };
const tema ambar = { rgb( 168, 112, 18 ), rgb( 192, 130, 24 ), rgb( 232, 178, 72 ),
                     rgb( 246, 210, 140 ), rgb( 40, 30, 12 ), rgb( 50, 38, 16 )
                   };
const tema violeta = { rgb( 110, 78, 180 ), rgb( 128, 94, 204 ), rgb( 170, 140, 232 ),
                       rgb( 212, 196, 250 ), rgb( 30, 24, 46 ), rgb( 38, 30, 58 )
                     };
const tema azul = { rgb( 38, 104, 178 ), rgb( 48, 122, 204 ), rgb( 104, 164, 232 ),
                    rgb( 176, 210, 248 ), rgb( 16, 30, 48 ), rgb( 22, 38, 60 )
                  };
const tema rosa = { rgb( 168, 60, 116 ), rgb( 192, 74, 136 ), rgb( 228, 128, 180 ),
                    rgb( 246, 192, 222 ), rgb( 44, 18, 32 ), rgb( 56, 24, 42 )
                  };
const tema anil = { rgb( 66, 84, 196 ), rgb( 82, 102, 220 ), rgb( 140, 156, 244 ),
                    rgb( 200, 208, 252 ), rgb( 20, 24, 52 ), rgb( 28, 32, 66 )
                  };
const tema oliva = { rgb( 112, 124, 44 ), rgb( 130, 144, 54 ), rgb( 182, 196, 96 ),
                     rgb( 230, 238, 180 ), rgb( 32, 35, 16 ), rgb( 42, 46, 22 )
                   };
const tema esmeralda = { rgb( 36, 132, 100 ), rgb( 46, 154, 118 ), rgb( 96, 200, 160 ),
                         rgb( 190, 240, 218 ), rgb( 16, 38, 31 ), rgb( 22, 50, 41 )
                       };
const tema coral = { rgb( 178, 88, 70 ), rgb( 200, 104, 84 ), rgb( 236, 150, 128 ),
                     rgb( 250, 216, 204 ), rgb( 46, 24, 20 ), rgb( 62, 33, 28 )
                   };
const tema areia = { rgb( 146, 116, 56 ), rgb( 168, 136, 70 ), rgb( 212, 180, 112 ),
                     rgb( 242, 226, 186 ), rgb( 40, 33, 20 ), rgb( 54, 44, 27 )
                   };
const tema verde = { rgb( 70, 122, 40 ), rgb( 86, 146, 50 ), rgb( 132, 190, 86 ),
                     rgb( 190, 230, 150 ), rgb( 24, 38, 17 ), rgb( 31, 48, 22 )
                   };
const tema aco = { rgb( 52, 98, 126 ), rgb( 64, 116, 148 ), rgb( 112, 172, 208 ),
                   rgb( 192, 224, 242 ), rgb( 20, 32, 40 ), rgb( 27, 42, 52 )
                 };
const tema neutro = { rgb( 58, 63, 70 ), rgb( 74, 80, 88 ), rgb( 141, 147, 154 ),
                      rgb( 233, 231, 227 ), rgb( 31, 34, 38 ), rgb( 42, 46, 51 )
                    };

const ImVec4 cor_fundo = rgb( 22, 24, 27 );
const ImVec4 cor_cartao = rgb( 31, 34, 38 );
const ImVec4 cor_cartao_claro = rgb( 42, 46, 51 );
const ImVec4 cor_borda = rgb( 44, 48, 53 );
const ImVec4 cor_texto = rgb( 233, 231, 227 );
const ImVec4 cor_suave = rgb( 163, 168, 174 );
const ImVec4 cor_apagado = rgb( 111, 117, 124 );
const ImVec4 cor_tem = rgb( 143, 219, 230 );
const ImVec4 cor_tem_fundo = rgb( 18, 52, 58 );
const ImVec4 cor_falta = rgb( 255, 176, 143 );
const ImVec4 cor_falta_fundo = rgb( 58, 34, 23 );

escopo::escopo( const tema &t )
{
    // A lista genérica do jogo (uilist) desliga o mouse do ImGui quando o cursor
    // some por uso do teclado, e só religa quando ela mesma é desenhada de novo.
    // As telas novas sempre querem o mouse ligado.
    ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    const auto cor = [this]( ImGuiCol qual, const ImVec4 & valor ) {
        ImGui::PushStyleColor( qual, valor );
        ++cores;
    };
    const auto var2 = [this]( ImGuiStyleVar qual, const ImVec2 & valor ) {
        ImGui::PushStyleVar( qual, valor );
        ++variaveis;
    };
    const auto var1 = [this]( ImGuiStyleVar qual, float valor ) {
        ImGui::PushStyleVar( qual, valor );
        ++variaveis;
    };

    var2( ImGuiStyleVar_WindowPadding, ImVec2( 16.0f, 14.0f ) );
    var1( ImGuiStyleVar_WindowRounding, 10.0f );
    var1( ImGuiStyleVar_WindowBorderSize, 1.0f );
    var1( ImGuiStyleVar_ChildRounding, 8.0f );
    var1( ImGuiStyleVar_ChildBorderSize, 1.0f );
    var1( ImGuiStyleVar_PopupRounding, 8.0f );
    var1( ImGuiStyleVar_PopupBorderSize, 1.0f );
    var1( ImGuiStyleVar_FrameRounding, 6.0f );
    var2( ImGuiStyleVar_FramePadding, ImVec2( 10.0f, 6.0f ) );
    var2( ImGuiStyleVar_ItemSpacing, ImVec2( 10.0f, 7.0f ) );
    var2( ImGuiStyleVar_ItemInnerSpacing, ImVec2( 8.0f, 6.0f ) );
    var1( ImGuiStyleVar_IndentSpacing, 18.0f );
    var1( ImGuiStyleVar_ScrollbarSize, 10.0f );
    var1( ImGuiStyleVar_ScrollbarRounding, 6.0f );
    var1( ImGuiStyleVar_GrabRounding, 6.0f );
    var1( ImGuiStyleVar_TabRounding, 6.0f );

    cor( ImGuiCol_WindowBg, cor_fundo );
    cor( ImGuiCol_ChildBg, ImVec4( 0, 0, 0, 0 ) );
    cor( ImGuiCol_PopupBg, cor_cartao );
    cor( ImGuiCol_Border, cor_borda );
    cor( ImGuiCol_Text, cor_texto );
    cor( ImGuiCol_TextDisabled, cor_apagado );
    cor( ImGuiCol_TitleBg, t.fundo_titulo );
    cor( ImGuiCol_TitleBgActive, t.fundo_titulo );
    cor( ImGuiCol_FrameBg, cor_cartao_claro );
    cor( ImGuiCol_FrameBgHovered, cor_cartao_claro );
    cor( ImGuiCol_FrameBgActive, cor_cartao_claro );
    cor( ImGuiCol_Header, t.destaque );
    cor( ImGuiCol_HeaderHovered, cor_cartao_claro );
    cor( ImGuiCol_HeaderActive, t.destaque_hover );
    cor( ImGuiCol_Button, t.destaque );
    cor( ImGuiCol_ButtonHovered, t.destaque_hover );
    cor( ImGuiCol_ButtonActive, t.destaque_claro );
    cor( ImGuiCol_PlotHistogram, t.destaque_claro );
    cor( ImGuiCol_Tab, cor_cartao );
    cor( ImGuiCol_TabHovered, t.destaque_hover );
    cor( ImGuiCol_TabSelected, t.destaque );
    cor( ImGuiCol_TabSelectedOverline, t.destaque_claro );
    cor( ImGuiCol_Separator, cor_borda );
    cor( ImGuiCol_ScrollbarBg, ImVec4( 0, 0, 0, 0 ) );
    cor( ImGuiCol_ScrollbarGrab, cor_cartao_claro );
    cor( ImGuiCol_ScrollbarGrabHovered, t.destaque );
    cor( ImGuiCol_ScrollbarGrabActive, t.destaque_claro );
    cor( ImGuiCol_DragDropTarget, t.destaque_claro );
    cor( ImGuiCol_TableBorderLight, cor_borda );
    cor( ImGuiCol_TableBorderStrong, cor_borda );
}

escopo::~escopo()
{
    ImGui::PopStyleColor( cores );
    ImGui::PopStyleVar( variaveis );
}

void pilula( const char *texto, const ImVec4 &fundo, const ImVec4 &cor_texto_pilula )
{
    const ImVec2 tam_texto = ImGui::CalcTextSize( texto );
    const ImVec2 folga( 8.0f, 1.0f );
    const ImVec2 tam( tam_texto.x + folga.x * 2.0f, tam_texto.y + folga.y * 2.0f );
    const ImVec2 inicio = ImGui::GetCursorScreenPos();
    const float desloc = std::max( 0.0f, ( ImGui::GetTextLineHeight() - tam.y ) * 0.5f );
    const ImVec2 a( inicio.x, inicio.y + desloc );
    const ImVec2 b( a.x + tam.x, a.y + tam.y );
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled( a, b, ImGui::GetColorU32( fundo ), tam.y * 0.5f );
    dl->AddText( ImVec2( a.x + folga.x, a.y + folga.y ), ImGui::GetColorU32( cor_texto_pilula ), texto );
    ImGui::Dummy( ImVec2( tam.x, std::max( tam.y, ImGui::GetTextLineHeight() ) ) );
}

void barra( float fracao, float largura, const ImVec4 &cor )
{
    const float altura = 6.0f;
    const ImVec2 inicio = ImGui::GetCursorScreenPos();
    const float desloc = ( ImGui::GetTextLineHeight() - altura ) * 0.5f;
    const ImVec2 a( inicio.x, inicio.y + desloc );
    const ImVec2 b( a.x + largura, a.y + altura );
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled( a, b, ImGui::GetColorU32( cor_cartao_claro ), altura * 0.5f );
    const float f = std::clamp( fracao, 0.0f, 1.0f );
    if( f > 0.0f ) {
        dl->AddRectFilled( a, ImVec2( a.x + std::max( altura, largura * f ), b.y ), ImGui::GetColorU32( cor ),
                           altura * 0.5f );
    }
    ImGui::Dummy( ImVec2( largura, ImGui::GetTextLineHeight() ) );
}

void suave( const char *texto )
{
    ImGui::PushStyleColor( ImGuiCol_Text, cor_suave );
    ImGui::TextUnformatted( texto );
    ImGui::PopStyleColor();
}

void comecar_cartao( const char *id, bool destaque, const tema &t )
{
    ImGui::PushStyleColor( ImGuiCol_ChildBg, cor_cartao );
    ImGui::PushStyleColor( ImGuiCol_Border, destaque ? t.destaque_claro : cor_borda );
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 14.0f, 10.0f ) );
    ImGui::PushStyleVar( ImGuiStyleVar_ChildBorderSize, destaque ? 2.0f : 1.0f );
    ImGui::BeginChild( id, ImVec2( 0.0f, 0.0f ),
                       ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding,
                       ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse );
    ImGui::PopStyleVar( 2 );
    ImGui::PopStyleColor( 2 );
}

void terminar_cartao()
{
    ImGui::EndChild();
    ImGui::Dummy( ImVec2( 0.0f, 2.0f ) );
}

#if defined(TILES)
namespace
{
// Os sprites do tileset têm margens transparentes (o item ocupa só o meio do
// quadro). Descobre, uma vez por sprite, a caixa onde há pixels visíveis, para
// o desenho preencher o ícone. Se algo falhar, usa o quadro inteiro.
SDL_Rect parte_visivel( SDL_Texture *origem, const SDL_Rect &r )
{
    using chave = std::tuple<std::uintptr_t, int, int, int, int>;
    static std::map<chave, SDL_Rect> cache;
    const chave k( reinterpret_cast<std::uintptr_t>( origem ), r.x, r.y, r.w, r.h );
    const auto achado = cache.find( k );
    if( achado != cache.end() ) {
        return achado->second;
    }
    SDL_Rect resultado = r;
    SDL_Renderer *rd = get_sdl_renderer().get();
    SDL_Texture *alvo = rd == nullptr ? nullptr : SDL_CreateTexture( rd, SDL_PIXELFORMAT_ARGB8888,
                        SDL_TEXTUREACCESS_TARGET, r.w, r.h );
    if( alvo != nullptr ) {
        SDL_Texture *antigo = SDL_GetRenderTarget( rd );
        SDL_BlendMode modo = SDL_BLENDMODE_BLEND;
        SDL_GetTextureBlendMode( origem, &modo );
        Uint8 cr = 255;
        Uint8 cg = 255;
        Uint8 cb = 255;
        Uint8 ca = 255;
        SDL_GetRenderDrawColor( rd, &cr, &cg, &cb, &ca );
        std::vector<Uint32> px( static_cast<size_t>( r.w ) * r.h, 0 );
        bool ok = SDL_SetRenderTarget( rd, alvo ) == 0;
        if( ok ) {
            SDL_SetRenderDrawColor( rd, 0, 0, 0, 0 );
            SDL_RenderClear( rd );
            SDL_SetTextureBlendMode( origem, SDL_BLENDMODE_NONE );
            ok = SDL_RenderCopy( rd, origem, &r, nullptr ) == 0 &&
                 SDL_RenderReadPixels( rd, nullptr, SDL_PIXELFORMAT_ARGB8888, px.data(), r.w * 4 ) == 0;
            SDL_SetTextureBlendMode( origem, modo );
        }
        SDL_SetRenderTarget( rd, antigo );
        SDL_SetRenderDrawColor( rd, cr, cg, cb, ca );
        SDL_DestroyTexture( alvo );
        if( ok ) {
            int x0 = r.w;
            int y0 = r.h;
            int x1 = -1;
            int y1 = -1;
            for( int y = 0; y < r.h; ++y ) {
                for( int x = 0; x < r.w; ++x ) {
                    if( ( px[static_cast<size_t>( y ) * r.w + x] >> 24 ) > 16 ) {
                        x0 = std::min( x0, x );
                        y0 = std::min( y0, y );
                        x1 = std::max( x1, x );
                        y1 = std::max( y1, y );
                    }
                }
            }
            if( x1 >= x0 && y1 >= y0 ) {
                resultado = SDL_Rect{ r.x + x0, r.y + y0, x1 - x0 + 1, y1 - y0 + 1 };
            }
        }
    }
    cache.emplace( k, resultado );
    return resultado;
}
} // namespace
#endif

#if defined(TILES)
namespace
{
// `dl` = nullptr desenha na janela atual. Fora de janelas (quadros por cima do mapa)
// é preciso passar uma lista, senão o ImGui cria sozinho uma janela "Debug".
bool desenhar_textura( const texture *t, const ImVec2 &centro, float lado, ImDrawList *dl )
{
    if( t == nullptr || t->sdl_texture() == nullptr ) {
        return false;
    }
    int largura = 0;
    int altura = 0;
    if( SDL_QueryTexture( t->sdl_texture(), nullptr, nullptr, &largura, &altura ) != 0 || largura <= 0 ||
        altura <= 0 ) {
        return false;
    }
    if( t->source_rect().w <= 0 || t->source_rect().h <= 0 ) {
        return false;
    }
    const SDL_Rect r = parte_visivel( t->sdl_texture(), t->source_rect() );
    const float lw = static_cast<float>( largura );
    const float lh = static_cast<float>( altura );
    const ImVec2 uv0( static_cast<float>( r.x ) / lw, static_cast<float>( r.y ) / lh );
    const ImVec2 uv1( static_cast<float>( r.x + r.w ) / lw, static_cast<float>( r.y + r.h ) / lh );
    const float escala = lado / static_cast<float>( std::max( r.w, r.h ) );
    const float w = static_cast<float>( r.w ) * escala;
    const float h = static_cast<float>( r.h ) * escala;
    const ImVec2 a( centro.x - w * 0.5f, centro.y - h * 0.5f );
    ( dl != nullptr ? dl : ImGui::GetWindowDrawList() )->AddImage( static_cast<ImTextureID>( reinterpret_cast<std::uintptr_t>
                                          ( t->sdl_texture() ) ), a, ImVec2( a.x + w, a.y + h ), uv0, uv1 );
    return true;
}
} // namespace
#endif

bool sprite_do_monstro( const std::string &id, const ImVec2 &centro, float lado, ImDrawList *dl )
{
#if defined(TILES)
    if( !use_tiles || !tilecontext ) {
        return false;
    }
    return desenhar_textura( tilecontext->sprite_de_item( id, "", TILE_CATEGORY::MONSTER ), centro, lado, dl );
#else
    ( void )id;
    ( void )centro;
    ( void )lado;
    ( void )dl;
    return false;
#endif
}

bool sprite_do_personagem( bool male, const std::vector<std::pair<std::string, std::string>> &camadas,
                           const ImVec2 &centro, float lado, ImDrawList *dl )
{
#if defined(TILES)
    if( !use_tiles || !tilecontext ) {
        return false;
    }
    const std::vector<const texture *> ts = tilecontext->sprites_do_personagem( male, camadas );
    if( ts.empty() || ts.front()->source_rect().w <= 0 ) {
        return false;
    }
    // Caixa visível juntando todas as camadas (relativa ao quadro do sprite), para
    // o personagem preencher a prévia sem as margens transparentes do tileset.
    int ux0 = 1 << 20;
    int uy0 = 1 << 20;
    int ux1 = -( 1 << 20 );
    int uy1 = -( 1 << 20 );
    for( const texture *t : ts ) {
        if( t == nullptr || t->sdl_texture() == nullptr || t->source_rect().w <= 0 ) {
            continue;
        }
        const SDL_Rect &q = t->source_rect();
        const SDL_Rect v = parte_visivel( t->sdl_texture(), q );
        ux0 = std::min( ux0, v.x - q.x );
        uy0 = std::min( uy0, v.y - q.y );
        ux1 = std::max( ux1, v.x - q.x + v.w );
        uy1 = std::max( uy1, v.y - q.y + v.h );
    }
    if( ux1 <= ux0 || uy1 <= uy0 ) {
        return false;
    }
    const float escala = lado / static_cast<float>( std::max( ux1 - ux0, uy1 - uy0 ) );
    const float larg_total = ( ux1 - ux0 ) * escala;
    const float alt_total = ( uy1 - uy0 ) * escala;
    const ImVec2 origem( centro.x - larg_total * 0.5f, centro.y - alt_total * 0.5f );
    ImDrawList *d = dl != nullptr ? dl : ImGui::GetWindowDrawList();
    for( const texture *t : ts ) {
        if( t == nullptr || t->sdl_texture() == nullptr ) {
            continue;
        }
        int largura = 0;
        int altura = 0;
        if( SDL_QueryTexture( t->sdl_texture(), nullptr, nullptr, &largura, &altura ) != 0 || largura <= 0 ||
            altura <= 0 ) {
            continue;
        }
        const SDL_Rect &q = t->source_rect();
        // recorte [ux0,ux1) x [uy0,uy1) dentro deste quadro (limitado ao quadro)
        const int cx0 = std::max( 0, ux0 );
        const int cy0 = std::max( 0, uy0 );
        const int cx1 = std::min( q.w, ux1 );
        const int cy1 = std::min( q.h, uy1 );
        if( cx1 <= cx0 || cy1 <= cy0 ) {
            continue;
        }
        const float lw = static_cast<float>( largura );
        const float lh = static_cast<float>( altura );
        const ImVec2 a( origem.x + ( cx0 - ux0 ) * escala, origem.y + ( cy0 - uy0 ) * escala );
        const ImVec2 b( a.x + ( cx1 - cx0 ) * escala, a.y + ( cy1 - cy0 ) * escala );
        d->AddImage( static_cast<ImTextureID>( reinterpret_cast<std::uintptr_t>( t->sdl_texture() ) ), a, b,
                     ImVec2( ( q.x + cx0 ) / lw, ( q.y + cy0 ) / lh ), ImVec2( ( q.x + cx1 ) / lw, ( q.y + cy1 ) / lh ) );
    }
    return true;
#else
    ( void )male;
    ( void )camadas;
    ( void )centro;
    ( void )lado;
    ( void )dl;
    return false;
#endif
}

bool sprite_do_tipo( const std::string &id, const std::string &variante, const ImVec2 &centro,
                     float lado, ImDrawList *dl )
{
#if defined(TILES)
    if( !use_tiles || !tilecontext ) {
        return false;
    }
    return desenhar_textura( tilecontext->sprite_de_item( id, variante ), centro, lado, dl );
#else
    ( void )id;
    ( void )variante;
    ( void )centro;
    ( void )lado;
    ( void )dl;
    return false;
#endif
}

bool sprite_do_mapa_mundi( const tripoint_abs_omt &omp, const ImVec2 &a, const ImVec2 &b,
                           ImDrawList *dl )
{
#if defined(TILES)
    if( !use_tiles || !overmap_tilecontext ) {
        return false;
    }
    float angulo = 0.0f;
    const texture *t = overmap_tilecontext->sprite_do_mapa_mundi( omp, angulo );
    if( t == nullptr || t->sdl_texture() == nullptr ) {
        return false;
    }
    int largura = 0;
    int altura = 0;
    if( SDL_QueryTexture( t->sdl_texture(), nullptr, nullptr, &largura, &altura ) != 0 || largura <= 0 ||
        altura <= 0 ) {
        return false;
    }
    const SDL_Rect &r = t->source_rect();
    const float lw = static_cast<float>( largura );
    const float lh = static_cast<float>( altura );
    // Cantos da textura (u,v) na ordem: cima-esq, cima-dir, baixo-dir, baixo-esq.
    ImVec2 uv[4] = {
        ImVec2( r.x / lw, r.y / lh ), ImVec2( ( r.x + r.w ) / lw, r.y / lh ),
        ImVec2( ( r.x + r.w ) / lw, ( r.y + r.h ) / lh ), ImVec2( r.x / lw, ( r.y + r.h ) / lh )
    };
    // Girar o desenho = girar os cantos da textura em passos de 90°.
    int passos = static_cast<int>( std::lround( angulo / 90.0f ) );
    passos = ( ( passos % 4 ) + 4 ) % 4;
    ImVec2 g[4];
    for( int i = 0; i < 4; ++i ) {
        g[i] = uv[( i + 4 - passos ) % 4];
    }
    ( dl != nullptr ? dl : ImGui::GetWindowDrawList() )->AddImageQuad(
        static_cast<ImTextureID>( reinterpret_cast<std::uintptr_t>( t->sdl_texture() ) ),
        a, ImVec2( b.x, a.y ), b, ImVec2( a.x, b.y ), g[0], g[1], g[2], g[3] );
    return true;
#else
    ( void )omp;
    ( void )a;
    ( void )b;
    ( void )dl;
    return false;
#endif
}

bool sprite_do_mapa( const std::string &id, bool movel, const ImVec2 &centro, float lado,
                     ImDrawList *dl )
{
#if defined(TILES)
    if( !use_tiles || !tilecontext ) {
        return false;
    }
    return desenhar_textura( tilecontext->sprite_de_item( id, "", movel ? TILE_CATEGORY::FURNITURE :
                             TILE_CATEGORY::TERRAIN ), centro, lado, dl );
#else
    ( void )id;
    ( void )movel;
    ( void )centro;
    ( void )lado;
    ( void )dl;
    return false;
#endif
}

bool sprite_de_peca( const std::string &id, const std::string &variante, const ImVec2 &centro, float lado,
                     ImDrawList *dl )
{
#if defined(TILES)
    if( !use_tiles || !tilecontext ) {
        return false;
    }
    return desenhar_textura( tilecontext->sprite_de_item( "vp_" + id, variante, TILE_CATEGORY::VEHICLE_PART ),
                             centro, lado, dl );
#else
    ( void )id;
    ( void )variante;
    ( void )centro;
    ( void )lado;
    ( void )dl;
    return false;
#endif
}

void interrogacao( const ImVec2 &centro, float lado )
{
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const ImVec2 a( centro.x - lado * 0.5f, centro.y - lado * 0.5f );
    const ImVec2 b( centro.x + lado * 0.5f, centro.y + lado * 0.5f );
    dl->AddRectFilled( a, b, ImGui::GetColorU32( cor_cartao_claro ), lado * 0.25f );
    dl->AddRect( a, b, ImGui::GetColorU32( cor_borda ), lado * 0.25f, 0, 1.0f );
    // O "?" ocupa uns três quartos do quadrado, em cinza claro, desenhado duas
    // vezes com 1 pixel de diferença para ficar mais grosso.
    ImFont *fonte = ImGui::GetFont();
    const float tamanho = std::max( ImGui::GetFontSize(), lado * 0.8f );
    const ImVec2 t = fonte->CalcTextSizeA( tamanho, FLT_MAX, 0.0f, "?" );
    const ImVec2 p( std::round( centro.x - t.x * 0.5f ), std::round( centro.y - t.y * 0.5f ) );
    const ImU32 cor = ImGui::GetColorU32( ImVec4( 0.80f, 0.82f, 0.86f, 1.0f ) );
    dl->AddText( fonte, tamanho, p, cor, "?" );
    dl->AddText( fonte, tamanho, ImVec2( p.x + 1.0f, p.y ), cor, "?" );
}

bool botao_principal( const char *rotulo, const tema &t, const ImVec2 &tamanho )
{
    ImGui::PushStyleColor( ImGuiCol_Button, t.destaque );
    ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 1.0f, 1.0f, 1.0f, 1.0f ) );
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 12.0f, 9.0f ) );
    const bool r = ImGui::Button( rotulo, tamanho );
    ImGui::PopStyleVar();
    ImGui::PopStyleColor( 2 );
    return r;
}

bool botao_secundario( const char *rotulo, const ImVec2 &tamanho )
{
    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0, 0, 0, 0 ) );
    ImGui::PushStyleColor( ImGuiCol_ButtonHovered, cor_cartao_claro );
    ImGui::PushStyleColor( ImGuiCol_Border, cor_borda );
    ImGui::PushStyleVar( ImGuiStyleVar_FrameBorderSize, 1.0f );
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 12.0f, 9.0f ) );
    const bool r = ImGui::Button( rotulo, tamanho );
    ImGui::PopStyleVar( 2 );
    ImGui::PopStyleColor( 3 );
    return r;
}

} // namespace ui_estilo
