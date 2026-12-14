#pragma once
#ifndef CATA_SRC_UI_FICHA_H
#define CATA_SRC_UI_FICHA_H

/**
 * Nova interface: ficha do personagem (tecla de informações do personagem).
 * Abas: Resumo, Habilidades, Características e Efeitos. Um botão abre a ficha
 * clássica, que continua tendo todos os detalhes.
 * Teclado: 4/6 (ou ←/→, Tab) trocam de aba; setas ou 8/2 rolam; Esc fecha.
 */
namespace ficha_ui
{
void abrir();
} // namespace ficha_ui

#endif // CATA_SRC_UI_FICHA_H
