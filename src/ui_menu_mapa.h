#pragma once
#ifndef CATA_SRC_UI_MENU_MAPA_H
#define CATA_SRC_UI_MENU_MAPA_H

#include "coords_fwd.h"

/**
 * Menu do botão direito no mapa (fork "Nova interface do CDDA").
 *
 * Mostra, perto do mouse, só as ações possíveis no quadrado clicado: andar até
 * lá, abrir ou fechar uma porta, examinar, pegar itens, atacar ou atirar numa
 * criatura, interagir com uma pessoa, cavar ou construir na casa ao lado,
 * olhar com detalhes. Este módulo só
 * pergunta; quem executa a ação é game::handle_action, com as rotinas do jogo.
 */
namespace menu_mapa_ui
{

enum class escolha {
    nada,
    andar,
    atacar,
    atirar,
    examinar,
    abrir_porta,
    fechar_porta,
    pegar,
    interagir,
    olhar,
    inventario,
    fabricar,    // fabricar na bancada ou local de artesanato ao lado
    cavar,       // cavar um buraco na casa ao lado (se der)
    construir    // abrir a tela de construção mirando a casa ao lado
};

// Abre o menu para o quadrado `alvo` e devolve a escolha (nada = cancelou).
escolha escolher( const tripoint_bub_ms &alvo );

} // namespace menu_mapa_ui

#endif // CATA_SRC_UI_MENU_MAPA_H
