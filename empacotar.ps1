# Monta uma cópia do jogo para distribuir, só com o necessário.
#
# Fica de fora: saves, mundos, personagens, jogos salvos em espaços (salvamentos),
# configurações, memoriais, cemitério, modelos de personagem, logs, a pasta de trabalho
# das traduções e o pacote de som Otopack (que não é nosso).
#
# Uso (no PowerShell, dentro de C:\dev\cdda):
#     powershell -ExecutionPolicy Bypass -File .\empacotar.ps1
# Opcional:
#     -Versao "0.1"             vai no nome do zip
#     -Destino "C:\dev\dist"    onde a pasta e o zip são criados
#     -Traducoes                leva junto as suas traduções (traducoes\*.csv) para
#                               data\traducoes, para quem baixar poder usá-las

param(
    [string]$Origem = "C:\dev\cdda",
    [string]$Destino = "C:\dev\distribuicao",
    [string]$Versao = (Get-Date -Format "yyyy-MM-dd"),
    [switch]$Traducoes
)

$ErrorActionPreference = "Stop"
$nome = "CDDA-Doug-Edition-$Versao"
$pasta = Join-Path $Destino $nome

Write-Host ""
Write-Host "== Montando $nome ==" -ForegroundColor Cyan

# 1. O executável precisa existir e ser recente.
$exe = Join-Path $Origem "cataclysm-tiles.exe"
if (-not (Test-Path $exe)) {
    Write-Host "Não achei $exe. Compile em Release | x64 antes." -ForegroundColor Red
    exit 1
}
$idade = (Get-Date) - (Get-Item $exe).LastWriteTime
Write-Host ("Executável compilado há {0:N0} minutos ({1})." -f $idade.TotalMinutes, (Get-Item $exe).LastWriteTime)
$fontes = Get-ChildItem (Join-Path $Origem "src") -Include *.cpp, *.h -Recurse |
          Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($fontes.LastWriteTime -gt (Get-Item $exe).LastWriteTime) {
    Write-Host "Atenção: $($fontes.Name) foi alterado depois da última compilação. Compile de novo antes de distribuir." -ForegroundColor Yellow
    $r = Read-Host "Continuar mesmo assim? (s/n)"
    if ($r -ne "s") { exit 1 }
}

# 2. Pasta limpa.
if (Test-Path $pasta) { Remove-Item $pasta -Recurse -Force }
New-Item -ItemType Directory -Path $pasta | Out-Null

# 3. Só o que o jogo precisa para rodar.
Copy-Item $exe $pasta
# data: tudo, menos pacotes de som de terceiros (Otopack) e o data\cache
# (o cache guarda as datas dos arquivos DESTE computador; levado no zip, faz o jogo
# de quem baixar acusar "Stale game data detected").
robocopy (Join-Path $Origem "data") (Join-Path $pasta "data") /E /XD "Otopack*" "otopack*" (Join-Path $Origem "data\cache") /NFL /NDL /NJH /NJS /NP | Out-Null
if (Test-Path (Join-Path $pasta "data\cache")) { Remove-Item (Join-Path $pasta "data\cache") -Recurse -Force }
# gfx: tilesets (inclui o UltiCa).
robocopy (Join-Path $Origem "gfx") (Join-Path $pasta "gfx") /E /NFL /NDL /NJH /NJS /NP | Out-Null
# lang\mo: traduções compiladas (português e as outras).
if (Test-Path (Join-Path $Origem "lang\mo")) {
    robocopy (Join-Path $Origem "lang\mo") (Join-Path $pasta "lang\mo") /E /NFL /NDL /NJH /NJS /NP | Out-Null
} else {
    Write-Host "Aviso: não achei lang\mo; o jogo sairá só em inglês." -ForegroundColor Yellow
}
# Traduções feitas na tela "Traduzir o jogo" (só com -Traducoes). Vão para data\traducoes;
# ficam de fora a lista de textos vistos (_vistos.txt) e os arquivos de exportação (" - ").
if ($Traducoes) {
    $trad = Join-Path $Origem "traducoes"
    if (Test-Path $trad) {
        $destTrad = Join-Path $pasta "data\traducoes"
        New-Item -ItemType Directory -Path $destTrad -Force | Out-Null
        Get-ChildItem $trad -Filter "*.csv" | Where-Object { $_.Name -notlike "_*" -and $_.Name -notlike "* - *" } |
            ForEach-Object {
                Copy-Item $_.FullName $destTrad
                Write-Host "Tradução incluída: $($_.BaseName)"
            }
    } else {
        Write-Host "Aviso: pedi -Traducoes, mas não achei a pasta traducoes." -ForegroundColor Yellow
    }
}
# Licenças e créditos (obrigatórias pela licença CC BY-SA).
Get-ChildItem $Origem -Filter "LICENSE*.txt" | Copy-Item -Destination $pasta
foreach ($f in @("README.md", "VERSION.txt")) {
    if (Test-Path (Join-Path $Origem $f)) { Copy-Item (Join-Path $Origem $f) $pasta }
}
$leiame = Join-Path $PSScriptRoot "LEIA-ME.txt"
if (Test-Path $leiame) { Copy-Item $leiame $pasta } else {
    Write-Host "Aviso: LEIA-ME.txt não está ao lado do script." -ForegroundColor Yellow
}

# 4. Conferência: nada pessoal nem gerado pelo jogo pode ir junto.
#    (Se o jogo for aberto nesta pasta, ele cria cache, config, mods etc.; o cache
#    levado no zip causa os avisos "Stale game data detected" em quem baixar.)
$proibidos = @("save", "config", "memorial", "graveyard", "templates", "cache", "mods", "debug.log", "error.log",
                "salvamentos", "traducoes")
foreach ($p in $proibidos) {
    if (Test-Path (Join-Path $pasta $p)) {
        Write-Host "ERRO: $p foi copiado; apagando." -ForegroundColor Red
        Remove-Item (Join-Path $pasta $p) -Recurse -Force
    }
}
$sons = Join-Path $pasta "data\sound"
if (Test-Path $sons) {
    Write-Host "Pastas de som incluídas (confira se nenhuma é de terceiros):"
    Get-ChildItem $sons -Directory | ForEach-Object { Write-Host "   - $($_.Name)" }
}

# 5. Zip. (Não abra o jogo desta pasta enquanto compacta.)
$zip = Join-Path $Destino "$nome.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
foreach ($p in $proibidos) {
    if (Test-Path (Join-Path $pasta $p)) { Remove-Item (Join-Path $pasta $p) -Recurse -Force }
}
if (Test-Path (Join-Path $pasta "data\cache")) { Remove-Item (Join-Path $pasta "data\cache") -Recurse -Force }
Write-Host "Compactando (pode levar alguns minutos; não abra o jogo desta pasta enquanto isso)..."
Compress-Archive -Path $pasta -DestinationPath $zip -CompressionLevel Optimal
# Confere o que entrou no zip.
Add-Type -AssemblyName System.IO.Compression.FileSystem
$arq = [System.IO.Compression.ZipFile]::OpenRead($zip)
$ruins = $arq.Entries | Where-Object {
    $partes = $_.FullName -split "[\\/]"
    ( $partes.Count -gt 1 -and $proibidos -contains $partes[1] ) -or
    ( $partes.Count -gt 2 -and $partes[1] -eq "data" -and $partes[2] -eq "cache" )
}
$arq.Dispose()
if ($ruins) {
    Write-Host "ERRO: o zip levou arquivos que não devia (ex.: $($ruins[0].FullName)). Feche o jogo e rode o script de novo." -ForegroundColor Red
    exit 1
}
$mb = (Get-Item $zip).Length / 1MB
Write-Host ""
Write-Host ("Pronto: {0}  ({1:N0} MB)" -f $zip, $mb) -ForegroundColor Green
Write-Host "Teste antes de publicar: extraia o zip em outra pasta e abra o jogo."
