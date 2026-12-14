#pragma once
#ifndef CATA_SRC_UI_MUNICAO_H
#define CATA_SRC_UI_MUNICAO_H

#include <optional>

#include "item_location.h"

/**
 * Nova interface: tela de recarregar e descarregar (armas, carregadores,
 * lanternas, ferramentas com bateria…), aberta pelas teclas de recarregar item
 * e de descarregar.
 *
 * Cada item mostra a carga atual ("6/15 9mm") e os botões possíveis:
 * Recarregar e/ou Descarregar.
 * Teclado: setas ou 8/2 andam; 4/6 escolhem a ação; Enter, Espaço ou 5 fazem;
 * Esc fecha.
 */
namespace municao_ui
{
struct pedido {
    item_location loc;
    bool recarregar = true;     // false = descarregar
};
// `descarregar_primeiro`: abre com "Descarregar" já escolhido (tecla de descarregar).
std::optional<pedido> escolher( bool descarregar_primeiro );
} // namespace municao_ui

#endif // CATA_SRC_UI_MUNICAO_H
