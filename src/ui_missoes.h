#pragma once
#ifndef CATA_SRC_UI_MISSOES_H
#define CATA_SRC_UI_MISSOES_H

/**
 * Nova interface: tela de missões.
 *
 * Abas em pílulas (Ativas / Concluídas / Falhas, com a contagem), lista de
 * cartões (quem deu, distância, prazo, objetivo atual) e, ao lado, a missão
 * marcada: descrição, prazo e tempo restante, distância e direção do alvo,
 * e os botões "Definir como objetivo atual" e "Ver no mapa".
 */
namespace missoes_ui
{
void abrir();
} // namespace missoes_ui

#endif // CATA_SRC_UI_MISSOES_H
