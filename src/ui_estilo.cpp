#include "ui_estilo.h"

#include <algorithm>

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

bool botao_principal( const char *rotulo, const tema &t )
{
    ImGui::PushStyleColor( ImGuiCol_Button, t.destaque );
    ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 1.0f, 1.0f, 1.0f, 1.0f ) );
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 12.0f, 9.0f ) );
    const bool r = ImGui::Button( rotulo, ImVec2( -FLT_MIN, 0.0f ) );
    ImGui::PopStyleVar();
    ImGui::PopStyleColor( 2 );
    return r;
}

bool botao_secundario( const char *rotulo )
{
    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0, 0, 0, 0 ) );
    ImGui::PushStyleColor( ImGuiCol_ButtonHovered, cor_cartao_claro );
    ImGui::PushStyleColor( ImGuiCol_Border, cor_borda );
    ImGui::PushStyleVar( ImGuiStyleVar_FrameBorderSize, 1.0f );
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 12.0f, 9.0f ) );
    const bool r = ImGui::Button( rotulo, ImVec2( -FLT_MIN, 0.0f ) );
    ImGui::PopStyleVar( 2 );
    ImGui::PopStyleColor( 3 );
    return r;
}

} // namespace ui_estilo
