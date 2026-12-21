#include "ui_atalhos.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <array>
#include <cctype>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "avatar.h"
#include "avatar_action.h"
#include "cata_utility.h"
#include "character.h"
#include "game.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "magic.h"
#include "messages.h"
#include "options.h"
#include "output.h"
#include "panels.h"
#include "path_info.h"
#include "string_formatter.h"
#include "ui_escolha.h"
#include "ui_estilo.h"
#include "worldfactory.h"

static const flag_id flag_FROZEN( "FROZEN" );

namespace
{

constexpr int total_slots = 10;

struct atalho {
    std::string tipo;       // id do tipo de item; vazio = quadrado livre
    std::string variante;
};

struct estado_atalhos {
    std::array<atalho, total_slots> slots;
    std::string de_quem;     // nome do personagem cujos atalhos estão carregados
    std::array<ImVec2, total_slots> min_slot;
    std::array<ImVec2, total_slots> max_slot;
    bool desenhada = false;
};

estado_atalhos &estado()
{
    static estado_atalhos e;
    return e;
}

std::string arquivo()
{
    return PATH_INFO::config_dir() + "nova_atalhos.txt";
}

// De quem são os atalhos: mundo + personagem (um personagem novo com o mesmo nome em
// outro mundo não herda a barra; num personagem novo, start_game limpa a barra).
std::string chave_personagem()
{
    std::string mundo = world_generator->active_world != nullptr ? world_generator->active_world->world_name :
                        std::string();
    for( char &c : mundo ) {
        if( c == '|' ) {
            c = '_';
        }
    }
    return mundo + "/" + get_avatar().get_name();
}

// Formato: uma linha por atalho: "mundo/personagem|slot|tipo|variante".
void carregar_se_preciso()
{
    estado_atalhos &e = estado();
    const std::string nome = chave_personagem();
    if( e.de_quem == nome ) {
        return;
    }
    e.de_quem = nome;
    e.slots = {};
    bool achou = false;
    std::array<atalho, total_slots> antigos{};
    read_from_file_optional( arquivo(), [&]( std::istream & in ) {
        std::string linha;
        while( std::getline( in, linha ) ) {
            std::vector<std::string> partes;
            size_t ini = 0;
            for( size_t fim; ( fim = linha.find( '|', ini ) ) != std::string::npos; ini = fim + 1 ) {
                partes.push_back( linha.substr( ini, fim - ini ) );
            }
            partes.push_back( linha.substr( ini ) );
            if( partes.size() < 4 ) {
                continue;
            }
            const int s = std::atoi( partes[1].c_str() );
            if( s < 0 || s >= total_slots ) {
                continue;
            }
            if( partes[0] == nome ) {
                e.slots[s] = { partes[2], partes[3] };
                achou = true;
            } else if( partes[0] == get_avatar().get_name() ) {
                antigos[s] = { partes[2], partes[3] };   // formato antigo (só o nome)
            }
        }
    } );
    if( !achou ) {
        e.slots = antigos;
    }
}

void salvar()
{
    estado_atalhos &e = estado();
    // Mantém as linhas dos outros personagens e reescreve as deste.
    std::vector<std::string> outras;
    read_from_file_optional( arquivo(), [&]( std::istream & in ) {
        std::string linha;
        while( std::getline( in, linha ) ) {
            if( linha.rfind( e.de_quem + "|", 0 ) != 0 && !linha.empty() ) {
                outras.push_back( linha );
            }
        }
    } );
    write_to_file( arquivo(), [&]( std::ostream & out ) {
        for( const std::string &l : outras ) {
            out << l << "\n";
        }
        for( int s = 0; s < total_slots; ++s ) {
            if( !e.slots[s].tipo.empty() ) {
                out << e.de_quem << "|" << s << "|" << e.slots[s].tipo << "|" << e.slots[s].variante << "\n";
            }
        }
    }, nullptr );
}

// Todos os itens desse tipo que você carrega (na mão, na roupa, em bolsas).
std::vector<item_location> carregados( const std::string &tipo )
{
    std::vector<item_location> r;
    for( item_location &loc : get_avatar().all_items_loc() ) {
        if( loc && !loc->is_null() && loc->typeId().str() == tipo ) {
            r.push_back( loc );
        }
    }
    return r;
}

// Atalho de item feito para arremessar (pedra, faca de arremesso…)? Guarda a
// "família" (todas as pedras juntas) ou vazio se não for de arremesso.
const std::string &familia_de_arremesso( const std::string &tipo )
{
    static std::map<std::string, std::string> cache;
    const auto it = cache.find( tipo );
    if( it != cache.end() ) {
        return it->second;
    }
    std::string fam;
    const itype_id id( tipo );
    if( id.is_valid() ) {
        const item modelo( id );
        if( escolha_ui::feito_para_arremessar( modelo ) ) {
            fam = escolha_ui::familia_arremesso( modelo );
        }
    }
    return cache.emplace( tipo, fam ).first->second;
}

// O que o atalho conta: o tipo exato ou, se for de arremesso, a família toda.
std::vector<item_location> carregados_do_atalho( const std::string &tipo )
{
    const std::string &fam = familia_de_arremesso( tipo );
    if( fam.empty() ) {
        return carregados( tipo );
    }
    avatar &u = get_avatar();
    std::vector<item_location> r;
    for( item_location &loc : u.all_items_loc() ) {
        if( loc && !loc->is_null() && !u.is_worn( *loc ) && !loc->is_container() &&
            escolha_ui::familia_arremesso( *loc ) == fam ) {
            r.push_back( loc );
        }
    }
    return r;
}

int quantidade( const std::vector<item_location> &locs )
{
    int n = 0;
    for( const item_location &l : locs ) {
        n += l->count();
    }
    return n;
}

std::string rotulo_tecla( int s )
{
    return s == 9 ? "0" : std::to_string( s + 1 );
}

// Feitiços ficam no mesmo arquivo, com o tipo "feitico:<id>".
const std::string prefixo_feitico = "feitico:";

bool eh_feitico( const atalho &a )
{
    return a.tipo.rfind( prefixo_feitico, 0 ) == 0;
}

spell_id id_feitico( const atalho &a )
{
    return spell_id( a.tipo.substr( prefixo_feitico.size() ) );
}

// O personagem conhece o feitiço do atalho? (Se sim, devolve o feitiço.)
spell *feitico_conhecido( const atalho &a )
{
    avatar &u = get_avatar();
    const spell_id id = id_feitico( a );
    if( !id.is_valid() || !u.magic->knows_spell( id ) ) {
        return nullptr;
    }
    return &u.magic->get_spell( id );
}

std::string nome_do_atalho( const atalho &a )
{
    if( eh_feitico( a ) ) {
        const spell_id id = id_feitico( a );
        return id.is_valid() ? remove_color_tags( id->name.translated() ) : a.tipo;
    }
    return item::nname( itype_id( a.tipo ) );
}

// Desenha o que está no quadrado (desenho do item e quantidade, ou o feitiço).
// Devolve a quantidade (para itens) ou 1/0 (feitiço lançável ou não).
int desenhar_conteudo( ImDrawList *dl, const ImVec2 &a, const ImVec2 &b, float lado, const atalho &at )
{
    const ImVec2 c( ( a.x + b.x ) * 0.5f, ( a.y + b.y ) * 0.5f + 2.0f );
    if( eh_feitico( at ) ) {
        spell *sp = feitico_conhecido( at );
        avatar &u = get_avatar();
        const bool pode = sp != nullptr && u.magic->has_enough_energy( u, *sp );
        // Um "brilho" anil com as iniciais do feitiço.
        const float r = lado * 0.5f - 9.0f;
        dl->AddCircleFilled( c, r, ImGui::GetColorU32( ui_estilo::anil.fundo_suave ), 24 );
        dl->AddCircle( c, r, ImGui::GetColorU32( ui_estilo::anil.destaque_claro ), 24, 1.5f );
        std::string nome = nome_do_atalho( at );
        std::string iniciais;
        bool novo = true;
        for( size_t i = 0; i < nome.size() && iniciais.size() < 2; ++i ) {
            const unsigned char ch = static_cast<unsigned char>( nome[i] );
            if( ch == ' ' ) {
                novo = true;
            } else if( novo && ch < 0x80 ) {
                iniciais += static_cast<char>( std::toupper( ch ) );
                novo = false;
            } else {
                novo = false;
            }
        }
        const ImVec2 t = ImGui::CalcTextSize( iniciais.c_str() );
        dl->AddText( ImVec2( c.x - t.x * 0.5f, c.y - t.y * 0.5f ), ImGui::GetColorU32( ui_estilo::anil.texto_claro ),
                     iniciais.c_str() );
        if( !pode ) {
            dl->AddRectFilled( a, b, ImGui::GetColorU32( ImVec4( 0, 0, 0, 0.55f ) ), 8.0f );
        }
        return pode ? 1 : 0;
    }
    const bool de_arremesso = !familia_de_arremesso( at.tipo ).empty();
    const int n = quantidade( carregados_do_atalho( at.tipo ) );
    if( de_arremesso ) {
        // Marquinha coral no canto: este atalho já entra mirando.
        dl->AddTriangleFilled( ImVec2( b.x - 13.0f, a.y + 2.0f ), ImVec2( b.x - 2.0f, a.y + 2.0f ),
                               ImVec2( b.x - 2.0f, a.y + 13.0f ), ImGui::GetColorU32( ui_estilo::coral.destaque_claro ) );
    }
    if( !ui_estilo::sprite_do_tipo( at.tipo, at.variante, c, lado - 14.0f, dl ) ) {
        dl->AddRectFilled( ImVec2( c.x - 8.0f, c.y - 8.0f ), ImVec2( c.x + 8.0f, c.y + 8.0f ),
                           ImGui::GetColorU32( ui_estilo::cor_suave ), 4.0f );
    }
    if( n == 0 ) {
        // Acabou: apaga o quadrado.
        dl->AddRectFilled( a, b, ImGui::GetColorU32( ImVec4( 0, 0, 0, 0.55f ) ), 8.0f );
    }
    const std::string q = string_format( "%dx", n );
    const ImVec2 tq = ImGui::CalcTextSize( q.c_str() );
    dl->AddText( ImVec2( b.x - tq.x - 4.0f, b.y - tq.y - 1.0f ),
                 ImGui::GetColorU32( n == 0 ? ui_estilo::cor_falta : ui_estilo::cor_texto ), q.c_str() );
    return n;
}

// Comida ou bebida dentro de um recipiente (ex.: a água dentro da garrafa).
const item *comestivel_dentro( const item &recipiente )
{
    for( const item *dentro : recipiente.all_items_top( pocket_type::CONTAINER ) ) {
        if( dentro != nullptr && dentro->is_comestible() ) {
            return dentro;
        }
    }
    return nullptr;
}

void definir( int s, const item &it )
{
    estado_atalhos &e = estado();
    // Arrastou uma garrafa de água? O atalho guarda a ÁGUA (o que se bebe), não a
    // garrafa: assim conta a água de todas as garrafas e o número bebe direto.
    const item *alvo = &it;
    if( !it.is_comestible() ) {
        if( const item *dentro = comestivel_dentro( it ) ) {
            alvo = dentro;
        }
    }
    const atalho novo{ alvo->typeId().str(), alvo->has_itype_variant() ? alvo->itype_variant().id : std::string() };
    // O mesmo item em dois quadrados não faz sentido: tira dos outros.
    for( int k = 0; k < total_slots; ++k ) {
        if( k != s && e.slots[k].tipo == novo.tipo && e.slots[k].variante == novo.variante ) {
            e.slots[k] = {};
        }
    }
    e.slots[s] = novo;
    salvar();
}

// Guarda a arma da mão numa bolsa (sem perguntar); se não couber, o jogo pergunta.
void guardar_arma( avatar &u )
{
    item_location na_mao = u.get_wielded_item();
    if( !na_mao ) {
        return;
    }
    item &arma = *na_mao;
    const std::string nome = arma.tname();
    item_pocket *bolso = u.best_pocket( arma, &arma ).second;
    if( bolso != nullptr ) {
        static_cast<Character &>( u ).store( bolso, arma );   // avatar::store(JsonOut) esconde este
        add_msg( m_info, _d( "Você guarda %s." ), nome );
    } else {
        u.unwield();
    }
}

} // namespace

void atalhos_ui::usar( int slot )
{
    if( slot < 0 || slot >= total_slots ) {
        return;
    }
    carregar_se_preciso();
    estado_atalhos &e = estado();
    const atalho a = e.slots[slot];
    if( a.tipo.empty() ) {
        add_msg( m_info, _d( "O atalho %s está vazio. Arraste um item para ele na tela do inventário." ),
                 rotulo_tecla( slot ) );
        return;
    }
    if( eh_feitico( a ) ) {
        spell *sp = feitico_conhecido( a );
        if( sp == nullptr ) {
            add_msg( m_info, _d( "Você não conhece o feitiço do atalho %s." ), rotulo_tecla( slot ) );
            return;
        }
        avatar &u = get_avatar();
        u.magic->last_spell = sp->id();
        u.cast_spell( *sp, false, std::nullopt );
        return;
    }
    std::vector<item_location> locs = carregados_do_atalho( a.tipo );
    if( locs.empty() ) {
        add_msg( m_info, _d( "Você não está carregando nenhum item do atalho %s." ), rotulo_tecla( slot ) );
        return;
    }
    avatar &u = get_avatar();
    if( !familia_de_arremesso( a.tipo ).empty() ) {
        // Item de arremesso: vai direto para a mira. Prefere o que já está na mão,
        // depois o mesmo tipo do atalho, depois qualquer um da família.
        const item_location mao = u.get_wielded_item();
        item_location escolhido;
        for( item_location &l : locs ) {
            if( mao && l.get_item() == mao.get_item() ) {
                escolhido = l;
                break;
            }
        }
        if( !escolhido ) {
            for( item_location &l : locs ) {
                if( l->typeId().str() == a.tipo ) {
                    escolhido = l;
                    break;
                }
            }
        }
        if( !escolhido ) {
            escolhido = locs.front();
        }
        avatar_action::plthrow( u, escolhido );
        return;
    }
    const item_location na_mao = u.get_wielded_item();
    // Apertou o atalho da arma que já está na mão: guarda (deixa a mão livre).
    if( na_mao && na_mao->typeId().str() == a.tipo && !na_mao->is_comestible() &&
        ( na_mao->is_gun() || na_mao->is_melee() ) ) {
        guardar_arma( u );
        return;
    }
    // Comida/bebida: escolhe uma que dê para consumir agora: não congelada e,
    // entre essas, a que estraga primeiro. Vale também para recipientes (garrafas).
    const auto o_que_se_come = []( const item_location & l ) -> const item * {
        if( l->is_comestible() )
        {
            return l.get_item();
        }
        return comestivel_dentro( *l );
    };
    if( o_que_se_come( locs.front() ) != nullptr ) {
        std::vector<item_location> boas;
        for( item_location &l : locs ) {
            const item *c = o_que_se_come( l );
            if( c != nullptr && !c->is_frozen_liquid() && !c->has_flag( flag_FROZEN ) ) {
                boas.push_back( l );
            }
        }
        if( boas.empty() ) {
            add_msg( m_info, _d( "Tudo o que você tem de %s está congelado. Espere descongelar ou aqueça." ),
                     remove_color_tags( o_que_se_come( locs.front() )->tname( 1, false ) ) );
            return;
        }
        std::stable_sort( boas.begin(), boas.end(), [&]( const item_location & a, const item_location & b ) {
            const item *ca = o_que_se_come( a );
            const item *cb = o_que_se_come( b );
            const bool sa = ca->goes_bad();
            const bool sb = cb->goes_bad();
            if( sa != sb ) {
                return sa;   // o que estraga vem antes do que não estraga
            }
            return sa && ca->get_shelf_life() - ca->get_rot() < cb->get_shelf_life() - cb->get_rot();
        } );
        locs = boas;
    }
    // Prefere um que não esteja na mão (para comer/usar o "de reserva").
    item_location loc = locs.front();
    for( item_location &l : locs ) {
        if( !na_mao || l.get_item() != na_mao.get_item() ) {
            loc = l;
            break;
        }
    }
    // Recipiente com comida/bebida (atalho antigo da garrafa): consome o que está dentro.
    if( !loc->is_comestible() ) {
        if( const item *dentro = comestivel_dentro( *loc ) ) {
            item_location conteudo( loc, const_cast<item *>( dentro ) );
            avatar_action::eat( u, conteudo );
            return;
        }
    }
    const item &it = *loc;
    if( it.is_comestible() ) {
        avatar_action::eat( u, loc );
    } else if( it.is_gun() || ( it.is_melee() && !it.type->has_use() ) ) {
        // A arma que estava na mão passa a ocupar este mesmo quadrado.
        const bool tinha_arma = na_mao && !na_mao->is_null();
        item anterior = tinha_arma ? *na_mao : item();
        if( u.wield( loc ) && tinha_arma ) {
            definir( slot, anterior );
        }
    } else if( it.type->has_use() ) {
        avatar_action::use_item( u, loc );
    } else if( it.is_book() ) {
        u.read( loc );
    } else {
        g->inventory_item_menu( loc );
    }
}

void atalhos_ui::faixa_do_mapa( float &x_ini, float &x_fim )
{
    const ImVec2 tela = ImGui::GetIO().DisplaySize;
    // Largura do mapa = tela menos a coluna lateral (de um lado ou do outro).
    panel_manager &mgr = panel_manager::get_manager();
    const bool direita = get_option<std::string>( "SIDEBAR_POSITION" ) == "right";
    const float px_col = TERMX > 0 ? tela.x / static_cast<float>( TERMX ) : 8.0f;
    x_ini = direita ? 0.0f : mgr.get_width_left() * px_col;
    x_fim = direita ? tela.x - mgr.get_width_right() * px_col : tela.x;
}

void atalhos_ui::area_da_barra( ImVec2 &a, ImVec2 &b )
{
    const ImVec2 tela = ImGui::GetIO().DisplaySize;
    float x_ini = 0.0f;
    float x_fim = tela.x;
    faixa_do_mapa( x_ini, x_fim );
    const float lado = 46.0f;
    const float vao = 6.0f;
    const float largura = total_slots * lado + ( total_slots - 1 ) * vao;
    a = ImVec2( ( x_ini + x_fim ) * 0.5f - largura * 0.5f, tela.y - lado - 12.0f );
    b = ImVec2( a.x + largura, a.y + lado );
}

void atalhos_ui::desenhar()
{
#if defined(TILES)
    estado_atalhos &e = estado();
    e.desenhada = false;
    if( ImGui::GetCurrentContext() == nullptr ) {
        return;
    }
    carregar_se_preciso();
    ImVec2 area_min;
    ImVec2 area_max;
    atalhos_ui::area_da_barra( area_min, area_max );
    const float lado = 46.0f;
    const float vao = 6.0f;
    const float x0 = area_min.x;
    const float y0 = area_min.y;
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    for( int s = 0; s < total_slots; ++s ) {
        const ImVec2 a( x0 + s * ( lado + vao ), y0 );
        const ImVec2 b( a.x + lado, a.y + lado );
        e.min_slot[s] = a;
        e.max_slot[s] = b;
        const bool sobre = mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y;
        dl->AddRectFilled( a, b, ImGui::GetColorU32( ImVec4( ui_estilo::cor_cartao.x, ui_estilo::cor_cartao.y,
                           ui_estilo::cor_cartao.z, sobre ? 1.0f : 0.88f ) ), 8.0f );
        dl->AddRect( a, b, ImGui::GetColorU32( sobre ? ui_estilo::turquesa.destaque_claro : ui_estilo::cor_borda ),
                     8.0f );
        const atalho &at = e.slots[s];
        if( !at.tipo.empty() ) {
            desenhar_conteudo( dl, a, b, lado, at );
        }
        const std::string num = rotulo_tecla( s );
        dl->AddText( ImVec2( a.x + 5.0f, a.y + 2.0f ), ImGui::GetColorU32( ui_estilo::cor_suave ), num.c_str() );
    }
    e.desenhada = true;
#endif
}

bool atalhos_ui::clique( const point &p )
{
    const estado_atalhos &e = estado();
    if( !e.desenhada ) {
        return false;
    }
    for( int s = 0; s < total_slots; ++s ) {
        if( p.x >= e.min_slot[s].x && p.x < e.max_slot[s].x && p.y >= e.min_slot[s].y &&
            p.y < e.max_slot[s].y ) {
            usar( s );
            return true;
        }
    }
    return false;
}

void atalhos_ui::desenhar_no_inventario( const item_location &arrastando, const char *payload )
{
    carregar_se_preciso();
    estado_atalhos &e = estado();
    const float lado = 44.0f;
    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
    ImGui::TextUnformatted( _d( "Atalhos (teclas 1 a 0): arraste um item seu para um quadrado; botão direito limpa." ) );
    ImGui::PopStyleColor();
    ImDrawList *dl = ImGui::GetWindowDrawList();
    for( int s = 0; s < total_slots; ++s ) {
        if( s > 0 ) {
            ImGui::SameLine( 0.0f, 6.0f );
        }
        ImGui::PushID( s );
        ImGui::InvisibleButton( "slot", ImVec2( lado, lado ) );
        const ImVec2 a = ImGui::GetItemRectMin();
        const ImVec2 b = ImGui::GetItemRectMax();
        const bool sobre = ImGui::IsItemHovered( ImGuiHoveredFlags_AllowWhenBlockedByActiveItem );
        dl->AddRectFilled( a, b, ImGui::GetColorU32( sobre ? ui_estilo::cor_cartao_claro : ui_estilo::cor_cartao ),
                           8.0f );
        dl->AddRect( a, b, ImGui::GetColorU32( sobre ? ui_estilo::turquesa.destaque_claro : ui_estilo::cor_borda ),
                     8.0f );
        const atalho &at = e.slots[s];
        if( !at.tipo.empty() ) {
            desenhar_conteudo( dl, a, b, lado, at );
            if( sobre ) {
                ImGui::SetTooltip( "%s", nome_do_atalho( at ).c_str() );
            }
            if( ImGui::IsItemClicked( ImGuiMouseButton_Right ) ) {
                e.slots[s] = {};
                salvar();
            }
        }
        dl->AddText( ImVec2( a.x + 5.0f, a.y + 2.0f ), ImGui::GetColorU32( ui_estilo::cor_suave ),
                     rotulo_tecla( s ).c_str() );
        if( ImGui::BeginDragDropTarget() ) {
            if( arrastando && arrastando.carrier() != nullptr && ImGui::AcceptDragDropPayload( payload ) ) {
                definir( s, *arrastando );
            }
            ImGui::EndDragDropTarget();
        }
        ImGui::PopID();
    }
}

void atalhos_ui::definir_feitico( int slot, const std::string &id )
{
    if( slot < 0 || slot >= total_slots ) {
        return;
    }
    carregar_se_preciso();
    estado().slots[slot] = { prefixo_feitico + id, std::string() };
    salvar();
}

std::string atalhos_ui::tecla_do_slot( int slot )
{
    return rotulo_tecla( slot );
}

void atalhos_ui::desenhar_para_feiticos( const char *payload )
{
    carregar_se_preciso();
    estado_atalhos &e = estado();
    const float lado = 44.0f;
    ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
    ImGui::TextUnformatted( _d( "Atalhos (teclas 1 a 0): arraste um feitiço para um quadrado, ou aperte o número "
                            "com ele marcado; botão direito limpa." ) );
    ImGui::PopStyleColor();
    ImDrawList *dl = ImGui::GetWindowDrawList();
    for( int s = 0; s < total_slots; ++s ) {
        if( s > 0 ) {
            ImGui::SameLine( 0.0f, 6.0f );
        }
        ImGui::PushID( s );
        ImGui::InvisibleButton( "slot", ImVec2( lado, lado ) );
        const ImVec2 a = ImGui::GetItemRectMin();
        const ImVec2 b = ImGui::GetItemRectMax();
        const bool sobre = ImGui::IsItemHovered( ImGuiHoveredFlags_AllowWhenBlockedByActiveItem );
        dl->AddRectFilled( a, b, ImGui::GetColorU32( sobre ? ui_estilo::cor_cartao_claro : ui_estilo::cor_cartao ),
                           8.0f );
        dl->AddRect( a, b, ImGui::GetColorU32( sobre ? ui_estilo::anil.destaque_claro : ui_estilo::cor_borda ), 8.0f );
        const atalho &at = e.slots[s];
        if( !at.tipo.empty() ) {
            desenhar_conteudo( dl, a, b, lado, at );
            if( sobre ) {
                ImGui::SetTooltip( "%s", nome_do_atalho( at ).c_str() );
            }
            if( ImGui::IsItemClicked( ImGuiMouseButton_Right ) ) {
                e.slots[s] = {};
                salvar();
            }
        }
        dl->AddText( ImVec2( a.x + 5.0f, a.y + 2.0f ), ImGui::GetColorU32( ui_estilo::cor_suave ),
                     rotulo_tecla( s ).c_str() );
        if( ImGui::BeginDragDropTarget() ) {
            if( const ImGuiPayload *p = ImGui::AcceptDragDropPayload( payload ) ) {
                const std::string id( static_cast<const char *>( p->Data ) );
                definir_feitico( s, id );
            }
            ImGui::EndDragDropTarget();
        }
        ImGui::PopID();
    }
}

void atalhos_ui::novo_personagem()
{
    estado_atalhos &e = estado();
    e.de_quem = chave_personagem();
    e.slots = {};
    salvar();
}

void atalhos_ui::guardar_na_mao()
{
    guardar_arma( get_avatar() );
}
