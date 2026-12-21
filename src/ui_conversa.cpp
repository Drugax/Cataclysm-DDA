#include "ui_conversa.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <string>
#include <vector>

#include "cata_imgui.h"
#include "cata_utility.h"
#include "dialogue_win.h"
#include "input.h"
#include "input_context.h"
#include "output.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_manager.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

const ui_estilo::tema &tema_conv = ui_estilo::coral;

const ImVec4 cor_perigo( 0.93f, 0.38f, 0.34f, 1.0f );
const ImVec4 cor_cuidado( 0.95f, 0.62f, 0.40f, 1.0f );
const ImVec4 cor_acao( 0.50f, 0.80f, 0.52f, 1.0f );

struct resposta_vista {
    std::string texto;        // sem a etiqueta do teste
    std::string teste;        // "Mentir 40%", "Medicina 2/3"…
    std::string aviso;        // "pode haver briga", "arriscado", "ação"
    ImVec4 cor_aviso;
    std::string tecla;        // letra original (a, b, c…)
    bool bloqueada = false;
};

bool mesma_cor( const nc_color &a, const nc_color &b )
{
    return a.to_int() == b.to_int();
}

std::vector<resposta_vista> preparar( const std::vector<talk_data> &respostas, const std::vector<bool> &bloq )
{
    std::vector<resposta_vista> r;
    for( size_t i = 0; i < respostas.size(); ++i ) {
        const talk_data &t = respostas[i];
        resposta_vista v;
        v.texto = remove_color_tags( t.text );
        // "[MENTIR 40%] texto" → etiqueta + texto.
        if( !v.texto.empty() && v.texto[0] == '[' ) {
            const size_t fim = v.texto.find( ']' );
            if( fim != std::string::npos ) {
                v.teste = v.texto.substr( 1, fim - 1 );
                v.texto = trim( v.texto.substr( fim + 1 ) );
            }
        }
        if( mesma_cor( t.color, c_red ) ) {
            v.aviso = _d( "pode haver briga" );
            v.cor_aviso = cor_perigo;
        } else if( mesma_cor( t.color, c_light_red ) ) {
            v.aviso = _d( "arriscado" );
            v.cor_aviso = cor_cuidado;
        } else if( mesma_cor( t.color, c_green ) ) {
            v.aviso = _d( "ação" );
            v.cor_aviso = cor_acao;
        }
        v.tecla = trim( t.hotkey_desc );
        v.bloqueada = i < bloq.size() && bloq[i];
        r.push_back( v );
    }
    return r;
}

// Etiqueta arredondada desenhada na lista de desenho, na posição dada. Devolve a largura.
float etiqueta( ImDrawList *dl, const ImVec2 &p, const std::string &t, const ImVec4 &cor )
{
    const ImVec2 tam = ImGui::CalcTextSize( t.c_str() );
    const ImVec2 a( p.x, p.y - 1.0f );
    const ImVec2 b( p.x + tam.x + 14.0f, p.y + tam.y + 1.0f );
    dl->AddRectFilled( a, b, ImGui::GetColorU32( ImVec4( cor.x, cor.y, cor.z, 0.18f ) ), ( b.y - a.y ) * 0.5f );
    dl->AddText( ImVec2( p.x + 7.0f, p.y ), ImGui::GetColorU32( cor ), t.c_str() );
    return b.x - a.x;
}

class conversa_janela : public cataimgui::window
{
    public:
        conversa_janela( const dialogue_window &d, std::string quem, nc_color cor, std::vector<resposta_vista> r,
                         bool mostrar_especiais ) :
            cataimgui::window( _d( "Conversa" ), ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                               ImGuiWindowFlags_NoNavFocus ),
            dw( d ), nome( std::move( quem ) ), respostas( std::move( r ) ), especiais( mostrar_especiais ) {
            cor_nome = cataimgui::imvec4_from_color( cor );
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
            // Começa na primeira resposta que dá para escolher.
            for( size_t i = 0; i < respostas.size(); ++i ) {
                if( !respostas[i].bloqueada ) {
                    marcada = static_cast<int>( i );
                    break;
                }
            }
        }

        input_context ctxt;
        conversa_ui::resultado res;
        bool pronto = false;

        void draw() override {
            const ui_estilo::escopo estilo( tema_conv );
            cataimgui::window::draw();
        }

        void escolher( int i ) {
            if( i < 0 || i >= static_cast<int>( respostas.size() ) || respostas[i].bloqueada ) {
                return;
            }
            res.indice = i;
            pronto = true;
        }

        void tecla( int ch ) {
            int numpad = 0;
#if defined(TILES)
            if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
                numpad = ch;
            }
#endif
            const int total = static_cast<int>( respostas.size() );
            if( ch == KEY_ESCAPE ) {
                res.sair = true;
                pronto = true;
            } else if( ch == KEY_UP || numpad == '8' ) {
                mover( -1 );
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                mover( 1 );
            } else if( ch == ' ' || ch == '\n' || ch == '\r' || ch == KEY_ENTER || numpad == '5' ) {
                escolher( marcada );
            } else if( ch >= '1' && ch <= '9' && numpad == 0 ) {
                escolher( ch - '1' );
            } else if( ch > ' ' && ch < 127 ) {
                for( int i = 0; i < total; ++i ) {
                    if( respostas[i].tecla.size() == 1 && respostas[i].tecla[0] == ch ) {
                        escolher( i );
                        break;
                    }
                }
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.62f, 0.9f };
        }

        void draw_controls() override {
            cabecalho();
            const float alt_total = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 1.6f;
            const float alt_resp = std::min( alt_total * 0.5f, altura_respostas() + 20.0f );
            const float alt_hist = std::max( 80.0f, alt_total - alt_resp - 8.0f );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 14.0f, 12.0f ) );
            if( ImGui::BeginChild( "historico", ImVec2( 0, alt_hist ), ImGuiChildFlags_Borders |
                                   ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
                desenhar_historico();
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 2.0f, 6.0f ) );
            if( ImGui::BeginChild( "respostas", ImVec2( 0, alt_resp ), ImGuiChildFlags_AlwaysUseWindowPadding,
                                   ImGuiWindowFlags_NoNavInputs ) ) {
                desenhar_respostas();
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( "%s", _d( "Setas ou 8/2: escolher  ·  Enter, Espaço ou 5: responder  ·  1 a 9: responder direto  ·  "
                                "Esc: encerrar a conversa" ) );
            ImGui::PopStyleColor();
        }

    private:
        const dialogue_window &dw;
        std::string nome;
        ImVec4 cor_nome;
        std::vector<resposta_vista> respostas;
        bool especiais;
        int marcada = 0;
        bool rolar_marcada = false;
        size_t falas_vistas = 0;

        void mover( int d ) {
            const int total = static_cast<int>( respostas.size() );
            for( int k = 0; k < total; ++k ) {
                marcada = ( ( marcada + d ) % total + total ) % total;
                if( !respostas[marcada].bloqueada ) {
                    break;
                }
            }
            rolar_marcada = true;
        }

        void cabecalho() {
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float r = 18.0f;
            const ImVec2 c( p.x + r, p.y + r );
            dl->AddCircleFilled( c, r, ImGui::GetColorU32( tema_conv.fundo_suave ), 32 );
            dl->AddCircle( c, r, ImGui::GetColorU32( cor_nome ), 32, 2.0f );
            std::string inicial = nome.empty() ? std::string( "?" ) : nome.substr( 0, 1 );
            const ImVec2 t = ImGui::CalcTextSize( inicial.c_str() );
            dl->AddText( ImVec2( c.x - t.x * 0.5f, c.y - t.y * 0.5f ), ImGui::GetColorU32( cor_nome ),
                         inicial.c_str() );
            ImGui::Dummy( ImVec2( r * 2.0f, r * 2.0f ) );
            ImGui::SameLine( 0.0f, 12.0f );
            ImGui::BeginGroup();
            ImGui::SetWindowFontScale( 1.25f );
            ImGui::PushStyleColor( ImGuiCol_Text, tema_conv.texto_claro );
            ImGui::TextUnformatted( nome.empty() ? _d( "Conversa" ) : nome.c_str() );
            ImGui::PopStyleColor();
            ImGui::SetWindowFontScale( 1.0f );
            if( especiais ) {
                const auto botao = [&]( const char *rot, const char *acao, const char *dica ) {
                    if( ImGui::SmallButton( rot ) ) {
                        res.especial = acao;
                        pronto = true;
                    }
                    if( ImGui::IsItemHovered() ) {
                        ImGui::SetTooltip( "%s", dica );
                    }
                    ImGui::SameLine();
                };
                botao( _d( "Olhar" ), "LOOK_AT", _d( "Como a pessoa está: roupas, ferimentos, armas." ) );
                botao( _d( "Avaliar" ), "SIZE_UP_STATS", _d( "Estimar força, destreza, inteligência e percepção." ) );
                botao( _d( "Personalidade" ), "ASSESS_PERSONALITY", _d( "Como a pessoa costuma agir." ) );
                botao( _d( "Opinião" ), "CHECK_OPINION", _d( "O que a pessoa acha de você." ) );
                botao( _d( "Gritar" ), "YELL", _d( "Gritar algo (pode chamar atenção)." ) );
                ImGui::NewLine();
            }
            ImGui::EndGroup();
            ImGui::SameLine( ImGui::GetContentRegionMax().x - 110.0f );
            if( ui_estilo::botao_secundario( _d( "Encerrar" ), ImVec2( 110.0f, 0.0f ) ) ) {
                res.sair = true;
                pronto = true;
            }
            ImGui::Spacing();
        }

        void desenhar_historico() {
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float largura = ImGui::GetContentRegionAvail().x;
            const float max_balao = largura * 0.72f;
            const float pad = 10.0f;
            for( const dialogue_window::fala &f : dw.falas ) {
                std::string texto = remove_color_tags( f.texto );
                if( f.quem == 1 && !texto.empty() && texto[0] == '[' ) {
                    // Sua fala sem a etiqueta do teste ("[MENTIR 40%] ...").
                    const size_t fim = texto.find( ']' );
                    if( fim != std::string::npos ) {
                        texto = trim( texto.substr( fim + 1 ) );
                    }
                }
                if( texto.empty() ) {
                    continue;
                }
                const float x0 = ImGui::GetCursorScreenPos().x;
                if( f.quem == 2 ) {
                    // Narração / ação / resultado de "Olhar", "Avaliar"…: um cartão largo,
                    // alinhado à esquerda, com uma faixa na cor do tema.
                    std::string t = texto;
                    // "Segurando:pá; Vestindo:..." → uma informação por linha.
                    for( size_t pos = 0; ( pos = t.find( ';', pos ) ) != std::string::npos; ) {
                        size_t fim = pos + 1;
                        while( fim < t.size() && t[fim] == ' ' ) {
                            ++fim;
                        }
                        t.replace( pos, fim - pos, "\n" );
                    }
                    for( size_t pos = 0; ( pos = t.find( ':', pos ) ) != std::string::npos; ++pos ) {
                        if( pos + 1 < t.size() && t[pos + 1] != ' ' && t[pos + 1] != '\n' ) {
                            t.insert( pos + 1, " " );
                        }
                    }
                    const float larg_txt = largura - pad * 2.0f - 4.0f;
                    const ImVec2 tam = ImGui::CalcTextSize( t.c_str(), nullptr, false, larg_txt );
                    const ImVec2 a( x0, ImGui::GetCursorScreenPos().y );
                    const ImVec2 b( x0 + largura, a.y + tam.y + pad * 1.4f );
                    dl->AddRectFilled( a, b, ImGui::GetColorU32( ImVec4( 1.0f, 1.0f, 1.0f, 0.03f ) ), 6.0f );
                    dl->AddRectFilled( a, ImVec2( a.x + 3.0f, b.y ), ImGui::GetColorU32( tema_conv.destaque ), 2.0f );
                    dl->AddText( ImGui::GetFont(), ImGui::GetFontSize(), ImVec2( a.x + pad + 4.0f, a.y + pad * 0.7f ),
                                 ImGui::GetColorU32( ui_estilo::cor_suave ), t.c_str(), nullptr, larg_txt );
                    ImGui::Dummy( ImVec2( largura, b.y - a.y ) );
                    ImGui::Dummy( ImVec2( 1.0f, 6.0f ) );
                    continue;
                }
                const bool eu = f.quem == 1;
                const ImVec2 t = ImGui::CalcTextSize( texto.c_str(), nullptr, false, max_balao - pad * 2.0f );
                const float w = t.x + pad * 2.0f;
                const float bx = eu ? x0 + largura - w : x0;
                // Nome em cima do balão.
                const std::string quem = eu ? std::string( _d( "Você" ) ) : remove_color_tags( f.nome );
                if( !quem.empty() ) {
                    const ImVec2 tn = ImGui::CalcTextSize( quem.c_str() );
                    const ImVec2 pn( eu ? x0 + largura - tn.x - 4.0f : x0 + 4.0f, ImGui::GetCursorScreenPos().y );
                    dl->AddText( pn, ImGui::GetColorU32( eu ? tema_conv.destaque_claro : cor_nome ), quem.c_str() );
                    ImGui::Dummy( ImVec2( 1.0f, tn.y + 2.0f ) );
                }
                const ImVec2 a( bx, ImGui::GetCursorScreenPos().y );
                const ImVec2 b( bx + w, a.y + t.y + pad * 1.4f );
                dl->AddRectFilled( a, b, ImGui::GetColorU32( eu ? tema_conv.fundo_suave : ui_estilo::cor_cartao_claro ),
                                   10.0f );
                if( eu ) {
                    dl->AddRect( a, b, ImGui::GetColorU32( ImVec4( tema_conv.destaque.x, tema_conv.destaque.y,
                                                           tema_conv.destaque.z, 0.6f ) ), 10.0f );
                }
                dl->AddText( ImGui::GetFont(), ImGui::GetFontSize(), ImVec2( a.x + pad, a.y + pad * 0.7f ),
                             ImGui::GetColorU32( ui_estilo::cor_texto ), texto.c_str(), nullptr, max_balao - pad * 2.0f );
                ImGui::Dummy( ImVec2( largura, b.y - a.y ) );
                ImGui::Dummy( ImVec2( 1.0f, 6.0f ) );
            }
            // Fala nova: desce até o fim.
            if( dw.falas.size() != falas_vistas ) {
                falas_vistas = dw.falas.size();
                ImGui::SetScrollHereY( 1.0f );
            }
        }

        float altura_cartao( const resposta_vista &r, float largura_texto ) const {
            const ImVec2 t = ImGui::CalcTextSize( r.texto.c_str(), nullptr, false, largura_texto );
            const bool tem_etiqueta = !r.teste.empty() || !r.aviso.empty() || r.bloqueada;
            return t.y + 18.0f + ( tem_etiqueta ? ImGui::GetTextLineHeight() + 6.0f : 0.0f );
        }

        float altura_respostas() const {
            const float largura_texto = ImGui::GetContentRegionAvail().x - 70.0f;
            float h = 0.0f;
            for( const resposta_vista &r : respostas ) {
                h += altura_cartao( r, largura_texto ) + 6.0f;
            }
            return h;
        }

        void desenhar_respostas() {
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float largura = ImGui::GetContentRegionAvail().x;
            const float x_texto = 46.0f;
            const float largura_texto = largura - x_texto - 16.0f;
            for( size_t k = 0; k < respostas.size(); ++k ) {
                const resposta_vista &r = respostas[k];
                ImGui::PushID( static_cast<int>( k ) );
                const float h = altura_cartao( r, largura_texto );
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const ImVec2 b( a.x + largura, a.y + h );
                ImGui::InvisibleButton( "resp", ImVec2( largura, h ) );
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                if( ImGui::IsItemHovered() && !r.bloqueada && ( delta.x != 0.0f || delta.y != 0.0f ) ) {
                    marcada = static_cast<int>( k );
                }
                if( ImGui::IsItemClicked( ImGuiMouseButton_Left ) ) {
                    escolher( static_cast<int>( k ) );
                }
                const bool eh = static_cast<int>( k ) == marcada && !r.bloqueada;
                if( eh && rolar_marcada ) {
                    ImGui::SetScrollHereY( 0.5f );
                }
                dl->AddRectFilled( a, b, ImGui::GetColorU32( eh ? tema_conv.fundo_suave : ui_estilo::cor_cartao ), 8.0f );
                dl->AddRect( a, b, ImGui::GetColorU32( eh ? tema_conv.destaque_claro : ui_estilo::cor_borda ), 8.0f,
                             0, eh ? 1.5f : 1.0f );
                // Número.
                const std::string num = k < 9 ? std::to_string( k + 1 ) : r.tecla;
                const ImVec2 c( a.x + 22.0f, a.y + 9.0f + ImGui::GetTextLineHeight() * 0.5f );
                dl->AddCircleFilled( c, 11.0f, ImGui::GetColorU32( eh ? tema_conv.destaque : ui_estilo::cor_cartao_claro ),
                                     20 );
                const ImVec2 tn = ImGui::CalcTextSize( num.c_str() );
                dl->AddText( ImVec2( c.x - tn.x * 0.5f, c.y - tn.y * 0.5f ),
                             ImGui::GetColorU32( eh ? tema_conv.texto_claro : ui_estilo::cor_suave ), num.c_str() );
                // Etiquetas (teste, aviso) e texto.
                float y = a.y + 9.0f;
                const bool tem_etiqueta = !r.teste.empty() || !r.aviso.empty() || r.bloqueada;
                if( tem_etiqueta ) {
                    float x = a.x + x_texto;
                    if( !r.teste.empty() ) {
                        x += etiqueta( dl, ImVec2( x, y ), r.teste, tema_conv.destaque_claro ) + 6.0f;
                    }
                    if( !r.aviso.empty() ) {
                        x += etiqueta( dl, ImVec2( x, y ), r.aviso, r.cor_aviso ) + 6.0f;
                    }
                    if( r.bloqueada ) {
                        etiqueta( dl, ImVec2( x, y ), _d( "indisponível agora" ), ui_estilo::cor_suave );
                    }
                    y += ImGui::GetTextLineHeight() + 6.0f;
                }
                dl->AddText( ImGui::GetFont(), ImGui::GetFontSize(), ImVec2( a.x + x_texto, y ),
                             ImGui::GetColorU32( r.bloqueada ? ui_estilo::cor_apagado : ui_estilo::cor_texto ),
                             r.texto.c_str(), nullptr, largura_texto );
                ImGui::Dummy( ImVec2( 1.0f, 6.0f ) );
                ImGui::PopID();
            }
            rolar_marcada = false;
        }
};

} // namespace

conversa_ui::resultado conversa_ui::escolher( const dialogue_window &janela, const std::string &nome,
        nc_color cor_nome, const std::vector<talk_data> &respostas, const std::vector<bool> &bloqueada,
        bool especiais )
{
    conversa_janela j( janela, nome, cor_nome, preparar( respostas, bloqueada ), especiais );
    while( true ) {
        ui_manager::redraw();
        if( j.pronto ) {
            break;
        }
        const std::string acao = j.ctxt.handle_input();
        if( j.pronto ) {
            break;
        }
        if( !j.get_is_open() ) {
            j.res.sair = true;
            break;
        }
        if( acao == "ANY_INPUT" ) {
            j.tecla( j.ctxt.get_raw_input().get_first_input() );
            if( j.pronto ) {
                break;
            }
        }
    }
    return j.res;
}
