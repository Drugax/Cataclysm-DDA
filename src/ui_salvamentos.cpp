#include "ui_salvamentos.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_utility.h"
#include "creature_tracker.h"
#include "cursesdef.h"
#include "filesystem.h"
#include "game.h"
#include "input.h"
#include "item.h"
#include "json.h"
#include "json_loader.h"
#include "main_menu.h"
#include "map.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "output.h"
#include "path_info.h"
#include "popup.h"
#include "string_formatter.h"
#include "ui_dialogos.h"
#include "ui_estilo.h"
#include "ui_manager.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "worldfactory.h"

namespace fs = std::filesystem;

namespace
{

constexpr int raio_foto = 4;
constexpr int lado_foto = raio_foto * 2 + 1;
constexpr int max_rapidos = 4;

// Uma casa da fotinho.
struct casa_foto {
    std::string ter;
    std::string movel;
    std::string item;
    std::string veiculo;
    std::string variante;
    std::string criatura;   // id do monstro, "@" (você) ou "npc"
};

struct espaco {
    fs::path pasta;
    salvamentos_ui::tipo t = salvamentos_ui::tipo::manual;
    std::string nome;
    std::string mundo;
    std::string personagem;
    std::string save_id;
    std::string data_jogo;
    int64_t quando = 0;
    int64_t bytes = 0;
    bool masculino = true;
    std::vector<std::pair<std::string, std::string>> camadas;
    std::vector<casa_foto> foto;
};

fs::path raiz()
{
    return fs::u8path( PATH_INFO::user_dir() + "salvamentos" );
}

fs::path pasta_do_mundo( const std::string &mundo )
{
    return fs::u8path( PATH_INFO::savedir() + mundo );
}

std::string tipo_texto( salvamentos_ui::tipo t )
{
    switch( t ) {
        case salvamentos_ui::tipo::automatico:
            return "auto";
        case salvamentos_ui::tipo::rapido:
            return "rapido";
        case salvamentos_ui::tipo::manual:
            break;
    }
    return "manual";
}

salvamentos_ui::tipo tipo_de( const std::string &s )
{
    if( s == "auto" ) {
        return salvamentos_ui::tipo::automatico;
    }
    if( s == "rapido" ) {
        return salvamentos_ui::tipo::rapido;
    }
    return salvamentos_ui::tipo::manual;
}

// Só letras e números ASCII no nome da pasta (o nome de verdade fica no info.json).
std::string limpo( const std::string &s )
{
    std::string r;
    for( const char c : s ) {
        const unsigned char u = static_cast<unsigned char>( c );
        r += ( u < 0x80 && std::isalnum( u ) ) ? c : '_';
    }
    return r.substr( 0, 40 );
}

std::string data_real( int64_t t )
{
    const std::time_t tt = static_cast<std::time_t>( t );
    std::tm tmv{};
#if defined(_WIN32)
    localtime_s( &tmv, &tt );
#else
    localtime_r( &tt, &tmv );
#endif
    char buf[64];
    std::strftime( buf, sizeof( buf ), "%d/%m/%Y  %H:%M", &tmv );
    return buf;
}

std::string data_no_jogo()
{
    const time_point agora = calendar::turn;
    return string_format( _d( "%s, dia %d  ·  %s" ), calendar::name_season( season_of_year( agora ) ),
                          day_of_season<int>( agora ) + 1, to_string_time_of_day( agora ) );
}

int64_t tamanho( const fs::path &p )
{
    int64_t total = 0;
    std::error_code ec;
    for( fs::recursive_directory_iterator it( p, ec ), fim; !ec && it != fim; it.increment( ec ) ) {
        if( it->is_regular_file( ec ) ) {
            total += static_cast<int64_t>( it->file_size( ec ) );
        }
    }
    return total;
}

std::vector<casa_foto> tirar_foto()
{
    std::vector<casa_foto> r;
    avatar &u = get_avatar();
    map &here = get_map();
    creature_tracker &criaturas = get_creature_tracker();
    const tripoint_bub_ms eu = u.pos_bub();
    for( int dy = -raio_foto; dy <= raio_foto; ++dy ) {
        for( int dx = -raio_foto; dx <= raio_foto; ++dx ) {
            casa_foto c;
            const tripoint_bub_ms p = eu + tripoint_rel_ms( dx, dy, 0 );
            if( here.inbounds( p ) && ( p == eu || u.sees( here, p ) ) ) {
                c.ter = here.ter( p ).id().str();
                if( here.has_furn( p ) ) {
                    c.movel = here.furn( p ).id().str();
                }
                for( const item &it : here.i_at( p ) ) {
                    c.item = it.typeId().str();
                    break;
                }
                if( const optional_vpart_position vp = here.veh_at( p ) ) {
                    if( const std::optional<vpart_reference> parte = vp->part_displayed() ) {
                        c.veiculo = parte->part().info().id.str();
                        c.variante = parte->part().variant;
                    }
                }
                if( p == eu ) {
                    c.criatura = "@";
                } else if( monster *m = criaturas.creature_at<monster>( p ) ) {
                    if( u.sees( here, *m ) ) {
                        c.criatura = m->type->id.str();
                    }
                } else if( npc *n = criaturas.creature_at<npc>( p ) ) {
                    if( u.sees( here, *n ) ) {
                        c.criatura = "npc";
                    }
                }
            }
            r.push_back( c );
        }
    }
    return r;
}

void escrever_info( const fs::path &arquivo, const espaco &e )
{
    write_to_file( arquivo.u8string(), [&]( std::ostream & f ) {
        JsonOut jo( f, true );
        jo.start_object();
        jo.member( "tipo", tipo_texto( e.t ) );
        jo.member( "nome", e.nome );
        jo.member( "mundo", e.mundo );
        jo.member( "personagem", e.personagem );
        jo.member( "save_id", e.save_id );
        jo.member( "data_jogo", e.data_jogo );
        jo.member( "quando", e.quando );
        jo.member( "bytes", e.bytes );
        jo.member( "masculino", e.masculino );
        jo.member( "camadas" );
        jo.start_array();
        for( const auto &c : e.camadas ) {
            jo.start_array();
            jo.write( c.first );
            jo.write( c.second );
            jo.end_array();
        }
        jo.end_array();
        jo.member( "foto" );
        jo.start_array();
        for( const casa_foto &c : e.foto ) {
            jo.start_array();
            jo.write( c.ter );
            jo.write( c.movel );
            jo.write( c.item );
            jo.write( c.veiculo );
            jo.write( c.variante );
            jo.write( c.criatura );
            jo.end_array();
        }
        jo.end_array();
        jo.end_object();
    }, nullptr );
}

std::optional<espaco> ler_info( const fs::path &pasta )
{
    const fs::path arquivo = pasta / "info.json";
    std::error_code ec;
    if( !fs::exists( arquivo, ec ) || !fs::exists( pasta / "mundo", ec ) ) {
        return std::nullopt;
    }
    espaco e;
    e.pasta = pasta;
    bool ok = false;
    read_from_file( arquivo, [&]( std::istream & in ) {
        const std::string texto( ( std::istreambuf_iterator<char>( in ) ), std::istreambuf_iterator<char>() );
        JsonValue jv = json_loader::from_string( texto );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        e.t = tipo_de( jo.get_string( "tipo", "manual" ) );
        e.nome = jo.get_string( "nome", "" );
        e.mundo = jo.get_string( "mundo", "" );
        e.personagem = jo.get_string( "personagem", "" );
        e.save_id = jo.get_string( "save_id", "" );
        e.data_jogo = jo.get_string( "data_jogo", "" );
        e.quando = static_cast<int64_t>( jo.get_float( "quando", 0.0 ) );
        e.bytes = static_cast<int64_t>( jo.get_float( "bytes", 0.0 ) );
        e.masculino = jo.get_bool( "masculino", true );
        for( JsonArray c : jo.get_array( "camadas" ) ) {
            e.camadas.emplace_back( c.get_string( 0 ), c.get_string( 1 ) );
        }
        for( JsonArray c : jo.get_array( "foto" ) ) {
            casa_foto cf;
            cf.ter = c.get_string( 0 );
            cf.movel = c.get_string( 1 );
            cf.item = c.get_string( 2 );
            cf.veiculo = c.get_string( 3 );
            cf.variante = c.get_string( 4 );
            cf.criatura = c.get_string( 5 );
            e.foto.push_back( cf );
        }
        ok = !e.mundo.empty() && !e.save_id.empty();
    } );
    if( !ok ) {
        return std::nullopt;
    }
    return e;
}

// Todos os espaços: automático, depois rápidos, depois os seus; cada grupo do mais novo
// para o mais velho.
std::vector<espaco> listar()
{
    std::vector<espaco> r;
    std::error_code ec;
    const fs::path base = raiz();
    if( !fs::exists( base, ec ) ) {
        return r;
    }
    for( fs::directory_iterator it( base, ec ), fim; !ec && it != fim; it.increment( ec ) ) {
        if( !it->is_directory( ec ) ) {
            continue;
        }
        const std::string nome = it->path().filename().u8string();
        if( nome.empty() || nome[0] == '_' || nome.find( ".tmp" ) != std::string::npos ) {
            continue;
        }
        if( std::optional<espaco> e = ler_info( it->path() ) ) {
            r.push_back( *e );
        }
    }
    std::sort( r.begin(), r.end(), []( const espaco & a, const espaco & b ) {
        if( a.t != b.t ) {
            return static_cast<int>( a.t ) < static_cast<int>( b.t );
        }
        return a.quando > b.quando;
    } );
    return r;
}

bool copiar_pasta( const fs::path &de, const fs::path &para )
{
    std::error_code ec;
    fs::create_directories( para, ec );
    if( ec ) {
        return false;
    }
    fs::copy( de, para, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec );
    return !ec;
}

// Troca o mundo pelo do espaço. O mundo de antes vai para "_antes_de_carregar".
bool restaurar( const espaco &e )
{
    std::error_code ec;
    const fs::path mundo = pasta_do_mundo( e.mundo );
    const fs::path antes = raiz() / "_antes_de_carregar";
    fs::remove_all( antes, ec );
    ec.clear();
    if( fs::exists( mundo, ec ) ) {
        fs::create_directories( raiz(), ec );
        ec.clear();
        fs::rename( mundo, antes, ec );
        if( ec ) {
            // Outro disco ou arquivo preso: copia e apaga.
            ec.clear();
            if( !copiar_pasta( mundo, antes ) ) {
                popup( _d( "Não consegui guardar o mundo atual antes de carregar. Nada foi mudado." ) );
                return false;
            }
            fs::remove_all( mundo, ec );
        }
    }
    if( !copiar_pasta( e.pasta / "mundo", mundo ) ) {
        popup( _d( "Não consegui copiar o jogo salvo de volta.  O mundo de antes está em\n%s" ),
               antes.u8string() );
        return false;
    }
    // Relê a lista de mundos e personagens (o mundo pode ter sumido quando o personagem morreu).
    world_generator->init();
    return true;
}

std::string pendente;   // pasta do espaço escolhido no meio do jogo

// ---------- a tela ----------

void desenhar_foto( const espaco &e, const ImVec2 &canto, float lado_casa )
{
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const float total = lado_casa * lado_foto;
    dl->AddRectFilled( canto, ImVec2( canto.x + total, canto.y + total ), ImGui::GetColorU32( ImVec4( 0.05f, 0.05f, 0.06f,
                       1.0f ) ), 6.0f );
    if( static_cast<int>( e.foto.size() ) != lado_foto * lado_foto ) {
        return;
    }
    dl->PushClipRect( canto, ImVec2( canto.x + total, canto.y + total ), true );
    for( int y = 0; y < lado_foto; ++y ) {
        for( int x = 0; x < lado_foto; ++x ) {
            const casa_foto &c = e.foto[static_cast<size_t>( y * lado_foto + x )];
            if( c.ter.empty() ) {
                continue;
            }
            const ImVec2 centro( canto.x + ( x + 0.5f ) * lado_casa, canto.y + ( y + 0.5f ) * lado_casa );
            if( !ui_estilo::sprite_do_mapa( c.ter, false, centro, lado_casa + 0.5f, dl ) ) {
                dl->AddRectFilled( ImVec2( centro.x - lado_casa * 0.5f, centro.y - lado_casa * 0.5f ),
                                   ImVec2( centro.x + lado_casa * 0.5f, centro.y + lado_casa * 0.5f ),
                                   ImGui::GetColorU32( ImVec4( 0.22f, 0.2f, 0.17f, 1.0f ) ) );
            }
            if( !c.movel.empty() ) {
                ui_estilo::sprite_do_mapa( c.movel, true, centro, lado_casa, dl );
            }
            if( !c.veiculo.empty() ) {
                ui_estilo::sprite_de_peca( c.veiculo, c.variante, centro, lado_casa, dl );
            }
            if( !c.item.empty() ) {
                ui_estilo::sprite_do_tipo( c.item, std::string(), centro, lado_casa, dl );
            }
            if( c.criatura == "@" ) {
                if( !ui_estilo::sprite_do_personagem( e.masculino, e.camadas, centro, lado_casa, dl ) ) {
                    dl->AddCircleFilled( centro, lado_casa * 0.35f, ImGui::GetColorU32( ui_estilo::laranja.destaque_claro ) );
                }
            } else if( c.criatura == "npc" ) {
                dl->AddCircleFilled( centro, lado_casa * 0.3f, ImGui::GetColorU32( ui_estilo::turquesa.destaque_claro ) );
            } else if( !c.criatura.empty() ) {
                if( !ui_estilo::sprite_do_monstro( c.criatura, centro, lado_casa, dl ) ) {
                    dl->AddCircleFilled( centro, lado_casa * 0.3f, ImGui::GetColorU32( ui_estilo::cor_falta ) );
                }
            }
        }
    }
    dl->PopClipRect();
    dl->AddRect( canto, ImVec2( canto.x + total, canto.y + total ), ImGui::GetColorU32( ui_estilo::cor_borda ), 6.0f );
}

std::string rotulo_tipo( const espaco &e )
{
    switch( e.t ) {
        case salvamentos_ui::tipo::automatico:
            return _d( "Salvamento automático" );
        case salvamentos_ui::tipo::rapido:
            return _d( "Salvamento rápido" );
        case salvamentos_ui::tipo::manual:
            break;
    }
    return e.nome.empty() ? std::string( _d( "Salvo por você" ) ) : e.nome;
}

enum class pedido_tela { nada, carregar, apagar, salvar_novo, salvar_sair };

// A lista de espaços. `no_jogo`: mostra os botões de salvar. Devolve o pedido e o índice.
std::pair<pedido_tela, int> tela( std::vector<espaco> &espacos, bool no_jogo )
{
    const ui_estilo::tema &tema = ui_estilo::violeta;
    ui_dialogos::janela_livre j( "##salvamentos", tema, 980.0f, 0.88f );
    int sel = 0;
    bool rolar = true;
    int ultimo_hover = -1;
    pedido_tela pedido = pedido_tela::nada;
    int alvo = -1;
    std::string personagem_atual;
    std::string mundo_atual;
    if( no_jogo && world_generator->active_world != nullptr ) {
        personagem_atual = get_avatar().get_name();
        mundo_atual = world_generator->active_world->world_name;
    }
    j.corpo = [&]() {
        ImGui::SetWindowFontScale( 1.4f );
        ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
        ImGui::TextUnformatted( _d( "Jogos salvos" ) );
        ImGui::PopStyleColor();
        ImGui::SetWindowFontScale( 1.0f );
        ui_estilo::suave( _d( "Automático, os 4 rápidos e os que você salvou, do mais novo para o mais velho." ) );
        if( no_jogo ) {
            ImGui::Spacing();
            if( ui_estilo::botao_principal( _d( "Salvar num espaço novo" ), tema, ImVec2( 230.0f, 0.0f ) ) ) {
                pedido = pedido_tela::salvar_novo;
            }
            ImGui::SameLine( 0.0f, 10.0f );
            if( ui_estilo::botao_secundario( _d( "Salvar e sair do jogo" ), ImVec2( 200.0f, 0.0f ) ) ) {
                pedido = pedido_tela::salvar_sair;
            }
        }
        ImGui::Spacing();
        const float rodape = ImGui::GetTextLineHeightWithSpacing() + 8.0f;
        if( ImGui::BeginChild( "lista", ImVec2( 0.0f, ImGui::GetContentRegionAvail().y - rodape ), ImGuiChildFlags_None,
                               ImGuiWindowFlags_NoNavInputs ) ) {
            if( espacos.empty() ) {
                ui_estilo::suave( no_jogo ? _d( "Nenhum jogo salvo ainda. Use \"Salvar num espaço novo\"." ) :
                                  _d( "Nenhum jogo salvo ainda. Eles aparecem aqui depois do primeiro salvamento." ) );
            }
            salvamentos_ui::tipo grupo_anterior = salvamentos_ui::tipo::manual;
            for( int i = 0; i < static_cast<int>( espacos.size() ); ++i ) {
                const espaco &e = espacos[i];
                if( i == 0 || e.t != grupo_anterior ) {
                    grupo_anterior = e.t;
                    ImGui::Spacing();
                    ui_estilo::suave( e.t == salvamentos_ui::tipo::automatico ? _d( "AUTOMÁTICO" ) :
                                      e.t == salvamentos_ui::tipo::rapido ? _d( "RÁPIDOS" ) : _d( "SALVOS POR VOCÊ" ) );
                }
                const bool eh = i == sel;
                ImGui::PushID( i );
                const bool h = ui_dialogos::cartao( "s", eh, tema, [&]() {
                    const float lado_casa = 13.0f;
                    const ImVec2 c0 = ImGui::GetCursorScreenPos();
                    desenhar_foto( e, c0, lado_casa );
                    const float foto = lado_casa * lado_foto;
                    ImGui::SetCursorScreenPos( ImVec2( c0.x + foto + 16.0f, c0.y ) );
                    ImGui::BeginGroup();
                    ImGui::SetWindowFontScale( 1.15f );
                    ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
                    ImGui::TextUnformatted( rotulo_tipo( e ).c_str() );
                    ImGui::PopStyleColor();
                    ImGui::SetWindowFontScale( 1.0f );
                    ImGui::Text( "%s", e.personagem.c_str() );
                    ImGui::SameLine( 0.0f, 6.0f );
                    ui_estilo::suave( ( _d( "·  mundo " ) + e.mundo ).c_str() );
                    ImGui::Text( _d( "No jogo: %s" ), e.data_jogo.c_str() );
                    ui_estilo::suave( string_format( _d( "Salvo em %s  ·  %.0f MB" ), data_real( e.quando ),
                                                     static_cast<double>( e.bytes ) / ( 1024.0 * 1024.0 ) ).c_str() );
                    if( no_jogo && ( e.personagem != personagem_atual || e.mundo != mundo_atual ) ) {
                        ui_estilo::suave( _d( "(outro personagem ou mundo)" ) );
                    }
                    ImGui::Spacing();
                    if( ui_estilo::botao_principal( _d( "Carregar" ), tema, ImVec2( 120.0f, 0.0f ) ) ) {
                        sel = i;
                        pedido = pedido_tela::carregar;
                    }
                    ImGui::SameLine( 0.0f, 8.0f );
                    ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.55f, 0.16f, 0.14f, 1.0f ) );
                    if( ui_estilo::botao_secundario( _d( "Apagar" ), ImVec2( 90.0f, 0.0f ) ) ) {
                        sel = i;
                        pedido = pedido_tela::apagar;
                    }
                    ImGui::PopStyleColor();
                    ImGui::EndGroup();
                    ImGui::SetCursorScreenPos( ImVec2( c0.x, std::max( ImGui::GetCursorScreenPos().y, c0.y + foto ) ) );
                    ImGui::Dummy( ImVec2( 1.0f, 2.0f ) );
                } );
                ImGui::PopID();
                if( h && ui_dialogos::mouse_mexeu() && ultimo_hover != i ) {
                    ultimo_hover = i;
                    sel = i;
                }
                if( rolar && eh ) {
                    ImGui::SetScrollHereY( 0.4f );
                }
            }
            rolar = false;
        }
        ImGui::EndChild();
        ui_estilo::suave( _d( "8/2: escolher  ·  5 ou Enter: carregar  ·  x: apagar  ·  Esc: fechar" ) );
    };
    while( pedido == pedido_tela::nada ) {
        const int ch = j.proxima_tecla();
        j.pegar_acao();
        if( pedido != pedido_tela::nada ) {
            break;
        }
        if( ch == KEY_ESCAPE ) {
            return { pedido_tela::nada, -1 };
        }
        if( ch == 0 ) {
            continue;
        }
        const int np = ui_dialogos::tecla_numpad( ch );
        const int n = static_cast<int>( espacos.size() );
        if( n == 0 ) {
            continue;
        }
        if( ch == KEY_UP || np == '8' ) {
            sel = ( sel + n - 1 ) % n;
            rolar = true;
        } else if( ch == KEY_DOWN || np == '2' ) {
            sel = ( sel + 1 ) % n;
            rolar = true;
        } else if( ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ' || np == '5' ) {
            pedido = pedido_tela::carregar;
        } else if( ch == 'x' || ch == KEY_DC ) {
            pedido = pedido_tela::apagar;
        }
    }
    alvo = sel;
    return { pedido, alvo };
}

// Antes da lista: em qual mundo estão os jogos salvos que você quer ver.
std::optional<std::string> escolher_mundo( const std::vector<espaco> &todos )
{
    struct mundo_info {
        std::string nome;
        int quantos = 0;
        int64_t ultimo = 0;
        std::vector<std::string> personagens;
    };
    std::vector<mundo_info> mundos;
    for( const espaco &e : todos ) {
        auto it = std::find_if( mundos.begin(), mundos.end(), [&e]( const mundo_info & m ) {
            return m.nome == e.mundo;
        } );
        if( it == mundos.end() ) {
            mundos.push_back( { e.mundo, 0, 0, {} } );
            it = std::prev( mundos.end() );
        }
        it->quantos++;
        it->ultimo = std::max( it->ultimo, e.quando );
        if( std::find( it->personagens.begin(), it->personagens.end(), e.personagem ) == it->personagens.end() ) {
            it->personagens.push_back( e.personagem );
        }
    }
    std::sort( mundos.begin(), mundos.end(), []( const mundo_info & a, const mundo_info & b ) {
        return a.ultimo > b.ultimo;
    } );
    if( mundos.size() <= 1 ) {
        return mundos.empty() ? std::optional<std::string>() : mundos.front().nome;
    }
    const ui_estilo::tema &tema = ui_estilo::violeta;
    ui_dialogos::janela_livre j( "##salvamentos_mundo", tema, 720.0f, 0.7f );
    int sel = 0;
    bool escolheu = false;
    int ultimo_hover = -1;
    j.corpo = [&]() {
        ImGui::SetWindowFontScale( 1.4f );
        ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
        ImGui::TextUnformatted( _d( "Jogos salvos" ) );
        ImGui::PopStyleColor();
        ImGui::SetWindowFontScale( 1.0f );
        ui_estilo::suave( _d( "Escolha o mundo." ) );
        ImGui::Spacing();
        for( int i = 0; i < static_cast<int>( mundos.size() ); ++i ) {
            const mundo_info &m = mundos[i];
            ImGui::PushID( i );
            const bool h = ui_dialogos::cartao( "m", i == sel, tema, [&]() {
                ImGui::SetWindowFontScale( 1.15f );
                ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
                ImGui::TextUnformatted( m.nome.c_str() );
                ImGui::PopStyleColor();
                ImGui::SetWindowFontScale( 1.0f );
                std::string nomes;
                for( const std::string &p : m.personagens ) {
                    nomes += ( nomes.empty() ? "" : ", " ) + p;
                }
                ImGui::Text( _d( "%d jogo(s) salvo(s)  ·  %s" ), m.quantos, nomes.c_str() );
                ui_estilo::suave( ( _d( "Último: " ) + data_real( m.ultimo ) ).c_str() );
                if( ui_estilo::botao_principal( _d( "Ver" ), tema, ImVec2( 100.0f, 0.0f ) ) ) {
                    sel = i;
                    escolheu = true;
                }
            } );
            ImGui::PopID();
            if( h && ui_dialogos::mouse_mexeu() && ultimo_hover != i ) {
                ultimo_hover = i;
                sel = i;
            }
        }
        ImGui::Spacing();
        ui_estilo::suave( _d( "8/2: escolher  ·  5 ou Enter: ver  ·  Esc: voltar" ) );
    };
    while( !escolheu ) {
        const int ch = j.proxima_tecla();
        j.pegar_acao();
        if( escolheu ) {
            break;
        }
        if( ch == KEY_ESCAPE ) {
            return std::nullopt;
        }
        const int np = ui_dialogos::tecla_numpad( ch );
        const int n = static_cast<int>( mundos.size() );
        if( ch == KEY_UP || np == '8' ) {
            sel = ( sel + n - 1 ) % n;
        } else if( ch == KEY_DOWN || np == '2' ) {
            sel = ( sel + 1 ) % n;
        } else if( ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ' || np == '5' ) {
            escolheu = true;
        }
    }
    return mundos[sel].nome;
}

std::vector<espaco> so_do_mundo( std::vector<espaco> todos, const std::string &mundo )
{
    todos.erase( std::remove_if( todos.begin(), todos.end(), [&mundo]( const espaco & e ) {
        return e.mundo != mundo;
    } ), todos.end() );
    return todos;
}

bool confirmar_apagar( const espaco &e )
{
    return query_yn( string_format( _d( "Apagar o jogo salvo \"%s\" (%s, %s)?  Não dá para desfazer." ),
                                    rotulo_tipo( e ), e.personagem, data_real( e.quando ) ) );
}

void apagar( const espaco &e )
{
    std::error_code ec;
    fs::remove_all( e.pasta, ec );
}

} // namespace

bool salvamentos_ui::salvar_espaco( tipo t, const std::string &nome )
{
    const WORLD *w = world_generator->active_world;
    if( w == nullptr ) {
        return false;
    }
    avatar &u = get_avatar();
    espaco e;
    e.t = t;
    e.nome = nome;
    e.mundo = w->world_name;
    e.personagem = u.get_name();
    e.save_id = u.get_save_id();
    e.data_jogo = data_no_jogo();
    e.quando = static_cast<int64_t>( std::time( nullptr ) );
    e.masculino = u.male;
    e.camadas = u.get_overlay_ids();
    e.foto = tirar_foto();

    const std::string chave = limpo( e.mundo ) + "_" + limpo( e.save_id );
    std::string pasta_nome;
    if( t == tipo::automatico ) {
        pasta_nome = "auto_" + chave;
    } else if( t == tipo::rapido ) {
        // 4 espaços: usa um vazio ou troca o mais antigo deste personagem.
        int escolhido = 1;
        int64_t mais_antigo = INT64_MAX;
        for( int k = 1; k <= max_rapidos; ++k ) {
            const std::optional<espaco> velho = ler_info( raiz() / ( "rapido_" + chave + "_" + std::to_string( k ) ) );
            if( !velho ) {
                escolhido = k;
                break;
            }
            if( velho->quando < mais_antigo ) {
                mais_antigo = velho->quando;
                escolhido = k;
            }
        }
        pasta_nome = "rapido_" + chave + "_" + std::to_string( escolhido );
    } else {
        pasta_nome = "manual_" + chave + "_" + std::to_string( e.quando );
    }
    const fs::path destino = raiz() / pasta_nome;
    const fs::path temporaria = raiz() / ( pasta_nome + ".tmp" );
    std::error_code ec;
    fs::remove_all( temporaria, ec );
    ec.clear();
    if( !copiar_pasta( fs::path( w->folder_path() ), temporaria / "mundo" ) ) {
        fs::remove_all( temporaria, ec );
        add_msg( m_bad, _d( "Não consegui copiar o jogo para o espaço de salvamento." ) );
        return false;
    }
    e.bytes = tamanho( temporaria / "mundo" );
    escrever_info( temporaria / "info.json", e );
    fs::remove_all( destino, ec );
    ec.clear();
    fs::rename( temporaria, destino, ec );
    if( ec ) {
        add_msg( m_bad, _d( "Não consegui terminar o salvamento no espaço." ) );
        return false;
    }
    if( t == tipo::manual ) {
        add_msg( m_good, _d( "Jogo salvo no espaço \"%s\"." ), nome.empty() ? std::string( _d( "sem nome" ) ) : nome );
    } else if( t == tipo::rapido ) {
        add_msg( m_good, _d( "Salvamento rápido feito." ) );
    }
    return true;
}

int salvamentos_ui::quantos()
{
    return static_cast<int>( listar().size() );
}

void salvamentos_ui::abrir_no_jogo()
{
    const std::string mundo_atual = world_generator->active_world != nullptr ?
                                    world_generator->active_world->world_name : std::string();
    while( true ) {
        std::vector<espaco> espacos = so_do_mundo( listar(), mundo_atual );
        const std::pair<pedido_tela, int> r = tela( espacos, true );
        if( r.first == pedido_tela::nada ) {
            return;
        }
        if( r.first == pedido_tela::salvar_novo ) {
            const std::optional<std::string> nome = ui_dialogos::digitar( _d( "Salvar num espaço novo" ),
                                                    _d( "Um nome para lembrar (opcional):" ), get_avatar().get_name() + " — " + data_no_jogo(), 60, false,
                                                    std::string() );
            if( !nome ) {
                continue;
            }
            static_popup aviso;
            aviso.message( "%s", _d( "Salvando o jogo…" ) );
            ui_manager::redraw();
            refresh_display();
            if( g->save() ) {
                salvar_espaco( tipo::manual, *nome );
            }
            continue;
        }
        if( r.first == pedido_tela::salvar_sair ) {
            if( g->save() ) {
                salvar_espaco( tipo::automatico );
                get_avatar().set_moves( 0 );
                g->uquit = QUIT_SAVED;
            }
            return;
        }
        if( r.second < 0 || r.second >= static_cast<int>( espacos.size() ) ) {
            continue;
        }
        const espaco &e = espacos[r.second];
        if( r.first == pedido_tela::apagar ) {
            if( confirmar_apagar( e ) ) {
                apagar( e );
            }
            continue;
        }
        if( r.first == pedido_tela::carregar ) {
            if( !query_yn( string_format( _d( "Carregar \"%s\" (%s, %s)?\nO que aconteceu desde o último salvamento será perdido." ),
                                          rotulo_tipo( e ), e.personagem, e.data_jogo ) ) ) {
                continue;
            }
            // Sai do jogo sem salvar; o menu principal restaura o espaço e carrega.
            pendente = e.pasta.u8string();
            main_menu::queued_world_to_load = e.mundo;
            main_menu::queued_save_id_to_load = e.save_id;
            get_avatar().set_moves( 0 );
            g->uquit = QUIT_NOSAVED;
            return;
        }
    }
}

bool salvamentos_ui::aplicar_pendente()
{
    if( pendente.empty() ) {
        return true;
    }
    const std::optional<espaco> e = ler_info( fs::u8path( pendente ) );
    pendente.clear();
    if( !e ) {
        popup( _d( "O jogo salvo escolhido não foi encontrado." ) );
        return false;
    }
    return restaurar( *e );
}

bool salvamentos_ui::escolher_no_menu( std::string &mundo, std::string &save_id )
{
    while( true ) {
        const std::vector<espaco> todos = listar();
        if( todos.empty() ) {
            std::vector<espaco> vazio;
            tela( vazio, false );
            return false;
        }
        const std::optional<std::string> qual = escolher_mundo( todos );
        if( !qual ) {
            return false;
        }
        bool voltar_aos_mundos = false;
        while( !voltar_aos_mundos ) {
            std::vector<espaco> espacos = so_do_mundo( listar(), *qual );
            if( espacos.empty() ) {
                break;
            }
            const std::pair<pedido_tela, int> r = tela( espacos, false );
            if( r.first == pedido_tela::nada || r.second < 0 || r.second >= static_cast<int>( espacos.size() ) ) {
                // Esc: volta para a escolha do mundo (ou sai, se só há um mundo).
                voltar_aos_mundos = true;
                continue;
            }
            const espaco &e = espacos[r.second];
            if( r.first == pedido_tela::apagar ) {
                if( confirmar_apagar( e ) ) {
                    apagar( e );
                }
                continue;
            }
            if( r.first == pedido_tela::carregar ) {
                if( !query_yn( string_format( _d( "Carregar \"%s\" (%s, %s)?\nO mundo \"%s\" volta a ficar como estava nesse momento." ),
                                              rotulo_tipo( e ), e.personagem, e.data_jogo, e.mundo ) ) ) {
                    continue;
                }
                if( !restaurar( e ) ) {
                    continue;
                }
                mundo = e.mundo;
                save_id = e.save_id;
                return true;
            }
        }
        // Só um mundo: Esc na lista sai direto.
        std::vector<std::string> nomes;
        for( const espaco &e : todos ) {
            if( std::find( nomes.begin(), nomes.end(), e.mundo ) == nomes.end() ) {
                nomes.push_back( e.mundo );
            }
        }
        if( nomes.size() <= 1 ) {
            return false;
        }
    }
}
