#pragma once
#ifndef CATA_SRC_UI_CONVERSA_H
#define CATA_SRC_UI_CONVERSA_H

#include <string>
#include <vector>

#include "color.h"

class dialogue_window;
struct talk_data;

/**
 * Nova interface: conversa com NPCs (e computadores que "falam").
 *
 * A conversa aparece em balões (o outro à esquerda, você à direita, ações no
 * meio) e as respostas viram cartões clicáveis e numerados, com etiquetas
 * para testes ("mentir 40%"), ações e riscos ("pode haver briga").
 * Teclado: 8/2 ou setas escolhem, 5/Espaço/Enter confirmam, 1 a 9 (fileira
 * de cima) e as letras de sempre escolhem direto, Esc sai da conversa.
 */
namespace conversa_ui
{

struct resultado {
    int indice = -1;          // resposta escolhida
    bool sair = false;        // Esc / botão "Encerrar"
    std::string especial;     // "LOOK_AT", "SIZE_UP_STATS"…: ações rápidas sobre o NPC
};

// `bloqueada[i]` = a resposta i aparece mas não pode ser escolhida agora.
// `especiais` = mostrar os botões Olhar / Avaliar / Personalidade / Opinião / Gritar.
resultado escolher( const dialogue_window &janela, const std::string &nome, nc_color cor_nome,
                    const std::vector<talk_data> &respostas, const std::vector<bool> &bloqueada,
                    bool especiais );

} // namespace conversa_ui

#endif // CATA_SRC_UI_CONVERSA_H
