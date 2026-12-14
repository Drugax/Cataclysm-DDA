#pragma once
#ifndef CATA_SRC_UI_FEITICOS_H
#define CATA_SRC_UI_FEITICOS_H

#include "type_id.h"

/**
 * Nova interface: tela de feitiços (com mods de magia, como o Magiclysm).
 *
 * No alto, a mana (ou outra energia) disponível. Cada feitiço é um cartão com
 * nível e progresso, custo, tempo para lançar, alcance, chance de falhar, dano e
 * duração; os que não dá para lançar agora aparecem apagados com o motivo.
 * Teclado: setas ou 8/2 andam; Enter, Espaço ou 5 lançam; Esc fecha.
 */
namespace feiticos_ui
{
// Devolve o feitiço escolhido (spell_id nulo se cancelou).
spell_id escolher();
} // namespace feiticos_ui

#endif // CATA_SRC_UI_FEITICOS_H
