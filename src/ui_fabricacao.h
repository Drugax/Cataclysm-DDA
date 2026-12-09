#pragma once
#ifndef CATA_SRC_UI_FABRICACAO_H
#define CATA_SRC_UI_FABRICACAO_H

/**
 * Nova tela de fabricação (fork "Nova interface do CDDA").
 *
 * Receitas separadas em três abas: "Posso fazer agora", "Falta pouco" (até
 * dois requisitos faltando) e "Todas". Cada receita mostra habilidade,
 * ferramentas, qualidades e materiais, marcando o que você tem e o que falta.
 * Usa as mesmas regras e a mesma rotina de fabricação do menu original.
 */
#include "type_id.h"

namespace fabricacao_ui
{
// Abre a tela. Volta quando o jogador fecha a tela ou começa a fabricar.
void abrir();
// Abre a tela mostrando só as receitas que usam `componente` como material ou ferramenta.
void abrir_usando( const itype_id &componente );
} // namespace fabricacao_ui

#endif // CATA_SRC_UI_FABRICACAO_H
