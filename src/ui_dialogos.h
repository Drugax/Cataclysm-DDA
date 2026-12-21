#pragma once
#ifndef CATA_SRC_UI_DIALOGOS_H
#define CATA_SRC_UI_DIALOGOS_H

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ui_estilo.h"

namespace catacurses
{
class window;
} // namespace catacurses

/**
 * Janelinhas simples da nova interface que substituem as caixas ASCII antigas:
 * digitar um texto (nome, número...) e escolher um mundo.
 */
namespace ui_dialogos
{

// cataimgui::draw_colored_text quebra as linhas contando "espaços"; com a fonte
// proporcional (espaço estreito) as linhas passam da borda. Esta função converte a
// largura em pixels para o valor que faz a quebra cair dentro da área.
float largura_dobra( float pixels );

// true quando o visual novo deve ser usado (versão com gráficos, sem leitor de tela).
bool ativo();

// Reabre uma tela quando a ação que ela começou terminar (desmontar, guardar,
// fabricar…), para continuar sem abrir o menu de novo. Não reabre se houver
// inimigo por perto (aí o jogador precisa ver o mapa).
void reabrir_depois( const std::function<void()> &abrir );

// Doug Edition: anota em config/desenhos_ruins.txt que o desenho de `id` ficou estranho
// (tipo: "item" ou "monstro"), para ser refeito. Avisa com uma mensagem curta.
void anotar_desenho_estranho( const std::string &tipo, const std::string &id );

// Caixa para digitar um texto. Devolve std::nullopt se a pessoa cancelar.
// `max_largura` <= 0: sem limite. `so_digitos`: aceita só números (e '-').
// `proibidos`: caracteres que não podem ser digitados (ex.: '/' em nome de arquivo).
std::optional<std::string> digitar( const std::string &titulo, const std::string &descricao,
                                    const std::string &inicial, int max_largura, bool so_digitos,
                                    const std::string &proibidos = std::string() );

// Texto longo com rolagem (epílogos, histórias...). Fecha com Esc/Enter ou o botão.
void texto_longo( const std::string &titulo, const std::string &texto );

struct item_mundo {
    std::string nome;
    int personagens = 0;
    int mods = 0;
};
// Lista de mundos. Devolve o índice escolhido, ou -1 se cancelar.
int escolher_mundo( const std::vector<item_mundo> &mundos );

// Tecla do teclado numérico ('1'..'9') ou 0 se a tecla não veio do teclado numérico.
int tecla_numpad( int ch );
// true se o mouse se mexeu neste quadro.
bool mouse_mexeu();

/**
 * Janela grande centralizada, cujo conteúdo é desenhado por `corpo`.
 * Tem a caixa de busca do jogo (f ou /) e devolve as teclas apertadas.
 * Uso: while(...) { int ch = j.proxima_tecla(); std::string a = j.pegar_acao(); ... }
 */
class janela_livre
{
    public:
        // largura em pixels; altura em pixels (> 1) ou fração da tela (<= 1).
        janela_livre( const char *id, const ui_estilo::tema &tema, float largura, float altura );
        ~janela_livre();
        std::function<void()> corpo;
        std::string acao;          // a janela põe aqui o que um botão pediu
        bool filtrando() const;
        void filtrar( bool sim );
        std::string get_filter() const;
        void desenhar_filtro();
        void esconder( bool sim );
        int proxima_tecla();       // 0 = nada (ou só a busca mexeu)
        std::string pegar_acao();
    private:
        struct impl;
        std::unique_ptr<impl> p;
};
// Bloco com fundo de cartão (arredondado; contorno quando marcado). Devolve true com o mouse em cima.
bool cartao( const char *id, bool marcado, const ui_estilo::tema &tema, const std::function<void()> &conteudo );
// Pílula clicável (ligada = cor do tema).
bool pilula( const char *texto, bool ligada, const ui_estilo::tema &tema );

// Tabela de exemplos em duas colunas (exemplo em destaque | explicação).
void tabela_exemplos( const std::vector<std::pair<std::string, std::string>> &linhas, const ImVec4 &cor_exemplo );

// Mostra as linhas [0, linhas) de uma janela de texto do jogo antigo (com as cores),
// como texto da nova interface. Usado para aproveitar descrições já prontas.
void texto_de_janela( const catacurses::window &w, int linhas );

// Esconde a janela enquanto uma pergunta do jogo estiver aberta.
struct oculta_livre {
    janela_livre &j;
    explicit oculta_livre( janela_livre &jj );
    ~oculta_livre();
};

} // namespace ui_dialogos

#endif // CATA_SRC_UI_DIALOGOS_H
