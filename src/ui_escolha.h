#pragma once
#ifndef CATA_SRC_UI_ESCOLHA_H
#define CATA_SRC_UI_ESCOLHA_H

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coords_fwd.h"
#include "item_location.h"
#include "ui_estilo.h"

/**
 * Nova interface: tela genérica de "escolha um item" (empunhar, arremessar,
 * guardar dentro de uma bolsa…), no lugar das listas ASCII do inventário.
 *
 * Lista o que você carrega (na mão, vestindo, dentro de cada bolsa) e, se
 * pedido, o que está no chão e nos veículos em volta, com desenho, um resumo
 * por item (dano, alcance, espaço livre…) e, à direita, os detalhes do item
 * marcado. Itens que não servem aparecem apagados, com o motivo.
 * Teclado: setas ou 8/2 andam; Enter ou 5 escolhem (no modo de vários itens,
 * Espaço ou 5 marcam, 4/6 mudam a quantidade e Enter confirma); f ou / buscam;
 * Esc cancela.
 */
namespace escolha_ui
{
struct config {
    std::string titulo;
    std::string dica;                    // linha suave embaixo do título
    const ui_estilo::tema *tema = &ui_estilo::turquesa;
    std::string verbo = "Escolher";      // texto do botão principal
    // Quais itens entram na lista (vazio = todos).
    std::function<bool( const item_location & )> mostrar;
    // Por que um item não pode ser escolhido (vazio = pode).
    std::function<std::string( const item_location & )> negar;
    // Resumo curto à direita da linha (ex.: "dano 12 · 95 mov").
    std::function<std::string( const item_location & )> resumo;
    // Linhas "rótulo: valor" extras nos detalhes do item marcado.
    std::function<std::vector<std::pair<std::string, std::string>>( const item_location & )> detalhes;
    // Grupos em destaque no topo da lista: devolve 0 (normal) ou 1, 2… = índice+1 em
    // `destaque_nomes`. Nesses grupos, itens do mesmo tipo viram uma linha só, mesmo
    // vindo de bolsos diferentes ou com pequenas diferenças (peso, dano).
    std::function<int( const item_location & )> destaque;
    std::vector<std::string> destaque_nomes;
    bool perto = false;                  // também o chão e veículos em volta
    bool so_perto = false;               // só o chão e veículos em volta (sem o que você carrega)
    std::string vazio = "Nada para escolher.";
    // Se não estiver vazio, a lista mostra só estes itens (no grupo `so_estes_lugar`).
    std::vector<item_location> so_estes;
    std::string so_estes_lugar;
    // No modo de vários: itens que já vêm marcados quando a tela abre.
    std::function<bool( const item_location & )> marcado_no_inicio;
};

// Prontos para cada tela do jogo:
// Empunhar (tecla w): o que você carrega e o que está em volta.
item_location para_empunhar();
// Arremessar (tecla t). Com `alvo`, mostra só o que alcança aquela casa.
item_location para_arremessar( const std::optional<tripoint_bub_ms> &alvo );
// Guardar (tecla v), 1º passo: em qual bolsa/recipiente.
item_location recipiente_para_guardar();
// Guardar, 2º passo: o que pôr dentro de `recipiente` (vários, com quantidade).
drop_locations o_que_guardar( const item_location &recipiente );

// Encher (água do tanque, do rio…): em qual recipiente pôr `liquido`.
// Dá para marcar vários (Espaço/5, ou "a" para todos): o jogo devolve o primeiro e
// guarda os outros numa fila, que vai sendo usada conforme cada um enche.
item_location recipiente_para_liquido( const item &liquido, const item *evitar );
// Encher vários: `cheio` acabou de encher; devolve o próximo recipiente marcado em
// que ainda cabe `liquido` (ou nada, e a fila acaba).
// Ainda há recipientes marcados no "Encher" para este líquido? Devolve o próximo em que
// cabe (e tira da fila), ou nada. Usado para não perguntar "O que fazer com…" a cada um.
item_location proximo_da_fila( const item &liquido, const item *evitar );
item_location proximo_para_encher( const item *cheio, const item &liquido );

// Desmontar (tecla "("): o que dá para desmontar, com o que rende e o tempo.
item_location para_desmontar();

// Arremesso: "família" do item (pedras de vários tipos são uma família só) e se ele
// é feito para ser jogado (pedra, faca de arremesso, dardo…).
std::string familia_arremesso( const item &it );
bool feito_para_arremessar( const item &it );
// Guarda a família do último item arremessado (fica salvo em config/nova_arremesso.txt).
void lembrar_arremesso( const item &it );
std::string ultimo_arremesso();

// Um item (ou nada, se cancelou).
item_location escolher( const config &c );
// Vários itens, com quantidade (ou vazio, se cancelou).
drop_locations escolher_varios( const config &c );
} // namespace escolha_ui

#endif // CATA_SRC_UI_ESCOLHA_H
