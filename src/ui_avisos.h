#pragma once
#ifndef CATA_SRC_UI_AVISOS_H
#define CATA_SRC_UI_AVISOS_H

#include <optional>
#include <string>

#include "coords_fwd.h"

#include "point.h"

/**
 * Nova interface: coisas desenhadas por cima do mapa, sem janela própria.
 *
 * - "Avisos +": ao chegar numa casa, mostra o que dá para fazer nela e em volta
 *   ("+ Abrir · porta (norte)"), duas ações por vez, com "1 de 3" quando há mais.
 *   Saiu da casa, os avisos dela somem.
 * - Painel "Dirigindo" (só ao dirigir): velocímetro, alvo, rumo, motor,
 *   combustível, bateria e o botão "Controles".
 * - Botões de zoom (+ e −) no canto do mapa.
 * - Quadro "Ao redor", no canto de baixo à esquerda do mapa (acima da barra de
 *   atalhos se encostar nela): o que está no chão embaixo e em volta do
 *   personagem. Úteis primeiro; lixo apagado. Clique pega; botão direito marca
 *   ou desmarca como lixo (fica salvo em config/nova_lixo.txt). Embaixo, "Para
 *   colher": plantas em volta com colheita agora; clique colhe.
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

// O que um clique no quadro "Ao redor" pede: pegar o que está numa casa (a linha
// clicada; a casa sai em casa_clicada()), colher a planta de uma casa, pegar de todas as casas (título ou "+N"),
// ou só redesenhar (recolher/expandir, ou botão direito = marcar como lixo).
enum class clique_quadro { nada, pegar_na_casa, colher_na_casa, pegar_tudo, recolher };
clique_quadro clique_ao_redor( const point &clique, bool direito = false );
// A casa (em relação ao personagem) da última linha clicada.
point casa_clicada();
// O mouse está em cima do quadro? (Para ele acender e ficar menos transparente.)
bool mouse_sobre_quadro();
// Cartão "o que tem nesta casa" perto do mouse (no lugar da caixa ASCII "Visão com
// mouse"). `p` = casa sob o mouse; vazio = esconder.
void definir_casa_mouse( const std::optional<tripoint_bub_ms> &p );
bool visao_mouse_ligada();
// Clique no botão do olho (abaixo do zoom): liga/desliga o cartão. true se foi nele.
bool clique_olho( const point &clique );
// Clique no painel "Dirigindo": 0 = fora; 1 = no painel; 2 = no botão "Controles".
int clique_dirigindo( const point &clique );
// Aviso de perigo, em vermelho, no alto do mapa, por alguns segundos
// (substitui a trava do modo seguro e a pergunta "parar de fabricar?").
void alerta_inimigo( const std::string &texto );
} // namespace avisos_ui

#endif // CATA_SRC_UI_AVISOS_H
