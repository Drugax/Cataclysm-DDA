#include "ui_teclas.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "action.h"
#include "cata_utility.h"
#include "cursesdef.h"
#include "game.h"
#include "input.h"
#include "input_context.h"
#include "path_info.h"
#include "string_formatter.h"
#include "localized_comparator.h"
#include "ui_dialogos.h"
#include "ui_estilo.h"

namespace
{

using relogio = std::chrono::steady_clock;

// O que vem marcado da primeira vez (e no "Restaurar padrão").
const std::vector<std::string> &padrao()
{
    static const std::vector<std::string> p = {
        "inventory", "pickup", "drop", "wield", "wear", "eat", "apply", "read",
        "throw", "disassemble", "craft", "construct", "workout", "wait", "sleep", "map"
    };
    return p;
}

// Nomes curtos em português para as ações mais comuns (as outras usam o nome do jogo).
const std::map<std::string, std::string> &nomes_curtos()
{
    static const std::map<std::string, std::string> n = {
        { "inventory", "Inventário" }, { "advinv", "Inventário avançado" },
        { "pickup", "Pegar" }, { "pickup_all", "Pegar tudo em volta" }, { "drop", "Largar" },
        { "wield", "Empunhar" }, { "wear", "Vestir" }, { "take_off", "Tirar roupa" },
        { "eat", "Comer / beber" }, { "apply", "Usar item" }, { "read", "Ler" },
        { "throw", "Arremessar" }, { "fire", "Atirar" }, { "reload_weapon", "Recarregar arma" },
        { "reload_item", "Recarregar item" }, { "unload", "Descarregar" },
        { "disassemble", "Desmontar" }, { "craft", "Fabricar" }, { "recraft", "Fabricar de novo" },
        { "construct", "Construir" }, { "workout", "Treinar (exercício)" }, { "wait", "Esperar" },
        { "sleep", "Dormir" }, { "map", "Mapa" }, { "look", "Olhar em volta" },
        { "examine", "Examinar" }, { "smash", "Esmagar" }, { "butcher", "Carnear" },
        { "open", "Abrir" }, { "close", "Fechar" }, { "chat", "Conversar" },
        { "player_data", "Ficha do personagem" }, { "missions", "Missões" },
        { "messages", "Mensagens" }, { "diary", "Diário" }, { "control_vehicle", "Dirigir veículo" },
        { "mend", "Remendar" }, { "insert", "Guardar em…" }, { "list_items", "Lista de itens perto" },
        { "toggle_run", "Correr" }, { "toggle_crouch", "Agachar" }, { "toggle_prone", "Deitar" },
        { "medical", "Saúde" }, { "morale", "Humor" }, { "bionics", "Biônicos" },
        { "mutations", "Mutações" }, { "sort_armor", "Camadas de roupa" }, { "cast_spell", "Lançar feitiço" },
        { "zones", "Zonas" }, { "loot", "Arrumar zonas" }, { "haul", "Arrastar itens" },
        { "grab", "Agarrar / puxar" }, { "peek", "Espiar" }, { "factions", "Facções" },
        { "quicksave", "Salvamento rápido" }, { "save", "Jogos salvos (salvar/carregar)" },
        { "quickload", "Jogos salvos (carregar)" }, { "keybindings", "Teclas do jogo" },
        { "options", "Opções" }, { "help", "Ajuda" }, { "action_menu", "Menu de ações" },
        { "item_action", "Ações de item" }, { "fire_burst", "Rajada" }
    };
    return n;
}

struct linha {
    std::string id;
    std::string nome;
    std::string tecla;      // "" = sem tecla
};

struct estado_teclas {
    bool carregado = false;
    bool recolhido = false;
    std::vector<std::string> ids;
    std::vector<linha> linhas;
    relogio::time_point atualizado;
    bool sujo = true;
    // Onde foi desenhado (para os cliques).
    bool desenhado = false;
    ImVec2 quadro_min, quadro_max, editar_min, editar_max, recolher_min, recolher_max;
    struct linha_tela {
        ImVec2 min;
        ImVec2 max;
        size_t indice;
    };
    std::vector<linha_tela> telas;
};

estado_teclas &estado()
{
    static estado_teclas e;
    return e;
}

std::string arquivo()
{
    return PATH_INFO::config_dir() + "nova_teclas.txt";
}

void carregar()
{
    estado_teclas &e = estado();
    if( e.carregado ) {
        return;
    }
    e.carregado = true;
    std::ifstream f( arquivo() );
    if( !f ) {
        e.ids = padrao();
        return;
    }
    std::string l;
    bool achou_lista = false;
    while( std::getline( f, l ) ) {
        if( !l.empty() && l.back() == '\r' ) {
            l.pop_back();
        }
        if( l.empty() || l[0] == '#' ) {
            continue;
        }
        if( l.rfind( "recolhido=", 0 ) == 0 ) {
            e.recolhido = l.substr( 10 ) == "1";
            continue;
        }
        achou_lista = true;
        if( look_up_action( l ) != ACTION_NULL ) {
            e.ids.push_back( l );
        }
    }
    if( !achou_lista ) {
        e.ids = padrao();
    }
}

void salvar()
{
    const estado_teclas &e = estado();
    std::ofstream f( arquivo() );
    f << "# Quadro de teclas da nova interface. Uma ação por linha (id do keybindings.json).\n";
    f << "recolhido=" << ( e.recolhido ? "1" : "0" ) << '\n';
    f << "-\n";   // marca que a lista existe (mesmo vazia)
    for( const std::string &id : e.ids ) {
        f << id << '\n';
    }
}

std::string nome_de( const input_context &ctxt, const std::string &id )
{
    const auto it = nomes_curtos().find( id );
    if( it != nomes_curtos().end() ) {
        return _d( it->second.c_str() );
    }
    return ctxt.get_action_name( id );
}

std::string tecla_de( const input_context &ctxt, const std::string &id )
{
    const std::vector<input_event> ks = ctxt.keys_bound_to( id, -1, false );
    if( ks.empty() ) {
        return std::string();
    }
    // Prefere uma tecla que não seja do teclado numérico nem do mouse.
    for( const input_event &k : ks ) {
        if( k.type == input_event_t::keyboard_char || k.type == input_event_t::keyboard_code ) {
            return k.short_description();
        }
    }
    return ks.front().short_description();
}

// Refaz nomes e teclas (as teclas podem mudar no menu de teclas do jogo).
void atualizar()
{
    estado_teclas &e = estado();
    carregar();
    if( !e.sujo && relogio::now() - e.atualizado < std::chrono::seconds( 3 ) ) {
        return;
    }
    const input_context ctxt = get_default_mode_input_context();
    e.linhas.clear();
    for( const std::string &id : e.ids ) {
        e.linhas.push_back( { id, nome_de( ctxt, id ), tecla_de( ctxt, id ) } );
    }
    e.atualizado = relogio::now();
    e.sujo = false;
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

bool dentro( const point &p, const ImVec2 &a, const ImVec2 &b )
{
    return p.x >= a.x && p.x < b.x && p.y >= a.y && p.y < b.y;
}

// Ações que não fazem sentido no quadro (andar, mexer a tela, depuração…).
bool fora_da_lista( action_id a )
{
    if( a <= ACTION_TIMEOUT ) {
        return true;
    }
    if( a >= ACTION_MOVE_FORTH && a <= ACTION_MOVE_UP ) {
        return true;
    }
    if( a >= ACTION_SHIFT_N && a <= ACTION_SHIFT_NW ) {
        return true;
    }
    switch( a ) {
        case ACTION_CYCLE_MOVE:
        case ACTION_CYCLE_MOVE_REVERSE:
        case ACTION_RESET_MOVE:
        case ACTION_CENTER:
        case ACTION_TOGGLE_LANGUAGE_TO_EN:
        case ACTION_SUICIDE:
        case ACTION_DEBUG:
        case ACTION_DISPLAY_SCENT:
        case ACTION_DISPLAY_SCENT_TYPE:
        case ACTION_TOGGLE_DEBUG_MODE:
        case ACTION_DISPLAY_TEMPERATURE:
        case ACTION_DISPLAY_VEHICLE_AI:
        case ACTION_DISPLAY_VISIBILITY:
        case ACTION_DISPLAY_LIGHTING:
        case ACTION_DISPLAY_RADIATION:
        case ACTION_DISPLAY_TRANSPARENCY:
        case ACTION_DISPLAY_NPC_ATTACK_POTENTIAL:
        case ACTION_RELOAD_TILESET:
        case ACTION_ZOOM_IN:
        case ACTION_ZOOM_OUT:
            return true;
        default:
            return false;
    }
}

} // namespace

void teclas_ui::desenhar( ImDrawList *dl, float x0, float y_topo, float y_base )
{
    estado_teclas &e = estado();
    atualizar();
    e.desenhado = false;
    e.telas.clear();
    e.editar_min = e.editar_max = e.recolher_min = e.recolher_max = ImVec2( -1.0f, -1.0f );
    const float alt_texto = ImGui::GetTextLineHeight();
    if( y_base - y_topo < alt_texto * 2.0f + 20.0f ) {
        return;   // sem espaço (janela muito baixa)
    }
    const bool sobre = e.quadro_max.x > e.quadro_min.x && mouse_em( e.quadro_min, e.quadro_max );
    // Bem apagado parado; acende com o mouse em cima.
    const float alfa = sobre ? 1.0f : 0.55f;
    const ImU32 cor_fundo = ImGui::GetColorU32( ImVec4( ui_estilo::cor_cartao.x, ui_estilo::cor_cartao.y,
                            ui_estilo::cor_cartao.z, sobre ? 0.94f : 0.45f ) );
    const ImU32 cor_borda = ImGui::GetColorU32( com_alfa( sobre ? ui_estilo::cor_suave : ui_estilo::cor_borda,
                            sobre ? 1.0f : 0.5f ) );
    const ImU32 cor_texto = ImGui::GetColorU32( com_alfa( ui_estilo::cor_texto, alfa ) );
    const ImU32 cor_suave = ImGui::GetColorU32( com_alfa( ui_estilo::cor_suave, alfa ) );

    if( e.recolhido ) {
        const char *texto = _d( "Teclas  +" );
        const ImVec2 t = ImGui::CalcTextSize( texto );
        const ImVec2 a( x0, y_topo );
        const ImVec2 b( a.x + t.x + 24.0f, a.y + t.y + 12.0f );
        dl->AddRectFilled( a, b, cor_fundo, ( b.y - a.y ) * 0.5f );
        dl->AddRect( a, b, cor_borda, ( b.y - a.y ) * 0.5f );
        dl->AddText( ImVec2( a.x + 12.0f, a.y + 6.0f ), cor_texto, texto );
        e.quadro_min = e.recolher_min = a;
        e.quadro_max = e.recolher_max = b;
        e.desenhado = true;
        return;
    }

    const float pad = 8.0f;
    const float alt_linha = std::max( alt_texto + 5.0f, 21.0f );
    // Largura: a maior tecla + o maior nome.
    float larg_tecla = ImGui::CalcTextSize( "W" ).x;
    float larg_nome = ImGui::CalcTextSize( _d( "Teclas  editar  −" ) ).x;
    for( const linha &l : e.linhas ) {
        larg_tecla = std::max( larg_tecla, ImGui::CalcTextSize( l.tecla.empty() ? "—" : l.tecla.c_str() ).x );
        larg_nome = std::max( larg_nome, ImGui::CalcTextSize( l.nome.c_str() ).x );
    }
    larg_tecla = std::min( larg_tecla, 70.0f ) + 12.0f;
    larg_nome = std::min( larg_nome, 190.0f );
    const float largura = pad * 2.0f + larg_tecla + 8.0f + larg_nome;

    const float alt_titulo = alt_texto + 8.0f;
    const float cabem = std::floor( ( y_base - y_topo - pad * 2.0f - alt_titulo ) / alt_linha );
    const size_t mostrar = std::min( e.linhas.size(), static_cast<size_t>( std::max( 0.0f, cabem ) ) );
    const float altura = pad * 2.0f + alt_titulo + alt_linha * static_cast<float>( std::max<size_t>( mostrar,
                         e.linhas.empty() ? 1 : 0 ) );
    const ImVec2 a( x0, y_topo );
    const ImVec2 b( x0 + largura, y_topo + altura );
    dl->AddRectFilled( a, b, cor_fundo, 10.0f );
    dl->AddRect( a, b, cor_borda, 10.0f );
    e.quadro_min = a;
    e.quadro_max = b;
    e.desenhado = true;

    // Título, "editar" e "−".
    const float yt = a.y + pad;
    dl->AddText( ImVec2( a.x + pad, yt ), cor_suave, _d( "Teclas" ) );
    {
        const char *menos = "−";
        const ImVec2 tm = ImGui::CalcTextSize( menos );
        e.recolher_min = ImVec2( b.x - pad - tm.x - 8.0f, yt - 2.0f );
        e.recolher_max = ImVec2( b.x - pad + 2.0f, yt + tm.y + 2.0f );
        const bool em = sobre && mouse_em( e.recolher_min, e.recolher_max );
        dl->AddText( ImVec2( e.recolher_min.x + 4.0f, yt ), em ? cor_texto : cor_suave, menos );
        const char *ed = "editar";
        const ImVec2 te = ImGui::CalcTextSize( ed );
        e.editar_max = ImVec2( e.recolher_min.x - 4.0f, yt + te.y + 2.0f );
        e.editar_min = ImVec2( e.editar_max.x - te.x - 12.0f, yt - 2.0f );
        if( sobre ) {
            const bool em_ed = mouse_em( e.editar_min, e.editar_max );
            dl->AddRectFilled( e.editar_min, e.editar_max, ImGui::GetColorU32( em_ed ? ui_estilo::cor_cartao_claro :
                               ImVec4( 0, 0, 0, 0 ) ), 6.0f );
            dl->AddText( ImVec2( e.editar_min.x + 6.0f, yt ), em_ed ? cor_texto : cor_suave, ed );
        }
    }

    float y = a.y + pad + alt_titulo;
    if( e.linhas.empty() ) {
        dl->AddText( ImVec2( a.x + pad, y + 2.0f ), cor_suave, _d( "vazio (clique em editar)" ) );
    }
    for( size_t i = 0; i < mostrar; ++i ) {
        const linha &l = e.linhas[i];
        const ImVec2 la( a.x + 4.0f, y );
        const ImVec2 lb( b.x - 4.0f, y + alt_linha );
        const bool em = sobre && mouse_em( la, lb );
        if( em ) {
            dl->AddRectFilled( la, lb, ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 6.0f );
        }
        // Tecla numa "teclinha" arredondada.
        const std::string tecla = l.tecla.empty() ? "—" : l.tecla;
        const ImVec2 ka( a.x + pad, y + 2.0f );
        const ImVec2 kb( ka.x + larg_tecla, y + alt_linha - 2.0f );
        dl->AddRectFilled( ka, kb, ImGui::GetColorU32( com_alfa( ui_estilo::cor_cartao_claro, sobre ? 1.0f : 0.6f ) ),
                           5.0f );
        const ImVec2 tt = ImGui::CalcTextSize( tecla.c_str() );
        dl->PushClipRect( ka, kb, true );
        dl->AddText( ImVec2( ka.x + std::max( 4.0f, ( larg_tecla - tt.x ) * 0.5f ), y + ( alt_linha - tt.y ) * 0.5f ),
                     l.tecla.empty() ? cor_suave : ImGui::GetColorU32( com_alfa( ui_estilo::laranja.destaque_claro, alfa ) ),
                     tecla.c_str() );
        dl->PopClipRect();
        const float xn = kb.x + 8.0f;
        dl->PushClipRect( ImVec2( xn, y ), ImVec2( b.x - pad, y + alt_linha ), true );
        dl->AddText( ImVec2( xn, y + ( alt_linha - alt_texto ) * 0.5f ), em ? ImGui::GetColorU32( ui_estilo::cor_texto ) :
                     cor_texto, l.nome.c_str() );
        dl->PopClipRect();
        e.telas.push_back( { la, lb, i } );
        y += alt_linha;
    }

    // Dica embaixo, só com o mouse em cima.
    if( sobre ) {
        std::string dica = _d( "clique: fazer · botão direito: tirar" );
        if( mostrar < e.linhas.size() ) {
            dica += string_format( _d( " · +%d sem espaço" ), static_cast<int>( e.linhas.size() - mostrar ) );
        }
        const ImVec2 td = ImGui::CalcTextSize( dica.c_str() );
        const ImVec2 da( a.x, b.y + 4.0f );
        const ImVec2 db( da.x + td.x + 16.0f, da.y + td.y + 8.0f );
        dl->AddRectFilled( da, db, ImGui::GetColorU32( ui_estilo::cor_cartao ), 6.0f );
        dl->AddText( ImVec2( da.x + 8.0f, da.y + 4.0f ), ImGui::GetColorU32( ui_estilo::cor_suave ), dica.c_str() );
    }
}

teclas_ui::clique_teclas teclas_ui::clique( const point &p, bool direito, std::string &acao )
{
    estado_teclas &e = estado();
    if( !e.desenhado || !dentro( p, e.quadro_min, e.quadro_max ) ) {
        return clique_teclas::nada;
    }
    if( e.recolhido ) {
        if( !direito ) {
            e.recolhido = false;
            salvar();
        }
        return clique_teclas::consumido;
    }
    if( !direito && dentro( p, e.recolher_min, e.recolher_max ) ) {
        e.recolhido = true;
        salvar();
        return clique_teclas::consumido;
    }
    if( !direito && dentro( p, e.editar_min, e.editar_max ) ) {
        return clique_teclas::editar;
    }
    for( const estado_teclas::linha_tela &l : e.telas ) {
        if( !dentro( p, l.min, l.max ) || l.indice >= e.linhas.size() ) {
            continue;
        }
        if( direito ) {
            const std::string id = e.linhas[l.indice].id;
            e.ids.erase( std::remove( e.ids.begin(), e.ids.end(), id ), e.ids.end() );
            e.sujo = true;
            salvar();
            return clique_teclas::consumido;
        }
        acao = e.linhas[l.indice].id;
        return clique_teclas::executar;
    }
    return clique_teclas::consumido;
}

bool teclas_ui::mouse_sobre()
{
    const estado_teclas &e = estado();
    return ImGui::GetCurrentContext() != nullptr && e.desenhado && mouse_em( e.quadro_min, e.quadro_max );
}

void teclas_ui::editar()
{
    estado_teclas &e = estado();
    carregar();
    const input_context ctxt = get_default_mode_input_context();

    struct opcao {
        std::string id;
        std::string nome;
        std::string tecla;
    };
    std::vector<opcao> todas;
    for( int i = 0; i < NUM_ACTIONS; ++i ) {
        const action_id a = static_cast<action_id>( i );
        if( fora_da_lista( a ) ) {
            continue;
        }
        const std::string id = action_ident( a );
        if( id.empty() || id == "unknown" ) {
            continue;
        }
        todas.push_back( { id, nome_de( ctxt, id ), tecla_de( ctxt, id ) } );
    }
    std::sort( todas.begin(), todas.end(), []( const opcao & x, const opcao & y ) {
        return localized_comparator()( x.nome, y.nome );
    } );

    const ui_estilo::tema &tema = ui_estilo::neutro;
    ui_dialogos::janela_livre j( "##editar_teclas", tema, 720.0f, 0.82f );
    size_t sel = 0;
    bool rolar = true;
    bool fechar = false;
    std::vector<size_t> visiveis;
    const auto marcado = [&]( const std::string & id ) {
        return std::find( e.ids.begin(), e.ids.end(), id ) != e.ids.end();
    };
    const auto alternar = [&]( const std::string & id ) {
        if( marcado( id ) ) {
            e.ids.erase( std::remove( e.ids.begin(), e.ids.end(), id ), e.ids.end() );
        } else {
            e.ids.push_back( id );
        }
        e.sujo = true;
        salvar();
    };

    j.corpo = [&]() {
        ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
        ImGui::SetWindowFontScale( 1.25f );
        ImGui::TextUnformatted( _d( "Quadro de teclas" ) );
        ImGui::SetWindowFontScale( 1.0f );
        ImGui::PopStyleColor();
        ui_estilo::suave( _d( "Marque as ações que quer ver no canto do mapa. As novas entram no fim da lista." ) );
        j.desenhar_filtro();

        const std::string filtro = j.get_filter();
        visiveis.clear();
        for( size_t i = 0; i < todas.size(); ++i ) {
            if( filtro.empty() || lcmatch( todas[i].nome, filtro ) || lcmatch( todas[i].tecla, filtro ) ) {
                visiveis.push_back( i );
            }
        }
        if( !visiveis.empty() && std::find( visiveis.begin(), visiveis.end(), sel ) == visiveis.end() ) {
            sel = visiveis.front();
        }
        const float alt_rodape = ImGui::GetFrameHeightWithSpacing() + ImGui::GetTextLineHeightWithSpacing() + 10.0f;
        ImGui::BeginChild( "##lista", ImVec2( 0.0f, std::max( 120.0f, ImGui::GetContentRegionAvail().y - alt_rodape ) ),
                           true );
        const float alt_linha = std::max( ImGui::GetTextLineHeight() + 8.0f, 26.0f );
        for( const size_t i : visiveis ) {
            const opcao &o = todas[i];
            ImGui::PushID( static_cast<int>( i ) );
            const ImVec2 c0 = ImGui::GetCursorScreenPos();
            const float larg = ImGui::GetContentRegionAvail().x;
            if( ImGui::Selectable( "##o", i == sel, 0, ImVec2( 0.0f, alt_linha ) ) ) {
                sel = i;
                alternar( o.id );
            }
            if( rolar && i == sel ) {
                ImGui::SetScrollHereY( 0.5f );
            }
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const bool m = marcado( o.id );
            const ImVec2 ca( c0.x + 6.0f, c0.y + ( alt_linha - 16.0f ) * 0.5f );
            const ImVec2 cb( ca.x + 16.0f, ca.y + 16.0f );
            dl->AddRect( ca, cb, ImGui::GetColorU32( ui_estilo::cor_suave ), 4.0f );
            if( m ) {
                dl->AddRectFilled( ImVec2( ca.x + 3.0f, ca.y + 3.0f ), ImVec2( cb.x - 3.0f, cb.y - 3.0f ),
                                   ImGui::GetColorU32( ui_estilo::laranja.destaque_claro ), 2.0f );
            }
            const float yt = c0.y + ( alt_linha - ImGui::GetTextLineHeight() ) * 0.5f;
            dl->AddText( ImVec2( cb.x + 10.0f, yt ), ImGui::GetColorU32( m ? ui_estilo::cor_texto : ui_estilo::cor_suave ),
                         o.nome.c_str() );
            const std::string tecla = o.tecla.empty() ? _d( "sem tecla" ) : o.tecla;
            const float lt = ImGui::CalcTextSize( tecla.c_str() ).x;
            dl->AddText( ImVec2( c0.x + larg - lt - 10.0f, yt ),
                         ImGui::GetColorU32( o.tecla.empty() ? ui_estilo::cor_apagado : ui_estilo::laranja.destaque_claro ),
                         tecla.c_str() );
            ImGui::PopID();
        }
        rolar = false;
        ImGui::EndChild();
        ui_estilo::suave( _d( "8/2: mover · 5, Enter ou Espaço: marcar · / : buscar · Esc: fechar" ) );
        if( ui_estilo::botao_secundario( _d( "Restaurar padrão" ), ImVec2( 180.0f, 0.0f ) ) ) {
            e.ids = padrao();
            e.sujo = true;
            salvar();
        }
        ImGui::SameLine( ImGui::GetWindowContentRegionMax().x - 140.0f );
        if( ui_estilo::botao_principal( _d( "Pronto" ), tema, ImVec2( 140.0f, 0.0f ) ) ) {
            fechar = true;
        }
    };

    while( !fechar ) {
        const int ch = j.proxima_tecla();
        j.pegar_acao();
        if( ch == 0 || visiveis.empty() ) {
            if( ch == KEY_ESCAPE ) {
                fechar = true;
            }
            continue;
        }
        const int np = ui_dialogos::tecla_numpad( ch );
        auto pos = std::find( visiveis.begin(), visiveis.end(), sel );
        const size_t k = pos == visiveis.end() ? 0 : static_cast<size_t>( pos - visiveis.begin() );
        if( ch == KEY_ESCAPE ) {
            fechar = true;
        } else if( ch == KEY_UP || np == '8' ) {
            sel = visiveis[k == 0 ? visiveis.size() - 1 : k - 1];
            rolar = true;
        } else if( ch == KEY_DOWN || np == '2' ) {
            sel = visiveis[( k + 1 ) % visiveis.size()];
            rolar = true;
        } else if( ch == KEY_PPAGE || np == '9' ) {
            sel = visiveis[k >= 10 ? k - 10 : 0];
            rolar = true;
        } else if( ch == KEY_NPAGE || np == '3' ) {
            sel = visiveis[std::min( k + 10, visiveis.size() - 1 )];
            rolar = true;
        } else if( ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ' || np == '5' ) {
            if( sel < todas.size() ) {
                alternar( todas[sel].id );
            }
        }
    }
    e.sujo = true;
}
