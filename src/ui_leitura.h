#pragma once
#ifndef CATA_SRC_UI_LEITURA_H
#define CATA_SRC_UI_LEITURA_H

#include "item_location.h"

/**
 * Nova interface: tela de leitura.
 *
 * Mostra os livros que você carrega e os do chão em volta, separados em
 * "Ensina algo para você", "Só diversão", "Você já sabe tudo" e "Não dá para
 * ler agora" (com o motivo: escuro, sem óculos…). Para cada livro: a
 * habilidade e o nível que ensina, receitas novas, alegria e tempo de um
 * capítulo. Livros que você nunca abriu aparecem com "?".
 * Teclado: setas ou 8/2 andam; Enter, Espaço ou 5 leem; Esc fecha.
 */
namespace leitura_ui
{
// Devolve o livro escolhido (vazio se cancelou).
item_location escolher();
} // namespace leitura_ui

#endif // CATA_SRC_UI_LEITURA_H
