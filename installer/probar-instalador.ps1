# Prueba del asistente en modo silencioso, con carpetas falsas. Pensada para GitHub Actions:
# toca el registro del usuario, asi que no conviene correrla en tu PC.
param([Parameter(Mandatory)][string]$Instalador)
$ErrorActionPreference = 'Stop'
if (-not $env:CI) { throw 'Esta prueba es solo para CI.' }

function Comprobar($condicion, $que) {
    if (-not $condicion) { throw "FALLO: $que" }
    Write-Host "ok  $que"
}
function Ejecutar($exe, [string]$argumentos) {
    $p = Start-Process -FilePath $exe -ArgumentList $argumentos -PassThru
    if (-not $p.WaitForExit(120000)) { $p.Kill(); throw "Se colgo: $exe $argumentos" }
    return $p.ExitCode
}
function CarpetaJuego($ruta, [switch]$SinGeode) {
    New-Item -ItemType Directory -Force -Path $ruta | Out-Null
    Set-Content -LiteralPath (Join-Path $ruta 'GeometryDash.exe') 'falso'
    if (-not $SinGeode) { Set-Content -LiteralPath (Join-Path $ruta 'Geode.dll') 'falso' }
}

$base = Join-Path $env:RUNNER_TEMP 'gdt prueba'
$destino = Join-Path $env:LOCALAPPDATA 'Programs\GDTwitch'
$accesoDirecto = Join-Path ([Environment]::GetFolderPath('Programs')) 'GD Twitch\GD Twitch.lnk'

# 1. Sin Geode no instala nada
$sinGeode = Join-Path $base 'sin geode\Geometry Dash'
CarpetaJuego $sinGeode -SinGeode
$codigo = Ejecutar $Instalador "/S /GAME=`"$sinGeode`""
Comprobar ($codigo -ne 0) "sin Geode devuelve error ($codigo)"
Comprobar (-not (Test-Path (Join-Path $sinGeode 'geode'))) 'sin Geode no copia el mod'
Comprobar (-not (Test-Path (Join-Path $destino 'app'))) 'sin Geode no instala la app'

# 2. Instalacion completa
$juego = Join-Path $base 'con geode\Geometry Dash'
CarpetaJuego $juego
$codigo = Ejecutar $Instalador "/S /GAME=`"$juego`""
Comprobar ($codigo -eq 0) "instala ($codigo)"
$mod = Join-Path $juego 'geode\mods\carlos.gd-twitch.geode'
Comprobar (Test-Path -LiteralPath $mod) 'copia el mod'
Comprobar ((Get-Item -LiteralPath $mod).Length -gt 100000) 'el mod no esta vacio'
Comprobar (Test-Path (Join-Path $destino 'app\GDTwitch.exe')) 'instala la app'
Comprobar (Test-Path $accesoDirecto) 'crea el acceso directo'

# 3. La app empaquetada arranca y abre su puerto local
$app = Start-Process -FilePath (Join-Path $destino 'app\GDTwitch.exe') -PassThru
$escucha = $null
for ($i = 0; $i -lt 60 -and -not $escucha; $i++) {
    Start-Sleep -Seconds 1
    $escucha = Get-NetTCPConnection -LocalPort 47832 -State Listen -ErrorAction SilentlyContinue
}
Comprobar ($null -ne $escucha) 'la app abre el puerto'
Comprobar (@($escucha | Where-Object { $_.LocalAddress -ne '127.0.0.1' }).Count -eq 0) 'solo escucha en 127.0.0.1'

# 4. Con la app abierta no la pisa
$codigo = Ejecutar $Instalador "/S /GAME=`"$juego`""
Comprobar ($codigo -ne 0) "con la app abierta avisa ($codigo)"
Get-Process -Name GDTwitch -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Seconds 3

# "Abrir al iniciar Windows", manejando la app instalada
& node (Join-Path $PSScriptRoot 'probar-arranque.js') (Join-Path $destino 'app\GDTwitch.exe')
Comprobar ($LASTEXITCODE -eq 0) 'funciona el arranque con Windows'
Get-Process -Name GDTwitch -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Seconds 3

# 5. Desinstalar (_?= hace que el desinstalador corra sin copiarse a otro lado, y se puede esperar)
$codigo = Ejecutar (Join-Path $destino 'desinstalar.exe') "/S _?=$destino"
Comprobar ($codigo -eq 0) "desinstala ($codigo)"
Comprobar (-not (Test-Path -LiteralPath $mod)) 'borra el mod'
Comprobar (-not (Test-Path (Join-Path $destino 'app'))) 'borra la app'
Comprobar (-not (Test-Path $accesoDirecto)) 'borra el acceso directo'
Comprobar (Test-Path -LiteralPath (Join-Path $juego 'GeometryDash.exe')) 'no toca el juego'
Comprobar (-not (Test-Path 'HKCU:\Software\GDTwitch')) 'limpia el registro'
$arranque = Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name GDTwitch -ErrorAction SilentlyContinue
Comprobar ($null -eq $arranque) 'quita el arranque con Windows'

# 6. Encuentra el juego en una segunda biblioteca de Steam, e instala solo el mod
$steam = Join-Path $base 'Steam'
$biblioteca = Join-Path $base 'OtraBiblioteca'
$juegoSteam = Join-Path $biblioteca 'steamapps\common\Geometry Dash'
CarpetaJuego $juegoSteam
New-Item -ItemType Directory -Force -Path (Join-Path $steam 'steamapps') | Out-Null
$escapada = $biblioteca.Replace('\', '\\')
Set-Content -LiteralPath (Join-Path $steam 'steamapps\libraryfolders.vdf') @"
"libraryfolders"
{
	"0"
	{
		"path"		"$escapada"
	}
}
"@
New-Item -Path 'HKCU:\Software\Valve\Steam' -Force | Out-Null
Set-ItemProperty 'HKCU:\Software\Valve\Steam' -Name SteamPath -Value $steam.Replace('\', '/')
$codigo = Ejecutar $Instalador '/S /NOAPP'
Comprobar ($codigo -eq 0) "detecta Steam e instala ($codigo)"
Comprobar (Test-Path -LiteralPath (Join-Path $juegoSteam 'geode\mods\carlos.gd-twitch.geode')) 'instala en la biblioteca correcta'
Comprobar (-not (Test-Path (Join-Path $destino 'app'))) '/NOAPP no instala la app'
Write-Host 'Instalador: todo OK'
