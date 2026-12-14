#pragma once
#ifndef CATA_SRC_UI_COMER_H
#define CATA_SRC_UI_COMER_H

#include "item_location.h"

/**
 * Nova interface: tela de comer e beber (e tomar remédios).
 *
 * Lista o que você carrega e o que está no chão em volta, com desenho,
 * quanto mata a fome (calorias) e a sede, alegria, quando estraga e por que
 * algo não dá para consumir agora (congelado, cheio demais…). O que dá para
 * consumir vem primeiro, e entre isso o que estraga antes.
 * Teclado: setas ou 8/2 do teclado numérico andam; Enter, Espaço ou 5
 * consomem; Tab troca a categoria; Esc fecha.
 */
namespace comer_ui
{
// Devolve o item escolhido (vazio se cancelou).
// `reaberta` = a tela voltou sozinha depois de comer: se não houver mais nada,
// fecha sem avisar.
item_location escolher( bool reaberta = false );
// Escolhe, consome e volta para a tela depois (até você fechar com Esc).
void abrir( bool reaberta = false );
} // namespace comer_ui

#endif // CATA_SRC_UI_COMER_H
