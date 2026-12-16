#pragma once
#ifndef CATA_SRC_UI_TECLAS_H
#define CATA_SRC_UI_TECLAS_H

#include <string>

#include "point.h"

struct ImDrawList;

/**
 * Nova interface: "cola" de teclas no canto esquerdo do mapa (abaixo do zoom e
 * do olho, acima do quadro "Ao redor"). Cinza e transparente; acende com o mouse.
 *
 * - Clique numa linha: faz a ação (como apertar a tecla).
 * - Botão direito numa linha: tira do quadro.
 * - "editar": janela para escolher quais ações aparecem.
 * - "−": recolhe numa pílula "Teclas".
 * A lista fica salva em config/nova_teclas.txt.
 */
namespace teclas_ui
{
// Desenha entre as alturas y_topo e y_base, a partir de x0 (em pixels da janela).
void desenhar( ImDrawList *dl, float x0, float y_topo, float y_base );

enum class clique_teclas { nada, consumido, executar, editar };
// `acao` recebe o id da ação a executar (quando devolve executar).
clique_teclas clique( const point &p, bool direito, std::string &acao );
bool mouse_sobre();
// Janela de escolher as ações do quadro.
void editar();
} // namespace teclas_ui

#endif // CATA_SRC_UI_TECLAS_H
