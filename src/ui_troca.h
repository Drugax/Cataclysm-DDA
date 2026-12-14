#pragma once
#ifndef CATA_SRC_UI_TROCA_H
#define CATA_SRC_UI_TROCA_H

#include <string>

#include "trade_ui.h"

class avatar;
class npc;

/**
 * Nova interface: troca de itens com um NPC.
 *
 * Duas colunas (o que o NPC oferece / o que você oferece), cada item com
 * desenho, quantidade (-/+) e preço; no alto, o saldo da troca (crédito ou
 * dívida) e se o NPC aceita. Devolve o mesmo resultado da tela antiga, para
 * o jogo fazer a troca do mesmo jeito.
 */
namespace troca_ui
{
trade_ui::trade_result_t negociar( avatar &voce, npc &np, int custo, const std::string &titulo );
} // namespace troca_ui

#endif // CATA_SRC_UI_TROCA_H
