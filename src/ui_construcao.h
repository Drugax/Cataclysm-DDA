#pragma once
#ifndef CATA_SRC_UI_CONSTRUCAO_H
#define CATA_SRC_UI_CONSTRUCAO_H

/**
 * Nova tela de construção (fork "Nova interface do CDDA").
 *
 * Lista as construções separadas em "Posso construir aqui", "Falta pouco" e
 * "Todas", com filtro por categoria. Cada construção mostra o resultado (com o
 * desenho do tileset), onde pode ser feita, habilidades, ferramentas e
 * materiais, marcando o que você tem e o que falta. Ao escolher "Construir",
 * o jogo pergunta em qual casa ao seu lado, como no menu original.
 */
#include <optional>
#include <string>

#include "coords_fwd.h"

namespace construcao_ui
{
// Abre a tela. Volta quando o jogador fecha a tela ou começa a construir.
void abrir();
// Abre a tela já mirando a casa `alvo` (ao lado do personagem): só conta o que
// dá para construir ali, e "Construir" começa ali mesmo, sem perguntar onde.
void abrir_em( const tripoint_bub_ms &alvo );
// Se dá para cavar um buraco em `alvo` agora, o texto da opção ("Cavar buraco raso"…).
std::optional<std::string> cavar_possivel( const tripoint_bub_ms &alvo,
        bool atualizar_inventario = true );
// Começa a cavar em `alvo` (use depois de cavar_possivel).
void cavar( const tripoint_bub_ms &alvo );
} // namespace construcao_ui

#endif // CATA_SRC_UI_CONSTRUCAO_H
