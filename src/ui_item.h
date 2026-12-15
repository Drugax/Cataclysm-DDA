#pragma once
#ifndef CATA_SRC_UI_ITEM_H
#define CATA_SRC_UI_ITEM_H

#include <string>
#include <vector>

#include "output.h"

/**
 * Nova interface: a ficha de um item (descrição + ações), no lugar da tela
 * antiga do inventário (texto à esquerda e a lista de ações à direita).
 */
namespace ui_item
{

struct opcao {
    int tecla;            // devolvida quando escolhida (mesma tecla da tela antiga)
    std::string texto;
    int dica;             // 0 = não dá agora, 1 = arriscado, 2 = boa
};

// Devolve a tecla da ação escolhida, ou -1 se a pessoa fechar.
int ficha( const std::string &nome, const std::string &tipo_nome, const std::string &tipo_id,
           const std::string &variante, const std::vector<iteminfo> &info,
           const std::vector<opcao> &opcoes );

} // namespace ui_item

#endif // CATA_SRC_UI_ITEM_H
