#pragma once
#ifndef CATA_SRC_UI_SALVAMENTOS_H
#define CATA_SRC_UI_SALVAMENTOS_H

#include <string>

/**
 * Doug Edition: jogos salvos em espaços, como em outros jogos.
 *
 * Cada espaço é uma cópia completa do mundo (mapa e personagens) num momento,
 * com um arquivo de informações: personagem, mundo, data no jogo, data real e
 * uma "fotinho" das 4 casas em volta do personagem.
 *
 * - 1 espaço automático (o salvamento automático do jogo e o "salvar e sair");
 * - 4 espaços rápidos (tecla de salvamento rápido; o mais antigo é trocado);
 * - quantos espaços você quiser, com nome ("Salvar num espaço novo").
 *
 * Os espaços ficam na pasta "salvamentos", ao lado da pasta "save".
 * Carregar um espaço troca o mundo inteiro pelo daquele momento; o estado de
 * antes fica guardado em "salvamentos/_antes_de_carregar" (o último só).
 */
namespace salvamentos_ui
{
enum class tipo { automatico, rapido, manual };

// Copia o mundo (já salvo em disco por game::save) para um espaço.
// `nome` só vale para os espaços manuais.
bool salvar_espaco( tipo t, const std::string &nome = std::string() );

// Tela de jogos salvos durante o jogo (salvar num espaço novo, salvar e sair,
// carregar, apagar). Carregar sai do jogo atual e entra no espaço escolhido.
void abrir_no_jogo();

// Tela de jogos salvos no menu principal. Se a pessoa escolher um espaço, o
// mundo é restaurado e `mundo`/`save_id` dizem quem carregar (devolve true).
bool escolher_no_menu( std::string &mundo, std::string &save_id );

// Quantos espaços existem (para o botão do menu principal).
int quantos();

// Chamado pelo menu principal antes de carregar o jogo da fila: se um espaço foi
// escolhido no meio do jogo, restaura o mundo agora. Devolve false se falhou.
bool aplicar_pendente();
} // namespace salvamentos_ui

#endif // CATA_SRC_UI_SALVAMENTOS_H
