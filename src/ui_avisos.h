#pragma once
#ifndef CATA_SRC_UI_AVISOS_H
#define CATA_SRC_UI_AVISOS_H

#include <string>

#include "point.h"

/**
 * Nova interface: coisas desenhadas por cima do mapa, sem janela própria.
 *
 * - "Avisos +": ao chegar numa casa, mostra o que dá para fazer nela e em volta
 *   ("+ Abrir · porta (norte)"), duas ações por vez, com "1 de 3" quando há mais.
 *   Saiu da casa, os avisos dela somem.
 * - Botões de zoom (+ e −) no canto do mapa.
 * - Quadro "Ao redor", fixo no canto de baixo: o que está no chão embaixo e em
 *   volta do personagem, sem abrir o inventário.
 */
namespace avisos_ui
{
// Desenha os avisos e os botões. Chamado no fim de game::draw().
void desenhar();
// Se o clique (em pixels da janela) caiu num botão de zoom: +1 (aproximar),
// -1 (afastar); 0 se não caiu.
int botao_zoom_em( const point &clique );
// Há aviso na tela ou na fila? (Enquanto houver, o mapa precisa ser redesenhado
// de tempos em tempos para o aviso aparecer, sumir e dar a vez ao próximo.)
bool precisa_redesenhar();

// O que um clique no quadro "Ao redor" pede.
enum class clique_quadro { nada, abrir_inventario, recolher };
clique_quadro clique_ao_redor( const point &clique );
// Aviso de perigo, em vermelho, no alto do mapa, por alguns segundos
// (substitui a trava do modo seguro e a pergunta "parar de fabricar?").
void alerta_inimigo( const std::string &texto );
} // namespace avisos_ui

#endif // CATA_SRC_UI_AVISOS_H
