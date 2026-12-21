#include "ui_dialogos.h"
#include "traducao_doug.h"

#include "cursesport.h" // IWYU pragma: keep
#if defined(TILES)
#include "sdl_font.h"
#endif

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>
#include <algorithm>
#include <cfloat>

#include "cata_imgui.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "color.h"
#include "input.h"
#include "input_context.h"
#include "options.h"
#include "path_info.h"
#include "output.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_manager.h"
#include "game.h"
#include "messages.h"
#include "uistate.h"
#include <memory>

#if defined(TILES)
extern int nova_interface_ultima_tecla;
#endif

namespace ui_dialogos
{

bool ativo()
{
#if defined(TILES)
    return !get_option<bool>( "SCREEN_READER_MODE" );
#else
    return false;
#endif
}

float largura_dobra( float pixels )
{
    const float espaco = ImGui::CalcTextSize( " " ).x;
    static const char *amostra = "O jogo tem textos com letras largas e estreitas, como Mãe e Pai.";
    const float media = ImGui::CalcTextSize( amostra ).x / static_cast<float>( utf8_width( amostra ) );
    if( espaco <= 0.0f || media <= 0.0f ) {
        return pixels;
    }
    // folga de 8% para palavras com letras mais largas que a média
    return std::max( 1.0f, pixels * espaco / media * 0.92f );
}

static bool mouse_mexeu_interno()
{
    const ImVec2 d = ImGui::GetIO().MouseDelta;
    return d.x != 0.0f || d.y != 0.0f;
}

// Número do teclado numérico (1..9) ou 0.
static int tecla_numpad_interna( int ch )
{
#if defined(TILES)
    if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
        return ch;
    }
#else
    ( void )ch;
#endif
    return 0;
}

// ---------------------------------------------------------------------------
// Digitar um texto
// ---------------------------------------------------------------------------
namespace
{

struct dados_digitar {
    int max_largura = 0;
    bool so_digitos = false;
    std::string proibidos;
};

int filtro_texto( ImGuiInputTextCallbackData *data )
{
    const dados_digitar *d = static_cast<const dados_digitar *>( data->UserData );
    if( data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter ) {
        const ImWchar c = data->EventChar;
        if( d->so_digitos && !( ( c >= '0' && c <= '9' ) || c == '-' ) ) {
            return 1;
        }
        if( c < 0x80 && d->proibidos.find( static_cast<char>( c ) ) != std::string::npos ) {
            return 1;
        }
        return 0;
    }
    if( data->EventFlag == ImGuiInputTextFlags_CallbackEdit && d->max_largura > 0 ) {
        std::string atual( data->Buf, data->BufTextLen );
        while( !atual.empty() && utf8_width( atual ) > d->max_largura ) {
            // corta o último caractere (UTF-8)
            size_t n = atual.size() - 1;
            while( n > 0 && ( static_cast<unsigned char>( atual[n] ) & 0xC0 ) == 0x80 ) {
                --n;
            }
            atual.erase( n );
        }
        if( static_cast<int>( atual.size() ) != data->BufTextLen ) {
            data->DeleteChars( 0, data->BufTextLen );
            data->InsertChars( 0, atual.c_str() );
        }
    }
    return 0;
}

class janela_digitar : public cataimgui::window
{
    public:
        janela_digitar( const std::string &t, const std::string &d, const std::string &inicial, int max,
                        bool digitos, const std::string &proibidos ) : cataimgui::window( "##digitar", ImGuiWindowFlags_NoTitleBar |
                                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoSavedSettings |
                                    ImGuiWindowFlags_AlwaysAutoResize ), titulo( t ), descricao( d ), texto( inicial ) {
            dados.max_largura = max;
            dados.so_digitos = digitos;
            dados.proibidos = proibidos;
        }
        std::string titulo;
        std::string descricao;
        std::string texto;
        int resposta = 0;  // 1 = ok, 2 = cancelar

        void draw() override {
            const ui_estilo::escopo estilo( ui_estilo::laranja );
            cataimgui::window::draw();
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 560.0f, -1.0f };
        }
        void draw_controls() override {
            const float largura = ImGui::GetContentRegionAvail().x;
            if( !titulo.empty() ) {
                ImGui::SetWindowFontScale( 1.15f );
                cataimgui::draw_colored_text( titulo, c_white, largura_dobra( largura ) );
                ImGui::SetWindowFontScale( 1.0f );
                ImGui::Spacing();
            }
            if( !descricao.empty() ) {
                cataimgui::draw_colored_text( descricao, c_light_gray, largura_dobra( largura ) );
                ImGui::Spacing();
            }
            if( !ImGui::IsWindowFocused() ) {
                foco = true;
            }
            if( foco && ImGui::IsWindowFocused() ) {
                ImGui::SetKeyboardFocusHere();
                foco = false;
            }
            ImGui::SetNextItemWidth( -FLT_MIN );
            ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 12.0f, 9.0f ) );
            ImGui::InputText( "##texto", &texto, ImGuiInputTextFlags_CallbackCharFilter |
                              ImGuiInputTextFlags_CallbackEdit, filtro_texto, &dados );
            ImGui::PopStyleVar();
            ImGui::Spacing();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted( _d( "Enter: confirmar  ·  Esc: cancelar" ) );
            ImGui::PopStyleColor();
            const float lb = 110.0f;
            ImGui::SameLine( std::max( 0.0f, largura - lb * 2.0f - 8.0f ) + ImGui::GetStyle().WindowPadding.x );
            if( ui_estilo::botao_secundario( _d( "Cancelar" ), ImVec2( lb, 0.0f ) ) ) {
                resposta = 2;
            }
            ImGui::SameLine( 0.0f, 8.0f );
            if( ui_estilo::botao_principal( "OK", ui_estilo::laranja, ImVec2( lb, 0.0f ) ) ) {
                resposta = 1;
            }
        }
    private:
        dados_digitar dados;
        bool foco = true;
};

} // namespace

std::optional<std::string> digitar( const std::string &titulo, const std::string &descricao,
                                    const std::string &inicial, int max_largura, bool so_digitos,
                                    const std::string &proibidos )
{
    janela_digitar j( titulo, descricao, inicial, max_largura, so_digitos, proibidos );
    input_context ctxt( "STRING_INPUT", keyboard_mode::keychar );
    ctxt.register_action( "TEXT.CONFIRM" );
    ctxt.register_action( "TEXT.QUIT" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "COORDINATE" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.set_timeout( 50 );
    while( true ) {
        ui_manager::redraw();
        const std::string a = ctxt.handle_input();
        if( a == "TEXT.CONFIRM" || j.resposta == 1 ) {
            return j.texto;
        }
        if( a == "TEXT.QUIT" || j.resposta == 2 ) {
            return std::nullopt;
        }
    }
}

// ---------------------------------------------------------------------------
// Escolher o mundo
// ---------------------------------------------------------------------------
namespace
{

class janela_mundos : public cataimgui::window
{
    public:
        explicit janela_mundos( const std::vector<item_mundo> &m ) : cataimgui::window( "##mundos",
                    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                    ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize |
                    ImGuiWindowFlags_NoMove ), mundos( m ) {}

        const std::vector<item_mundo> &mundos;
        int marcada = 0;
        int escolhida = -2;   // -2 = ainda não; -1 = cancelou
        bool rolar = true;

        void draw() override {
            const ui_estilo::escopo estilo( ui_estilo::laranja );
            cataimgui::window::draw();
        }

    protected:
        cataimgui::bounds get_bounds() override {
            const ImVec2 t = ImGui::GetMainViewport()->Size;
            const float w = std::min( 620.0f, t.x - 40.0f );
            const float lin = 64.0f;
            const float h = std::min( t.y * 0.8f, 170.0f + lin * static_cast<float>( mundos.size() ) );
            return { -1.0f, -1.0f, w, h };   // centraliza no mapa (sem cobrir a coluna)
        }
        void draw_controls() override {
            const ui_estilo::tema &tema = ui_estilo::laranja;
            ImGui::SetWindowFontScale( 1.35f );
            ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
            ImGui::TextUnformatted( _d( "Escolha o mundo" ) );
            ImGui::PopStyleColor();
            ImGui::SetWindowFontScale( 1.0f );
            ui_estilo::suave( _d( "O mundo guarda o mapa, os mods e as regras. Cada mundo pode ter vários personagens." ) );
            ImGui::Spacing();
            const float alt = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() - 6.0f;
            if( ImGui::BeginChild( "lista", ImVec2( 0.0f, alt ), ImGuiChildFlags_None,
                                   ImGuiWindowFlags_NoNavInputs ) ) {
                ImDrawList *dl = ImGui::GetWindowDrawList();
                const float lin = 58.0f;
                for( size_t i = 0; i < mundos.size(); ++i ) {
                    const item_mundo &m = mundos[i];
                    const bool eh = static_cast<int>( i ) == marcada;
                    const ImVec2 a = ImGui::GetCursorScreenPos();
                    const float w = ImGui::GetContentRegionAvail().x;
                    const ImVec2 b( a.x + w, a.y + lin );
                    ImGui::PushID( static_cast<int>( i ) );
                    if( ImGui::InvisibleButton( "m", ImVec2( w, lin ) ) ) {
                        escolhida = static_cast<int>( i );
                    }
                    const bool hover = ImGui::IsItemHovered();
                    ImGui::PopID();
                    if( hover && mouse_mexeu_interno() && ultimo_hover != static_cast<int>( i ) ) {
                        ultimo_hover = static_cast<int>( i );
                        marcada = ultimo_hover;
                    }
                    dl->AddRectFilled( a, b, ImGui::GetColorU32( eh ? tema.fundo_suave : hover ? ui_estilo::cor_cartao_claro :
                                       ui_estilo::cor_cartao ), 8.0f );
                    if( eh ) {
                        dl->AddRect( a, b, ImGui::GetColorU32( tema.destaque_claro ), 8.0f, 0, 1.5f );
                    }
                    // número de atalho
                    const ImVec2 c( a.x + 26.0f, a.y + lin * 0.5f );
                    dl->AddCircleFilled( c, 13.0f, ImGui::GetColorU32( eh ? tema.destaque : ui_estilo::cor_cartao_claro ) );
                    if( i < 9 ) {
                        const std::string n = std::to_string( i + 1 );
                        const ImVec2 tn = ImGui::CalcTextSize( n.c_str() );
                        dl->AddText( ImVec2( c.x - tn.x * 0.5f, c.y - tn.y * 0.5f ), ImGui::GetColorU32( ImVec4( 1, 1, 1, 1 ) ),
                                     n.c_str() );
                    }
                    const float fs = ImGui::GetFontSize();
                    dl->AddText( ImGui::GetFont(), fs * 1.15f, ImVec2( a.x + 52.0f, a.y + 9.0f ),
                                 ImGui::GetColorU32( eh ? tema.texto_claro : ui_estilo::cor_texto ), m.nome.c_str() );
                    std::string l2 = m.personagens == 0 ? std::string( _d( "sem personagens" ) ) :
                                     string_format( m.personagens == 1 ? _d( "%d personagem" ) : _d( "%d personagens" ), m.personagens );
                    l2 += m.mods == 0 ? _d( "  ·  sem mods" ) : string_format( m.mods == 1 ? _d( "  ·  %d mod" ) : _d( "  ·  %d mods" ), m.mods );
                    dl->AddText( ImVec2( a.x + 52.0f, a.y + 13.0f + fs * 1.15f ), ImGui::GetColorU32( ui_estilo::cor_suave ),
                                 l2.c_str() );
                    if( eh && rolar ) {
                        ImGui::SetScrollHereY( 0.5f );
                        rolar = false;
                    }
                    ImGui::Dummy( ImVec2( 0.0f, 0.0f ) );
                }
            }
            ImGui::EndChild();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted( _d( "8/2: escolher  ·  Enter, Espaço ou 5: entrar  ·  Esc: voltar" ) );
            ImGui::PopStyleColor();
            const float lb = 110.0f;
            ImGui::SameLine( ImGui::GetWindowContentRegionMax().x - lb * 2.0f - 8.0f );
            if( ui_estilo::botao_secundario( _d( "Voltar" ), ImVec2( lb, 0.0f ) ) ) {
                escolhida = -1;
            }
            ImGui::SameLine( 0.0f, 8.0f );
            if( ui_estilo::botao_principal( _d( "Entrar" ), tema, ImVec2( lb, 0.0f ) ) ) {
                escolhida = marcada;
            }
        }
    private:
        int ultimo_hover = -1;
};

} // namespace

int escolher_mundo( const std::vector<item_mundo> &mundos )
{
    if( mundos.empty() ) {
        return -1;
    }
    janela_mundos j( mundos );
    input_context ctxt( "default", keyboard_mode::keychar );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "COORDINATE" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "ANY_INPUT" );
    ctxt.set_timeout( 50 );
    const int total = static_cast<int>( mundos.size() );
    while( j.escolhida == -2 ) {
        ui_manager::redraw();
        const std::string a = ctxt.handle_input();
        if( j.escolhida != -2 ) {
            break;
        }
        if( a != "ANY_INPUT" ) {
            continue;
        }
        const int ch = ctxt.get_raw_input().get_first_input();
        const int np = tecla_numpad_interna( ch );
        if( ch == KEY_ESCAPE ) {
            j.escolhida = -1;
        } else if( ch == KEY_UP || np == '8' ) {
            j.marcada = ( j.marcada + total - 1 ) % total;
            j.rolar = true;
        } else if( ch == KEY_DOWN || np == '2' ) {
            j.marcada = ( j.marcada + 1 ) % total;
            j.rolar = true;
        } else if( ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ' || np == '5' ) {
            j.escolhida = j.marcada;
        } else if( np == 0 && ch >= '1' && ch <= '9' && ch - '1' < total ) {
            j.escolhida = ch - '1';
        }
    }
    return j.escolhida;
}

} // namespace ui_dialogos

// ---------------------------------------------------------------------------
// Janela livre (conteúdo desenhado por fora)
// ---------------------------------------------------------------------------
namespace ui_dialogos
{

int tecla_numpad( int ch )
{
    return tecla_numpad_interna( ch );
}

bool mouse_mexeu()
{
    return mouse_mexeu_interno();
}

namespace
{
class janela_livre_imgui : public cataimgui::window
{
    public:
        janela_livre_imgui( const char *id, const ui_estilo::tema &t, float l, float a ) : cataimgui::window( id,
                    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus |
                    ImGuiWindowFlags_NoSavedSettings ), tema( t ), larg( l ), alt( a ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "FILTER" );
            ctxt.register_action( "TEXT.CONFIRM" );
            ctxt.register_action( "TEXT.CLEAR" );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
        }
        const ui_estilo::tema &tema;
        input_context ctxt;
        std::function<void()> *corpo = nullptr;
        bool filtrando = false;
        void esconder( bool sim ) {
            hide_ui = sim;
        }
        bool filtrando_antes = false;
        void filtro() {
            draw_filter( ctxt, filtrando );
            if( filtrando && !filtrando_antes ) {
                ImGui::SetKeyboardFocusHere( -1 );
            }
            filtrando_antes = filtrando;
        }
        void limpar() {
            clear_filter();
        }
        void draw() override {
            const ui_estilo::escopo estilo( tema );
            cataimgui::window::draw();
        }
    protected:
        cataimgui::bounds get_bounds() override {
            const ImVec2 t = ImGui::GetMainViewport()->Size;
            const float w = std::min( larg, t.x - 24.0f );
            const float h = alt <= 1.0f ? t.y * alt : std::min( alt, t.y - 24.0f );
            return { -1.0f, -1.0f, w, h };   // centraliza no mapa (sem cobrir a coluna)
        }
        void draw_controls() override {
            hide_if_hidden();
            if( corpo != nullptr && *corpo ) {
                ( *corpo )();
            }
        }
    private:
        float larg;
        float alt;
};
} // namespace

struct janela_livre::impl {
    janela_livre_imgui w;
    impl( const char *id, const ui_estilo::tema &t, float l, float a ) : w( id, t, l, a ) {}
};

janela_livre::janela_livre( const char *id, const ui_estilo::tema &tema, float largura, float altura )
    : p( std::make_unique<impl>( id, tema, largura, altura ) )
{
    p->w.corpo = &corpo;
}

janela_livre::~janela_livre() = default;

bool janela_livre::filtrando() const
{
    return p->w.filtrando;
}

void janela_livre::filtrar( bool sim )
{
    p->w.filtrando = sim;
}

std::string janela_livre::get_filter() const
{
    return p->w.get_filter();
}

void janela_livre::desenhar_filtro()
{
    p->w.filtro();
}

void janela_livre::esconder( bool sim )
{
    p->w.esconder( sim );
}

std::string janela_livre::pegar_acao()
{
    std::string r;
    std::swap( r, acao );
    return r;
}

int janela_livre::proxima_tecla()
{
    ui_manager::redraw();
    if( p->w.has_button_action() ) {
        // Botões da caixa de busca ("Filtro", "Redefinir filtro", "Cancelar", "OK").
        const std::string b = p->w.get_button_action();
        if( b == "FILTER" ) {
            p->w.filtrando = true;
        } else if( b == "RESET_FILTER" || b == "QUIT" ) {
            p->w.limpar();
            p->w.filtrando = false;
        } else if( b == "TEXT.CONFIRM" ) {
            p->w.filtrando = false;
        }
        return 0;
    }
    if( !acao.empty() ) {
        return 0;
    }
    input_context &ctxt = p->w.ctxt;
    const std::string a = ctxt.handle_input();
    if( !acao.empty() ) {
        return 0;
    }
    if( p->w.filtrando ) {
        if( a == "TEXT.CONFIRM" ) {
            p->w.filtrando = false;
        } else if( a == "ANY_INPUT" && ctxt.get_raw_input().get_first_input() == KEY_ESCAPE ) {
            p->w.limpar();
            p->w.filtrando = false;
        }
        return 0;
    }
    if( a == "FILTER" ) {
        p->w.filtrando = true;
        return 0;
    }
    if( a == "TEXT.CLEAR" ) {
        p->w.limpar();
        return 0;
    }
    if( a == "TEXT.CONFIRM" ) {
        return '\n';
    }
    if( a == "ANY_INPUT" ) {
        return ctxt.get_raw_input().get_first_input();
    }
    return 0;
}

void anotar_desenho_estranho( const std::string &tipo, const std::string &id )
{
    const std::string arquivo = PATH_INFO::config_dir() + "desenhos_ruins.txt";
    const std::string linha = tipo + " | " + id;
    bool ja = false;
    std::string antes;
    read_from_file_optional( arquivo, [&]( std::istream & in ) {
        std::string l;
        while( std::getline( in, l ) ) {
            if( !l.empty() && l.back() == '\r' ) {
                l.pop_back();
            }
            ja = ja || l == linha;
            antes += l + "\n";
        }
    } );
    if( !ja ) {
        write_to_file( arquivo, [&]( std::ostream & out ) {
            out << antes << linha << "\n";
        }, nullptr );
    }
    add_msg( m_info, _d( "Anotado: esse desenho vai ser refeito." ) );
}

void texto_longo( const std::string &titulo, const std::string &texto )
{
    const ui_estilo::tema &tema = ui_estilo::neutro;
    janela_livre j( "##texto_longo", tema, 820.0f, 0.8f );
    bool fechar = false;
    float rolar = 0.0f;
    j.corpo = [&]() {
        ImGui::SetWindowFontScale( 1.35f );
        ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.95f, 0.85f, 0.6f, 1.0f ) );
        ImGui::TextUnformatted( remove_color_tags( titulo ).c_str() );
        ImGui::PopStyleColor();
        ImGui::SetWindowFontScale( 1.0f );
        ImGui::Spacing();
        const float rodape = ImGui::GetFrameHeightWithSpacing() + 8.0f;
        ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
        ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 22.0f, 18.0f ) );
        if( ImGui::BeginChild( "t", ImVec2( 0.0f, ImGui::GetContentRegionAvail().y - rodape ),
                               ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
            if( rolar != 0.0f ) {
                ImGui::SetScrollY( std::max( 0.0f, ImGui::GetScrollY() + rolar ) );
                rolar = 0.0f;
            }
            const float lw = largura_dobra( ImGui::GetContentRegionAvail().x );
            for( const std::string &par : string_split( texto, '\n' ) ) {
                if( par.empty() ) {
                    ImGui::Spacing();
                } else {
                    cataimgui::draw_colored_text( par, c_light_gray, lw );
                }
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        ImGui::Spacing();
        ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted( _d( "8/2 ou PgUp/PgDn: rolar  ·  Esc ou Enter: continuar" ) );
        ImGui::PopStyleColor();
        ImGui::SameLine( ImGui::GetWindowContentRegionMax().x - 140.0f );
        if( ui_estilo::botao_principal( _d( "Continuar" ), tema, ImVec2( 140.0f, 0.0f ) ) ) {
            fechar = true;
        }
    };
    while( !fechar ) {
        const int ch = j.proxima_tecla();
        j.pegar_acao();
        const int np = tecla_numpad( ch );
        if( ch == KEY_ESCAPE || ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ' || np == '5' ) {
            fechar = true;
        } else if( ch == KEY_UP || np == '8' ) {
            rolar = -40.0f;
        } else if( ch == KEY_DOWN || np == '2' ) {
            rolar = 40.0f;
        } else if( ch == KEY_PPAGE || np == '9' ) {
            rolar = -300.0f;
        } else if( ch == KEY_NPAGE || np == '3' ) {
            rolar = 300.0f;
        }
    }
}

bool cartao( const char *id, bool marcado, const ui_estilo::tema &tema, const std::function<void()> &conteudo )
{
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->ChannelsSplit( 2 );
    dl->ChannelsSetCurrent( 1 );
    ImGui::PushID( id );
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorScreenPos( ImVec2( a.x + 12.0f, a.y + 7.0f ) );
    ImGui::BeginGroup();
    ImGui::PushItemWidth( w - 24.0f );
    conteudo();
    ImGui::PopItemWidth();
    ImGui::EndGroup();
    const ImVec2 b( a.x + w, ImGui::GetItemRectMax().y + 7.0f );
    ImGui::PopID();
    dl->ChannelsSetCurrent( 0 );
    const bool hover = ImGui::IsMouseHoveringRect( a, b ) && ImGui::IsWindowHovered( ImGuiHoveredFlags_ChildWindows );
    dl->AddRectFilled( a, b, ImGui::GetColorU32( marcado ? tema.fundo_suave : ui_estilo::cor_cartao ), 8.0f );
    if( marcado ) {
        dl->AddRect( a, b, ImGui::GetColorU32( tema.destaque_claro ), 8.0f, 0, 1.5f );
    }
    dl->ChannelsMerge();
    ImGui::SetCursorScreenPos( a );
    ImGui::Dummy( ImVec2( w, b.y - a.y ) );
    return hover;
}

bool pilula( const char *texto, bool ligada, const ui_estilo::tema &tema )
{
    ImGui::PushStyleColor( ImGuiCol_Button, ligada ? tema.destaque : ui_estilo::cor_cartao_claro );
    ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ligada ? tema.destaque_hover : ImVec4( 0.24f, 0.26f, 0.29f, 1.0f ) );
    ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, 12.0f );
    const bool r = ImGui::Button( texto );
    ImGui::PopStyleVar();
    ImGui::PopStyleColor( 2 );
    return r;
}

void tabela_exemplos( const std::vector<std::pair<std::string, std::string>> &linhas, const ImVec4 &cor_exemplo )
{
    float larg = 0.0f;
    for( const auto &l : linhas ) {
        larg = std::max( larg, ImGui::CalcTextSize( l.first.c_str() ).x );
    }
    larg += 16.0f;
    for( const auto &l : linhas ) {
        if( l.first.empty() ) {
            // linha de título
            ImGui::Spacing();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_texto );
            ImGui::TextWrapped( "%s", l.second.c_str() );
            ImGui::PopStyleColor();
            continue;
        }
        const float x0 = ImGui::GetCursorPosX();
        ImGui::PushStyleColor( ImGuiCol_Text, cor_exemplo );
        ImGui::TextUnformatted( l.first.c_str() );
        ImGui::PopStyleColor();
        ImGui::SameLine( x0 + larg );
        ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
        ImGui::TextWrapped( "%s", l.second.c_str() );
        ImGui::PopStyleColor();
    }
}

oculta_livre::oculta_livre( janela_livre &jj ) : j( jj )
{
    j.esconder( true );
    ui_manager::redraw();
}

oculta_livre::~oculta_livre()
{
    j.esconder( false );
}

} // namespace ui_dialogos

// ---------- Texto de uma janela antiga, com as cores ----------
#if defined(TILES)
extern palette_array windowsPalette;

void ui_dialogos::texto_de_janela( const catacurses::window &w, int linhas )
{
    cata_cursesport::WINDOW *win = w.get<cata_cursesport::WINDOW>();
    if( win == nullptr ) {
        return;
    }
    linhas = std::min( linhas, static_cast<int>( win->line.size() ) );
    int brancas = 0;
    for( int y = 0; y < linhas; ++y ) {
        const std::vector<cata_cursesport::cursecell> &cel = win->line[y].chars;
        int fim = static_cast<int>( cel.size() );
        while( fim > 0 && ( cel[fim - 1].ch.empty() || cel[fim - 1].ch == " " ) ) {
            --fim;
        }
        int ini = 0;
        while( ini < fim && ( cel[ini].ch.empty() || cel[ini].ch == " " ) ) {
            ++ini;
        }
        if( fim <= ini ) {
            brancas++;
            continue;
        }
        if( brancas > 0 && y > 0 ) {
            ImGui::Dummy( ImVec2( 1.0f, 4.0f ) );
        }
        brancas = 0;
        bool primeiro = true;
        std::string pedaco;
        int fg = cel[ini].FG;
        const auto soltar = [&]() {
            if( pedaco.empty() ) {
                return;
            }
            if( !primeiro ) {
                ImGui::SameLine( 0.0f, 0.0f );
            }
            const SDL_Color &c = windowsPalette[std::clamp( fg, 0, static_cast<int>( windowsPalette.size() ) - 1 )];
            ImVec4 cor( c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 1.0f );
            // o cinza-claro "normal" do jogo fica um pouco mais suave aqui
            if( c.r == c.g && c.g == c.b && c.r > 150 && c.r < 230 ) {
                cor = ui_estilo::cor_texto;
            }
            ImGui::PushStyleColor( ImGuiCol_Text, cor );
            ImGui::TextUnformatted( pedaco.c_str() );
            ImGui::PopStyleColor();
            primeiro = false;
            pedaco.clear();
        };
        for( int x = ini; x < fim; ++x ) {
            if( cel[x].FG != fg ) {
                soltar();
                fg = cel[x].FG;
            }
            pedaco += cel[x].ch;
        }
        soltar();
    }
}
#else
void ui_dialogos::texto_de_janela( const catacurses::window &, int )
{
}
#endif

void ui_dialogos::reabrir_depois( const std::function<void()> &abrir )
{
    if( !ativo() ) {
        return;
    }
    uistate.open_menu = [abrir]() {
        if( g->is_hostile_nearby() != nullptr ) {
            add_msg( m_info, _d( "Tem perigo por perto: a tela não reabriu." ) );
            return;
        }
        abrir();
    };
}
