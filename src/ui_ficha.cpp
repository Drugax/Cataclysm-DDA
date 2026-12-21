#include "ui_ficha.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "avatar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "display.h"
#include "effect.h"
#include "input.h"
#include "input_context.h"
#include "mutation.h"
#include "output.h"
#include "skill.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_manager.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

const ui_estilo::tema &tema_ficha = ui_estilo::turquesa;
const char *const abas[] = { "Resumo", "Habilidades", "Características", "Efeitos" };
constexpr int total_abas = 4;

class ficha_janela : public cataimgui::window
{
    public:
        explicit ficha_janela( avatar &personagem ) :
            cataimgui::window( _d( "Personagem" ), ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                               ImGuiWindowFlags_NoNavFocus ), u( personagem ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
        }

        input_context ctxt;
        bool fechar = false;
        bool classica = false;

        void draw() override {
            const ui_estilo::escopo estilo( tema_ficha );
            cataimgui::window::draw();
        }

        void tecla( int ch ) {
            int numpad = 0;
#if defined(TILES)
            if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
                numpad = ch;
            }
#endif
            const float linha = ImGui::GetTextLineHeightWithSpacing();
            if( ch == KEY_ESCAPE ) {
                fechar = true;
            } else if( ch == KEY_RIGHT || numpad == '6' || ch == '\t' ) {
                aba = ( aba + 1 ) % total_abas;
                trocou = true;
            } else if( ch == KEY_LEFT || numpad == '4' || ch == KEY_BTAB ) {
                aba = ( aba + total_abas - 1 ) % total_abas;
                trocou = true;
            } else if( ch == KEY_UP || numpad == '8' ) {
                rolar = -linha * 3.0f;
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                rolar = linha * 3.0f;
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.8f, 0.86f };
        }

        void draw_controls() override {
            ImGui::PushStyleColor( ImGuiCol_Text, tema_ficha.texto_claro );
            ImGui::SetWindowFontScale( 1.3f );
            ImGui::TextUnformatted( u.get_name().c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            ImGui::SameLine( 0.0f, 16.0f );
            ui_estilo::suave( remove_color_tags( u.male ? _d( "homem" ) : _d( "mulher" ) ).c_str() );
            ImGui::SameLine( ImGui::GetWindowWidth() - 200.0f );
            if( ui_estilo::botao_secundario( _d( "Ficha clássica" ), ImVec2( 180.0f, 0.0f ) ) ) {
                classica = true;
            }
            if( ImGui::BeginTabBar( "abas" ) ) {
                for( int i = 0; i < total_abas; ++i ) {
                    ImGuiTabItemFlags f = trocou && aba == i ? ImGuiTabItemFlags_SetSelected : 0;
                    if( ImGui::BeginTabItem( _d( abas[i] ), nullptr, f ) ) {
                        if( !trocou ) {
                            aba = i;
                        }
                        ImGui::EndTabItem();
                    }
                }
                trocou = false;
                ImGui::EndTabBar();
            }
            const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 1.6f;
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 18.0f, 14.0f ) );
            if( ImGui::BeginChild( "conteudo", ImVec2( 0, altura ), ImGuiChildFlags_Borders |
                                   ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                switch( aba ) {
                    case 0:
                        resumo();
                        break;
                    case 1:
                        habilidades();
                        break;
                    case 2:
                        caracteristicas();
                        break;
                    default:
                        efeitos();
                        break;
                }
                if( rolar != 0.0f ) {
                    ImGui::SetScrollY( ImGui::GetScrollY() + rolar );
                    rolar = 0.0f;
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( "%s", _d( "4/6 ou Tab: trocar de aba  ·  Setas ou 8/2: rolar  ·  Esc: fechar" ) );
            ImGui::PopStyleColor();
        }

    private:
        avatar &u;
        int aba = 0;
        bool trocou = false;
        float rolar = 0.0f;

        static void titulo( const char *t ) {
            ImGui::Spacing();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::turquesa.texto_claro );
            ImGui::TextUnformatted( t );
            ImGui::PopStyleColor();
            ImGui::Separator();
        }

        static void valor( const char *rotulo, const std::string &v, const ImVec4 &cor = ui_estilo::cor_texto ) {
            ui_estilo::suave( rotulo );
            ImGui::SameLine( 180.0f );
            ImGui::PushStyleColor( ImGuiCol_Text, cor );
            ImGui::TextUnformatted( v.c_str() );
            ImGui::PopStyleColor();
        }

        void atributo( const char *nome, int atual, int base, const char *explica ) {
            std::string v = std::to_string( atual );
            if( atual != base ) {
                v += string_format( _d( "  (normal %d)" ), base );
            }
            valor( nome, v, atual < base ? ui_estilo::cor_falta : atual > base ? ui_estilo::cor_tem : ui_estilo::cor_texto );
            ImGui::SameLine( 320.0f );
            ui_estilo::suave( explica );
        }

        void resumo() {
            titulo( _d( "Atributos" ) );
            atributo( _d( "Força" ), u.get_str(), u.get_str_base(), _d( "carregar peso, dano corpo a corpo" ) );
            atributo( _d( "Destreza" ), u.get_dex(), u.get_dex_base(), _d( "acertar golpes e tiros, esquivar" ) );
            atributo( _d( "Inteligência" ), u.get_int(), u.get_int_base(), _d( "aprender, ler, fabricar" ) );
            atributo( _d( "Percepção" ), u.get_per(), u.get_per_base(), _d( "mirar, enxergar, perceber armadilhas" ) );
            titulo( _d( "Estado" ) );
            valor( _d( "Velocidade" ), std::to_string( u.get_speed() ), u.get_speed() < 100 ? ui_estilo::cor_falta :
                   ui_estilo::cor_texto );
            valor( _d( "Vigor" ), string_format( "%d%%", 100 * u.get_stamina() / std::max( 1, u.get_stamina_max() ) ) );
            valor( _d( "Humor" ), std::to_string( u.get_morale_level() ) );
            valor( _d( "Dor" ), std::to_string( u.get_perceived_pain() ) );
            const auto par = []( const std::pair<std::string, nc_color> &p ) {
                return remove_color_tags( p.first );
            };
            const std::string fome = par( display::hunger_text_color( u ) );
            const std::string sede = par( display::thirst_text_color( u ) );
            const std::string sono = par( display::sleepiness_text_color( u ) );
            valor( _d( "Fome" ), fome.empty() ? std::string( "normal" ) : fome );
            valor( _d( "Sede" ), sede.empty() ? std::string( "normal" ) : sede );
            valor( _d( "Sono" ), sono.empty() ? std::string( _d( "descansado" ) ) : sono );
            valor( _d( "Corpo" ), remove_color_tags( display::weight_string( u ) ) );
            valor( _d( "Carga" ), string_format( _d( "%.1f de %.1f kg" ), units::to_kilogram( u.weight_carried() ),
                                           units::to_kilogram( u.weight_capacity() ) ) );
        }

        void habilidades() {
            // Agrupadas pela categoria do jogo; mostra nível, progresso até o próximo
            // e, se a teoria (livros) estiver à frente da prática, o nível de teoria.
            std::map<std::string, std::vector<const Skill *>> grupos;
            for( const Skill &s : Skill::skills ) {
                if( s.obsolete() || s.is_contextual_skill() ) {
                    continue;
                }
                grupos[s.display_category()->display_string()].push_back( &s );
            }
            for( auto &g : grupos ) {
                titulo( g.first.c_str() );
                for( const Skill *s : g.second ) {
                    const SkillLevel &n = u.get_skill_level_object( s->ident() );
                    const int nivel = n.level();
                    const int teoria = n.knowledgeLevel();
                    const int prog = n.exercise();
                    ImGui::PushStyleColor( ImGuiCol_Text, nivel > 0 ? ui_estilo::cor_texto : ui_estilo::cor_suave );
                    ImGui::TextUnformatted( s->name().c_str() );
                    ImGui::PopStyleColor();
                    ImGui::SameLine( 220.0f );
                    ImGui::Text( "%d", nivel );
                    ImGui::SameLine( 260.0f );
                    const ImVec2 a = ImGui::GetCursorScreenPos();
                    const float w = 160.0f;
                    const float h = 6.0f;
                    const ImVec2 c( a.x, a.y + ( ImGui::GetTextLineHeight() - h ) * 0.5f );
                    ImDrawList *dl = ImGui::GetWindowDrawList();
                    dl->AddRectFilled( c, ImVec2( c.x + w, c.y + h ), ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 3.0f );
                    if( prog > 0 ) {
                        dl->AddRectFilled( c, ImVec2( c.x + std::max( h, w * std::clamp( prog / 100.0f, 0.0f, 1.0f ) ), c.y + h ),
                                           ImGui::GetColorU32( tema_ficha.destaque_claro ), 3.0f );
                    }
                    ImGui::Dummy( ImVec2( w, ImGui::GetTextLineHeight() ) );
                    ImGui::SameLine();
                    ui_estilo::suave( string_format( "%d%%", prog ).c_str() );
                    if( teoria > nivel ) {
                        ImGui::SameLine();
                        ImGui::PushStyleColor( ImGuiCol_Text, tema_ficha.texto_claro );
                        ImGui::Text( _d( "  teoria %d (dos livros: praticando sobe mais rápido)" ), teoria );
                        ImGui::PopStyleColor();
                    }
                }
            }
        }

        void caracteristicas() {
            const std::vector<trait_id> lista = u.get_mutations( false );
            if( lista.empty() ) {
                ui_estilo::suave( _d( "Nenhuma característica." ) );
                return;
            }
            for( const trait_id &t : lista ) {
                ImGui::PushStyleColor( ImGuiCol_Text, tema_ficha.texto_claro );
                ImGui::TextUnformatted( remove_color_tags( t->name() ).c_str() );
                ImGui::PopStyleColor();
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextWrapped( "%s", remove_color_tags( t->desc() ).c_str() );
                ImGui::PopStyleColor();
                ImGui::Spacing();
            }
        }

        void efeitos() {
            bool algum = false;
            for( const effect &e : u.get_effects() ) {
                const std::string nome = remove_color_tags( e.disp_name() );
                if( nome.empty() ) {
                    continue;
                }
                algum = true;
                ImGui::PushStyleColor( ImGuiCol_Text, tema_ficha.texto_claro );
                ImGui::TextUnformatted( nome.c_str() );
                ImGui::PopStyleColor();
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextWrapped( "%s", remove_color_tags( e.disp_desc() ).c_str() );
                ImGui::PopStyleColor();
                ImGui::Spacing();
            }
            if( !algum ) {
                ui_estilo::suave( _d( "Nenhum efeito no momento." ) );
            }
        }
};

} // namespace

void ficha_ui::abrir()
{
    avatar &u = get_avatar();
    bool classica = false;
    {
        ficha_janela janela( u );
        while( true ) {
            ui_manager::redraw();
            if( janela.fechar || janela.classica ) {
                break;
            }
            const std::string acao = janela.ctxt.handle_input();
            if( janela.fechar || janela.classica || !janela.get_is_open() ) {
                break;
            }
            if( acao == "ANY_INPUT" ) {
                janela.tecla( janela.ctxt.get_raw_input().get_first_input() );
            }
        }
        classica = janela.classica;
    }
    if( classica ) {
        u.disp_info( true );
    }
}
