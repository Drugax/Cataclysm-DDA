#include "ui_roupas.h"
#include "traducao_doug.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <string>
#include <vector>

#include "avatar.h"
#include "bodypart.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "character_attire.h"
#include "damage.h"
#include "flag.h"
#include <map>
#include "input.h"
#include "input_context.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "map.h"
#include "map_selector.h"
#include "messages.h"
#include "output.h"
#include "ret_val.h"
#include "string_formatter.h"
#include "ui_estilo.h"
#include "ui_manager.h"
#include "uistate.h"

#if defined(TILES)
extern int nova_interface_ultima_tecla;   // sdltiles.cpp
#endif

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_cut( "cut" );

namespace
{

const ui_estilo::tema &tema_roupa = ui_estilo::violeta;
constexpr float lado_icone = 24.0f;

struct peca {
    item_location loc;
    std::string nome;
    std::string onde;
    std::string tipo;
    std::string variante;
    bool vestindo = false;
    bool pode = true;
    std::string motivo;
};

std::string direcao( const point_rel_ms &d )
{
    if( d.y() < 0 ) {
        return d.x() < 0 ? _d( "noroeste" ) : d.x() > 0 ? _d( "nordeste" ) : _d( "norte" );
    }
    if( d.y() > 0 ) {
        return d.x() < 0 ? _d( "sudoeste" ) : d.x() > 0 ? _d( "sudeste" ) : _d( "sul" );
    }
    return d.x() < 0 ? _d( "oeste" ) : d.x() > 0 ? _d( "leste" ) : _d( "aqui" );
}

peca montar( avatar &u, const item_location &loc, bool vestindo, const std::string &onde )
{
    peca p;
    p.loc = loc;
    p.nome = remove_color_tags( loc->tname( 1, false ) );
    p.onde = onde;
    p.tipo = loc->typeId().str();
    p.variante = loc->has_itype_variant() ? loc->itype_variant().id : std::string();
    p.vestindo = vestindo;
    const ret_val<void> r = vestindo ? u.can_takeoff( *loc ) : u.can_wear( *loc );
    p.pode = r.success();
    p.motivo = remove_color_tags( r.str() );
    return p;
}

enum class tipo_pedido { vestir, tirar, subir, descer, lado, esconder, ordenar };

struct pedido_roupa {
    item_location loc;
    tipo_pedido tipo = tipo_pedido::vestir;
};

// Peça vestida que estava escolhida antes de a tela reabrir (depois de subir/descer…).
const item *lembrar_peca = nullptr;
const flag_id flag_escondido( "HIDDEN" );

class roupas_janela : public cataimgui::window
{
    public:
        explicit roupas_janela( avatar &personagem ) :
            cataimgui::window( _d( "Roupas" ), ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNavInputs |
                               ImGuiWindowFlags_NoNavFocus ), u( personagem ) {
            ctxt = input_context( "default", keyboard_mode::keychar );
            ctxt.register_action( "SELECT" );
            ctxt.register_action( "COORDINATE" );
            ctxt.register_action( "MOUSE_MOVE" );
            ctxt.register_action( "ANY_INPUT" );
            ctxt.set_timeout( 50 );
            juntar();
        }

        input_context ctxt;
        bool cancelado = false;
        std::optional<pedido_roupa> pedido;

        void draw() override {
            const ui_estilo::escopo estilo( tema_roupa );
            cataimgui::window::draw();
        }

        void tecla( int ch ) {
            int numpad = 0;
#if defined(TILES)
            if( ch >= '1' && ch <= '9' && nova_interface_ultima_tecla == keycode::kp_1 + ( ch - '1' ) ) {
                numpad = ch;
            }
#endif
            std::vector<peca> &lista = coluna == 0 ? vestindo : para_vestir;
            const int total = static_cast<int>( lista.size() );
            if( ch == KEY_ESCAPE ) {
                cancelado = true;
            } else if( ch == KEY_UP || numpad == '8' ) {
                marcada[coluna] = total == 0 ? 0 : ( marcada[coluna] + total - 1 ) % total;
            } else if( ch == KEY_DOWN || numpad == '2' ) {
                marcada[coluna] = total == 0 ? 0 : ( marcada[coluna] + 1 ) % total;
            } else if( ch == KEY_LEFT || numpad == '4' || ch == KEY_RIGHT || numpad == '6' || ch == '\t' ) {
                coluna = 1 - coluna;
            } else if( ch == ' ' || ch == '\n' || ch == '\r' || ch == KEY_ENTER || numpad == '5' ) {
                if( marcada[coluna] < total ) {
                    agir( lista[marcada[coluna]] );
                }
            } else if( coluna == 0 && marcada[0] < total ) {
                // Só para o que está vestindo: ordem das camadas, lado e esconder.
                const peca &p = lista[marcada[0]];
                if( ch == KEY_PPAGE || numpad == '9' ) {
                    pedir( p, tipo_pedido::subir );
                } else if( ch == KEY_NPAGE || numpad == '3' ) {
                    pedir( p, tipo_pedido::descer );
                } else if( ch == 'c' && p.loc->is_sided() ) {
                    pedir( p, tipo_pedido::lado );
                } else if( ch == 'h' ) {
                    pedir( p, tipo_pedido::esconder );
                } else if( ch == 's' ) {
                    pedir( p, tipo_pedido::ordenar );
                }
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            return { -1.0f, -1.0f, 0.9f, 0.88f };
        }

        void draw_controls() override {
            ImGui::PushStyleColor( ImGuiCol_Text, tema_roupa.texto_claro );
            ImGui::TextUnformatted( _d( "O que você quer vestir ou tirar?" ) );
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ui_estilo::suave( _d( "estorvo alto deixa você mais lento e desajeitado naquela parte do corpo" ) );
            ImGui::Spacing();
            const float alt_total = ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 1.8f;
            const float alt_listas = alt_total * 0.62f;
            ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, ImVec2( 10.0f, 0.0f ) );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ui_estilo::cor_cartao );
            if( ImGui::BeginTable( "colunas", 3, ImGuiTableFlags_Resizable ) ) {
                ImGui::TableSetupColumn( _d( "Corpo" ), ImGuiTableColumnFlags_WidthStretch, 0.22f );
                ImGui::TableSetupColumn( _d( "Vestindo" ), ImGuiTableColumnFlags_WidthStretch, 0.39f );
                ImGui::TableSetupColumn( _d( "Para vestir" ), ImGuiTableColumnFlags_WidthStretch, 0.39f );
                ImGui::TableNextRow();
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 12.0f, 10.0f ) );
                ImGui::TableSetColumnIndex( 0 );
                if( ImGui::BeginChild( "corpo", ImVec2( 0, alt_listas ), ImGuiChildFlags_Borders |
                                       ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
                    desenhar_corpo();
                }
                ImGui::EndChild();
                ImGui::TableSetColumnIndex( 1 );
                titulo( _d( "Vestindo" ), 0 );
                ImGui::SameLine();
                ui_estilo::suave( _d( "(de dentro para fora)" ) );
                if( !vestindo.empty() ) {
                    const char *rot = _d( "Arrumar por camada" );
                    ImGui::SameLine( ImGui::GetContentRegionMax().x - ImGui::CalcTextSize( rot ).x -
                                     ImGui::GetStyle().FramePadding.x * 2.0f );
                    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 6.0f, 0.0f ) );
                    if( ImGui::SmallButton( rot ) ) {
                        pedir( vestindo.front(), tipo_pedido::ordenar );
                    }
                    if( ImGui::IsItemHovered() ) {
                        ImGui::SetTooltip( "%s", _d( "Põe cada peça na sua camada (roupa de baixo, normal, por cima…).\n"
                                           "Peças fora de ordem aumentam o estorvo." ) );
                    }
                    ImGui::PopStyleVar();
                }
                if( ImGui::BeginChild( "vestindo", ImVec2( 0, alt_listas - ImGui::GetTextLineHeightWithSpacing() ),
                                       ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                    desenhar_lista( vestindo, 0 );
                }
                ImGui::EndChild();
                alvo_coluna( 0 );
                ImGui::TableSetColumnIndex( 2 );
                titulo( _d( "Para vestir" ), 1 );
                if( ImGui::BeginChild( "para_vestir", ImVec2( 0, alt_listas - ImGui::GetTextLineHeightWithSpacing() ),
                                       ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoNavInputs ) ) {
                    desenhar_lista( para_vestir, 1 );
                }
                ImGui::EndChild();
                alvo_coluna( 1 );
                ImGui::PopStyleVar();
                ImGui::EndTable();
            }
            ImGui::Spacing();
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 18.0f, 14.0f ) );
            if( ImGui::BeginChild( "detalhes", ImVec2( 0, ImGui::GetContentRegionAvail().y -
                                   ImGui::GetTextLineHeightWithSpacing() * 1.6f ), ImGuiChildFlags_Borders |
                                   ImGuiChildFlags_AlwaysUseWindowPadding ) ) {
                desenhar_detalhes();
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_suave );
            ImGui::TextWrapped( "%s", _d( "8/2: escolher  ·  4/6 ou Tab: coluna  ·  Enter, Espaço ou 5: vestir/tirar  ·  "
                                "9/3 ou PgUp/PgDn: subir/descer a camada  ·  c: trocar de lado  ·  h: esconder no boneco  ·  "
                                "s: arrumar tudo por camada  ·  Esc: fechar" ) );
            ImGui::PopStyleColor();
        }

    private:
        avatar &u;
        std::vector<peca> vestindo;
        std::vector<peca> para_vestir;
        int coluna = 0;
        // Arrastando: de qual coluna (0 vestindo, 1 para vestir) e qual peça.
        int arr_coluna = -1;
        size_t arr_indice = 0;

        // Soltar na coluna `destino` uma peça vinda da outra coluna: veste ou tira.
        void alvo_coluna( int destino ) {
            if( ImGui::BeginDragDropTarget() ) {
                if( arr_coluna == 1 - destino && ImGui::AcceptDragDropPayload( "roupa" ) ) {
                    const std::vector<peca> &origem = arr_coluna == 0 ? vestindo : para_vestir;
                    if( arr_indice < origem.size() ) {
                        agir( origem[arr_indice] );
                    }
                }
                ImGui::EndDragDropTarget();
            }
        }
        int marcada[2] = { 0, 0 };

        void juntar() {
            for( item_location &loc : u.worn.top_items_loc( u ) ) {
                if( loc && loc->is_armor() ) {
                    vestindo.push_back( montar( u, loc, true, _d( "vestindo" ) ) );
                }
            }
            for( item_location &loc : u.all_items_loc() ) {
                if( loc && !loc->is_null() && loc->is_armor() && !u.is_worn( *loc ) &&
                    loc.get_item() != u.get_wielded_item().get_item() ) {
                    const std::string onde = loc.has_parent() ? remove_color_tags( loc.parent_item()->tname( 1,
                                             false ) ) : std::string( _d( "com você" ) );
                    para_vestir.push_back( montar( u, loc, false, onde ) );
                }
            }
            map &here = get_map();
            const tripoint_bub_ms eu = u.pos_bub();
            for( const tripoint_bub_ms &p : here.points_in_radius( eu, 1 ) ) {
                if( !here.inbounds( p ) || !u.sees( here, p ) ) {
                    continue;
                }
                // Cofre trancado e outros móveis lacrados: não dá para mexer no que está dentro.
                if( here.accessible_items( p ) ) {
                    for( item &it : here.i_at( p ) ) {
                        if( it.is_armor() ) {
                            para_vestir.push_back( montar( u, item_location( map_cursor( p ), &it ), false,
                                                           _d( "chão · " ) + direcao( ( p - eu ).xy() ) ) );
                        }
                    }
                }
            }
            std::stable_sort( para_vestir.begin(), para_vestir.end(), []( const peca & a, const peca & b ) {
                return a.pode && !b.pode;
            } );
            if( vestindo.empty() ) {
                coluna = 1;
            }
            if( lembrar_peca != nullptr ) {
                for( size_t k = 0; k < vestindo.size(); ++k ) {
                    if( vestindo[k].loc.get_item() == lembrar_peca ) {
                        coluna = 0;
                        marcada[0] = static_cast<int>( k );
                    }
                }
                lembrar_peca = nullptr;
            }
            std::map<bodypart_id, encumbrance_data> vals;
            static const item nada;
            u.worn.item_encumb( vals, nada, u );
            for( const auto &v : vals ) {
                penalidade[v.first] = v.second.layer_penalty;
            }
        }
        std::map<bodypart_id, int> penalidade;   // estorvo extra por camadas fora de ordem

        void pedir( const peca &p, tipo_pedido t ) {
            pedido = pedido_roupa{ p.loc, t };
        }

        void titulo( const char *t, int qual ) {
            ImGui::PushStyleColor( ImGuiCol_Text, coluna == qual ? tema_roupa.texto_claro : ui_estilo::cor_suave );
            ImGui::TextUnformatted( t );
            ImGui::PopStyleColor();
        }

        void agir( const peca &p ) {
            if( p.pode ) {
                pedido = pedido_roupa{ p.loc, p.vestindo ? tipo_pedido::tirar : tipo_pedido::vestir };
            }
        }

        // Estorvo de cada parte do corpo, em barras (0–10 bom, 11–20 atenção, >20 ruim).
        void desenhar_corpo() {
            ui_estilo::suave( _d( "Estorvo por parte do corpo" ) );
            ImGui::Spacing();
            ImDrawList *dl = ImGui::GetWindowDrawList();
            // Peça escolhida: mostra quais partes ela cobre.
            const peca *sel = selecionada();
            for( const bodypart_id &bp : u.get_all_body_parts( get_body_part_flags::only_main ) ) {
                const int e = u.encumb( bp );
                const std::string nome = body_part_name_as_heading( bp, 1 );
                const bool cobre = sel != nullptr && sel->loc->covers( bp );
                ImGui::PushStyleColor( ImGuiCol_Text, cobre ? tema_roupa.texto_claro : ui_estilo::cor_texto );
                ImGui::TextUnformatted( nome.c_str() );
                ImGui::PopStyleColor();
                const auto pen = penalidade.find( bp );
                const int extra = pen == penalidade.end() ? 0 : pen->second;
                const std::string v = extra > 0 ? string_format( _d( "%d  (+%d camadas)" ), e, extra ) : std::to_string( e );
                ImGui::SameLine( ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x -
                                 ImGui::CalcTextSize( v.c_str() ).x );
                const ImVec4 cor = e <= 10 ? ui_estilo::cor_tem : e <= 20 ? ImVec4( 0.94f, 0.62f, 0.15f,
                                   1.0f ) : ui_estilo::cor_falta;
                ImGui::PushStyleColor( ImGuiCol_Text, cor );
                ImGui::TextUnformatted( v.c_str() );
                ImGui::PopStyleColor();
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float w = ImGui::GetContentRegionAvail().x;
                dl->AddRectFilled( a, ImVec2( a.x + w, a.y + 5.0f ), ImGui::GetColorU32( ui_estilo::cor_cartao_claro ), 2.5f );
                dl->AddRectFilled( a, ImVec2( a.x + w * std::min( 1.0f, e / 40.0f ), a.y + 5.0f ), ImGui::GetColorU32( cor ),
                                   2.5f );
                if( cobre ) {
                    dl->AddRect( ImVec2( a.x - 2.0f, a.y - ImGui::GetTextLineHeight() - 4.0f ), ImVec2( a.x + w + 2.0f, a.y + 7.0f ),
                                 ImGui::GetColorU32( tema_roupa.destaque_claro ), 4.0f );
                }
                ImGui::Dummy( ImVec2( w, 10.0f ) );
            }
        }

        const peca *selecionada() const {
            const std::vector<peca> &l = coluna == 0 ? vestindo : para_vestir;
            if( l.empty() ) {
                return nullptr;
            }
            return &l[std::clamp( marcada[coluna], 0, static_cast<int>( l.size() ) - 1 )];
        }

        void desenhar_lista( std::vector<peca> &lista, int qual ) {
            if( lista.empty() ) {
                ui_estilo::suave( qual == 0 ? _d( "Você não está vestindo nada." ) :
                                  _d( "Nada para vestir com você ou no chão em volta." ) );
                return;
            }
            marcada[qual] = std::clamp( marcada[qual], 0, static_cast<int>( lista.size() ) - 1 );
            const float alt_linha = std::max( ImGui::GetTextLineHeight() + 12.0f, lado_icone + 8.0f );
            ImDrawList *dl = ImGui::GetWindowDrawList();
            for( size_t k = 0; k < lista.size(); ++k ) {
                const peca &p = lista[k];
                ImGui::PushID( static_cast<int>( k ) );
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float largura = ImGui::GetContentRegionAvail().x;
                const ImVec2 b( a.x + largura, a.y + alt_linha - 3.0f );
                ImGui::InvisibleButton( "linha", ImVec2( largura, alt_linha ) );
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                if( ImGui::IsItemHovered() && ( delta.x != 0.0f || delta.y != 0.0f ) ) {
                    coluna = qual;
                    marcada[qual] = static_cast<int>( k );
                }
                if( ImGui::IsItemClicked( ImGuiMouseButton_Left ) ) {
                    coluna = qual;
                    marcada[qual] = static_cast<int>( k );
                    if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) ) {
                        agir( p );
                    }
                }
                // Arrastar para a outra coluna: veste (para "Vestindo") ou tira (para "Para vestir").
                if( p.pode && ImGui::BeginDragDropSource() ) {
                    arr_coluna = qual;
                    arr_indice = k;
                    const int nada = 0;
                    ImGui::SetDragDropPayload( "roupa", &nada, sizeof( nada ) );
                    ImGui::TextUnformatted( p.nome.c_str() );
                    ui_estilo::suave( qual == 0 ? _d( "solte em \"Para vestir\" para tirar" ) :
                                      _d( "solte em \"Vestindo\" para vestir" ) );
                    ImGui::EndDragDropSource();
                }
                const bool eh = coluna == qual && static_cast<int>( k ) == marcada[qual];
                dl->AddRectFilled( a, b, ImGui::GetColorU32( eh ? tema_roupa.fundo_suave : ImVec4( 1, 1, 1, 0.025f ) ), 6.0f );
                dl->AddRect( a, b, ImGui::GetColorU32( eh ? tema_roupa.destaque_claro : ui_estilo::cor_borda ), 6.0f );
                const ImVec2 centro( a.x + 8.0f + lado_icone * 0.5f, ( a.y + b.y ) * 0.5f );
                if( !ui_estilo::sprite_do_tipo( p.tipo, p.variante, centro, lado_icone, dl ) ) {
                    dl->AddRectFilled( ImVec2( centro.x - 7.0f, centro.y - 7.0f ), ImVec2( centro.x + 7.0f, centro.y + 7.0f ),
                                       ImGui::GetColorU32( tema_roupa.destaque_claro ), 3.0f );
                }
                const float x = centro.x + lado_icone * 0.5f + 8.0f;
                const float y = a.y + ( b.y - a.y - ImGui::GetTextLineHeight() ) * 0.5f;
                // À direita: o estorvo desta peça e onde ela está.
                const std::string dir = string_format( _d( "estorvo %d%s" ), p.loc->get_avg_encumber( u ),
                                                       qual == 1 ? "  ·  " + p.onde : std::string() );
                const float x_dir = b.x - 8.0f - ImGui::CalcTextSize( dir.c_str() ).x;
                dl->AddText( ImVec2( x_dir, y ), ImGui::GetColorU32( ui_estilo::cor_suave ), dir.c_str() );
                std::string nome = p.nome;
                if( p.vestindo && p.loc->has_flag( flag_escondido ) ) {
                    nome += _d( "  (escondido)" );
                }
                if( !p.pode ) {
                    nome += "  —  " + ( p.motivo.empty() ? std::string( _d( "não dá" ) ) : p.motivo );
                }
                ImGui::PushStyleColor( ImGuiCol_Text, p.pode ? ui_estilo::cor_texto : ui_estilo::cor_falta );
                const float lim = std::max( x + 20.0f, x_dir - 10.0f );
                ImGui::RenderTextEllipsis( dl, ImVec2( x, y ), ImVec2( lim, y + ImGui::GetTextLineHeight() ), lim, lim,
                                           nome.c_str(), nullptr, nullptr );
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
        }

        void desenhar_detalhes() {
            const peca *p = selecionada();
            if( p == nullptr ) {
                ui_estilo::suave( _d( "Escolha uma peça para ver os detalhes." ) );
                return;
            }
            const item &it = *p->loc;
            const ImVec2 c = ImGui::GetCursorScreenPos();
            ui_estilo::sprite_do_tipo( p->tipo, p->variante, ImVec2( c.x + 20.0f, c.y + 20.0f ), 40.0f );
            ImGui::Indent( 52.0f );
            ImGui::PushStyleColor( ImGuiCol_Text, tema_roupa.texto_claro );
            ImGui::SetWindowFontScale( 1.25f );
            ImGui::TextWrapped( "%s", p->nome.c_str() );
            ImGui::SetWindowFontScale( 1.0f );
            ImGui::PopStyleColor();
            ui_estilo::suave( p->vestindo ? _d( "vestindo" ) : p->onde.c_str() );
            ImGui::Unindent( 52.0f );
            ImGui::Spacing();
            // O que cobre.
            std::string cobre;
            for( const bodypart_id &bp : u.get_all_body_parts( get_body_part_flags::only_main ) ) {
                if( it.covers( bp ) ) {
                    cobre += ( cobre.empty() ? "" : ", " ) + body_part_name_as_heading( bp, 1 );
                }
            }
            const auto linha = []( const char *r, const std::string & v ) {
                ui_estilo::suave( r );
                ImGui::SameLine( 140.0f );
                ImGui::TextUnformatted( v.c_str() );
            };
            if( ImGui::BeginTable( "numeros", 2, ImGuiTableFlags_SizingStretchSame ) ) {
                ImGui::TableNextColumn();
                linha( _d( "Cobre" ), cobre.empty() ? std::string( "—" ) : cobre );
                linha( _d( "Cobertura" ), string_format( "%d%%", it.get_avg_coverage() ) );
                linha( _d( "Estorvo" ), std::to_string( it.get_avg_encumber( u ) ) );
                linha( _d( "Calor" ), std::to_string( it.get_warmth() ) );
                ImGui::TableNextColumn();
                linha( _d( "Pancada" ), string_format( "%.1f", it.resist( damage_bash ) ) );
                linha( _d( "Corte" ), string_format( "%.1f", it.resist( damage_cut ) ) );
                linha( _d( "Tiro" ), string_format( "%.1f", it.resist( damage_bullet ) ) );
                ImGui::EndTable();
            }
            if( !p->pode ) {
                ImGui::PushStyleColor( ImGuiCol_Text, ui_estilo::cor_falta );
                ImGui::TextWrapped( "%s", p->motivo.c_str() );
                ImGui::PopStyleColor();
            }
            ImGui::Spacing();
            ImGui::BeginDisabled( !p->pode );
            if( ui_estilo::botao_principal( p->vestindo ? _d( "Tirar" ) : _d( "Vestir" ), tema_roupa, ImVec2( 220.0f, 0.0f ) ) ) {
                agir( *p );
            }
            ImGui::EndDisabled();
            if( p->vestindo ) {
                const ImVec2 tam( 150.0f, 0.0f );
                ImGui::SameLine();
                if( ui_estilo::botao_secundario( _d( "Subir camada  9" ), tam ) ) {
                    pedir( *p, tipo_pedido::subir );
                }
                ImGui::SameLine();
                if( ui_estilo::botao_secundario( _d( "Descer camada  3" ), tam ) ) {
                    pedir( *p, tipo_pedido::descer );
                }
                if( it.is_sided() ) {
                    ImGui::SameLine();
                    if( ui_estilo::botao_secundario( _d( "Trocar de lado  c" ), tam ) ) {
                        pedir( *p, tipo_pedido::lado );
                    }
                }
                ImGui::SameLine();
                const bool esc = it.has_flag( flag_escondido );
                if( ui_estilo::botao_secundario( esc ? _d( "Mostrar no boneco  h" ) : _d( "Esconder no boneco  h" ),
                                                 ImVec2( 190.0f, 0.0f ) ) ) {
                    pedir( *p, tipo_pedido::esconder );
                }
            }
        }
};

} // namespace

void roupas_ui::abrir( bool /*reaberta*/ )
{
    avatar &u = get_avatar();
    std::optional<pedido_roupa> pedido;
    {
        roupas_janela janela( u );
        while( true ) {
            ui_manager::redraw();
            if( janela.pedido || janela.cancelado ) {
                break;
            }
            const std::string acao = janela.ctxt.handle_input();
            if( janela.pedido || janela.cancelado || !janela.get_is_open() ) {
                break;
            }
            if( acao == "ANY_INPUT" ) {
                janela.tecla( janela.ctxt.get_raw_input().get_first_input() );
            }
        }
        pedido = janela.pedido;
    }
    if( !pedido ) {
        return;
    }
    item *peca_item = pedido->loc.get_item();
    switch( pedido->tipo ) {
        case tipo_pedido::vestir:
            u.wear( pedido->loc );
            break;
        case tipo_pedido::tirar:
            u.takeoff( pedido->loc.obtain( u ) );
            break;
        case tipo_pedido::subir:
        case tipo_pedido::descer:
            if( !u.worn.mover_na_ordem( *peca_item, pedido->tipo == tipo_pedido::subir ? -1 : 1 ) ) {
                if( peca_item->has_flag( flag_INTEGRATED ) ) {
                    add_msg( m_info, _d( "Isso faz parte do seu corpo; não dá para mudar a ordem." ) );
                }
            }
            u.calc_encumbrance();
            lembrar_peca = peca_item;
            break;
        case tipo_pedido::lado:
            u.change_side( *peca_item, false );
            lembrar_peca = peca_item;
            break;
        case tipo_pedido::esconder:
            if( peca_item->has_flag( flag_escondido ) ) {
                peca_item->unset_flag( flag_escondido );
            } else {
                peca_item->set_flag( flag_escondido );
            }
            lembrar_peca = peca_item;
            break;
        case tipo_pedido::ordenar:
            u.worn.ordenar_por_camada();
            u.calc_encumbrance();
            lembrar_peca = peca_item;
            break;
    }
    // Depois de vestir/tirar, a tela volta (feche com Esc).
    uistate.open_menu = []() {
        roupas_ui::abrir( true );
    };
}
