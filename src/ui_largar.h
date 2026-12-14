#pragma once
#ifndef CATA_SRC_UI_LARGAR_H
#define CATA_SRC_UI_LARGAR_H

#include "coords_fwd.h"
#include "item_location.h"

/**
 * Nova interface: tela de largar itens (o contrário da coleta).
 *
 * Mostra tudo o que você carrega, agrupado por onde está (na mão, vestindo,
 * dentro de cada bolsa), com marcação, quantidade ajustável e, no alto, com
 * quanto peso e volume você fica depois de largar.
 * Teclado: setas ou 8/2 andam; Espaço ou 5 marcam; 4/6 (ou -/+) mudam a
 * quantidade; Enter larga; T marca tudo; Esc cancela.
 */
namespace largar_ui
{
// `onde` = a casa onde os itens vão parar. Devolve o que largar (vazio se cancelou).
drop_locations escolher( const tripoint_bub_ms &onde );
} // namespace largar_ui

#endif // CATA_SRC_UI_LARGAR_H
