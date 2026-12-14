#pragma once
#ifndef CATA_SRC_UI_ROUPAS_H
#define CATA_SRC_UI_ROUPAS_H

/**
 * Nova interface: tela de roupas (vestir e tirar), aberta pelas teclas de
 * vestir e de tirar.
 *
 * Três colunas: o seu corpo (quanto cada parte está "estorvada" pelas roupas),
 * o que você está vestindo e o que dá para vestir (do inventário e do chão em
 * volta). O painel de baixo mostra o item escolhido: o que cobre, cobertura,
 * estorvo, calor e proteção contra pancada, corte e tiro.
 * Teclado: setas ou 8/2 andam; 4/6 trocam de coluna; Enter, Espaço ou 5
 * vestem/tiram; Esc fecha.
 */
namespace roupas_ui
{
// `reaberta` = voltou sozinha depois de vestir/tirar.
void abrir( bool reaberta = false );
} // namespace roupas_ui

#endif // CATA_SRC_UI_ROUPAS_H
