#pragma once
#ifndef CATA_SRC_UI_PODERES_H
#define CATA_SRC_UI_PODERES_H

/**
 * Nova interface: telas de mutações e de biônicos.
 * Cada um com nome, descrição e, se dá para ativar, um interruptor
 * ligado/desligado e o custo. Um botão abre a tela clássica.
 * Teclado: setas ou 8/2 escolhem; Enter, Espaço ou 5 ligam/desligam; Esc fecha.
 */
namespace poderes_ui
{
void mutacoes();
void bionicos();
} // namespace poderes_ui

#endif // CATA_SRC_UI_PODERES_H
