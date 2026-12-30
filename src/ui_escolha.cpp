#include "ui_escolha.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <algorithm>
#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "messages.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "damage.h"
#include "flag.h"
#include "inventory_ui.h"
#include "line.h"
#include "input.h"
#include "item.h"
#include "itype.h"
#include "map.h"
#include "map_selector.h"
#include "output.h"
#include "path_info.h"
#include "filesystem.h"
#include "string_formatter.h"
#include "ui_dialogos.h"
#include "ui_estilo.h"
#include "units.h"
#include "units_utility.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vpart_position.h"

namespace
{

// Itens iguais no mesmo lugar viram uma linha ("3 pedras").
struct entrada {
    std::vector<item_location> locais;
    std::string nome;
    std::string lugar;
    std::string tipo;
    std::string variante;
    std::string negado;
    std::string resumo;
    bool por_cargas = false;
    int maximo = 1;
    int quantidade = 1;
    bool marcado = false;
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

void agrupar( const escolha_ui::config &c, const std::vector<item_location> &itens, const std::string &lugar,
              std::vector<entrada> &saida, bool solto = false )
{
    const size_t inicio = saida.size();
    for( const item_location &loc : itens ) {
        if( !loc || loc->is_null() ) {
            continue;
        }
        if( c.mostrar && !c.mostrar( loc ) ) {
            continue;
        }
        bool juntou = false;
        for( size_t i = inicio; i < saida.size(); ++i ) {
            entrada &g = saida[i];
            const bool igual = solto ? g.tipo == loc->typeId().str() &&
                               g.locais.front()->count_by_charges() == loc->count_by_charges() :
                               g.locais.front()->display_stacked_with( *loc );
            if( igual ) {
                g.locais.push_back( loc );
                g.maximo += g.por_cargas ? loc->charges : 1;
                juntou = true;
                break;
            }
        }
        if( juntou ) {
            continue;
        }
        entrada g;
        g.locais.push_back( loc );
        g.nome = remove_color_tags( loc->tname( 1, false ) );
        g.lugar = lugar;
        g.tipo = loc->typeId().str();
        g.variante = loc->has_itype_variant() ? loc->itype_variant().id : std::string();
        g.por_cargas = loc->count_by_charges() && ( loc->charges > 1 || solto );
        g.maximo = g.por_cargas ? loc->charges : 1;
        if( c.negar ) {
            g.negado = remove_color_tags( c.negar( loc ) );
        }
        if( c.resumo ) {
            g.resumo = c.resumo( loc );
        }
        saida.push_back( g );
    }
    for( size_t i = inicio; i < saida.size(); ++i ) {
        saida[i].quantidade = saida[i].maximo;
    }
}

std::vector<entrada> juntar( const escolha_ui::config &c )
{
    std::vector<entrada> r;
    avatar &u = get_avatar();
    if( !c.so_estes.empty() ) {
        agrupar( c, c.so_estes, c.so_estes_lugar, r );
        return r;
    }
    if( !c.so_perto ) {
        std::vector<std::pair<std::string, std::vector<item_location>>> lugares;
        const auto lugar = [&lugares]( const std::string & nome ) -> std::vector<item_location> & {
            for( auto &l : lugares )
            {
                if( l.first == nome ) {
                    return l.second;
                }
            }
            lugares.emplace_back( nome, std::vector<item_location>() );
            return lugares.back().second;
        };
        const item_location na_mao = u.get_wielded_item();
        std::vector<std::vector<item_location>> destacados( c.destaque_nomes.size() );
        for( item_location &loc : u.all_items_loc() ) {
            if( !loc || loc->is_null() ) {
                continue;
            }
            std::string nome;
            const int nivel = c.destaque ? c.destaque( loc ) : 0;
            if( nivel > 0 && static_cast<size_t>( nivel ) <= c.destaque_nomes.size() ) {
                destacados[nivel - 1].push_back( loc );
                continue;
            }
            if( na_mao && loc.get_item() == na_mao.get_item() ) {
                nome = _d( "Na mão" );
            } else if( loc.has_parent() ) {
                nome = _d( "Dentro de: " ) + remove_color_tags( loc.parent_item()->tname( 1, false ) );
            } else {
                nome = _d( "Vestindo" );
            }
            lugar( nome ).push_back( loc );
        }
        // O que você veste vai para o fim: quase nunca é o que se quer jogar ou empunhar.
        std::stable_partition( lugares.begin(), lugares.end(), []( const auto & l ) {
            return l.first != _d( "Vestindo" );
        } );
        // Os grupos em destaque vêm antes de tudo, numa linha por tipo.
        for( size_t k = 0; k < destacados.size(); ++k ) {
            agrupar( c, destacados[k], c.destaque_nomes[k], r, true );
        }
        for( const auto &l : lugares ) {
            agrupar( c, l.second, l.first, r );
        }
    }
    if( c.perto || c.so_perto ) {
        map &here = get_map();
        const tripoint_bub_ms eu = u.pos_bub();
        std::vector<tripoint_bub_ms> casas;
        for( const tripoint_bub_ms &p : here.points_in_radius( eu, 1 ) ) {
            casas.push_back( p );
        }
        std::stable_partition( casas.begin(), casas.end(), [&eu]( const tripoint_bub_ms & p ) {
            return p == eu;
        } );
        for( const tripoint_bub_ms &p : casas ) {
            if( !here.inbounds( p ) || !u.sees( here, p ) ) {
                continue;
            }
            const std::string dir = direcao( ( p - eu ).xy() );
            if( const optional_vpart_position vp = here.veh_at( p ) ) {
                if( const std::optional<vpart_reference> carga = vp->cargo() ) {
                    std::vector<item_location> itens;
                    for( item &it : carga->vehicle().get_items( carga->part() ) ) {
                        itens.emplace_back( vehicle_cursor( carga->vehicle(),
                                                            static_cast<std::ptrdiff_t>( carga->part_index() ) ), &it );
                    }
                    agrupar( c, itens, remove_color_tags( carga->vehicle().name ) + " · " + dir, r );
                }
            }
            std::vector<item_location> itens;
            // Cofre trancado e outros móveis lacrados: não dá para mexer no que está dentro.
            if( here.accessible_items( p ) ) {
                for( item &it : here.i_at( p ) ) {
                    itens.emplace_back( map_cursor( p ), &it );
                }
            }
            const std::string onde = here.has_furn( p ) ? here.furnname( p ) : std::string( _d( "Chão" ) );
            agrupar( c, itens, onde + " · " + dir, r );
        }
    }
    return r;
}

// Desenha a tela e devolve os índices escolhidos (vazio = cancelou).
std::vector<size_t> executar( const escolha_ui::config &c, std::vector<entrada> &itens, bool varios )
{
    const ui_estilo::tema &tema = *c.tema;
    ui_dialogos::janela_livre j( "##escolha", tema, 1100.0f, 0.86f );
    size_t sel = 0;
    // Começa no primeiro item que pode ser escolhido.
    for( size_t i = 0; i < itens.size(); ++i ) {
        if( itens[i].negado.empty() ) {
            sel = i;
            break;
        }
    }
    bool rolar = true;
    std::string pedido;
    std::vector<size_t> visiveis;
    std::string aviso;

    const auto pode = [&]( size_t i ) {
        return i < itens.size() && itens[i].negado.empty();
    };

    j.corpo = [&]() {
        // Título e dica.
        ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
        ImGui::SetWindowFontScale( 1.25f );
        ImGui::TextUnformatted( c.titulo.c_str() );
        ImGui::SetWindowFontScale( 1.0f );
        ImGui::PopStyleColor();
        if( !c.dica.empty() ) {
            ui_estilo::suave( c.dica.c_str() );
        }
        j.desenhar_filtro();

        // Itens visíveis com a busca.
        const std::string filtro = j.get_filter();
        visiveis.clear();
        for( size_t i = 0; i < itens.size(); ++i ) {
            if( filtro.empty() || lcmatch( itens[i].nome, filtro ) ) {
                visiveis.push_back( i );
            }
        }
        if( !visiveis.empty() && std::find( visiveis.begin(), visiveis.end(), sel ) == visiveis.end() ) {
            sel = visiveis.front();
        }

        const float alt_rodape = ImGui::GetTextLineHeightWithSpacing() * 3.0f;
        const float alt = std::max( 120.0f, ImGui::GetContentRegionAvail().y - alt_rodape );
        const float larg = ImGui::GetContentRegionAvail().x;

        // ---------- Lista ----------
        ImGui::BeginChild( "##lista", ImVec2( std::floor( larg * 0.58f ), alt ), true );
        if( visiveis.empty() ) {
            ui_estilo::suave( itens.empty() ? c.vazio.c_str() : _d( "Nenhum item com esse nome." ) );
        }
        const float alt_linha = std::max( ImGui::GetTextLineHeight() + 10.0f, 30.0f );
        std::string lugar_atual;
        for( const size_t i : visiveis ) {
            entrada &g = itens[i];
            if( g.lugar != lugar_atual ) {
                lugar_atual = g.lugar;
                ImGui::Spacing();
                ImGui::PushStyleColor( ImGuiCol_Text, tema.destaque_claro );
                ImGui::TextUnformatted( g.lugar.c_str() );
                ImGui::PopStyleColor();
            }
            ImGui::PushID( static_cast<int>( i ) );
            const ImVec2 c0 = ImGui::GetCursorScreenPos();
            const float larg_linha = ImGui::GetContentRegionAvail().x;
            if( ImGui::Selectable( "##l", i == sel, ImGuiSelectableFlags_AllowDoubleClick,
                                   ImVec2( 0.0f, alt_linha ) ) ) {
                sel = i;
                if( varios && ImGui::GetIO().MousePos.x < c0.x + 26.0f ) {
                    pedido = "marcar";
                } else if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) ) {
                    pedido = varios ? "marcar" : "confirmar";
                }
            }
            if( rolar && i == sel ) {
                ImGui::SetScrollHereY( 0.5f );
            }
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const bool fraco = !g.negado.empty();
            float x = c0.x + 4.0f;
            if( varios ) {
                // Caixinha de marcar.
                const ImVec2 a( x, c0.y + ( alt_linha - 16.0f ) * 0.5f );
                const ImVec2 b( a.x + 16.0f, a.y + 16.0f );
                dl->AddRect( a, b, ImGui::GetColorU32( fraco ? ui_estilo::cor_apagado : ui_estilo::cor_suave ), 4.0f );
                if( g.marcado ) {
                    dl->AddRectFilled( ImVec2( a.x + 3.0f, a.y + 3.0f ), ImVec2( b.x - 3.0f, b.y - 3.0f ),
                                       ImGui::GetColorU32( tema.destaque_claro ), 2.0f );
                }
                x += 24.0f;
            }
            const float lado = alt_linha - 6.0f;
            const ImVec2 centro( x + lado * 0.5f, c0.y + alt_linha * 0.5f );
            if( !ui_estilo::sprite_do_tipo( g.tipo, g.variante, centro, lado, dl ) ) {
                dl->AddRectFilled( ImVec2( centro.x - 5.0f, centro.y - 5.0f ), ImVec2( centro.x + 5.0f, centro.y + 5.0f ),
                                   ImGui::GetColorU32( ui_estilo::cor_suave ), 3.0f );
            }
            if( fraco ) {
                dl->AddRectFilled( ImVec2( centro.x - lado * 0.5f, centro.y - lado * 0.5f ),
                                   ImVec2( centro.x + lado * 0.5f, centro.y + lado * 0.5f ),
                                   ImGui::GetColorU32( ImVec4( ui_estilo::cor_cartao.x, ui_estilo::cor_cartao.y,
                                                       ui_estilo::cor_cartao.z, 0.6f ) ), 4.0f );
            }
            x += lado + 8.0f;
            const float y_txt = c0.y + ( alt_linha - ImGui::GetTextLineHeight() ) * 0.5f;
            std::string nome = g.nome;
            const int total = g.maximo;
            if( varios && g.marcado && g.quantidade != total ) {
                nome += string_format( _d( "  (%d de %d)" ), g.quantidade, total );
            } else if( total > 1 ) {
                nome += string_format( "  ×%d", total );
            }
            const float larg_resumo = g.resumo.empty() ? 0.0f : ImGui::CalcTextSize( g.resumo.c_str() ).x + 12.0f;
            const float limite = c0.x + larg_linha - larg_resumo - 6.0f;
            dl->PushClipRect( ImVec2( x, c0.y ), ImVec2( limite, c0.y + alt_linha ), true );
            dl->AddText( ImVec2( x, y_txt ), ImGui::GetColorU32( fraco ? ui_estilo::cor_suave : ui_estilo::cor_texto ),
                         nome.c_str() );
            dl->PopClipRect();
            if( !g.resumo.empty() ) {
                dl->AddText( ImVec2( c0.x + larg_linha - larg_resumo + 6.0f, y_txt ),
                             ImGui::GetColorU32( fraco ? ui_estilo::cor_apagado : ui_estilo::cor_suave ), g.resumo.c_str() );
            }
            ImGui::PopID();
        }
        rolar = false;
        ImGui::EndChild();

        // ---------- Detalhes do item marcado ----------
        ImGui::SameLine( 0.0f, 12.0f );
        ImGui::BeginChild( "##det", ImVec2( 0.0f, alt ), false );
        if( sel < itens.size() && !visiveis.empty() ) {
            const entrada &g = itens[sel];
            const item_location &loc = g.locais.front();
            const ImVec2 c0 = ImGui::GetCursorScreenPos();
            const float lado = 64.0f;
            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled( c0, ImVec2( c0.x + lado + 8.0f, c0.y + lado + 8.0f ),
                               ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 8.0f );
            ui_estilo::sprite_do_tipo( g.tipo, g.variante, ImVec2( c0.x + 4.0f + lado * 0.5f, c0.y + 4.0f + lado * 0.5f ),
                                       lado, dl );
            ImGui::Dummy( ImVec2( lado + 8.0f, lado + 8.0f ) );
            ImGui::SameLine( 0.0f, 12.0f );
            ImGui::BeginGroup();
            ImGui::PushTextWrapPos( 0.0f );
            ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
            ImGui::TextUnformatted( g.nome.c_str() );
            ImGui::PopStyleColor();
            ui_estilo::suave( g.lugar.c_str() );
            ImGui::TextUnformatted( string_format( "%s %s  ·  %s %s",
                                                   format_volume( loc->volume() ), volume_units_abbr(),
                                                   string_format( "%.2f", convert_weight( loc->weight() ) ), weight_units() ).c_str() );
            ImGui::PopTextWrapPos();
            ImGui::EndGroup();
            if( !g.negado.empty() ) {
                ImGui::Spacing();
                ImGui::PushTextWrapPos( 0.0f );
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                ImGui::TextUnformatted( g.negado.c_str() );
                ImGui::PopStyleColor();
                ImGui::PopTextWrapPos();
            }
            if( c.detalhes ) {
                ImGui::Spacing();
                for( const auto &l : c.detalhes( loc ) ) {
                    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                    ImGui::TextUnformatted( l.first.c_str() );
                    ImGui::PopStyleColor();
                    ImGui::SameLine( 150.0f );
                    ImGui::PushTextWrapPos( 0.0f );
                    ImGui::TextUnformatted( l.second.c_str() );
                    ImGui::PopTextWrapPos();
                }
            }
            const std::string desc = loc->type->description.translated();
            if( !desc.empty() ) {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
                ImGui::PushTextWrapPos( 0.0f );
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
                ImGui::TextUnformatted( remove_color_tags( desc ).c_str() );
                ImGui::PopStyleColor();
                ImGui::PopTextWrapPos();
            }
        }
        ImGui::EndChild();

        // ---------- Rodapé ----------
        size_t marcados = 0;
        for( const entrada &g : itens ) {
            marcados += g.marcado ? 1 : 0;
        }
        const bool pronto = varios ? marcados > 0 : pode( sel ) && !visiveis.empty();
        std::string verbo = c.verbo + _d( "  (Enter)" );
        if( varios && marcados > 0 ) {
            verbo = string_format( _d( "%s %d %s  (Enter)" ), c.verbo, static_cast<int>( marcados ),
                                   marcados == 1 ? _d( "item" ) : _d( "itens" ) );
        }
        if( !pronto ) {
            ImGui::PushStyleVar( ImGuiStyleVar_Alpha, 0.45f );
        }
        if( ui_estilo::botao_principal( verbo.c_str(), tema, ImVec2( 0.0f, 0.0f ) ) ) {
            pedido = "confirmar";
        }
        if( !pronto ) {
            ImGui::PopStyleVar();
        }
        if( varios ) {
            ImGui::SameLine( 0.0f, 8.0f );
            if( ui_estilo::botao_secundario( _d( "Marcar todos  (a)" ), ImVec2( 0.0f, 0.0f ) ) ) {
                pedido = "todos";
            }
        }
        ImGui::SameLine( 0.0f, 8.0f );
        if( ui_estilo::botao_secundario( _d( "Cancelar  (Esc)" ), ImVec2( 0.0f, 0.0f ) ) ) {
            pedido = "cancelar";
        }
        if( !aviso.empty() ) {
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
            ImGui::TextUnformatted( aviso.c_str() );
            ImGui::PopStyleColor();
        } else {
            ui_estilo::suave( varios ?
                              _d( "8/2 ou setas: andar  ·  Espaço ou 5: marcar  ·  a: marcar todos  ·  4/6: quantidade  ·  f ou /: buscar  ·  Enter: confirmar  ·  Esc: cancelar" ) :
                              _d( "8/2 ou setas: andar  ·  Enter ou 5: escolher  ·  f ou /: buscar  ·  Esc: cancelar" ) );
        }
    };

    const auto mover = [&]( int passo ) {
        if( visiveis.empty() ) {
            return;
        }
        auto it = std::find( visiveis.begin(), visiveis.end(), sel );
        long k = it == visiveis.end() ? 0 : static_cast<long>( it - visiveis.begin() );
        const long n = static_cast<long>( visiveis.size() );
        k = ( ( k + passo ) % n + n ) % n;
        sel = visiveis[static_cast<size_t>( k )];
        rolar = true;
    };
    const auto marcar = [&]() {
        if( !pode( sel ) ) {
            aviso = sel < itens.size() ? itens[sel].negado : std::string();
            return;
        }
        itens[sel].marcado = !itens[sel].marcado;
        aviso.clear();
    };
    // Marca (ou desmarca, se já estavam todos marcados) tudo o que está visível e pode ser escolhido.
    const auto marcar_todos = [&]() {
        bool todos = true;
        for( const size_t i : visiveis ) {
            if( pode( i ) && !itens[i].marcado ) {
                todos = false;
            }
        }
        for( const size_t i : visiveis ) {
            if( pode( i ) ) {
                itens[i].marcado = !todos;
                itens[i].quantidade = itens[i].maximo;
            }
        }
        aviso.clear();
    };
    const auto confirmar = [&]() -> bool {
        if( varios )
        {
            for( const entrada &g : itens ) {
                if( g.marcado ) {
                    return true;
                }
            }
            if( pode( sel ) ) {
                // Nada marcado: Enter usa o item da linha.
                itens[sel].marcado = true;
                return true;
            }
            aviso = _d( "Marque algum item primeiro (Espaço ou 5)." );
            return false;
        }
        if( !pode( sel ) || visiveis.empty() )
        {
            aviso = sel < itens.size() ? itens[sel].negado : std::string();
            return false;
        }
        return true;
    };

    while( true ) {
        const int ch = j.proxima_tecla();
        std::string a = j.pegar_acao();
        if( !pedido.empty() ) {
            a = pedido;
            pedido.clear();
        }
        if( a == "cancelar" ) {
            return {};
        }
        if( a == "marcar" ) {
            marcar();
            continue;
        }
        if( a == "todos" ) {
            marcar_todos();
            continue;
        }
        if( a == "confirmar" ) {
            if( confirmar() ) {
                break;
            }
            continue;
        }
        if( ch == 0 ) {
            continue;
        }
        const int np = ui_dialogos::tecla_numpad( ch );
        if( ch == KEY_ESCAPE ) {
            return {};
        } else if( ch == KEY_UP || np == '8' ) {
            mover( -1 );
        } else if( ch == KEY_DOWN || np == '2' ) {
            mover( 1 );
        } else if( ch == KEY_PPAGE ) {
            mover( -10 );
        } else if( ch == KEY_NPAGE ) {
            mover( 10 );
        } else if( varios && ( ch == ' ' || np == '5' ) ) {
            marcar();
        } else if( varios && ( ch == 'a' || ch == 'A' ) ) {
            marcar_todos();
        } else if( varios && ( ch == KEY_LEFT || np == '4' || ch == '-' ) && sel < itens.size() ) {
            entrada &g = itens[sel];
            g.quantidade = std::max( 1, g.quantidade - 1 );
            g.marcado = g.negado.empty();
        } else if( varios && ( ch == KEY_RIGHT || np == '6' || ch == '+' ) && sel < itens.size() ) {
            entrada &g = itens[sel];
            g.quantidade = std::min( g.maximo, g.quantidade + 1 );
            g.marcado = g.negado.empty();
        } else if( ch == '\n' || ch == '\r' || ( !varios && ( ch == ' ' || np == '5' ) ) ) {
            if( confirmar() ) {
                break;
            }
        }
    }
    std::vector<size_t> r;
    if( varios ) {
        for( size_t i = 0; i < itens.size(); ++i ) {
            if( itens[i].marcado && itens[i].negado.empty() ) {
                r.push_back( i );
            }
        }
    } else {
        r.push_back( sel );
    }
    return r;
}

} // namespace

item_location escolha_ui::escolher( const config &c )
{
    std::vector<entrada> itens = juntar( c );
    const std::vector<size_t> r = executar( c, itens, false );
    if( r.empty() || r.front() >= itens.size() ) {
        return item_location();
    }
    return itens[r.front()].locais.front();
}

drop_locations escolha_ui::escolher_varios( const config &c )
{
    std::vector<entrada> itens = juntar( c );
    if( c.marcado_no_inicio ) {
        for( entrada &g : itens ) {
            if( g.negado.empty() && !g.locais.empty() && c.marcado_no_inicio( g.locais.front() ) ) {
                g.marcado = true;
                g.quantidade = g.maximo;
            }
        }
    }
    const std::vector<size_t> r = executar( c, itens, true );
    drop_locations saida;
    for( const size_t i : r ) {
        const entrada &g = itens[i];
        int falta = g.quantidade;
        for( const item_location &loc : g.locais ) {
            if( falta <= 0 ) {
                break;
            }
            if( g.por_cargas ) {
                const int n = std::min( falta, loc->charges );
                saida.emplace_back( loc, n );
                falta -= n;
            } else {
                saida.emplace_back( loc, 1 );
                --falta;
            }
        }
    }
    return saida;
}

// ---------------------------------------------------------------------------
// Configurações prontas
// ---------------------------------------------------------------------------

namespace
{
int dano_corpo_a_corpo( const item &it )
{
    int total = 0;
    for( const damage_type &dt : damage_type::get_all() ) {
        total += it.damage_melee( dt.id );
    }
    return total;
}
} // namespace

item_location escolha_ui::para_empunhar()
{
    avatar &u = get_avatar();
    config c;
    c.titulo = _d( "Empunhar" );
    c.dica = _d( "O que segurar na mão: arma, ferramenta ou qualquer objeto. O que estava na mão vai para uma bolsa." );
    c.tema = &ui_estilo::laranja;
    c.verbo = _d( "Empunhar" );
    c.perto = true;
    c.vazio = _d( "Você não tem nada para empunhar." );
    c.mostrar = []( const item_location & loc ) {
        return loc->made_of( phase_id::SOLID );
    };
    c.negar = [&u]( const item_location & loc ) -> std::string {
        if( u.is_wielding( *loc ) )
        {
            return _d( "Já está na sua mão." );
        }
        const ret_val<void> r = u.can_wield( *loc );
        return r.success() ? std::string() : r.str();
    };
    c.resumo = [&u]( const item_location & loc ) {
        const int dano = dano_corpo_a_corpo( *loc );
        const int custo = loc.obtain_cost( u ) + ( u.is_wielding( *loc ) ? 0 : loc->on_wield_cost( u ) );
        if( dano > 0 ) {
            return string_format( _d( "dano %d  ·  %d mov" ), dano, custo );
        }
        return string_format( _d( "%d mov" ), custo );
    };
    c.detalhes = [&u]( const item_location & loc ) {
        std::vector<std::pair<std::string, std::string>> r;
        for( const damage_type &dt : damage_type::get_all() ) {
            const int d = loc->damage_melee( dt.id );
            if( d > 0 ) {
                r.emplace_back( _d( "Dano (" ) + dt.name.translated() + ")", std::to_string( d ) );
            }
        }
        r.emplace_back( _d( "Tempo do golpe" ), string_format( _d( "%d mov" ), loc->attack_time( u ) ) );
        r.emplace_back( _d( "Para pegar na mão" ), string_format( _d( "%d mov" ), loc.obtain_cost( u ) +
                        ( u.is_wielding( *loc ) ? 0 : loc->on_wield_cost( u ) ) ) );
        return r;
    };
    return escolher( c );
}

namespace
{
std::string &memoria_arremesso()
{
    static std::string m;
    static bool lido = false;
    if( !lido ) {
        lido = true;
        read_from_file_optional( PATH_INFO::config_dir() + "nova_arremesso.txt", [&]( std::istream & in ) {
            std::getline( in, m );
        } );
    }
    return m;
}

// Objetos pequenos e "brutos" (sem uso, sem qualidade de ferramenta, não comida,
// não recipiente) se juntam pelo material: pedra, pedra afiada, sílex… = "pedras".
bool objeto_bruto( const item &it )
{
    return !it.type->has_use() && it.type->qualities.empty() && !it.is_comestible() && !it.is_container() &&
           !it.is_book() && !it.is_gun() && !it.is_armor() && it.volume() / std::max( 1, it.count() ) <= 750_ml;
}
} // namespace

std::string escolha_ui::familia_arremesso( const item &it )
{
    if( objeto_bruto( it ) ) {
        return "material:" + it.get_base_material().id.str();
    }
    return "tipo:" + it.typeId().str();
}

bool escolha_ui::feito_para_arremessar( const item &it )
{
    if( it.has_flag( flag_NPC_THROWN ) ) {
        return true;
    }
    if( !objeto_bruto( it ) ) {
        return false;
    }
    const std::string mat = it.get_base_material().id.str();
    return mat == "stone" || mat == "rock";
}

void escolha_ui::lembrar_arremesso( const item &it )
{
    std::string &m = memoria_arremesso();
    const std::string novo = familia_arremesso( it );
    if( novo == m ) {
        return;
    }
    m = novo;
    write_to_file( PATH_INFO::config_dir() + "nova_arremesso.txt", [&]( std::ostream & out ) {
        out << m << "\n";
    }, nullptr );
}

std::string escolha_ui::ultimo_arremesso()
{
    return memoria_arremesso();
}

item_location escolha_ui::para_arremessar( const std::optional<tripoint_bub_ms> &alvo )
{
    avatar &u = get_avatar();
    const int distancia = alvo ? rl_dist( u.pos_bub(), *alvo ) : 0;
    config c;
    c.titulo = alvo ? _d( "Arremessar no alvo" ) : _d( "Arremessar" );
    c.dica = alvo ? string_format( _d( "O alvo está a %d %s. Só aparece o que você consegue jogar até lá." ), distancia,
                                   distancia == 1 ? _d( "casa" ) : _d( "casas" ) ) :
             _d( "Escolha o que jogar; depois você mira onde." );
    c.tema = &ui_estilo::coral;
    c.verbo = _d( "Arremessar" );
    c.vazio = _d( "Você não tem nada para arremessar." );
    c.negar = [&u, alvo, distancia]( const item_location & loc ) -> std::string {
        const ret_val<void> r = u.can_wield( *loc );
        if( !r.success() )
        {
            return r.str();
        }
        if( u.is_wielding( *loc ) && loc->has_flag( flag_NO_UNWIELD ) )
        {
            return _d( "Faz parte do seu corpo." );
        }
        const int alcance = u.throw_range( *loc );
        if( alcance <= 0 )
        {
            return _d( "Pesado demais para arremessar." );
        }
        if( alvo && alcance < distancia )
        {
            return string_format( _d( "Não alcança: você joga isto a %d %s." ), alcance, alcance == 1 ? _d( "casa" ) : _d( "casas" ) );
        }
        return std::string();
    };
    if( alvo ) {
        // Só o que alcança (o resto só atrapalharia a escolha).
        c.mostrar = [&u, distancia]( const item_location & loc ) {
            return u.throw_range( *loc ) >= distancia && u.can_wield( *loc ).success();
        };
    }
    c.resumo = [&u]( const item_location & loc ) {
        const int alcance = u.throw_range( *loc );
        return alcance > 0 ? string_format( _d( "alcance %d" ), alcance ) : std::string( _d( "pesado" ) );
    };
    // No topo: o que é parecido com o último arremesso e o que é feito para jogar,
    // juntando o que está espalhado em bolsos e bolsas diferentes.
    const std::string ultimo = ultimo_arremesso();
    c.destaque_nomes = { _d( "Parecidos com o último que você jogou" ), _d( "Feitos para arremessar" ) };
    c.destaque = [ultimo, &u]( const item_location & loc ) {
        if( u.is_worn( *loc ) || ( loc->is_container() && !loc->empty_container() ) ) {
            return 0;
        }
        if( !ultimo.empty() && escolha_ui::familia_arremesso( *loc ) == ultimo ) {
            return 1;
        }
        return escolha_ui::feito_para_arremessar( *loc ) ? 2 : 0;
    };
    c.detalhes = [&u]( const item_location & loc ) {
        std::vector<std::pair<std::string, std::string>> r;
        r.emplace_back( _d( "Alcance" ), string_format( _d( "%d casas" ), std::max( 0, u.throw_range( *loc ) ) ) );
        if( u.is_worn( *loc ) ) {
            r.emplace_back( _d( "Atenção" ), _d( "você está vestindo isto: vai tirar antes" ) );
        }
        return r;
    };
    return escolher( c );
}

item_location escolha_ui::recipiente_para_guardar()
{
    avatar &u = get_avatar();
    config c;
    c.titulo = _d( "Guardar dentro de…" );
    c.dica = _d( "Primeiro escolha a bolsa ou recipiente; depois, o que pôr dentro." );
    c.tema = &ui_estilo::violeta;
    c.verbo = _d( "Escolher" );
    c.perto = true;
    c.vazio = _d( "Você não tem onde guardar coisas." );
    c.mostrar = [&u]( const item_location & loc ) {
        return loc->is_container() && !loc->is_corpse() && u.rate_action_insert( loc ) == hint_rating::good;
    };
    c.resumo = []( const item_location & loc ) {
        return string_format( _d( "livre %s %s" ), format_volume( loc->get_remaining_capacity() ), volume_units_abbr() );
    };
    c.detalhes = []( const item_location & loc ) {
        std::vector<std::pair<std::string, std::string>> r;
        r.emplace_back( _d( "Espaço livre" ), string_format( _d( "%s de %s %s" ), format_volume( loc->get_remaining_capacity() ),
                        format_volume( loc->get_total_capacity() ), volume_units_abbr() ) );
        return r;
    };
    return escolher( c );
}

namespace
{
// Os recipientes marcados de uma vez no "Encher" (ver recipiente_para_liquido).
struct fila_de_encher {
    itype_id liquido;
    time_point turno = calendar::turn_zero;
    item_location atual;
    std::vector<item_location> resto;
    int total = 0;
    int feitos = 0;
};
fila_de_encher &fila_encher()
{
    static fila_de_encher f;
    return f;
}

// Quanto do líquido cabe (em porções), com as mesmas regras da tela antiga.
// Igual ao Character::pour_into: um recipiente mole dentro de uma bolsa cheia não
// consegue crescer, então conta também o espaço da bolsa de fora. (Sem isso, um galão
// dentro de uma bolsa lotada aparecia na lista, recebia 0 e o jogo travava pedindo de novo.)
int cabe_liquido( const item_location &loc, const item &liquido )
{
    if( !loc ) {
        return 0;
    }
    Character *carrier = loc.carrier();
    std::string erro;
    int n = carrier != nullptr ? loc->get_remaining_capacity_for_liquid( liquido, *carrier, &erro ) :
            loc->get_remaining_capacity_for_liquid( liquido, loc.where() == item_location::type::map, &erro );
    if( !erro.empty() ) {
        return 0;
    }
    if( n > 0 && !loc->all_pockets_rigid() ) {
        n = std::min( n, loc.max_charges_by_parent_recursive( liquido ).value() );
    }
    return std::max( n, 0 );
}

// Tira da fila o próximo recipiente em que ainda cabe o líquido.
item_location tirar_da_fila( const item &liquido, const item *evitar )
{
    fila_de_encher &f = fila_encher();
    while( !f.resto.empty() ) {
        item_location loc = f.resto.front();
        f.resto.erase( f.resto.begin() );
        f.feitos++;
        if( !loc || loc.get_item() == evitar || cabe_liquido( loc, liquido ) <= 0 ) {
            continue;
        }
        f.atual = loc;
        f.turno = calendar::turn;
        add_msg( m_info, _d( "Agora enchendo: %s (%d de %d)." ), remove_color_tags( loc->tname( 1, false ) ),
                 f.feitos + 1, f.total );
        return loc;
    }
    f = fila_de_encher();
    return item_location();
}
} // namespace

item_location escolha_ui::proximo_da_fila( const item &liquido, const item *evitar )
{
    fila_de_encher &f = fila_encher();
    // A fila vale para o mesmo líquido e enquanto você está enchendo (até 1 hora de jogo
    // desde o último recipiente), para não reaproveitar uma fila velha de outra vez.
    if( f.resto.empty() || f.liquido != liquido.typeId() || calendar::turn - f.turno > 1_hours ) {
        return item_location();
    }
    return tirar_da_fila( liquido, evitar );
}

item_location escolha_ui::proximo_para_encher( const item *cheio, const item &liquido )
{
    fila_de_encher &f = fila_encher();
    if( f.resto.empty() || cheio == nullptr || f.atual.get_item() != cheio ||
        f.liquido != liquido.typeId() ) {
        return item_location();
    }
    return tirar_da_fila( liquido, nullptr );
}

item_location escolha_ui::recipiente_para_liquido( const item &liquido, const item *evitar )
{
    {
        // Ainda sobra líquido no mesmo instante (ex.: despejando de um galão): o jogo
        // pergunta de novo, e a resposta já está na fila dos que você marcou.
        fila_de_encher &f = fila_encher();
        if( !f.resto.empty() && f.liquido == liquido.typeId() && f.turno == calendar::turn ) {
            item_location proximo = tirar_da_fila( liquido, evitar );
            if( proximo ) {
                return proximo;
            }
        }
        f = fila_de_encher();
    }
    // Quanto do líquido cabe (em porções), com as mesmas regras da tela antiga.
    // Igual ao Character::pour_into: um recipiente mole dentro de uma bolsa cheia não
    // consegue crescer, então conta também o espaço da bolsa de fora. (Sem isso, um galão
    // dentro de uma bolsa lotada aparecia na lista, recebia 0 e o jogo travava pedindo de novo.)
    const auto cabe = [&liquido]( const item_location & loc ) -> int {
        return cabe_liquido( loc, liquido );
    };
    const units::volume por_porcao = liquido.charges > 0 ? liquido.volume() / liquido.charges : liquido.volume();
    const auto litros = [por_porcao]( int porcoes ) {
        return string_format( "%s %s", format_volume( por_porcao * porcoes ), volume_units_abbr() );
    };
    config c;
    c.titulo = _d( "Encher com " ) + remove_color_tags( liquido.tname( 1, false ) );
    c.dica = liquido.charges >= item::INFINITE_CHARGES / 2 ?
             std::string( _d( "Fonte sem fim. Enter enche um; Espaço ou 5 marca vários, \"a\" marca todos." ) ) :
             string_format( _d( "Há %s. Enter enche um; Espaço ou 5 marca vários, \"a\" marca todos." ),
                            litros( std::max( 1, liquido.charges ) ) );
    c.tema = &ui_estilo::azul;
    c.verbo = _d( "Encher" );
    c.perto = true;
    c.vazio = _d( "Você não tem nenhum recipiente com espaço para esse líquido." );
    c.mostrar = [evitar, cabe]( const item_location & loc ) {
        return loc.get_item() != evitar && cabe( loc ) > 0;
    };
    c.resumo = [cabe, litros]( const item_location & loc ) {
        return _d( "cabe " ) + litros( cabe( loc ) );
    };
    c.detalhes = [cabe, litros]( const item_location & loc ) {
        std::vector<std::pair<std::string, std::string>> r;
        r.emplace_back( _d( "Cabe" ), litros( cabe( loc ) ) );
        if( !loc->empty_container() ) {
            const std::list<const item *> dentro = loc->all_items_top();
            if( !dentro.empty() ) {
                r.emplace_back( _d( "Já tem" ), remove_color_tags( dentro.front()->tname( dentro.front()->count() ) ) );
            }
        }
        return r;
    };
    const drop_locations marcados = escolher_varios( c );
    if( marcados.empty() ) {
        return item_location();
    }
    fila_de_encher &f = fila_encher();
    f = fila_de_encher();
    for( const drop_location &d : marcados ) {
        if( d.first ) {
            f.resto.push_back( d.first );
        }
    }
    if( f.resto.empty() ) {
        return item_location();
    }
    f.liquido = liquido.typeId();
    f.turno = calendar::turn;
    f.atual = f.resto.front();
    f.resto.erase( f.resto.begin() );
    f.total = static_cast<int>( f.resto.size() ) + 1;
    if( f.total > 1 ) {
        add_msg( m_info, _d( "Enchendo %d recipientes, um depois do outro." ), f.total );
    }
    return f.atual;
}

drop_locations escolha_ui::o_que_guardar( const item_location &recipiente )
{
    avatar &u = get_avatar();
    // As mesmas regras da tela antiga (o que cabe, o que não pode entrar…).
    const std::shared_ptr<inventory_holster_preset> regras =
        std::make_shared<inventory_holster_preset>( recipiente, &u );
    config c;
    c.titulo = _d( "Guardar em: " ) + remove_color_tags( recipiente->tname( 1, false ) );
    c.dica = string_format( _d( "Espaço livre: %s %s. Marque o que guardar (Espaço ou 5) e confirme com Enter." ),
                            format_volume( recipiente->get_remaining_capacity() ), volume_units_abbr() );
    c.tema = &ui_estilo::violeta;
    c.verbo = _d( "Guardar" );
    c.perto = true;
    c.vazio = _d( "Nada cabe aí." );
    c.mostrar = [regras]( const item_location & loc ) {
        return regras->is_shown( loc );
    };
    c.negar = [regras]( const item_location & loc ) {
        return regras->get_denial( loc );
    };
    c.resumo = []( const item_location & loc ) {
        return string_format( "%s %s", format_volume( loc->volume() ), volume_units_abbr() );
    };
    return escolher_varios( c );
}

item_location escolha_ui::para_desmontar()
{
    avatar &u = get_avatar();
    const inventory &inv = u.crafting_inventory();
    // O que a desmontagem rende ("2 retalhos de algodão, 1 botão…").
    const auto rende = []( const item_location & loc ) {
        std::vector<item_comp> comps = loc->get_uncraft_components();
        std::sort( comps.begin(), comps.end() );
        auto it = comps.begin();
        while( ( it = std::adjacent_find( it, comps.end() ) ) != comps.end() ) {
            ++( it->count );
            comps.erase( std::next( it ) );
        }
        return enumerate_as_string( comps.begin(), comps.end(), []( const item_comp & c ) {
            return c.to_string();
        } );
    };
    const auto tempo = [&u]( const item_location & loc ) {
        return to_string_clipped( recipe_dictionary::get_uncraft( loc->typeId() ).time_to_craft( u,
                                  recipe_time_flag::ignore_proficiencies ) );
    };
    config c;
    c.titulo = _d( "Desmontar" );
    c.dica = _d( "Desmontar um item devolve as partes dele (pano, botões, parafusos…). Leva tempo e às vezes ferramentas." );
    c.tema = &ui_estilo::areia;
    c.verbo = _d( "Desmontar" );
    c.perto = true;
    c.vazio = _d( "Você não tem nada que dê para desmontar." );
    c.mostrar = []( const item_location & loc ) {
        return !recipe_dictionary::get_uncraft( loc->typeId() ).is_null();
    };
    c.negar = [&u, &inv]( const item_location & loc ) -> std::string {
        const ret_val<void> r = u.can_disassemble( *loc, inv );
        return r.success() ? std::string() : r.str();
    };
    c.resumo = tempo;
    c.detalhes = [rende, tempo]( const item_location & loc ) {
        std::vector<std::pair<std::string, std::string>> r;
        r.emplace_back( _d( "Tempo" ), tempo( loc ) );
        const std::string o_que = rende( loc );
        if( !o_que.empty() ) {
            r.emplace_back( _d( "Rende" ), o_que );
        }
        return r;
    };
    return escolher( c );
}
