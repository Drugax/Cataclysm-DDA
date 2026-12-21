#pragma once
#ifndef CATA_SRC_UI_MENU_MAPA_H
#define CATA_SRC_UI_MENU_MAPA_H

#include <string>
#include <utility>
#include <vector>

#include "coords_fwd.h"

/**
 * Menu do botão direito no mapa (fork "Nova interface do CDDA").
 *
 * Mostra, perto do mouse, só as ações possíveis no quadrado clicado: andar até
 * lá, abrir ou fechar uma porta, examinar, pegar itens, atacar ou atirar numa
 * criatura, interagir com uma pessoa, cavar ou construir na casa ao lado,
 * olhar com detalhes. Este módulo só
 * pergunta; quem executa a ação é game::handle_action, com as rotinas do jogo.
 */
namespace menu_mapa_ui
{

enum class escolha {
    nada,
    andar,
    atacar,
    atirar,
    arremessar,  // escolher um item e jogar direto na criatura clicada
    examinar,
    abrir_porta,
    fechar_porta,
    pegar,
    interagir,
    olhar,
    inventario,
    fabricar,    // fabricar na bancada ou local de artesanato ao lado
    esmagar,     // esmagar a cabeça de um zumbi caído (para ele não levantar)
    descer,      // descer a escada onde o personagem está
    subir,       // subir a escada onde o personagem está
    cavar,       // cavar um buraco na casa ao lado (se der)
    construir,   // abrir a tela de construção mirando a casa ao lado
    beber_ate,   // beber da fonte (tanque, poça…) até matar a sede ou acabar
    continuar_fabricacao,  // voltar a trabalhar num item em progresso que está no chão
    desenho_estranho       // anotar que o desenho do monstro ficou estranho
};

// Bebe um gole da fonte em `fonte` e, quando terminar, bebe de novo, até matar a
// sede ou a água acabar (para também se ficar cheio ou aparecer inimigo).
void beber_ate_matar_sede( const tripoint_bub_ms &fonte );

// Volta a trabalhar no primeiro item em progresso (fabricação pela metade) em `onde`.
void continuar_fabricacao( const tripoint_bub_ms &onde );

// Abre o menu para o quadrado `alvo` e devolve a escolha (nada = cancelou).
escolha escolher( const tripoint_bub_ms &alvo, bool pelo_teclado = false );

// O mesmo quadro, com opções escolhidas por quem chama (ex.: "Esmagar" ou "Passar
// por cima"). Devolve a escolha, ou escolha::nada se cancelou (Esc).
escolha perguntar( const std::string &titulo,
                   const std::vector<std::pair<escolha, std::string>> &escolhas );

// Uma opção que o quadro ofereceria (usado pelos "avisos +").
struct acao_disponivel {
    escolha qual;
    std::string rotulo;   // ex.: "Abrir"
    std::string titulo;   // título do quadro, ex.: "porta"
};
// As opções que o quadro mostraria para a casa `alvo`. `atualizar_inventario` = false
// evita recalcular o inventário de fabricação a cada casa (quem chama recalcula antes).
std::vector<acao_disponivel> acoes_em( const tripoint_bub_ms &alvo, bool atualizar_inventario );

} // namespace menu_mapa_ui

#endif // CATA_SRC_UI_MENU_MAPA_H
