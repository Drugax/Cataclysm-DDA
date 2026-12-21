#pragma once
#ifndef CATA_SRC_TRADUCAO_DOUG_H
#define CATA_SRC_TRADUCAO_DOUG_H

#include <cstddef>
#include <string>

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

// Todos os textos marcados com _d() no código (lista gerada em traducao_doug_textos.cpp).
const char *const *textos_da_interface( std::size_t &quantos );
} // namespace traducao_doug

#define _d( x ) traducao_doug::texto_doug( x )

#endif // CATA_SRC_TRADUCAO_DOUG_H
