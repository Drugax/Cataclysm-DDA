#pragma once
#ifndef CATA_SRC_UI_ATALHOS_H
#define CATA_SRC_UI_ATALHOS_H

#include <string>

#include "point.h"

struct ImVec2;

class item_location;

/**
 * Nova interface: barra de atalhos 1 a 0, embaixo do mapa.
 *
 * Cada quadrado guarda um TIPO de item (ex.: barra de chocolate) e mostra o
 * desenho e quantos você carrega no total, somando todos os bolsos e bolsas.
 * A tecla do número (fileira de cima) ou um clique faz a ação principal:
 * comida e bebida → consumir; arma de fogo ou arma branca → empunhar (a arma
 * que estava na mão vai para o mesmo quadrado); itens com uso (lanterna,
 * celular, curativo…) → usar; livro → ler; o resto → menu do item.
 *
 * Os itens são colocados nos quadrados arrastando-os na tela do inventário.
 * Feitiços também cabem: arraste-os na tela de feitiços (ou aperte o número
 * com o feitiço marcado); o número então lança o feitiço.
 * Os atalhos ficam salvos em config/nova_atalhos.txt, por personagem.
 */
namespace atalhos_ui
{
// Desenha a barra por cima do mapa. Chamado em game::draw().
void desenhar();
// Clique (pixels da janela) na barra: usa o atalho. Devolve true se foi na barra.
bool clique( const point &p );
// Tecla de número da fileira de cima (1..9, 0) → usa o atalho. `slot` de 0 a 9.
void usar( int slot );
// Na tela do inventário: a fileira de quadrados que aceita itens arrastados.
// `arrastando` é o item sendo arrastado; `payload` o nome do arrasto do ImGui.
void desenhar_no_inventario( const item_location &arrastando, const char *payload );
// Na tela de feitiços: a mesma fileira, que aceita feitiços arrastados.
// O arrasto do ImGui leva o id do feitiço como texto, no `payload` dado.
void desenhar_para_feiticos( const char *payload );
// Põe um feitiço (pelo id) no quadrado `slot` (0 a 9).
void definir_feitico( int slot, const std::string &id );
// Onde fica o mapa na horizontal (pixels), sem a coluna lateral.
void faixa_do_mapa( float &x_ini, float &x_fim );
// Retângulo (pixels) ocupado pela barra embaixo do mapa.
void area_da_barra( ImVec2 &a, ImVec2 &b );
// Texto da tecla do quadrado: "1".."9", "0".
std::string tecla_do_slot( int slot );
// Começou um personagem novo: barra de atalhos vazia (não herda de outro jogo).
void novo_personagem();
// Deixa as mãos livres: guarda o que está na mão numa bolsa (ou o jogo pergunta onde).
void guardar_na_mao();
} // namespace atalhos_ui

#endif // CATA_SRC_UI_ATALHOS_H
