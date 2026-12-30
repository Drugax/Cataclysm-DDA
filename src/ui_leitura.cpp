#include "ui_leitura.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "input.h"
#include "input_context.h"
#include "item.h"
#include "itype.h"
#include "localized_comparator.h"
#include "map.h"
#include "map_selector.h"
#include "output.h"
#include "recipe.h"
#include "skill.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "magic.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_manager.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

namespace
{

const ui_estilo::tema &tema_ler = ui_estilo::azul;
constexpr float lado_icone = 24.0f;

// Grupos, na ordem em que aparecem.
enum class grupo { ensina, diversao, sabe_tudo, desconhecido, nao_da };

const char *nome_grupo( grupo g )
{
    switch( g ) {
        case grupo::ensina:
            return _d( "Ensina algo para você" );
        case grupo::diversao:
            return _d( "Só diversão" );
        case grupo::sabe_tudo:
            return _d( "Você já aprendeu tudo destes" );
        case grupo::desconhecido:
            return _d( "Nunca abertos (o que ensinam é um mistério)" );
        case grupo::nao_da:
            return _d( "Não dá para ler agora" );
    }
    return "";
}

struct livro {
    item_location loc;
    std::string nome;
    std::string onde;
    std::string tipo;
    std::string variante;
    grupo g = grupo::diversao;
    bool conhecido = true;
    std::string habilidade;      // "costura até 3 (você tem 1)"
    int receitas_novas = 0;
    int alegria = 0;
    std::string capitulo;        // tempo de um capítulo
    bool capitulo_lento = false;
    std::string motivo;          // por que não dá
    std::string descricao;
    bool magia = false;
};

std::string direcao( const point_rel_ms &d )
{
    if( d.y() < 0 ) {
        return d.x() < 0 ? _d( "noroeste" ) : d.x() > 0 ? _d( "nordeste" ) : _d( "norte" );
    }
    if( d.y() > 0 ) {
        return d.x() < 0 ? _d( "sudoeste" ) : d.x() > 0 ? _d( "sudeste" ) : _d( "sul" );
    }
    return d.x() < 0 ? _d( "oeste" ) : d.x() > 0 ? _d( "leste" ) : _d( "aqui" );
}

bool e_livro( const item &it )
{
    return it.is_book() || it.type->can_use( "learn_spell" );
}

livro montar( avatar &u, const item_location &loc, const std::string &onde )
{
    const item &it = *loc;
    livro l;
    l.loc = loc;
    l.nome = remove_color_tags( it.tname( 1, false ) );
    l.onde = onde;
    l.tipo = it.typeId().str();
    l.variante = it.has_itype_variant() ? it.itype_variant().id : std::string();
    l.magia = it.type->can_use( "learn_spell" );
    l.conhecido = u.has_identified( it.typeId() );
    l.descricao = remove_color_tags( it.type->description.translated() );
    std::vector<std::string> motivos;
    const Character *leitor = u.get_book_reader( it, motivos );
    if( leitor == nullptr && !motivos.empty() && !l.magia ) {
        l.g = grupo::nao_da;
        l.motivo = remove_color_tags( motivos.front() );
    }
    if( l.magia ) {
        // Pergaminhos e livros de feitiço: o que importa é o feitiço, não "abrir o livro".
        // Ensina enquanto houver feitiço que você não sabe ou que ainda não está no nível máximo.
        const use_function *uso = it.type->get_use( "learn_spell" );
        const learn_spell_actor *ator = uso != nullptr ? dynamic_cast<const learn_spell_actor *>
                                        ( uso->get_actor_ptr() ) : nullptr;
        bool falta = false;
        std::vector<std::string> partes;
        if( ator != nullptr ) {
            for( const std::string &s : ator->spells ) {
                const spell_id sp( s );
                if( !sp.is_valid() ) {
                    continue;
                }
                const std::string nome = sp->name.translated();
                if( !u.magic->knows_spell( sp ) ) {
                    falta = true;
                    partes.push_back( string_format( _d( "%s (novo)" ), nome ) );
                } else {
                    const spell &f = u.magic->get_spell( sp );
                    if( !f.is_max_level( u ) ) {
                        falta = true;
                    }
                    partes.push_back( string_format( _d( "%s (nível %d de %d)" ), nome, f.get_level(),
                                                     f.get_max_level( u ) ) );
                }
            }
        }
        l.conhecido = true;
        l.habilidade = partes.empty() ? std::string( _d( "ensina uma magia" ) ) :
                       _d( "feitiço: " ) + enumerate_as_string( partes );
        if( l.g != grupo::nao_da ) {
            l.g = falta || partes.empty() ? grupo::ensina : grupo::sabe_tudo;
        }
        return l;
    }
    if( !it.is_book() ) {
        if( l.g != grupo::nao_da ) {
            l.g = grupo::ensina;
        }
        l.habilidade = _d( "ensina uma magia" );
        return l;
    }
    const islot_book &b = *it.type->book;
    if( l.conhecido ) {
        bool ensina = false;
        if( b.skill ) {
            const SkillLevel &nivel = u.get_skill_level_object( b.skill );
            const int atual = nivel.knowledgeLevel();
            if( nivel.can_train() && atual < b.level ) {
                ensina = true;
                l.habilidade = string_format( _d( "%s até %d (você tem %d)" ), b.skill->name(), b.level, atual );
            } else {
                l.habilidade = string_format( _d( "%s até %d (você já tem %d)" ), b.skill->name(), b.level, atual );
            }
        }
        for( const islot_book::recipe_with_description_t &r : b.recipes ) {
            if( !u.knows_recipe( r.recipe ) ) {
                ++l.receitas_novas;
            }
        }
        ensina = ensina || l.receitas_novas > 0;
        l.alegria = u.book_fun_for( it, u );
        if( leitor != nullptr ) {
            const int real = to_turns<int>( u.time_to_read( it, *leitor ) );
            const int normal = to_turns<int>( b.time ) * leitor->read_speed() / 100;
            l.capitulo = to_string_approx( time_duration::from_turns( real ), false );
            l.capitulo_lento = real > normal;
        }
        if( l.g != grupo::nao_da ) {
            l.g = ensina ? grupo::ensina : ( b.skill || !b.recipes.empty() ) && l.alegria <= 0 ? grupo::sabe_tudo :
                  grupo::diversao;
        }
    } else if( l.g != grupo::nao_da ) {
        l.g = grupo::desconhecido;
    }
    return l;
}

std::vector<livro> juntar( avatar &u )
{
    std::vector<livro> r;
    for( item_location &loc : u.all_items_loc() ) {
        if( loc && !loc->is_null() && e_livro( *loc ) ) {
            const std::string onde = loc.has_parent() ? remove_color_tags( loc.parent_item()->tname( 1,
                                     false ) ) : std::string( _d( "com você" ) );
            r.push_back( montar( u, loc, onde ) );
        }
    }
    map &here = get_map();
    const tripoint_bub_ms eu = u.pos_bub();
    for( const tripoint_bub_ms &p : here.points_in_radius( eu, 1 ) ) {
        if( !here.inbounds( p ) || !u.sees( here, p ) ) {
            continue;
        }
        const std::string onde = _d( "chão · " ) + direcao( ( p - eu ).xy() );
        // Cofre trancado e outros móveis lacrados: não dá para mexer no que está dentro.
        if( here.accessible_items( p ) ) {
            for( item &it : here.i_at( p ) ) {
                item_location loc( map_cursor( p ), &it );
                if( e_livro( it ) ) {
                    r.push_back( montar( u, loc, onde ) );
                }
                for( item *dentro : it.all_items_top( pocket_type::CONTAINER ) ) {
                    if( dentro != nullptr && e_livro( *dentro ) ) {
                        r.push_back( montar( u, item_location( loc, dentro ), onde ) );
                    }
                }
            }
        }
    }
    std::stable_sort( r.begin(), r.end(), []( const livro & a, const livro & b ) {
        if( a.g != b.g ) {
            return static_cast<int>( a.g ) < static_cast<int>( b.g );
        }
        if( a.alegria != b.alegria ) {
            return a.alegria > b.alegria;
        }
        return localized_compare( a.nome, b.nome );
    } );
    return r;
}

class leitura_janela : public cataimgui::window
{
    public:
        leitura_janela( avatar &personagem, std::vector<livro> lista ) :
            cataimgui::window( _d( "Ler" ), ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                               ImGuiWindowFlags_NoNavFocus ),
            u( personagem ), livros( std::move( lista ) ) {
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

        input_context ctxt;
        bool filtrando = false;
        bool cancelado = false;
        std::optional<size_t> escolhido;

        void draw() override {
            const ui_estilo::escopo estilo( tema_ler );
            cataimgui::window::draw();
        }

        item_location resultado() const {
            return escolhido ? livros[*escolhido].loc : item_location();
        }

        void tecla( int ch ) {
            if( filtrando ) {
                if( ch == KEY_ESCAPE ) {
                    clear_filter();
                    filtrando = false;
                }
                return;
            }
            int numpad = 0;
#if defined(TILES)
            if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
                numpad = ch;
            }
#endif
            const std::vector<size_t> vis = visiveis();
            const int total = static_cast<int>( vis.size() );
            if( ch == KEY_ESCAPE ) {
                cancelado = true;
            } else if( ch == KEY_UP || numpad == '8' ) {
                marcada = total == 0 ? 0 : ( marcada + total - 1 ) % total;
                rolar = true;
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                marcada = total == 0 ? 0 : ( marcada + 1 ) % total;
                rolar = true;
            } else if( ch == ' ' || ch == '\n' || ch == '\r' || ch == KEY_ENTER || numpad == '5' ) {
                if( marcada < total ) {
                    confirmar( vis[marcada] );
                }
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.86f, 0.86f };
        }

        void draw_controls() override {
            ImGui::PushStyleColor( ImGuiCol_Text, tema_ler.texto_claro );
            ImGui::TextUnformatted( _d( "O que você quer ler?" ) );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ui_estilo::suave( _d( "ler ensina habilidades e receitas, e alguns livros só divertem" ) );
            draw_filter( ctxt, filtrando );
            ImGui::Spacing();
            const std::vector<size_t> vis = visiveis();
            if( !vis.empty() ) {
                marcada = std::clamp( marcada, 0, static_cast<int>( vis.size() ) - 1 );
            }
            const float altura = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 1.8f;
            ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, ImVec2( 10.0f, 0.0f ) );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            if( ImGui::BeginTable( "colunas", 2, ImGuiTableFlags_Resizable ) ) {
                ImGui::TableSetupColumn( _d( "Lista" ), ImGuiTableColumnFlags_WidthStretch, 0.6f );
                ImGui::TableSetupColumn( _d( "Detalhes" ), ImGuiTableColumnFlags_WidthStretch, 0.4f );
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex( 0 );
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 10.0f, 8.0f ) );
                if( ImGui::BeginChild( "lista", ImVec2( 0, altura ), ImGuiChildFlags_Borders |
                                       ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                    desenhar_lista( vis );
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::TableSetColumnIndex( 1 );
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 18.0f, 16.0f ) );
                if( ImGui::BeginChild( "detalhes", ImVec2( 0, altura ), ImGuiChildFlags_Borders |
                                       ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
                    if( !vis.empty() ) {
                        desenhar_detalhes( vis[marcada] );
                    }
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::EndTable();
            }
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( _d( "Setas ou 8/2: escolher  ·  Enter, Espaço ou 5: ler  ·  clique duplo: ler  ·  "
                                "%s: buscar  ·  Esc: fechar" ), ctxt.get_desc( "FILTER" ).c_str() );
            ImGui::PopStyleColor();
        }

    private:
        avatar &u;
        std::vector<livro> livros;
        int marcada = 0;
        bool rolar = false;

        void confirmar( size_t i ) {
            if( livros[i].g != grupo::nao_da ) {
                escolhido = i;
            }
        }

        std::vector<size_t> visiveis() {
            std::vector<size_t> r;
            const std::string filtro = get_filter();
            for( size_t i = 0; i < livros.size(); ++i ) {
                if( filtro.empty() || lcmatch( livros[i].nome, filtro ) || lcmatch( livros[i].habilidade, filtro ) ) {
                    r.push_back( i );
                }
            }
            return r;
        }

        void desenhar_lista( const std::vector<size_t> &vis ) {
            if( vis.empty() ) {
                ui_estilo::suave( _d( "Nenhum livro com você nem no chão em volta." ) );
                return;
            }
            const float alt_linha = std::max( ImGui::GetTextLineHeight() * 2.0f + 12.0f, lado_icone + 14.0f );
            ImDrawList *dl = ImGui::GetWindowDrawList();
            std::optional<grupo> grupo_atual;
            for( size_t k = 0; k < vis.size(); ++k ) {
                const livro &l = livros[vis[k]];
                if( !grupo_atual || *grupo_atual != l.g ) {
                    if( grupo_atual ) {
                        ImGui::Spacing();
                    }
                    ImGui::PushStyleColor( ImGuiCol_Text, l.g == grupo::nao_da ? ui_estilo::cor_suave : tema_ler.texto_claro );
                    ImGui::TextUnformatted( nome_grupo( l.g ) );
                    ImGui::PopStyleColor();
                    grupo_atual = l.g;
                }
                ImGui::PushID( static_cast<int>( vis[k] ) );
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float largura = ImGui::GetContentRegionAvail().x;
                const ImVec2 b( a.x + largura, a.y + alt_linha - 3.0f );
                ImGui::InvisibleButton( "linha", ImVec2( largura, alt_linha ) );
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                if( ImGui::IsItemHovered() && ( delta.x != 0.0f || delta.y != 0.0f ) ) {
                    marcada = static_cast<int>( k );
                }
                if( ImGui::IsItemClicked( ImGuiMouseButton_Left ) ) {
                    marcada = static_cast<int>( k );
                    if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) ) {
                        confirmar( vis[k] );
                    }
                }
                const bool eh = static_cast<int>( k ) == marcada;
                dl->AddRectFilled( a, b, ImGui::GetColorU32( eh ? tema_ler.fundo_suave : ImVec4( 1, 1, 1, 0.025f ) ), 6.0f );
                dl->AddRect( a, b, ImGui::GetColorU32( eh ? tema_ler.destaque_claro : ui_estilo::cor_borda ), 6.0f );
                if( eh && rolar ) {
                    ImGui::SetScrollHereY( 0.5f );
                }
                const ImVec2 centro( a.x + 10.0f + lado_icone * 0.5f, ( a.y + b.y ) * 0.5f );
                if( !l.conhecido ) {
                    ui_estilo::interrogacao( centro, lado_icone * 0.9f );
                } else if( !ui_estilo::sprite_do_tipo( l.tipo, l.variante, centro, lado_icone, dl ) ) {
                    dl->AddRectFilled( ImVec2( centro.x - 7.0f, centro.y - 7.0f ), ImVec2( centro.x + 7.0f, centro.y + 7.0f ),
                                       ImGui::GetColorU32( tema_ler.destaque_claro ), 3.0f );
                }
                const float x = centro.x + lado_icone * 0.5f + 10.0f;
                const float y1 = a.y + 6.0f;
                const float y2 = y1 + ImGui::GetTextLineHeight() + 2.0f;
                const ImVec2 t_onde = ImGui::CalcTextSize( l.onde.c_str() );
                const float x_onde = b.x - 10.0f - t_onde.x;
                dl->AddText( ImVec2( x_onde, y1 ), ImGui::GetColorU32( ui_estilo::cor_suave ), l.onde.c_str() );
                ImGui::PushStyleColor( ImGuiCol_Text, l.g == grupo::nao_da ? ui_estilo::cor_suave : ui_estilo::cor_texto );
                const float lim = std::max( x + 20.0f, x_onde - 12.0f );
                ImGui::RenderTextEllipsis( dl, ImVec2( x, y1 ), ImVec2( lim, y1 + ImGui::GetTextLineHeight() ), lim, lim,
                                           l.nome.c_str(), nullptr, nullptr );
                ImGui::PopStyleColor();
                // Linha 2: o que ensina / motivo.
                std::string sub;
                ImVec4 cor_sub = ui_estilo::cor_suave;
                if( l.g == grupo::nao_da ) {
                    sub = l.motivo;
                    cor_sub = ui_estilo::cor_falta;
                } else if( !l.conhecido ) {
                    sub = _d( "?  leia para descobrir o que ensina" );
                } else {
                    sub = l.habilidade;
                    if( l.receitas_novas > 0 ) {
                        sub += ( sub.empty() ? "" : "  ·  " ) + string_format( _d( "%d %s nova%s" ), l.receitas_novas,
                                l.receitas_novas == 1 ? _d( "receita" ) : _d( "receitas" ), l.receitas_novas == 1 ? "" : _d( "s" ) );
                    }
                    if( l.alegria != 0 ) {
                        sub += ( sub.empty() ? "" : "  ·  " ) + string_format( _d( "alegria %+d" ), l.alegria );
                    }
                    if( l.g == grupo::ensina ) {
                        cor_sub = tema_ler.destaque_claro;
                    }
                }
                ImGui::PushStyleColor( ImGuiCol_Text, cor_sub );
                ImGui::RenderTextEllipsis( dl, ImVec2( x, y2 ), ImVec2( b.x - 10.0f, y2 + ImGui::GetTextLineHeight() ),
                                           b.x - 10.0f, b.x - 10.0f, sub.c_str(), nullptr, nullptr );
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
            rolar = false;
        }

        void desenhar_detalhes( size_t i ) {
            const livro &l = livros[i];
            const ImVec2 c = ImGui::GetCursorScreenPos();
            if( l.conhecido ) {
                ui_estilo::sprite_do_tipo( l.tipo, l.variante, ImVec2( c.x + 20.0f, c.y + 20.0f ), 40.0f );
            } else {
                ui_estilo::interrogacao( ImVec2( c.x + 20.0f, c.y + 20.0f ), 40.0f );
            }
            ImGui::Indent( 52.0f );
            ImGui::PushStyleColor( ImGuiCol_Text, tema_ler.texto_claro );
            ImGui::SetWindowFontScale( 1.3f );
            ImGui::TextWrapped( "%s", l.nome.c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            ui_estilo::suave( l.onde.c_str() );
            ImGui::Unindent( 52.0f );
            ImGui::Spacing();
            if( l.g == grupo::nao_da ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                ImGui::TextWrapped( _d( "Não dá para ler agora: %s" ), l.motivo.c_str() );
                ImGui::PopStyleColor();
                ImGui::Spacing();
            }
            const auto linha = []( const char *r, const std::string & v ) {
                ui_estilo::suave( r );
                ImGui::SameLine( 150.0f );
                ImGui::TextWrapped( "%s", v.c_str() );
            };
            if( !l.conhecido ) {
                ImGui::TextWrapped( "%s", _d( "Você nunca abriu este livro. Lendo um pouco você descobre o que ele ensina." ) );
            } else {
                if( !l.habilidade.empty() ) {
                    linha( _d( "Ensina" ), l.habilidade );
                }
                if( l.receitas_novas > 0 ) {
                    linha( _d( "Receitas" ), string_format( _d( "%d que você ainda não sabe" ), l.receitas_novas ) );
                }
                linha( _d( "Alegria" ), l.alegria == 0 ? std::string( _d( "nenhuma" ) ) : string_format( "%+d", l.alegria ) );
                if( !l.capitulo.empty() ) {
                    linha( _d( "Um capítulo" ), l.capitulo + ( l.capitulo_lento ? _d( "  (difícil para você: demora mais)" ) : "" ) );
                }
            }
            if( !l.descricao.empty() ) {
                ImGui::Spacing();
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextWrapped( "%s", l.descricao.c_str() );
                ImGui::PopStyleColor();
            }
            ImGui::Spacing();
            ImGui::BeginDisabled( l.g == grupo::nao_da );
            if( ui_estilo::botao_principal( _d( "Ler" ), tema_ler, ImVec2( 220.0f, 0.0f ) ) ) {
                confirmar( i );
            }
            ImGui::EndDisabled();
        }
};

} // namespace

item_location leitura_ui::escolher()
{
    avatar &u = get_avatar();
    std::vector<livro> lista = juntar( u );
    if( lista.empty() ) {
        popup( _d( "Você não tem nada para ler, e não há livros por perto." ) );
        return item_location();
    }
    leitura_janela janela( u, std::move( lista ) );
    while( true ) {
        ui_manager::redraw();
        if( janela.escolhido || janela.cancelado ) {
            break;
        }
        const std::string acao = janela.ctxt.handle_input();
        if( janela.escolhido || janela.cancelado || !janela.get_is_open() ) {
            break;
        }
        if( janela.filtrando ) {
            if( acao == "TEXT.CONFIRM" ) {
                janela.filtrando = false;
            } else if( acao == "ANY_INPUT" ) {
                janela.tecla( janela.ctxt.get_raw_input().get_first_input() );
            }
            continue;
        }
        if( acao == "FILTER" ) {
            janela.filtrando = true;
        } else if( acao == "TEXT.CLEAR" ) {
            janela.clear_filter();
        } else if( acao == "TEXT.CONFIRM" ) {
            janela.tecla( '\n' );
        } else if( acao == "ANY_INPUT" ) {
            janela.tecla( janela.ctxt.get_raw_input().get_first_input() );
        }
    }
    return janela.resultado();
}
