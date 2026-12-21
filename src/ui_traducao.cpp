#include "ui_traducao.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cata_utility.h"
#include "filesystem.h"
#include "init.h"
#include "input.h"
#include "item_factory.h"
#include "itype.h"
#include "mapdata.h"
#include "monstergenerator.h"
#include "mtype.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "path_info.h"
#include "popup.h"
#include "string_formatter.h"
#include "system_locale.h"
#include "translation_cache.h"
#include "translation.h"
#include "translations.h"
#include "ui_dialogos.h"
#include "ui_estilo.h"

// ======================================================================
// Parte 1: a tradução do jogador (consultada pelo TranslationManager)
// ======================================================================
namespace
{
struct estado_t {
    // texto original (inglês; "contexto\004texto" quando tem contexto) → posição em `valores`
    std::unordered_map<std::string, size_t> indice;
    // Só cresce: o jogo guarda os ponteiros devolvidos por algum tempo.
    std::deque<std::string> valores;
    std::string idioma;
    bool ligado = false;
    traducao_doug::modo m = traducao_doug::modo::normal;
    std::unordered_set<std::string> vistos;   // textos que já apareceram no jogo
    bool vistos_mudou = false;
    bool iniciado = false;
};

estado_t &E()
{
    static estado_t e;
    return e;
}

std::mutex &trava()
{
    static std::mutex m;
    return m;
}

void anotar( estado_t &e, const char *msg )
{
    if( e.vistos.size() >= 80000 ) {
        return;
    }
    const size_t n = std::strlen( msg );
    if( n == 0 || n > 400 ) {
        return;
    }
    if( e.vistos.emplace( msg, n ).second ) {
        e.vistos_mudou = true;
    }
}

const char *procurar( const estado_t &e, const char *contexto, const char *msg )
{
    if( contexto != nullptr && *contexto != '\0' ) {
        std::string chave( contexto );
        chave += '\004';
        chave += msg;
        const auto it = e.indice.find( chave );
        if( it != e.indice.end() ) {
            return e.valores[it->second].c_str();
        }
    }
    const auto it = e.indice.find( msg );
    return it == e.indice.end() ? nullptr : e.valores[it->second].c_str();
}
} // namespace

const char *traducao_doug::buscar( const char *contexto, const char *msg )
{
    if( msg == nullptr || *msg == '\0' ) {
        return nullptr;
    }
    estado_t &e = E();
    if( e.m == modo::ingles ) {
        return msg;
    }
    if( e.m == modo::sem_a_minha ) {
        return nullptr;
    }
    std::lock_guard<std::mutex> l( trava() );
    anotar( e, msg );
    if( !e.ligado || e.indice.empty() ) {
        return nullptr;
    }
    return procurar( e, contexto, msg );
}

// Português → inglês dos textos da interface (montado uma vez).
const std::unordered_map<std::string, const char *> &mapa_ingles()
{
    static const std::unordered_map<std::string, const char *> m = [] {
        std::unordered_map<std::string, const char *> r;
        std::size_t n = 0;
        const traducao_doug::texto_interface *t = traducao_doug::textos_da_interface( n );
        r.reserve( n );
        for( std::size_t i = 0; i < n; ++i )
        {
            if( t[i].en != nullptr && *t[i].en != '\0' ) {
                r.emplace( t[i].pt, t[i].en );
            }
        }
        return r;
    }();
    return m;
}

const char *traducao_doug::texto_doug( const char *pt )
{
    if( pt == nullptr || *pt == '\0' ) {
        return pt;
    }
    estado_t &e = E();
    if( e.m == modo::ingles ) {
        return pt;   // a tela de tradução quer o original
    }
    if( e.m == modo::normal ) {
        std::lock_guard<std::mutex> l( trava() );
        if( e.ligado && !e.indice.empty() ) {
            if( const char *r = procurar( e, nullptr, pt ) ) {
                return r;
            }
        }
    }
    if( !interface_em_portugues() ) {
        const auto &m = mapa_ingles();
        const auto it = m.find( pt );
        if( it != m.end() ) {
            return it->second;
        }
    }
    return pt;
}

std::string traducao_doug::idioma_do_jogo()
{
#if defined(LOCALIZE)
    std::string l = get_option<std::string>( "USE_LANG" );
    if( l.empty() ) {
        l = SystemLocale::Language().value_or( "en" );
    }
    return l;
#else
    return "en";
#endif
}

bool traducao_doug::interface_em_portugues()
{
    // Só olha as opções quando o idioma muda (o jogo conta as trocas).
    static int versao = -1;
    static bool pt = true;
    const int v = detail::get_current_language_version();
    if( v != versao ) {
        versao = v;
        pt = idioma_do_jogo().rfind( "pt", 0 ) == 0;
    }
    return pt;
}

const char *traducao_doug::buscar_plural( const char *contexto, const char *singular,
        const char *plural, std::size_t n )
{
    if( singular == nullptr || *singular == '\0' ) {
        return nullptr;
    }
    estado_t &e = E();
    if( e.m == modo::ingles ) {
        return n == 1 || plural == nullptr ? singular : plural;
    }
    if( e.m == modo::sem_a_minha ) {
        return nullptr;
    }
    std::lock_guard<std::mutex> l( trava() );
    anotar( e, singular );
    if( !e.ligado || e.indice.empty() ) {
        return nullptr;
    }
    if( n != 1 && plural != nullptr && *plural != '\0' ) {
        if( const char *p = procurar( e, contexto, plural ) ) {
            return p;
        }
    }
    return procurar( e, contexto, singular );
}

void traducao_doug::mudar_modo( modo m )
{
    E().m = m;
    invalidar_cache();
}

namespace
{
std::string dir_usuario()
{
    return PATH_INFO::user_dir() + "traducoes/";
}
std::string dir_jogo()
{
    return PATH_INFO::datadir() + "traducoes/";
}
std::string arquivo_config()
{
    return PATH_INFO::config_dir() + "nova_traducao.txt";
}
std::string arquivo_vistos()
{
    return dir_usuario() + "_vistos.txt";
}
std::string arquivo_idioma( const std::string &nome )
{
    return dir_usuario() + nome + ".csv";
}

std::string aparar( const std::string &s )
{
    size_t a = 0;
    size_t b = s.size();
    while( a < b && std::isspace( static_cast<unsigned char>( s[a] ) ) ) {
        ++a;
    }
    while( b > a && std::isspace( static_cast<unsigned char>( s[b - 1] ) ) ) {
        --b;
    }
    return s.substr( a, b - a );
}

std::string minusculas( std::string s )
{
    for( char &c : s ) {
        c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    }
    return s;
}

std::string ler_tudo( const std::string &caminho )
{
    std::string txt;
    read_from_file_optional( caminho, [&]( std::istream & in ) {
        std::stringstream ss;
        ss << in.rdbuf();
        txt = ss.str();
    } );
    if( txt.size() >= 3 && static_cast<unsigned char>( txt[0] ) == 0xEF &&
        static_cast<unsigned char>( txt[1] ) == 0xBB && static_cast<unsigned char>( txt[2] ) == 0xBF ) {
        txt.erase( 0, 3 );
    }
    return txt;
}

// ---------- CSV (aceita vírgula, ponto e vírgula ou tab; aspas e quebras de linha) ----------
char separador_de( const std::string &txt )
{
    int virgula = 0;
    int ponto_virgula = 0;
    int tab = 0;
    bool aspas = false;
    for( const char c : txt ) {
        if( c == '"' ) {
            aspas = !aspas;
        } else if( !aspas && ( c == '\n' || c == '\r' ) ) {
            break;
        } else if( !aspas ) {
            virgula += c == ',';
            ponto_virgula += c == ';';
            tab += c == '\t';
        }
    }
    if( tab > virgula && tab > ponto_virgula ) {
        return '\t';
    }
    return ponto_virgula >= virgula && ponto_virgula > 0 ? ';' : ',';
}

std::vector<std::vector<std::string>> ler_csv( const std::string &txt )
{
    std::vector<std::vector<std::string>> linhas;
    const char sep = separador_de( txt );
    std::vector<std::string> linha;
    std::string campo;
    bool aspas = false;
    bool tem_algo = false;
    for( size_t i = 0; i < txt.size(); ++i ) {
        const char c = txt[i];
        if( aspas ) {
            if( c == '"' ) {
                if( i + 1 < txt.size() && txt[i + 1] == '"' ) {
                    campo += '"';
                    ++i;
                } else {
                    aspas = false;
                }
            } else {
                campo += c;
            }
            continue;
        }
        if( c == '"' ) {
            aspas = true;
            tem_algo = true;
        } else if( c == sep ) {
            linha.push_back( campo );
            campo.clear();
            tem_algo = true;
        } else if( c == '\n' || c == '\r' ) {
            if( c == '\r' && i + 1 < txt.size() && txt[i + 1] == '\n' ) {
                ++i;
            }
            if( tem_algo || !campo.empty() ) {
                linha.push_back( campo );
                linhas.push_back( linha );
            }
            linha.clear();
            campo.clear();
            tem_algo = false;
        } else {
            campo += c;
            tem_algo = true;
        }
    }
    if( tem_algo || !campo.empty() ) {
        linha.push_back( campo );
        linhas.push_back( linha );
    }
    return linhas;
}

void escrever_campo( std::ostream &out, const std::string &s )
{
    if( s.find_first_of( ";\"\n\r," ) == std::string::npos ) {
        out << s;
        return;
    }
    out << '"';
    for( const char c : s ) {
        if( c == '"' ) {
            out << "\"\"";
        } else {
            out << c;
        }
    }
    out << '"';
}

void escrever_linha( std::ostream &out, const std::vector<std::string> &campos )
{
    for( size_t i = 0; i < campos.size(); ++i ) {
        if( i > 0 ) {
            out << ';';
        }
        escrever_campo( out, campos[i] );
    }
    out << "\r\n";
}

// Colunas "original" e "traducao" de uma tabela (pelo cabeçalho; senão a 1ª e a última).
bool achar_colunas( const std::vector<std::vector<std::string>> &t, int &c_orig, int &c_trad, bool &cabecalho )
{
    c_orig = -1;
    c_trad = -1;
    cabecalho = false;
    if( t.empty() ) {
        return false;
    }
    for( size_t i = 0; i < t[0].size(); ++i ) {
        const std::string h = minusculas( aparar( t[0][i] ) );
        if( h == "original" || h == "english" || h == "ingles" || h == "inglês" ) {
            c_orig = static_cast<int>( i );
        } else if( h == "traducao" || h == "tradução" || h == "translation" || h == "traduccion" ||
                   h == "traducción" ) {
            c_trad = static_cast<int>( i );
        }
    }
    if( c_orig >= 0 && c_trad >= 0 ) {
        cabecalho = true;
        return true;
    }
    if( t[0].size() >= 2 ) {
        c_orig = 0;
        c_trad = static_cast<int>( t[0].size() ) - 1;
        return true;
    }
    return false;
}

void gravar_valor( const std::string &chave, const std::string &valor )
{
    estado_t &e = E();
    std::lock_guard<std::mutex> l( trava() );
    if( valor.empty() ) {
        e.indice.erase( chave );
        return;
    }
    e.valores.push_back( valor );
    e.indice[chave] = e.valores.size() - 1;
}

std::string valor_de( const std::string &chave )
{
    estado_t &e = E();
    std::lock_guard<std::mutex> l( trava() );
    const auto it = e.indice.find( chave );
    return it == e.indice.end() ? std::string() : e.valores[it->second];
}

size_t quantos_traduzidos()
{
    std::lock_guard<std::mutex> l( trava() );
    return E().indice.size();
}

void carregar_idioma( const std::string &nome )
{
    estado_t &e = E();
    {
        std::lock_guard<std::mutex> l( trava() );
        e.indice.clear();
        e.idioma = nome;
    }
    if( nome.empty() ) {
        return;
    }
    std::string caminho = arquivo_idioma( nome );
    if( !file_exist( caminho ) ) {
        caminho = dir_jogo() + nome + ".csv";
    }
    const std::vector<std::vector<std::string>> t = ler_csv( ler_tudo( caminho ) );
    int co = 0;
    int ct = 0;
    bool cab = false;
    if( !achar_colunas( t, co, ct, cab ) ) {
        return;
    }
    for( size_t i = cab ? 1 : 0; i < t.size(); ++i ) {
        const std::vector<std::string> &r = t[i];
        if( static_cast<int>( r.size() ) <= std::max( co, ct ) ) {
            continue;
        }
        const std::string o = r[co];
        const std::string v = aparar( r[ct] );
        if( !o.empty() && !v.empty() ) {
            gravar_valor( o, v );
        }
    }
}

bool salvar_idioma()
{
    estado_t &e = E();
    if( e.idioma.empty() ) {
        return false;
    }
    assure_dir_exist( dir_usuario() );
    std::vector<std::pair<std::string, std::string>> tudo;
    {
        std::lock_guard<std::mutex> l( trava() );
        tudo.reserve( e.indice.size() );
        for( const auto &kv : e.indice ) {
            tudo.emplace_back( kv.first, e.valores[kv.second] );
        }
    }
    std::sort( tudo.begin(), tudo.end() );
    return write_to_file( arquivo_idioma( e.idioma ), [&]( std::ostream & out ) {
        out << "\xEF\xBB\xBF";
        escrever_linha( out, { "original", "traducao" } );
        for( const auto &kv : tudo ) {
            escrever_linha( out, { kv.first, kv.second } );
        }
    }, _d( "Não consegui salvar a tradução" ) );
}

void salvar_config()
{
    const estado_t &e = E();
    write_to_file( arquivo_config(), [&]( std::ostream & out ) {
        out << e.idioma << "\n" << ( e.ligado ? "1" : "0" ) << "\n";
    }, nullptr );
}

std::string escapar_linha( const std::string &s )
{
    std::string r;
    for( const char c : s ) {
        if( c == '\\' ) {
            r += "\\\\";
        } else if( c == '\n' ) {
            r += "\\n";
        } else if( c == '\r' ) {
            r += "\\r";
        } else {
            r += c;
        }
    }
    return r;
}

std::string desescapar_linha( const std::string &s )
{
    std::string r;
    for( size_t i = 0; i < s.size(); ++i ) {
        if( s[i] == '\\' && i + 1 < s.size() ) {
            const char c = s[++i];
            r += c == 'n' ? '\n' : c == 'r' ? '\r' : c;
        } else {
            r += s[i];
        }
    }
    return r;
}

void salvar_vistos()
{
    estado_t &e = E();
    std::vector<std::string> lista;
    {
        std::lock_guard<std::mutex> l( trava() );
        if( !e.vistos_mudou ) {
            return;
        }
        e.vistos_mudou = false;
        lista.assign( e.vistos.begin(), e.vistos.end() );
    }
    std::sort( lista.begin(), lista.end() );
    assure_dir_exist( dir_usuario() );
    write_to_file( arquivo_vistos(), [&]( std::ostream & out ) {
        for( const std::string &s : lista ) {
            out << escapar_linha( s ) << "\n";
        }
    }, nullptr );
}
} // namespace

void traducao_doug::iniciar()
{
    estado_t &e = E();
    if( e.iniciado ) {
        return;
    }
    e.iniciado = true;
    const std::vector<std::string> cfg = [] {
        std::vector<std::string> r;
        std::stringstream ss( ler_tudo( arquivo_config() ) );
        std::string l;
        while( std::getline( ss, l ) )
        {
            r.push_back( aparar( l ) );
        }
        return r;
    }();
    const std::string nome = cfg.empty() ? std::string() : cfg[0];
    carregar_idioma( nome );
    {
        std::lock_guard<std::mutex> l( trava() );
        e.ligado = !nome.empty() && ( cfg.size() < 2 || cfg[1] != "0" );
        std::stringstream ss( ler_tudo( arquivo_vistos() ) );
        std::string linha;
        while( std::getline( ss, linha ) ) {
            if( !linha.empty() && linha.back() == '\r' ) {
                linha.pop_back();
            }
            if( !linha.empty() && e.vistos.size() < 80000 ) {
                e.vistos.insert( desescapar_linha( linha ) );
            }
        }
    }
    invalidar_cache();
}

// ======================================================================
// Parte 2: a tela "Traduzir o jogo"
// ======================================================================
namespace
{

enum grupo_t : int { G_ITENS, G_MONSTROS, G_TERRENO, G_MOVEIS, G_MUTACOES, G_DESCRICOES, G_INTERFACE, G_VISTOS, G_N };
// Traduzidos na hora de mostrar (com _d), não aqui: estas listas são montadas antes do jogo abrir.
const char *const nomes_grupo[G_N] = { "Itens", "Monstros", "Terreno", "Móveis", "Mutações", "Descrições", "Interface", "Textos vistos" };
const char *const nome_grupo_singular[G_N] = { "Item", "Monstro", "Terreno", "Móvel", "Mutação", "Descrição", "Interface", "Texto do jogo" };

struct termo {
    int g = G_ITENS;
    int dono = G_ITENS;          // de quem é o desenho (para descrições)
    std::string id;
    std::string original;        // inglês
    std::string no_jogo;         // como aparece hoje (tradução do jogo, sem a sua)
    std::string resumo_en;       // o que é (inglês)
    std::string resumo_jogo;     // o que é (como aparece hoje)
};

// Marcadores que precisam continuar na tradução: %s, %d, %1$s, <color_red>, </color>, <npcname>…
std::vector<std::string> marcadores( const std::string &s )
{
    std::vector<std::string> r;
    for( size_t i = 0; i < s.size(); ++i ) {
        if( s[i] == '%' ) {
            if( i + 1 < s.size() && s[i + 1] == '%' ) {
                r.emplace_back( "%%" );
                ++i;
                continue;
            }
            size_t j = i + 1;
            size_t depois_numero = j;
            while( j < s.size() && std::isdigit( static_cast<unsigned char>( s[j] ) ) ) {
                ++j;
            }
            if( j < s.size() && s[j] == '$' ) {
                depois_numero = j + 1;   // posição (%2$s): a ordem pode mudar
                j = depois_numero;
            }
            while( j < s.size() && std::strchr( "0123456789.-+ #lhz", s[j] ) != nullptr ) {
                ++j;
            }
            if( j < s.size() && std::isalpha( static_cast<unsigned char>( s[j] ) ) ) {
                r.push_back( "%" + s.substr( depois_numero, j - depois_numero + 1 ) );
                i = j;
            }
        } else if( s[i] == '<' ) {
            const size_t j = s.find( '>', i );
            if( j != std::string::npos && j - i < 48 && j > i + 1 && s[i + 1] != ' ' ) {
                r.push_back( s.substr( i, j - i + 1 ) );
                i = j;
            }
        }
    }
    std::sort( r.begin(), r.end() );
    return r;
}

std::string conferir_marcadores( const std::string &original, const std::string &traducao )
{
    const std::vector<std::string> a = marcadores( original );
    const std::vector<std::string> b = marcadores( traducao );
    if( a == b ) {
        return std::string();
    }
    std::string lista;
    for( const std::string &m : a ) {
        lista += ( lista.empty() ? "" : "  " ) + m;
    }
    return lista.empty() ? _d( "A tradução tem marcadores (%s, <...>) que o original não tem." ) :
           _d( "A tradução precisa ter os mesmos marcadores do original: " ) + lista;
}

std::string curto( const std::string &s, size_t n )
{
    std::string r = remove_color_tags( s );
    if( r.size() > n ) {
        size_t corte = n;
        // não cortar um caractere UTF-8 no meio
        while( corte > 0 && ( static_cast<unsigned char>( r[corte] ) & 0xC0 ) == 0x80 ) {
            --corte;
        }
        r = r.substr( 0, corte ) + "…";
    }
    return r;
}

// Lista todos os nomes do jogo, no idioma do modo atual.
struct coleta {
    std::vector<termo> t;   // g, dono, id, nome (em original), descrição (em resumo_en)
};
// No menu principal os dados do jogo (itens, monstros…) ainda não estão carregados:
// eles só existem depois de abrir um mundo. Mexer neles antes disso fecha o jogo.
bool dados_carregados()
{
    return DynamicDataLoader::get_instance().is_data_finalized();
}

coleta coletar()
{
    coleta c;
    if( !dados_carregados() ) {
        return c;
    }
    const auto por = [&c]( int g, const std::string & id, const std::string & nome, const std::string & desc ) {
        termo x;
        x.g = g;
        x.dono = g;
        x.id = id;
        x.original = nome;
        x.resumo_en = desc;
        c.t.push_back( std::move( x ) );
    };
    for( const itype *it : item_controller->all() ) {
        por( G_ITENS, it->get_id().str(), it->nname( 1 ), it->description.translated() );
    }
    for( const mtype &m : MonsterGenerator::generator().get_all_mtypes() ) {
        por( G_MONSTROS, m.id.str(), m.nname( 1 ), m.get_description() );
    }
    for( size_t i = 0; i < ter_t::count(); ++i ) {
        const ter_id tid( static_cast<int>( i ) );
        const ter_t &t = tid.obj();
        por( G_TERRENO, t.id.str(), t.name(), t.description.translated() );
    }
    for( size_t i = 0; i < furn_t::count(); ++i ) {
        const furn_id fid( static_cast<int>( i ) );
        const furn_t &f = fid.obj();
        por( G_MOVEIS, f.id.str(), f.name(), f.description.translated() );
    }
    for( const mutation_branch &m : mutation_branch::get_all() ) {
        por( G_MUTACOES, m.id.str(), m.name(), m.desc() );
    }
    return c;
}

std::vector<termo> montar_lista( const std::unordered_set<std::string> &vistos )
{
    traducao_doug::mudar_modo( traducao_doug::modo::ingles );
    const coleta en = coletar();
    traducao_doug::mudar_modo( traducao_doug::modo::sem_a_minha );
    const coleta jogo = coletar();
    // Os textos vistos, como aparecem hoje.
    std::vector<std::pair<std::string, std::string>> vistos_jogo;
    vistos_jogo.reserve( vistos.size() );
    for( const std::string &s : vistos ) {
        vistos_jogo.emplace_back( s, detail::_translate_internal( s ) );
    }
    traducao_doug::mudar_modo( traducao_doug::modo::normal );

    std::vector<termo> r;
    std::unordered_set<std::string> ja;
    std::vector<termo> descricoes;
    for( size_t i = 0; i < en.t.size() && i < jogo.t.size(); ++i ) {
        const termo &a = en.t[i];
        const termo &b = jogo.t[i];
        if( a.original.empty() ) {
            continue;
        }
        if( ja.insert( a.original ).second ) {
            termo x = a;
            x.no_jogo = b.original;
            x.resumo_jogo = b.resumo_en;
            r.push_back( std::move( x ) );
        }
        if( !a.resumo_en.empty() && ja.insert( a.resumo_en ).second ) {
            termo d;
            d.g = G_DESCRICOES;
            d.dono = a.g;
            d.id = a.id;
            d.original = a.resumo_en;
            d.no_jogo = b.resumo_en;
            d.resumo_en = _d( "Descrição de: " ) + a.original;
            d.resumo_jogo = _d( "Descrição de: " ) + b.original;
            descricoes.push_back( std::move( d ) );
        }
    }
    // Ordem simples (minúsculas, byte a byte). Não usar a comparação "do idioma" do
    // Windows aqui: com hífens e apóstrofos ela não é consistente, e o std::sort do
    // MSVC pode sair do vetor e fechar o jogo.
    {
        std::vector<std::pair<std::string, size_t>> chaves;
        chaves.reserve( r.size() );
        for( size_t i = 0; i < r.size(); ++i ) {
            chaves.emplace_back( string_format( "%02d", r[i].g ) + minusculas( r[i].no_jogo ) + '\001' + r[i].original, i );
        }
        std::sort( chaves.begin(), chaves.end() );
        std::vector<termo> ordenado;
        ordenado.reserve( r.size() );
        for( const auto &c : chaves ) {
            ordenado.push_back( std::move( r[c.second] ) );
        }
        r = std::move( ordenado );
    }
    for( termo &d : descricoes ) {
        r.push_back( std::move( d ) );
    }
    // Textos da própria Doug Edition (o original já está em português).
    {
        std::size_t n = 0;
        const traducao_doug::texto_interface *lista = traducao_doug::textos_da_interface( n );
        const bool em_pt = traducao_doug::interface_em_portugues();
        std::vector<termo> interface;
        for( std::size_t i = 0; i < n; ++i ) {
            if( lista[i].pt == nullptr || *lista[i].pt == '\0' || !ja.insert( lista[i].pt ).second ) {
                continue;
            }
            const bool tem_en = lista[i].en != nullptr && *lista[i].en != '\0';
            termo x;
            x.g = G_INTERFACE;
            x.dono = G_INTERFACE;
            x.original = lista[i].pt;
            x.no_jogo = !em_pt && tem_en ? lista[i].en : lista[i].pt;
            x.resumo_en = _d( "Texto da interface da Doug Edition (o original já está em português)." );
            if( tem_en ) {
                x.resumo_en += std::string( "\nEnglish: " ) + lista[i].en;
            }
            interface.push_back( std::move( x ) );
        }
        std::sort( interface.begin(), interface.end(), []( const termo & a, const termo & b ) {
            return a.original < b.original;
        } );
        for( termo &x : interface ) {
            r.push_back( std::move( x ) );
        }
    }
    std::vector<termo> outros;
    for( const auto &kv : vistos_jogo ) {
        if( ja.count( kv.first ) ) {
            continue;
        }
        termo x;
        x.g = G_VISTOS;
        x.dono = G_VISTOS;
        x.original = kv.first;
        x.no_jogo = kv.second;
        outros.push_back( std::move( x ) );
    }
    std::sort( outros.begin(), outros.end(), []( const termo & a, const termo & b ) {
        return a.original < b.original;
    } );
    for( termo &x : outros ) {
        r.push_back( std::move( x ) );
    }
    return r;
}

std::vector<std::string> listar_idiomas()
{
    std::vector<std::string> r;
    for( const std::string &dir : { dir_usuario(), dir_jogo() } ) {
        if( !dir_exist( dir ) ) {
            continue;
        }
        for( const std::string &f : get_files_from_path( ".csv", dir, false, true ) ) {
            std::string nome = f;
            const size_t barra = nome.find_last_of( "/\\" );
            if( barra != std::string::npos ) {
                nome = nome.substr( barra + 1 );
            }
            nome = nome.substr( 0, nome.size() - 4 );
            if( nome.empty() || nome[0] == '_' || nome.find( " - " ) != std::string::npos ) {
                continue;
            }
            if( std::find( r.begin(), r.end(), nome ) == r.end() ) {
                r.push_back( nome );
            }
        }
    }
    std::sort( r.begin(), r.end(), []( const std::string & a, const std::string & b ) {
        const std::string la = minusculas( a );
        const std::string lb = minusculas( b );
        return la != lb ? la < lb : a < b;
    } );
    return r;
}

int linhas_do_arquivo( const std::string &nome )
{
    std::string caminho = arquivo_idioma( nome );
    if( !file_exist( caminho ) ) {
        caminho = dir_jogo() + nome + ".csv";
    }
    const std::vector<std::vector<std::string>> t = ler_csv( ler_tudo( caminho ) );
    return std::max( 0, static_cast<int>( t.size() ) - 1 );
}

// Lista simples para escolher uma opção (idioma, arquivo…). Devolve o índice, -1 = cancelou,
// -2 = apertou o botão extra (se houver).
int escolher_da_lista( const std::string &titulo, const std::string &dica,
                       const std::vector<std::string> &opcoes, const std::vector<std::string> &detalhes,
                       const std::string &extra )
{
    const ui_estilo::tema &tema = ui_estilo::turquesa;
    ui_dialogos::janela_livre j( "##trad_lista", tema, 640.0f, 0.66f );
    int sel = 0;
    int ultimo_hover = -1;
    bool rolar = true;
    int resposta = -100;
    j.corpo = [&]() {
        ImGui::SetWindowFontScale( 1.3f );
        ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
        ImGui::TextUnformatted( titulo.c_str() );
        ImGui::PopStyleColor();
        ImGui::SetWindowFontScale( 1.0f );
        ImGui::PushTextWrapPos( 0.0f );
        ui_estilo::suave( dica.c_str() );
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if( !extra.empty() ) {
            if( ui_estilo::botao_principal( extra.c_str(), tema, ImVec2( 260.0f, 0.0f ) ) ) {
                resposta = -2;
            }
            ImGui::Spacing();
        }
        const float rodape = ImGui::GetTextLineHeightWithSpacing() + 8.0f;
        if( ImGui::BeginChild( "op", ImVec2( 0.0f, ImGui::GetContentRegionAvail().y - rodape ), ImGuiChildFlags_None,
                               ImGuiWindowFlags_NoNavInputs ) ) {
            for( int i = 0; i < static_cast<int>( opcoes.size() ); ++i ) {
                ImGui::PushID( i );
                const bool h = ui_dialogos::cartao( "o", i == sel, tema, [&]() {
                    ImGui::SetWindowFontScale( 1.15f );
                    ImGui::TextUnformatted( opcoes[i].c_str() );
                    ImGui::SetWindowFontScale( 1.0f );
                    if( static_cast<size_t>( i ) < detalhes.size() && !detalhes[i].empty() ) {
                        ui_estilo::suave( detalhes[i].c_str() );
                    }
                } );
                if( h && ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) {
                    sel = i;
                    resposta = i;
                }
                ImGui::PopID();
                if( h && ui_dialogos::mouse_mexeu() && ultimo_hover != i ) {
                    ultimo_hover = i;
                    sel = i;
                }
                if( rolar && i == sel ) {
                    ImGui::SetScrollHereY( 0.4f );
                }
            }
            rolar = false;
        }
        ImGui::EndChild();
        ui_estilo::suave( extra.empty() ? _d( "8/2: escolher  ·  5 ou Enter: confirmar  ·  Esc: voltar" ) :
                          _d( "8/2: escolher  ·  5 ou Enter: confirmar  ·  n: novo  ·  Esc: voltar" ) );
    };
    while( resposta == -100 ) {
        const int ch = j.proxima_tecla();
        j.pegar_acao();
        if( resposta != -100 ) {
            break;
        }
        if( ch == KEY_ESCAPE ) {
            return -1;
        }
        if( ch == 0 ) {
            continue;
        }
        const int np = ui_dialogos::tecla_numpad( ch );
        const int n = static_cast<int>( opcoes.size() );
        if( ( ch == 'n' || ch == 'N' ) && !extra.empty() ) {
            return -2;
        }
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
            return sel;
        }
    }
    return resposta;
}

std::optional<std::string> escolher_idioma()
{
    const std::vector<std::string> idiomas = listar_idiomas();
    std::vector<std::string> det;
    for( const std::string &n : idiomas ) {
        det.push_back( string_format( _d( "%d textos traduzidos" ), linhas_do_arquivo( n ) ) );
    }
    const int r = idiomas.empty() ? -2 :
                  escolher_da_lista( _d( "Para qual idioma?" ),
                                     _d( "Continue um idioma que você já começou ou crie um novo." ),
                                     idiomas, det, _d( "Novo idioma…  (n)" ) );
    if( r == -1 ) {
        return std::nullopt;
    }
    if( r >= 0 ) {
        return idiomas[r];
    }
    const std::optional<std::string> nome = ui_dialogos::digitar( _d( "Novo idioma" ),
                                            _d( "Digite o nome do idioma do jeito que quiser (ex.: Español, English, Deutsch, Português de Portugal)." ),
                                            "", 40, false, "/\\:*?\"<>|" );
    if( !nome ) {
        return std::nullopt;
    }
    const std::string limpo = aparar( *nome );
    if( limpo.empty() || limpo[0] == '_' || limpo[0] == '.' ) {
        return std::nullopt;
    }
    return limpo;
}

void usar_idioma( const std::string &nome )
{
    salvar_vistos();
    carregar_idioma( nome );
    {
        std::lock_guard<std::mutex> l( trava() );
        E().ligado = true;
    }
    salvar_config();
    if( !file_exist( arquivo_idioma( nome ) ) ) {
        salvar_idioma();   // cria o arquivo, para o idioma aparecer na lista
    }
    traducao_doug::invalidar_cache();
}

} // namespace

std::vector<traducao_doug::idioma_oficial> traducao_doug::idiomas_oficiais()
{
    std::vector<idioma_oficial> r;
#if defined(LOCALIZE)
    for( const options_manager::id_and_option &o : get_options().get_option( "USE_LANG" ).getItems() ) {
        if( o.first.empty() ) {
            continue;   // "idioma do sistema"
        }
        std::string nome = o.second.translated();
        const size_t cor = nome.find( " <color" );
        if( cor != std::string::npos ) {
            nome.erase( cor );
        }
        r.push_back( { o.first, remove_color_tags( nome ) } );
    }
#endif
    return r;
}

std::vector<std::string> traducao_doug::traducoes_de_jogador()
{
    return listar_idiomas();
}

std::string traducao_doug::traducao_em_uso()
{
    std::lock_guard<std::mutex> l( trava() );
    const estado_t &e = E();
    return e.ligado ? e.idioma : std::string();
}

namespace
{
void trocar_idioma_do_jogo( const std::string &codigo )
{
#if defined(LOCALIZE)
    options_manager &o = get_options();
    if( o.get_option( "USE_LANG" ).getValue() != codigo ) {
        o.get_option( "USE_LANG" ).setValue( codigo );
        o.update_global_locale();
        set_language_from_options();
        o.save();
    }
#else
    ( void ) codigo;
#endif
}
} // namespace

void traducao_doug::escolher_idioma_do_jogo( const std::string &codigo )
{
    salvar_vistos();
    {
        std::lock_guard<std::mutex> l( trava() );
        E().ligado = false;
    }
    salvar_config();
    trocar_idioma_do_jogo( codigo );
    invalidar_cache();
}

void traducao_doug::escolher_traducao_de_jogador( const std::string &nome )
{
    // O que o jogador não traduziu aparece em inglês, não em português.
    if( interface_em_portugues() ) {
        trocar_idioma_do_jogo( "en" );
    }
    usar_idioma( nome );
}

namespace
{
std::string texto_para_ia( const std::string &idioma, const std::string &arquivo )
{
    return string_format(
               _d( "Traduza para %s a coluna \"traducao\" do arquivo CSV em anexo (separado por ponto e vírgula).\n"
               "São textos do jogo Cataclysm: Dark Days Ahead (sobrevivência num apocalipse zumbi).\n"
               "- \"original\" é o texto em inglês: é ele que deve ser traduzido.\n"
               "- Nas linhas do grupo \"Interface\" o \"original\" está em português (são textos da Doug Edition): traduza a partir dele.\n"
               "- \"descricao\" explica o que a coisa é (só para ajudar; não traduza essa coluna).\n"
               "- \"no_jogo\" é como o texto aparece hoje no jogo (em outro idioma).\n"
               "- Mantenha exatamente os marcadores como %%s, %%d, %%1$s e as etiquetas como <color_red> e </color>.\n"
               "- Não mude as outras colunas, não junte nem apague linhas e mantenha o cabeçalho.\n"
               "- Devolva o CSV completo, no mesmo formato, para eu salvar e importar no jogo.\n\n"
               "Arquivo: %s" ), idioma, arquivo );
}

} // namespace

namespace
{
void abrir_tela()
{
    traducao_doug::iniciar();
    salvar_vistos();
    estado_t &e = E();
    if( e.idioma.empty() ) {
        const std::optional<std::string> nome = escolher_idioma();
        if( !nome ) {
            return;
        }
        usar_idioma( *nome );
    }

    std::unordered_set<std::string> vistos;
    {
        std::lock_guard<std::mutex> l( trava() );
        vistos = e.vistos;
    }
    std::vector<termo> termos;
    try {
        termos = montar_lista( vistos );
    } catch( const std::exception &ex ) {
        traducao_doug::mudar_modo( traducao_doug::modo::normal );
        popup( _d( "Não consegui montar a lista de textos: %s" ), ex.what() );
        return;
    }

    const ui_estilo::tema &tema = ui_estilo::turquesa;
    const ImVec4 cor_traduzido( 0.55f, 0.85f, 0.55f, 1.0f );
    ui_dialogos::janela_livre j( "##traducao", tema, 1240.0f, 0.92f );

    const bool sem_dados = !dados_carregados();
    int grupo = sem_dados ? G_INTERFACE : G_ITENS;   // -1 = tudo
    bool so_faltam = false;
    bool so_vistos = false;
    bool seguir = true;           // depois de salvar, abrir o próximo que falta
    std::vector<int> vis;         // índices em `termos`
    int sel = 0;
    int ultimo_hover = -1;
    bool rolar = true;
    bool sujo = true;
    std::string filtro_ant;
    std::string aviso;
    std::string pedido;
    int pedido_k = -1;
    int total_grupo[G_N] = {};
    int feitos_grupo[G_N] = {};
    std::vector<char> traduzido( termos.size(), 0 );

    const auto recontar = [&]() {
        std::fill( std::begin( total_grupo ), std::end( total_grupo ), 0 );
        std::fill( std::begin( feitos_grupo ), std::end( feitos_grupo ), 0 );
        std::lock_guard<std::mutex> l( trava() );
        for( size_t i = 0; i < termos.size(); ++i ) {
            traduzido[i] = e.indice.count( termos[i].original ) ? 1 : 0;
            total_grupo[termos[i].g]++;
            feitos_grupo[termos[i].g] += traduzido[i];
        }
    };
    recontar();

    const auto refazer = [&]( const std::string & filtro ) {
        const int antes = vis.empty() || sel >= static_cast<int>( vis.size() ) ? -1 : vis[sel];
        vis.clear();
        for( size_t i = 0; i < termos.size(); ++i ) {
            const termo &t = termos[i];
            if( grupo >= 0 && t.g != grupo ) {
                continue;
            }
            if( so_faltam && traduzido[i] ) {
                continue;
            }
            if( so_vistos && !vistos.count( t.original ) ) {
                continue;
            }
            if( !filtro.empty() && !lcmatch( t.original, filtro ) && !lcmatch( t.no_jogo, filtro ) &&
                !lcmatch( t.id, filtro ) && !( traduzido[i] && lcmatch( valor_de( t.original ), filtro ) ) ) {
                continue;
            }
            vis.push_back( static_cast<int>( i ) );
        }
        sel = 0;
        for( size_t k = 0; k < vis.size(); ++k ) {
            if( vis[k] == antes ) {
                sel = static_cast<int>( k );
                break;
            }
        }
        rolar = true;
        sujo = false;
    };

    const auto desenhar_sprite = [&]( const termo & t, const ImVec2 & c, float lado, ImDrawList * dl ) {
        switch( t.dono ) {
            case G_ITENS:
                if( !ui_estilo::sprite_do_tipo( t.id, "", c, lado, dl ) ) {
                    ui_estilo::interrogacao( c, lado * 0.8f );
                }
                break;
            case G_MONSTROS:
                if( !ui_estilo::sprite_do_monstro( t.id, c, lado, dl ) ) {
                    ui_estilo::interrogacao( c, lado * 0.8f );
                }
                break;
            case G_TERRENO:
                ui_estilo::sprite_do_mapa( t.id, false, c, lado, dl );
                break;
            case G_MOVEIS:
                ui_estilo::sprite_do_mapa( t.id, true, c, lado, dl );
                break;
            default:
                break;
        }
    };

    j.corpo = [&]() {
        // ---------- Cabeçalho ----------
        ImGui::SetWindowFontScale( 1.4f );
        ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
        ImGui::TextUnformatted( _d( "Traduzir o jogo" ) );
        ImGui::PopStyleColor();
        ImGui::SetWindowFontScale( 1.0f );
        ImGui::SameLine( 0.0f, 18.0f );
        ImGui::AlignTextToFramePadding();
        ImGui::Text( _d( "Idioma: %s" ), e.idioma.c_str() );
        ImGui::SameLine( 0.0f, 10.0f );
        if( ui_estilo::botao_secundario( _d( "Trocar (n)" ), ImVec2( 110.0f, 0.0f ) ) ) {
            pedido = "idioma";
        }
        ImGui::SameLine( 0.0f, 10.0f );
        if( ui_dialogos::pilula( e.ligado ? _d( "Usando no jogo (u)" ) : _d( "Desligada no jogo (u)" ), e.ligado, tema ) ) {
            pedido = "usar";
        }
        int total = 0;
        int feitos = 0;
        for( int g = 0; g < G_N; ++g ) {
            total += total_grupo[g];
            feitos += feitos_grupo[g];
        }
        ui_estilo::suave( string_format( _d( "%d de %d textos traduzidos.  Passe o mouse num texto para ver o que é; clique (ou 5/Enter) para traduzir." ),
                                         feitos, total ).c_str() );
        if( sem_dados ) {
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
            ImGui::TextUnformatted( _d( "Daqui do menu só dá para ver os textos que já apareceram no seu jogo. Para traduzir itens, monstros, terreno e o resto, entre num jogo e use Esc → Traduzir o jogo." ) );
            ImGui::PopStyleColor();
        }
        ImGui::Spacing();

        // ---------- Grupos (com o progresso) ----------
        if( ui_dialogos::pilula( _d( "Tudo" ), grupo == -1, tema ) ) {
            grupo = -1;
            sujo = true;
        }
        for( int g = 0; g < G_N; ++g ) {
            ImGui::SameLine( 0.0f, 6.0f );
            const std::string r = string_format( "%s %d/%d", _d( nomes_grupo[g] ), feitos_grupo[g], total_grupo[g] );
            ImGui::PushID( g );
            if( ui_dialogos::pilula( r.c_str(), grupo == g, tema ) ) {
                grupo = g;
                sujo = true;
            }
            ImGui::PopID();
        }
        if( grupo >= 0 && total_grupo[grupo] > 0 ) {
            ui_estilo::barra( static_cast<float>( feitos_grupo[grupo] ) / static_cast<float>( total_grupo[grupo] ),
                              ImGui::GetContentRegionAvail().x, tema.destaque_claro );
        }
        ImGui::Spacing();
        if( ui_dialogos::pilula( _d( "Só os que faltam (l)" ), so_faltam, tema ) ) {
            so_faltam = !so_faltam;
            sujo = true;
        }
        ImGui::SameLine( 0.0f, 6.0f );
        if( ui_dialogos::pilula( _d( "Só os que já vi no meu jogo (v)" ), so_vistos, tema ) ) {
            so_vistos = !so_vistos;
            sujo = true;
        }
        ImGui::SameLine( 0.0f, 6.0f );
        if( ui_dialogos::pilula( _d( "Ao salvar, abrir o próximo" ), seguir, tema ) ) {
            seguir = !seguir;
        }
        ImGui::SameLine( 0.0f, 18.0f );
        if( ui_estilo::botao_secundario( _d( "Exportar CSV (e)" ), ImVec2( 150.0f, 0.0f ) ) ) {
            pedido = "exportar";
        }
        ImGui::SameLine( 0.0f, 6.0f );
        if( ui_estilo::botao_secundario( _d( "Importar CSV (i)" ), ImVec2( 150.0f, 0.0f ) ) ) {
            pedido = "importar";
        }
        ImGui::SameLine( 0.0f, 6.0f );
        if( ui_estilo::botao_secundario( _d( "Copiar pedido para IA (c)" ), ImVec2( 210.0f, 0.0f ) ) ) {
            pedido = "ia";
        }
        j.desenhar_filtro();
        const std::string filtro = j.get_filter();
        if( filtro != filtro_ant ) {
            filtro_ant = filtro;
            sujo = true;
        }
        if( sujo ) {
            refazer( filtro );
        }

        // ---------- Lista ----------
        const float rodape = ImGui::GetTextLineHeightWithSpacing() * 2.0f + 8.0f;
        const float alt = 46.0f;
        const float lado = 38.0f;
        if( ImGui::BeginChild( "lista", ImVec2( 0.0f, ImGui::GetContentRegionAvail().y - rodape ), ImGuiChildFlags_Borders,
                               ImGuiWindowFlags_NoNavInputs ) ) {
            if( vis.empty() ) {
                ui_estilo::suave( _d( "Nada aqui com esses filtros." ) );
            }
            if( rolar && !vis.empty() ) {
                const float alvo = sel * alt - ImGui::GetWindowHeight() * 0.4f;
                const float y = ImGui::GetScrollY();
                if( sel * alt < y || sel * alt + alt > y + ImGui::GetWindowHeight() ) {
                    ImGui::SetScrollY( std::max( 0.0f, alvo ) );
                }
                rolar = false;
            }
            ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, ImVec2( 0.0f, 0.0f ) );
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float larg = std::max( 200.0f, ImGui::GetContentRegionAvail().x );
            const float col2 = std::floor( larg * 0.53f );
            ImGuiListClipper clip;
            clip.Begin( static_cast<int>( vis.size() ), alt );
            while( clip.Step() ) {
                for( int k = clip.DisplayStart; k < clip.DisplayEnd; ++k ) {
                    const int idx = vis[k];
                    const termo &t = termos[idx];
                    const ImVec2 c0 = ImGui::GetCursorScreenPos();
                    ImGui::PushID( k );
                    const bool clicou = ImGui::InvisibleButton( "l", ImVec2( larg, alt ) );
                    const bool hov = ImGui::IsItemHovered();
                    ImGui::PopID();
                    if( hov && ui_dialogos::mouse_mexeu() && ultimo_hover != k ) {
                        ultimo_hover = k;
                        sel = k;
                    }
                    if( clicou ) {
                        sel = k;
                        pedido = "editar";
                        pedido_k = k;
                    }
                    const bool eh = k == sel;
                    if( eh || hov ) {
                        dl->AddRectFilled( ImVec2( c0.x, c0.y + 1.0f ), ImVec2( c0.x + larg, c0.y + alt - 1.0f ),
                                           ImGui::GetColorU32( eh ? tema.fundo_suave : ui_estilo::cor_cartao ), 6.0f );
                    }
                    if( eh ) {
                        dl->AddRect( ImVec2( c0.x, c0.y + 1.0f ), ImVec2( c0.x + larg, c0.y + alt - 1.0f ),
                                     ImGui::GetColorU32( tema.destaque_claro ), 6.0f );
                    }
                    float x = c0.x + 8.0f;
                    if( t.dono != G_MUTACOES && t.dono != G_VISTOS && t.dono != G_INTERFACE ) {
                        desenhar_sprite( t, ImVec2( x + lado * 0.5f, c0.y + alt * 0.5f ), lado, dl );
                        x += lado + 10.0f;
                    }
                    const float h = ImGui::GetTextLineHeight();
                    // Coluna 1: original (inglês) e, embaixo, como aparece hoje.
                    dl->PushClipRect( ImVec2( x, c0.y ), ImVec2( c0.x + col2 - 10.0f, c0.y + alt ), true );
                    const std::string o = curto( t.original, 140 );
                    dl->AddText( ImVec2( x, c0.y + 4.0f ), ImGui::GetColorU32( ui_estilo::cor_texto ), o.c_str() );
                    const std::string dica = t.g == G_DESCRICOES ? curto( t.resumo_jogo, 120 ) :
                                             t.no_jogo != t.original ? _d( "no jogo: " ) + curto( t.no_jogo, 120 ) : std::string();
                    if( !dica.empty() ) {
                        dl->AddText( ImVec2( x, c0.y + 6.0f + h ), ImGui::GetColorU32( ui_estilo::cor_suave ), dica.c_str() );
                    }
                    dl->PopClipRect();
                    // Coluna 2: a sua tradução.
                    const float x2 = c0.x + col2;
                    dl->PushClipRect( ImVec2( x2, c0.y ), ImVec2( c0.x + larg - 8.0f, c0.y + alt ), true );
                    if( traduzido[idx] ) {
                        const std::string v = curto( valor_de( t.original ), 140 );
                        dl->AddText( ImVec2( x2, c0.y + ( alt - h ) * 0.5f ), ImGui::GetColorU32( cor_traduzido ), v.c_str() );
                    } else {
                        dl->AddText( ImVec2( x2, c0.y + ( alt - h ) * 0.5f ), ImGui::GetColorU32( ui_estilo::cor_suave ),
                                     _d( "— falta traduzir —" ) );
                    }
                    dl->PopClipRect();
                    // Resumo ao passar o mouse.
                    if( hov ) {
                        ImGui::BeginTooltip();
                        ImGui::PushTextWrapPos( 460.0f );
                        ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
                        ImGui::TextUnformatted( curto( t.original, 300 ).c_str() );
                        ImGui::PopStyleColor();
                        ui_estilo::suave( ( std::string( _d( nome_grupo_singular[t.g] ) ) + ( t.id.empty() ? "" : _d( "  ·  id: " ) + t.id ) ).c_str() );
                        if( t.no_jogo != t.original ) {
                            ImGui::Text( _d( "Como aparece hoje: %s" ), curto( t.no_jogo, 300 ).c_str() );
                        }
                        if( traduzido[idx] ) {
                            ImGui::PushStyleColor( ImGuiCol_Text, cor_traduzido );
                            ImGui::Text( _d( "Sua tradução: %s" ), curto( valor_de( t.original ), 300 ).c_str() );
                            ImGui::PopStyleColor();
                        }
                        const std::string &resumo = t.resumo_jogo.empty() ? t.resumo_en : t.resumo_jogo;
                        if( !resumo.empty() ) {
                            ImGui::Separator();
                            ImGui::TextUnformatted( curto( resumo, 600 ).c_str() );
                            if( t.resumo_en != t.resumo_jogo && !t.resumo_en.empty() && !t.resumo_jogo.empty() ) {
                                ImGui::Spacing();
                                ui_estilo::suave( curto( t.resumo_en, 400 ).c_str() );
                            }
                        }
                        const std::vector<std::string> m = marcadores( t.original );
                        if( !m.empty() ) {
                            std::string lista;
                            for( const std::string &s : m ) {
                                lista += ( lista.empty() ? "" : "  " ) + s;
                            }
                            ImGui::Spacing();
                            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                            ImGui::TextUnformatted( ( _d( "Mantenha na tradução: " ) + lista ).c_str() );
                            ImGui::PopStyleColor();
                        }
                        ImGui::PopTextWrapPos();
                        ImGui::EndTooltip();
                    }
                }
            }
            ImGui::PopStyleVar();
        }
        ImGui::EndChild();
        if( !aviso.empty() ) {
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
            ImGui::TextUnformatted( aviso.c_str() );
            ImGui::PopStyleColor();
        } else {
            ui_estilo::suave( string_format( _d( "Arquivos em: %s" ), dir_usuario() ).c_str() );
        }
        ui_estilo::suave( _d( "8/2: andar  ·  9/3: página  ·  4/6: grupo  ·  5/Enter: traduzir  ·  x: apagar tradução  ·  f ou /: buscar  ·  Esc: sair" ) );
    };

    // Salva uma tradução (ou apaga, se vazia). Devolve false se o texto tiver problema.
    const auto guardar = [&]( const termo & t, const std::string & v ) -> bool {
        if( !v.empty() ) {
            const std::string erro = conferir_marcadores( t.original, v );
            if( !erro.empty() ) {
                aviso = erro;
                return false;
            }
        }
        gravar_valor( t.original, v );
        salvar_idioma();
        traducao_doug::invalidar_cache();
        recontar();
        return true;
    };

    const auto editar = [&]( int k ) {
        std::string tentativa;   // o que foi digitado, quando precisa corrigir
        while( k >= 0 && k < static_cast<int>( vis.size() ) ) {
            const termo &t = termos[vis[k]];
            const std::string atual = valor_de( t.original );
            std::string desc = _d( "Original (inglês): " ) + remove_color_tags( t.original );
            if( t.no_jogo != t.original ) {
                desc += _d( "\nComo aparece hoje: " ) + remove_color_tags( t.no_jogo );
            }
            const std::string &resumo = t.resumo_jogo.empty() ? t.resumo_en : t.resumo_jogo;
            if( !resumo.empty() ) {
                desc += "\n\n" + curto( resumo, 300 );
            }
            const std::vector<std::string> m = marcadores( t.original );
            if( !m.empty() ) {
                desc += _d( "\n\nEste texto tem marcadores que precisam continuar iguais (o campo já veio com o original para você trocar só as palavras)." );
            }
            desc += _d( "\n\nEnter: salvar  ·  Esc: voltar  ·  deixe vazio para apagar a tradução." );
            if( !tentativa.empty() && !aviso.empty() ) {
                desc = "<color_light_red>" + aviso + "</color>\n\n" + desc;
            }
            const std::string inicial = !tentativa.empty() ? tentativa : !atual.empty() ? atual :
                                        !m.empty() ? t.original : std::string();
            tentativa.clear();
            std::optional<std::string> r;
            {
                const ui_dialogos::oculta_livre o( j );
                r = ui_dialogos::digitar( _d( "Traduzir para " ) + e.idioma, desc, inicial, 0, false );
            }
            if( !r ) {
                return;
            }
            const std::string v = aparar( *r );
            if( !guardar( t, v ) ) {
                tentativa = v;
                continue;   // mostra o aviso e abre de novo o mesmo texto
            }
            aviso = v.empty() ? _d( "Tradução apagada." ) : _d( "Salvo." );
            if( so_faltam ) {
                // O texto traduzido sai da lista; o próximo fica no mesmo lugar.
                refazer( filtro_ant );
                sel = std::min( k, std::max( 0, static_cast<int>( vis.size() ) - 1 ) );
            } else {
                sel = std::min( k + 1, std::max( 0, static_cast<int>( vis.size() ) - 1 ) );
                // Próximo que ainda falta.
                while( sel < static_cast<int>( vis.size() ) - 1 && traduzido[vis[sel]] ) {
                    ++sel;
                }
            }
            rolar = true;
            if( !seguir || v.empty() || vis.empty() || traduzido[vis[sel]] ) {
                return;
            }
            k = sel;
        }
    };

    const auto exportar = [&]() {
        assure_dir_exist( dir_usuario() );
        const std::string caminho = dir_usuario() + e.idioma + " - para traduzir.csv";
        const bool ok = write_to_file( caminho, [&]( std::ostream & out ) {
            out << "\xEF\xBB\xBF";
            escrever_linha( out, { "grupo", "id", "original", "descricao", "no_jogo", "traducao" } );
            for( const int i : vis ) {
                const termo &t = termos[i];
                const std::string desc = t.g == G_DESCRICOES ? t.resumo_en : curto( t.resumo_en, 300 );
                escrever_linha( out, { _d( nome_grupo_singular[t.g] ), t.id, t.original, desc, t.no_jogo, valor_de( t.original ) } );
            }
        }, _d( "Não consegui exportar" ) );
        if( ok ) {
            ImGui::SetClipboardText( caminho.c_str() );
            aviso = string_format( _d( "Exportei %d linhas (as da lista atual) em: %s  (caminho copiado)" ),
                                   static_cast<int>( vis.size() ), caminho );
        }
    };

    const auto importar = [&]() {
        std::vector<std::string> arquivos;
        std::vector<std::string> nomes;
        if( dir_exist( dir_usuario() ) ) {
            for( const std::string &f : get_files_from_path( ".csv", dir_usuario(), false, true ) ) {
                std::string nome = f;
                const size_t barra = nome.find_last_of( "/\\" );
                if( barra != std::string::npos ) {
                    nome = nome.substr( barra + 1 );
                }
                if( nome == e.idioma + ".csv" ) {
                    continue;
                }
                arquivos.push_back( f );
                nomes.push_back( nome );
            }
        }
        if( arquivos.empty() ) {
            aviso = "Nenhum .csv para importar. Salve o arquivo traduzido na pasta: " + dir_usuario();
            return;
        }
        int r = 0;
        {
            const ui_dialogos::oculta_livre o( j );
            r = escolher_da_lista( _d( "Importar qual arquivo?" ),
                                   _d( "Precisa ter as colunas \"original\" e \"traducao\" (ou o original na 1ª coluna e a tradução na última)." ),
                                   nomes, {}, "" );
        }
        if( r < 0 ) {
            return;
        }
        const std::vector<std::vector<std::string>> t = ler_csv( ler_tudo( arquivos[r] ) );
        int co = 0;
        int ct = 0;
        bool cab = false;
        if( !achar_colunas( t, co, ct, cab ) ) {
            aviso = _d( "Não entendi esse arquivo (precisa de pelo menos 2 colunas)." );
            return;
        }
        int ok = 0;
        int erros = 0;
        for( size_t i = cab ? 1 : 0; i < t.size(); ++i ) {
            const std::vector<std::string> &l = t[i];
            if( static_cast<int>( l.size() ) <= std::max( co, ct ) ) {
                continue;
            }
            const std::string o = l[co];
            const std::string v = aparar( l[ct] );
            if( o.empty() || v.empty() ) {
                continue;
            }
            if( !conferir_marcadores( o, v ).empty() ) {
                erros++;
                continue;
            }
            gravar_valor( o, v );
            ok++;
        }
        salvar_idioma();
        traducao_doug::invalidar_cache();
        recontar();
        sujo = true;
        aviso = erros == 0 ? string_format( _d( "Importei %d traduções de %s." ), ok, nomes[r] ) :
                string_format( _d( "Importei %d traduções de %s. %d ficaram de fora porque os marcadores (%%s, <...>) não batiam." ),
                               ok, nomes[r], erros );
    };

    const auto trocar_idioma = [&]() {
        std::optional<std::string> nome;
        {
            const ui_dialogos::oculta_livre o( j );
            nome = escolher_idioma();
        }
        if( !nome || *nome == e.idioma ) {
            return;
        }
        usar_idioma( *nome );
        recontar();
        sujo = true;
        aviso = _d( "Idioma: " ) + *nome;
    };

    while( true ) {
        const int ch = j.proxima_tecla();
        j.pegar_acao();
        if( !pedido.empty() ) {
            const std::string p = pedido;
            pedido.clear();
            aviso.clear();
            if( p == "editar" ) {
                editar( pedido_k );
            } else if( p == "idioma" ) {
                trocar_idioma();
            } else if( p == "usar" ) {
                {
                    std::lock_guard<std::mutex> l( trava() );
                    e.ligado = !e.ligado;
                }
                salvar_config();
                traducao_doug::invalidar_cache();
            } else if( p == "exportar" ) {
                exportar();
            } else if( p == "importar" ) {
                importar();
            } else if( p == "ia" ) {
                const std::string arq = dir_usuario() + e.idioma + " - para traduzir.csv";
                ImGui::SetClipboardText( texto_para_ia( e.idioma, arq ).c_str() );
                aviso = _d( "Pedido copiado. Exporte o CSV (e), mande para a IA com o pedido, salve a resposta na pasta e use Importar (i)." );
            }
            continue;
        }
        if( ch == KEY_ESCAPE ) {
            break;
        }
        if( ch == 0 ) {
            continue;
        }
        const int np = ui_dialogos::tecla_numpad( ch );
        const int n = static_cast<int>( vis.size() );
        if( ch == KEY_UP || np == '8' ) {
            sel = n > 0 ? ( sel + n - 1 ) % n : 0;
            rolar = true;
        } else if( ch == KEY_DOWN || np == '2' ) {
            sel = n > 0 ? ( sel + 1 ) % n : 0;
            rolar = true;
        } else if( ch == KEY_PPAGE || np == '9' ) {
            sel = std::max( 0, sel - 10 );
            rolar = true;
        } else if( ch == KEY_NPAGE || np == '3' ) {
            sel = std::max( 0, std::min( n - 1, sel + 10 ) );
            rolar = true;
        } else if( ch == KEY_LEFT || np == '4' || ch == 'q' || ch == 'Q' ) {
            grupo = grupo <= -1 ? G_N - 1 : grupo - 1;
            sujo = true;
        } else if( ch == KEY_RIGHT || np == '6' || ch == '\t' || ch == 'E' ) {
            grupo = grupo >= G_N - 1 ? -1 : grupo + 1;
            sujo = true;
        } else if( ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ' || np == '5' ) {
            aviso.clear();
            editar( sel );
        } else if( ch == 'x' || ch == KEY_DC ) {
            if( sel >= 0 && sel < n && traduzido[vis[sel]] ) {
                guardar( termos[vis[sel]], std::string() );
                aviso = _d( "Tradução apagada." );
                sujo = so_faltam;
            }
        } else if( ch == 'l' ) {
            so_faltam = !so_faltam;
            sujo = true;
        } else if( ch == 'v' ) {
            so_vistos = !so_vistos;
            sujo = true;
        } else if( ch == 'e' ) {
            exportar();
        } else if( ch == 'i' ) {
            importar();
        } else if( ch == 'c' ) {
            pedido = "ia";
        } else if( ch == 'u' ) {
            pedido = "usar";
        } else if( ch == 'n' ) {
            trocar_idioma();
        }
    }
    salvar_vistos();
}
} // namespace

void traducao_ui::abrir()
{
    try {
        abrir_tela();
    } catch( const std::exception &ex ) {
        traducao_doug::mudar_modo( traducao_doug::modo::normal );
        popup( _d( "A tela de tradução teve um erro: %s" ), ex.what() );
    }
}
