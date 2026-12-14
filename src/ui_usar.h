#pragma once
#ifndef CATA_SRC_UI_USAR_H
#define CATA_SRC_UI_USAR_H

/**
 * Nova interface: tela de usar e ativar itens (tecla de usar).
 *
 * Lista os itens que têm algum uso (lanterna, celular, curativo, isqueiro,
 * ferramentas…), os ligados agora primeiro, com desenho, carga/bateria e os
 * usos possíveis como botões ("Ligar", "Fazer fogo"…).
 * Teclado: setas ou 8/2 andam; 4/6 escolhem o uso; Enter, Espaço ou 5 usam;
 * Esc fecha. Depois de usar, a tela volta.
 */
namespace usar_ui
{
void abrir( bool reaberta = false );
} // namespace usar_ui

#endif // CATA_SRC_UI_USAR_H
