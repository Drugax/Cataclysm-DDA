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
} // namespace traducao_doug

#endif // CATA_SRC_TRADUCAO_DOUG_H
