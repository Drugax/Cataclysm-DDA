#pragma once
#ifndef CATA_SRC_UI_COLUNA_H
#define CATA_SRC_UI_COLUNA_H

#include "point.h"

/**
 * Nova interface: a coluna lateral (barra da direita) redesenhada em cartões.
 *
 * Cartões: alertas, corpo (silhueta com lesões), movimento (postura e modo de
 * andar, clicável), arma, ambiente, atributos, inimigos à vista, minimapa e
 * mensagens. Cada cartão pode aparecer "sempre", "só quando importa" ou
 * "nunca" (botão "Personalizar" no alto da coluna). A escolha fica salva em
 * config/nova_coluna.txt e vale para todos os saves.
 */
namespace coluna_ui
{
// A coluna nova está ligada? (Se não, o jogo desenha a barra antiga.)
bool ativa();
// Desenha a coluna por cima da área da barra lateral. Chamado em game::draw().
void desenhar();
// Trata um clique (em pixels da janela). Devolve true se o clique foi na coluna.
bool clique( const point &p );
// O mouse está sobre a coluna? (Para redesenhar e mostrar as dicas.)
bool mouse_sobre();
} // namespace coluna_ui

#endif // CATA_SRC_UI_COLUNA_H
