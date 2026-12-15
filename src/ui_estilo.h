#pragma once
#ifndef CATA_SRC_UI_ESTILO_H
#define CATA_SRC_UI_ESTILO_H

#include <imgui/imgui.h>
#include <string>
#include <utility>
#include <vector>

#include "coords_fwd.h"

/**
 * Estilo visual compartilhado da "Nova interface do CDDA".
 *
 * Cantos arredondados, cartões com fundo próprio, etiquetas em forma de
 * pílula e barras finas, no mesmo visual do desenho das telas. Cada tela
 * tem uma cor de destaque: turquesa (inventário), laranja (fabricação),
 * verde (construção) e neutra (menu do mapa).
 */
namespace ui_estilo
{

struct tema {
    ImVec4 destaque;        // botões principais, seleção
    ImVec4 destaque_hover;
    ImVec4 destaque_claro;  // barras, bordas de destaque
    ImVec4 texto_claro;     // títulos e textos em destaque
    ImVec4 fundo_titulo;    // barra de título da janela
    ImVec4 fundo_suave;     // fundo de pílulas e avisos na cor do tema
};

extern const tema turquesa;
extern const tema laranja;
extern const tema neutro;
extern const tema verde;
extern const tema ambar;   // comer e beber
extern const tema violeta; // roupas
extern const tema azul;    // ler
extern const tema rosa;    // usar
extern const tema anil;    // feitiços
extern const tema areia;   // mapa-múndi
extern const tema coral;   // conversas
extern const tema esmeralda; // troca de itens
extern const tema oliva;   // missões
extern const tema aco;     // veículos

// Cores comuns a todas as telas.
extern const ImVec4 cor_fundo;
extern const ImVec4 cor_cartao;
extern const ImVec4 cor_cartao_claro;
extern const ImVec4 cor_borda;
extern const ImVec4 cor_texto;
extern const ImVec4 cor_suave;
extern const ImVec4 cor_apagado;
extern const ImVec4 cor_tem;           // azul-claro: você tem
extern const ImVec4 cor_tem_fundo;
extern const ImVec4 cor_falta;         // laranja-claro: falta / atenção
extern const ImVec4 cor_falta_fundo;

// Aplica o estilo enquanto existir (use dentro de draw(), em volta do draw() da janela base).
class escopo
{
    public:
        explicit escopo( const tema &t );
        ~escopo();
        escopo( const escopo & ) = delete;
        escopo &operator=( const escopo & ) = delete;
    private:
        int cores = 0;
        int variaveis = 0;
};

// Etiqueta arredondada na linha atual (ex.: "perecível").
void pilula( const char *texto, const ImVec4 &fundo, const ImVec4 &cor_texto );
// Barra fina e arredondada, centralizada na altura de uma linha de texto.
void barra( float fracao, float largura, const ImVec4 &cor );
// Texto em cor suave.
void suave( const char *texto );

// Cartão: bloco com fundo e borda próprios que cresce com o conteúdo.
// `destaque` desenha a borda na cor clara do tema (ex.: bolsa que aceita o item arrastado).
void comecar_cartao( const char *id, bool destaque, const tema &t );
void terminar_cartao();

// Desenha o sprite de um tipo de item do tileset do jogo (UltiCa etc.), centralizado
// em `centro`, mantendo a proporção. Devolve false se não houver tileset ou sprite.
bool sprite_do_tipo( const std::string &id, const std::string &variante, const ImVec2 &centro,
                     float lado, ImDrawList *dl = nullptr );
// Desenha o sprite de um monstro (id do tipo, ex.: "mon_zombie") do tileset.
bool sprite_do_monstro( const std::string &id, const ImVec2 &centro, float lado, ImDrawList *dl = nullptr );
// Desenha um personagem (corpo + camadas: cabelo, pele, roupas...) do tileset,
// numa caixa quadrada de lado `lado`. Devolve false se não houver tileset/desenho.
bool sprite_do_personagem( bool male, const std::vector<std::pair<std::string, std::string>> &camadas,
                           const ImVec2 &centro, float lado, ImDrawList *dl = nullptr );
// O mesmo, para um terreno (`movel` = false) ou móvel (`movel` = true) do mapa:
// ex.: "t_wall_wood" ou "f_bed".
bool sprite_do_mapa( const std::string &id, bool movel, const ImVec2 &centro, float lado,
                     ImDrawList *dl = nullptr );
// Desenha uma peça de veículo (id da peça, sem o "vp_"; variante da peça) do tileset.
bool sprite_de_peca( const std::string &id, const std::string &variante, const ImVec2 &centro, float lado,
                     ImDrawList *dl = nullptr );
// Desenha o pedaço `omp` do mapa-múndi com o desenho do tileset do mapa-múndi,
// ocupando o quadrado [a, b]. Devolve false se não houver desenho.
bool sprite_do_mapa_mundi( const tripoint_abs_omt &omp, const ImVec2 &a, const ImVec2 &b,
                           ImDrawList *dl );
// Um "?" num quadrado arredondado: desenho ainda desconhecido.
void interrogacao( const ImVec2 &centro, float lado );

// Botões de largura total: principal (cor do tema) e secundário (só contorno).
// `tamanho` padrão = largura toda da área.
bool botao_principal( const char *rotulo, const tema &t, const ImVec2 &tamanho = ImVec2( -FLT_MIN, 0.0f ) );
bool botao_secundario( const char *rotulo, const ImVec2 &tamanho = ImVec2( -FLT_MIN, 0.0f ) );

} // namespace ui_estilo

#endif // CATA_SRC_UI_ESTILO_H
