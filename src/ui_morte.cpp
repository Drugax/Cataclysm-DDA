#include "ui_morte.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "achievement.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_imgui.h"
#include "event_statistics.h"
#include "game.h"
#include "input.h"
#include "kill_tracker.h"
#include "messages.h"
#include "mtype.h"
#include "profession.h"
#include "scores_ui.h"
#include "stats_tracker.h"
#include "string_formatter.h"
#include "ui_dialogos.h"
#include "ui_estilo.h"

namespace ui_morte
{

void resumo( avatar &u )
{
    const ui_estilo::tema &tema = ui_estilo::coral;
    ui_dialogos::janela_livre j( "##morte", tema, 1180.0f, 0.92f );

    // ---- Dados da jornada ----
    const time_duration vivido = calendar::turn - calendar::start_of_game;
    const int dias = to_days<int>( vivido );
    const int horas = to_hours<int>( vivido ) % 24;
    const kill_tracker &kt = g->get_kill_tracker();
    std::vector<std::pair<int, mtype_id>> abates;
    for( const auto &k : kt.kills ) {
        abates.emplace_back( k.second, k.first );
    }
    std::sort( abates.begin(), abates.end(), []( const auto & a, const auto & b ) {
        return a.first > b.first;
    } );
    const achievements_tracker &conq = g->achievements();
    std::vector<std::string> conquistas;
    std::vector<std::string> condutas;
    if( conq.is_enabled() ) {
        for( const achievement *a : conq.valid_achievements() ) {
            if( conq.is_hidden( a ) ) {
                continue;
            }
            if( a->is_conduct() ) {
                condutas.push_back( conq.ui_text_for( a ) );
            } else if( conq.is_completed( a->id ) == achievement_completion::completed ) {
                conquistas.push_back( a->name().translated() );
            }
        }
    }
    std::vector<std::string> pontos;
    stats_tracker &stats = g->stats();
    for( const score *scr : stats.valid_scores() ) {
        // Só o que aconteceu de verdade (sem a lista de zeros).
        const std::string v = scr->value( stats ).get_string();
        if( v.empty() || v == "0" || v == "0.0" || v == "0.00" || v == "false" ) {
            continue;
        }
        pontos.push_back( scr->description( stats ) );
    }
    const std::vector<std::pair<std::string, std::string>> ultimas = Messages::recent_messages( 8 );
    const std::vector<std::pair<std::string, std::string>> camadas = u.get_overlay_ids();

    bool fechar = false;
    j.corpo = [&]() {
        const float rodape = ImGui::GetFrameHeightWithSpacing() + 10.0f;
        // ---- Cabeçalho ----
        {
            const float lado = 110.0f;
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled( p, ImVec2( p.x + lado, p.y + lado ), ImGui::GetColorU32( ui_estilo::cor_cartao ), 12.0f );
            // O personagem, apagado (em tons de cinza escuro).
            dl->ChannelsSplit( 2 );
            dl->ChannelsSetCurrent( 0 );
            ui_estilo::sprite_do_personagem( u.male, camadas, ImVec2( p.x + lado * 0.5f, p.y + lado * 0.5f ), lado - 20.0f, dl );
            dl->ChannelsSetCurrent( 1 );
            dl->AddRectFilled( p, ImVec2( p.x + lado, p.y + lado ), IM_COL32( 20, 10, 10, 120 ), 12.0f );
            dl->ChannelsMerge();
            ImGui::Dummy( ImVec2( lado, lado ) );
            ImGui::SameLine( 0.0f, 18.0f );
            ImGui::BeginGroup();
            ImGui::Dummy( ImVec2( 1.0f, 6.0f ) );
            ImGui::SetWindowFontScale( 1.7f );
            ImGui::PushStyleColor( ImGuiCol_Text, tema.texto_claro );
            ImGui::TextUnformatted( string_format( _d( "%s morreu" ), u.get_name() ).c_str() );
            ImGui::PopStyleColor();
            ImGui::SetWindowFontScale( 1.0f );
            ui_estilo::suave( string_format( "%s  ·  %s", u.prof->gender_appropriate_name( u.male ),
                                             to_string( calendar::turn ) ).c_str() );
            ImGui::Spacing();
            // Números grandes
            const auto numero = [&]( const std::string & n, const char *rotulo ) {
                ImGui::BeginGroup();
                ImGui::SetWindowFontScale( 1.5f );
                ImGui::TextUnformatted( n.c_str() );
                ImGui::SetWindowFontScale( 1.0f );
                ui_estilo::suave( rotulo );
                ImGui::EndGroup();
                ImGui::SameLine( 0.0f, 36.0f );
            };
            const int minutos = to_minutes<int>( vivido ) % 60;
            numero( dias > 0 ? string_format( "%d d %d h", dias, horas ) : horas > 0 ?
                    string_format( _d( "%d h %d min" ), horas, minutos ) : string_format( _d( "%d min" ), minutos ),
                    _d( "sobrevivendo" ) );
            numero( std::to_string( kt.monster_kill_count() ), _d( "monstros abatidos" ) );
            numero( std::to_string( kt.npc_kill_count() ), _d( "pessoas abatidas" ) );
            numero( std::to_string( conquistas.size() ), _d( "conquistas" ) );
            ImGui::NewLine();
            ImGui::EndGroup();
        }
        ImGui::Spacing();
        const float alt = ImGui::GetContentRegionAvail().y - rodape;
        const float col = ( ImGui::GetContentRegionAvail().x - 12.0f ) * 0.5f;
        ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
        ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 16.0f, 12.0f ) );
        const auto titulo = [&]( const char *t ) {
            ImGui::Spacing();
            ImGui::PushStyleColor( ImGuiCol_Text, tema.destaque_claro );
            ImGui::TextUnformatted( t );
            ImGui::PopStyleColor();
        };
        // ---- Esquerda: últimos momentos + abates ----
        if( ImGui::BeginChild( "esq", ImVec2( col, alt ), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
            const float lw = ui_dialogos::largura_dobra( ImGui::GetContentRegionAvail().x );
            titulo( _d( "Últimos momentos" ) );
            for( const auto &m : ultimas ) {
                cataimgui::draw_colored_text( m.second, c_light_gray, lw );
            }
            titulo( _d( "Abates" ) );
            if( abates.empty() && kt.npc_kills.empty() ) {
                ui_estilo::suave( _d( "Nenhum." ) );
            }
            const float lado = 34.0f;
            for( size_t i = 0; i < abates.size() && i < 40; ++i ) {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                ImDrawList *dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled( p, ImVec2( p.x + lado, p.y + lado ), ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 6.0f );
                ui_estilo::sprite_do_monstro( abates[i].second.str(), ImVec2( p.x + lado * 0.5f, p.y + lado * 0.5f ), lado - 4.0f, dl );
                ImGui::Dummy( ImVec2( lado, lado ) );
                ImGui::SameLine( 0.0f, 10.0f );
                ImGui::SetCursorPosY( ImGui::GetCursorPosY() + ( lado - ImGui::GetTextLineHeight() ) * 0.5f );
                ImGui::TextUnformatted( string_format( "%d × %s", abates[i].first, abates[i].second->nname( abates[i].first ) ).c_str() );
            }
            if( abates.size() > 40 ) {
                ui_estilo::suave( string_format( _d( "… e mais %d tipos" ), static_cast<int>( abates.size() - 40 ) ).c_str() );
            }
            for( const std::string &n : kt.npc_kills ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.9f, 0.6f, 0.9f, 1.0f ) );
                ImGui::TextUnformatted( string_format( "1 × %s", n ).c_str() );
                ImGui::PopStyleColor();
            }
        }
        ImGui::EndChild();
        ImGui::SameLine( 0.0f, 12.0f );
        // ---- Direita: conquistas, condutas, pontuação ----
        if( ImGui::BeginChild( "dir", ImVec2( 0.0f, alt ), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
            const float lw = ui_dialogos::largura_dobra( ImGui::GetContentRegionAvail().x );
            titulo( _d( "Conquistas desta jornada" ) );
            if( !conq.is_enabled() ) {
                ui_estilo::suave( _d( "Desligadas (personagem de depuração)." ) );
            } else if( conquistas.empty() ) {
                ui_estilo::suave( _d( "Nenhuma desta vez." ) );
            }
            for( const std::string &c : conquistas ) {
                ui_estilo::pilula( c.c_str(), tema.fundo_suave, tema.texto_claro );
            }
            if( !condutas.empty() ) {
                titulo( _d( "Condutas" ) );
                for( const std::string &c : condutas ) {
                    cataimgui::draw_colored_text( c, c_light_gray, lw );
                    ImGui::Spacing();
                }
            }
            if( !pontos.empty() ) {
                titulo( _d( "Pontuação" ) );
                for( const std::string &pt : pontos ) {
                    cataimgui::draw_colored_text( pt, c_light_gray, lw );
                }
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        ImGui::Spacing();
        if( ui_estilo::botao_secundario( _d( "Todas as mensagens" ), ImVec2( 0.0f, 0.0f ) ) ) {
            j.acao = "MENSAGENS";
        }
        ImGui::SameLine( 0.0f, 6.0f );
        if( ui_estilo::botao_secundario( _d( "Conquistas e pontuação completas" ), ImVec2( 0.0f, 0.0f ) ) ) {
            j.acao = "PONTOS";
        }
        ImGui::SameLine( ImGui::GetWindowContentRegionMax().x - 160.0f );
        if( ui_estilo::botao_principal( _d( "Continuar" ), tema, ImVec2( 160.0f, 0.0f ) ) ) {
            fechar = true;
        }
    };

    while( !fechar ) {
        const int ch = j.proxima_tecla();
        const std::string acao = j.pegar_acao();
        if( ch == KEY_ESCAPE || ch == '\n' || ch == '\r' || ch == KEY_ENTER || ui_dialogos::tecla_numpad( ch ) == '5' ) {
            fechar = true;
        }
        if( acao == "MENSAGENS" ) {
            const ui_dialogos::oculta_livre o( j );
            Messages::display_messages();
        } else if( acao == "PONTOS" ) {
            const ui_dialogos::oculta_livre o( j );
            show_scores_ui();
        }
    }
}

} // namespace ui_morte
