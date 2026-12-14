#pragma once
#ifndef CATA_SRC_UI_COLETA_H
#define CATA_SRC_UI_COLETA_H

#include <optional>

#include "coords_fwd.h"
#include "item_location.h"

/**
 * Nova interface: tela de coleta (pegar itens do chão, de móveis e de veículos).
 *
 * Mostra os itens agrupados por lugar, com desenho, quantidade ajustável e
 * marcação; no alto, como ficam o peso e o volume se você pegar o que marcou.
 * Teclado: setas ou 8/2 do teclado numérico andam; Espaço ou 5 marcam;
 * 4/6 (ou ←/→) mudam a quantidade; Enter pega; T marca tudo; Esc cancela.
 */
namespace coleta_ui
{
// `onde` = uma casa; vazio = a sua casa e as 8 em volta. Devolve o que pegar
// (vazio se cancelou ou não há nada), no formato que Character::pick_up usa.
drop_locations escolher( const std::optional<tripoint_bub_ms> &onde );
} // namespace coleta_ui

#endif // CATA_SRC_UI_COLETA_H
