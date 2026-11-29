# Instalador de GD Twitch para Windows (Steam).
# Uso:  powershell -ExecutionPolicy Bypass -File instalar.ps1 [-Mod ruta.geode] [-Juego "C:\...\Geometry Dash"]
param(
    [string]$Mod,
    [string]$Juego
)
$ErrorActionPreference = 'Stop'

function Fallar($mensaje) {
    Write-Host "ERROR: $mensaje" -ForegroundColor Red
    exit 1
}

function Buscar-Juego {
    $steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
    if (-not $steam) { return $null }
    $bibliotecas = @($steam)
    $vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
    if (Test-Path -LiteralPath $vdf) {
        Select-String -LiteralPath $vdf -Pattern '"path"\s+"(.+)"' | ForEach-Object {
            $bibliotecas += $_.Matches[0].Groups[1].Value.Replace('\\', '\')
        }
    }
    foreach ($b in $bibliotecas) {
        $ruta = Join-Path $b 'steamapps\common\Geometry Dash'
        if (Test-Path -LiteralPath (Join-Path $ruta 'GeometryDash.exe') -ErrorAction SilentlyContinue) { return $ruta }
    }
    return $null
}

if (-not $Mod) {
    $Mod = Get-ChildItem -LiteralPath $PSScriptRoot -Filter 'carlos.gd-twitch.geode' |
        Select-Object -First 1 -ExpandProperty FullName
}
if (-not $Mod -or -not (Test-Path -LiteralPath $Mod)) {
    Fallar "No encuentro carlos.gd-twitch.geode. Ponelo al lado de este script o usa -Mod."
}

if (-not $Juego) { $Juego = Buscar-Juego }
if (-not $Juego -or -not (Test-Path -LiteralPath (Join-Path $Juego 'GeometryDash.exe'))) {
    Fallar 'No encuentro Geometry Dash. Pasa la carpeta con -Juego.'
}
if (-not (Test-Path -LiteralPath (Join-Path $Juego 'Geode.dll'))) {
    Fallar 'Geode no esta instalado. Instalalo desde https://geode-sdk.org y volve a correr esto.'
}
if (Get-Process -Name 'GeometryDash' -ErrorAction SilentlyContinue) {
    Fallar 'Cerra Geometry Dash antes de instalar.'
}

$destino = Join-Path $Juego 'geode\mods'
New-Item -ItemType Directory -Force -Path $destino | Out-Null
Copy-Item -LiteralPath $Mod -Destination (Join-Path $destino 'carlos.gd-twitch.geode') -Force
Write-Host "Listo. Instalado en $destino" -ForegroundColor Green
Write-Host 'Abri el juego, toca el boton violeta del chat en el menu y carga tu canal.'
