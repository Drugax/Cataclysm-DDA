# Doug Edition: gera src/traducao_doug_textos.cpp (textos marcados com _d() + inglês).
# Uso, de dentro de src/:  python3 ../tools/doug_traducao/gerar_lista.py .
# O inglês vem de interface_en.csv (colunas pt;en). Texto novo sem inglês aparece em português.
# Gera traducao_doug_textos.cpp com todos os textos marcados com _d( "..." ),
# mais os das listas que só são traduzidas na hora de mostrar.
import re,sys,glob,os
os.chdir(sys.argv[1])
LIT=r'"(?:[^"\\\n]|\\.)*"'
GRUPO=r'(%s(?:\s*%s)*)'%(LIT,LIT)
regioes={ # arquivo: (início, fim) — listas guardadas sem _d
 'ui_teclas.cpp':('const std::map<std::string, std::string> &nomes_curtos()','return n;'),
 'ui_coluna.cpp':('const std::array<def_cartao, 10> cartoes','struct preferencias'),
 'ui_ficha.cpp':('const char *const abas[]','constexpr int total_abas'),
 'ui_traducao.cpp':('const char *const nomes_grupo[G_N]','struct termo'),
'veh_interact.cpp':('const std::array<acao_veiculo, 11> &acoes_veiculo()','return a;'),
 'color.cpp':('static std::string nome_cor_amigavel(','std::string resto = id;'),
'ui_inventario.cpp':('static const char *const nomes[3][3]','return _d( nomes'),
 'ui_mapa.cpp':('static const char *nomes[] = { "leste"','int i = static_cast'),
}
vistos=[];ja=set()
def junta(g):
    partes=re.findall(LIT,g); return '"'+''.join(p[1:-1] for p in partes)+'"'
arquivos=sorted(f for f in glob.glob('*.cpp') if f!='traducao_doug_textos.cpp' and '#include "traducao_doug.h"' in open(f,encoding='utf-8').read())
for f in arquivos:
    s=open(f,encoding='utf-8').read()
    for m in re.finditer(r'_d\(\s*'+GRUPO+r'\s*\)',s):
        t=junta(m.group(1))
        if t not in ja: ja.add(t); vistos.append(t)
    if f in regioes:
        a,b=regioes[f]; i=s.index(a); j=s.index(b,i); bloco=s[i:j]
        lits=re.findall(LIT,bloco)
        if f=='color.cpp':
            lits=[m2.group(1) for m2 in re.finditer(r'\{\s*"[^"]*",\s*("[^"]*")\s*\}',bloco)]
            for lit in lits:
                if lit not in ja: ja.add(lit); vistos.append(lit)
            continue
        for lit in lits:
            txt=lit[1:-1]
            solta_ok = f in ('ui_inventario.cpp','ui_mapa.cpp')
            if re.search(r'[A-Za-zÀ-ÿ]',txt) and lit not in ja and (solta_ok or ' ' in txt or txt[:1].isupper() or any(ord(c)>127 for c in txt)) and not re.fullmatch(r'[A-Z_0-9]+',txt):
                ja.add(lit); vistos.append(lit)
# inglês: tools/doug_traducao/interface_en.csv  (pt;en, ponto e vírgula, aspas como no CSV)
import csv,io
en={}
caminho=os.path.join(os.path.dirname(os.path.abspath('.')) if False else '..','tools','doug_traducao','interface_en.csv')
if os.path.exists(caminho):
    for row in csv.reader(io.StringIO(open(caminho,encoding='utf-8-sig').read()),delimiter=';'):
        if len(row)>=2 and row[0]!='pt': en[row[0]]=row[1]
def c_lit(txt):
    return '"'+txt.replace('\\','\\\\').replace('"','\\"').replace('\n','\\n').replace('\t','\\t')+'"'
def decodifica(lit):
    # literal C -> texto
    return bytes(lit[1:-1],'utf-8').decode('unicode_escape').encode('latin-1').decode('utf-8')
faltam=[]
pares=[]
for t in vistos:
    txt=decodifica(t)
    e=en.get(txt,'')
    if not e: faltam.append(txt)
    pares.append('    { %s, %s },'%(t,c_lit(e)))
open('/tmp/faltam_en.txt','w',encoding='utf-8').write('\n'.join(faltam))
out=['// Gerado automaticamente por tools/doug_traducao/gerar_lista.py: textos da Doug Edition',
     '// marcados com _d() no código e a versão em inglês (tools/doug_traducao/interface_en.csv).',
     '// Servem para o jogo em inglês e para a tela "Traduzir o jogo" (grupo "Interface").',
     '#include "traducao_doug.h"','','namespace','{',
     'const traducao_doug::texto_interface textos[] = {']
out+=pares
out+=['};','} // namespace','',
 'const traducao_doug::texto_interface *traducao_doug::textos_da_interface( std::size_t &quantos )','{',
 '    quantos = sizeof( textos ) / sizeof( textos[0] );','    return textos;','}','']
open('traducao_doug_textos.cpp','w',encoding='utf-8').write('\n'.join(out))
print(len(vistos),'textos;',len(faltam),'sem inglês')
