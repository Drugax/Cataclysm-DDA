#pragma once
#ifndef CATA_SRC_TRADUCAO_DOUG_H
#define CATA_SRC_TRADUCAO_DOUG_H

#include <cstddef>
#include <string>
#include <vector>

/**
 * Doug Edition: tradução feita pelo próprio jogador, por cima da tradução do jogo.
 *
 * Cada idioma é um arquivo "traducoes/<Nome>.csv" (texto original em inglês → tradução).
 * O TranslationManager pergunta aqui antes de olhar o .mo do jogo; se o jogador
 * traduziu aquele texto, vale a tradução dele. A tela fica em ui_traducao.h.
 */
namespace traducao_doug
{
// Chamadas pelo TranslationManager. Devolvem nullptr quando não há tradução do jogador.
const char *buscar( const char *contexto, const char *msg );
const char *buscar_plural( const char *contexto, const char *singular, const char *plural, std::size_t n );

// Faz o jogo traduzir tudo de novo (definida em translations.cpp).
void invalidar_cache();

// Lê o idioma escolhido (config/nova_traducao.txt) e os textos já vistos. Pode ser chamada várias vezes.
void iniciar();

// Como o jogo traduz no momento (usado pela tela para descobrir os textos originais).
enum class modo { normal, ingles, sem_a_minha };
void mudar_modo( modo m );

// Textos da própria Doug Edition (escritos em português no código). Devolve a tradução
// do jogador, se houver, ou o próprio texto. Use pelo atalho _d( "texto" ).
const char *texto_doug( const char *pt );

// Todos os textos marcados com _d() no código, com a versão em inglês
// (lista gerada em traducao_doug_textos.cpp a partir de tools/doug_traducao/interface_en.csv).
struct texto_interface {
    const char *pt;
    const char *en;   // "" = ainda sem inglês
};
const texto_interface *textos_da_interface( std::size_t &quantos );

// ---- Idioma do jogo (menu principal: Português / English / mais idiomas) ----
// Código do idioma em uso (pt_BR, en, es_ES…), já resolvendo "idioma do sistema".
std::string idioma_do_jogo();
// true quando o jogo está em português: a interface da Doug Edition fica como foi escrita;
// em qualquer outro idioma ela aparece em inglês (ou na tradução do jogador).
bool interface_em_portugues();
// Idiomas oficiais do jogo que vieram com o jogo (código e nome no próprio idioma).
struct idioma_oficial {
    std::string codigo;
    std::string nome;
};
std::vector<idioma_oficial> idiomas_oficiais();
// Traduções feitas por jogadores (traducoes/*.csv e data/traducoes/*.csv).
std::vector<std::string> traducoes_de_jogador();
// Nome da tradução do jogador em uso ("" = nenhuma).
std::string traducao_em_uso();
// Troca o idioma do jogo e desliga a tradução do jogador. Fica gravado para a próxima vez.
void escolher_idioma_do_jogo( const std::string &codigo );
// Liga uma tradução de jogador (o que faltar traduzir aparece em inglês).
void escolher_traducao_de_jogador( const std::string &nome );
} // namespace traducao_doug

#define _d( x ) traducao_doug::texto_doug( x )

#endif // CATA_SRC_TRADUCAO_DOUG_H
