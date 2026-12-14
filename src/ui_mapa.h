#pragma once
#ifndef CATA_SRC_UI_MAPA_H
#define CATA_SRC_UI_MAPA_H

#include <memory>
#include <string>

namespace overmap_ui
{
struct overmap_draw_data_t;
} // namespace overmap_ui

/**
 * Nova interface: painel do mapa-múndi.
 *
 * Substitui a legenda de texto da direita do mapa-múndi por um painel com
 * cartões: o que há no lugar marcado (com o desenho do tileset), distância e
 * direção, notas, missão, rota, botões para as ações (traçar rota, viajar,
 * notas, buscar, subir/descer, zoom) e interruptores para as camadas.
 * Com o botão direito no mapa abre um menu de ações naquele lugar.
 *
 * O desenho do mapa continua sendo o do jogo (tileset do mapa-múndi).
 */
namespace mapa_ui
{

class janela_mapa;

// Enquanto este objeto existir, o painel novo aparece no lugar da legenda.
class sessao
{
    public:
        explicit sessao( overmap_ui::overmap_draw_data_t &dados );
        ~sessao();
        sessao( const sessao & ) = delete;
        sessao &operator=( const sessao & ) = delete;

        // Ação escolhida no painel (nome da ação do mapa, ex.: "CHOOSE_DESTINATION"),
        // ou vazio. Ao ler, a ação é consumida.
        std::string pegar_acao();
        // Abre o menu de ações no ponto do mouse (botão direito no mapa).
        void abrir_menu_no_mouse();
        // O menu do botão direito abriu, fechou ou mudou de lugar desde a última
        // pergunta? (Aí o mapa embaixo precisa ser redesenhado.)
        bool mapa_precisa_redesenhar();
    private:
        std::unique_ptr<janela_mapa> janela;
};

// O painel novo está aberto? (Se sim, a legenda antiga não é desenhada.)
bool ativo();

} // namespace mapa_ui

#endif // CATA_SRC_UI_MAPA_H
