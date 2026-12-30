#pragma once
#ifndef CATA_SRC_UI_INVENTARIO_H
#define CATA_SRC_UI_INVENTARIO_H

/**
 * Nova tela de inventário (fork "Nova interface do CDDA").
 *
 * Duas colunas: à esquerda o que você veste e carrega, como pastas que abrem
 * e fecham; à direita o que está ao seu alcance (chão e móveis ao redor).
 * Itens podem ser arrastados para dentro de bolsas; o botão direito abre um
 * menu com as ações possíveis; clique duplo pega ou abre as ações do item.
 */
namespace inventario_ui
{
// Abre a tela. Volta quando o jogador fecha a tela ou escolhe uma ação que
// leva tempo no jogo (essa ação vira uma atividade do personagem).
void abrir();
} // namespace inventario_ui

#include <vector>
class item_location;
namespace inventario_ui
{
void lembrar_pego( const item_location &loc );
// Anota itens que acabaram de ser colocados no chão (largados ou fabricados no chão).
void lembrar_no_chao( const std::vector<item_location> &locs );
// Anota um item que você fabricou e que ficou fora do inventário (bancada, chão…):
// ele aparece em "Feitos por você", no topo de "Ao redor".
void lembrar_feito( const item_location &loc );
} // namespace inventario_ui

#endif // CATA_SRC_UI_INVENTARIO_H
