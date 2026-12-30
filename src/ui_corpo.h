#pragma once
#ifndef CATA_SRC_UI_CORPO_H
#define CATA_SRC_UI_CORPO_H

#include "type_id.h"

class Character;

/**
 * Nova interface: "Status do corpo" (tecla de saúde). À esquerda as partes do corpo,
 * no meio o desenho do corpo pintado pela saúde de cada parte, à direita os detalhes
 * (saúde, umidade, temperatura, efeitos, roupas, cobertura, sobrecarga e proteção).
 * Partes com seta abrem um desenho mais detalhado (mão, pé, cabeça…).
 * Teclado: 8/2 escolhem a parte; 6 ou Enter abrem o detalhe; 4 volta; 9/3 rolam os
 * detalhes; Esc fecha. O mouse também escolhe, pela lista ou pelo desenho.
 */
namespace corpo_ui
{
void abrir( const Character &u, const bodygraph_id &id );
} // namespace corpo_ui

#endif // CATA_SRC_UI_CORPO_H
