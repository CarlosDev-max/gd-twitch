HECHO CON INTELIGENCIA ARTIFICIAL GENERATIVA
# GD Twitch (0.2.0-alpha.1)

Mod de Geode (GD 2.2091, Geode 6) para Windows, Android64 y Android32, con una app opcional para
Windows y un instalador.

> **Estado:** compila en GitHub Actions para las tres plataformas y la lógica independiente del juego
> tiene pruebas. La versión 0.1 se probó en el juego solo con el chat. **Lo nuevo de la 0.2 todavía no
> se probó dentro del juego**, y la app todavía no se probó contra Twitch de verdad (sus pruebas
> simulan las respuestas).

## Módulos

| Módulo | Qué hace | Por defecto |
|---|---|---|
| Chat en pantalla | Chat en varios renglones con insignias; respeta bans, timeouts y mensajes borrados | Prendido |
| Efectos del chat | El chat te complica el nivel, con contador de efectos activos | Apagado |
| Level requests | Cola de niveles pedidos por el chat, con sus datos | Prendido |

Se prenden y apagan desde el botón del mod (el globo de chat violeta con un rayo, en el menú
principal y en la pausa) o desde los ajustes de Geode. Con todos apagados, el mod no se conecta a
nada.

## La ventana del mod

El botón abre una ventana con las secciones a la izquierda. Casi todos los ajustes del mod se
cambian ahí, sin pasar por los de Geode; el botón **i** explica cada uno y **Restablecer** devuelve
a los valores de fábrica la página que estás viendo.

| Sección | Qué hay |
|---|---|
| Inicio | Estado, canal (podés pegar el link), los tres módulos, la cola y frenar efectos |
| Chat | **Aspecto:** posición, tamaño, ancho, fondo, renglones e insignias. **Opciones:** borrado, margen y usuarios ocultos. **Mensajes:** spam, repetidos, menciones y nuevos |
| Efectos | **Probar**, **Activar** (`!fx`, bits y canje), **Tiempos** (duración, esperas y protección), **Cuáles** y **HUD** (contador) |
| Pedidos | **Cola** (límites y prioridades), **Avisos** y **Datos** (consultas y filtros) |
| Moderación | Usuarios y palabras bloqueados, y links |
| App | Solo Windows: conectar la app opcional |

- **Probar efectos:** entrá a un nivel, pausá, tocá el botón y andá a Efectos → Probar. Elegí uno y
  reanudá. Si no se puede, la misma página dice por qué (módulo apagado, falta el modo práctica o
  efectos frenados).
- **Mover chat:** arrastrá con el mouse o el dedo y tocá Listo. Si el notch tapa algo, subí
  "Margen de pantalla".
- **Frenar efectos:** corta al instante los efectos activos. Mientras estén frenados, los gratis se
  ignoran y los pagados quedan en espera. Dura hasta que los reanudes o apagues el módulo.

## Comandos del chat

| Comando | Quién | Qué hace |
|---|---|---|
| `!fx <efecto>`, `!fx azar` | Todos (o solo subs), con cooldown | Activa un efecto |
| `!fx` o `!fx lista` * | Todos | Dice qué efectos hay |
| `!fxstop`, `!fxstart` | Streamer y mods | Frena o reanuda los efectos |
| `!fxclear` | Streamer y mods | Corta los activos, sin frenar los siguientes |
| `!req <id>` / `!request <id>` | Todos o solo subs y mods | Pide un nivel |
| `!unreq` | Quien pidió | Borra su último pedido |
| `!cambiar <id>` / `!reqswap <id>` | Quien pidió | Cambia su último pedido sin perder el lugar |
| `!cola`, `!pos` * | Todos | Qué niveles siguen y en qué lugar están los tuyos |
| `!reqopen`, `!reqclose` | Streamer y mods | Abre o cierra la cola |
| `!reqdel <id>`, `!reqclear` | Streamer y mods | Borra un pedido o toda la cola |
| `!reqtop <id>` | Streamer y mods | Pasa un pedido al primer lugar |
| `!reqban <id>`, `!requnban <id>` | Streamer y mods | Bloquea o desbloquea un nivel |
| `!nivel`, `!intentos` * | Todos | Qué nivel estás jugando (y quién lo pidió) y cuántos intentos llevás |
| `!chatclear`, `!chatoff`, `!chaton` | Streamer y mods | Limpia, oculta o muestra el chat en pantalla |
| `!gd` * | Todos | Dice qué comandos se pueden usar en ese momento |

\* Responden en el chat, así que necesitan la app conectada. De un nivel sin subir, `!nivel` no dice
el nombre.

Efectos: `voltear`/`flip`, `espejo`/`mirror`, `inclinar`/`tilt`, `zoom`, `temblor`/`shake`,
`oscuridad`/`dark`, `invisible`, `mareo`/`wave`. Son solo visuales: no tocan físicas, hitboxes ni
velocidad. Igual, si estás grabando un récord para una lista, apagá el módulo. En Efectos → Tiempos
elegís cuántos pueden estar activos a la vez (3 de fábrica); el contador muestra quién activó cada
uno. Con **Proteger run desde** (en el mismo lugar) no entra ningún efecto en modo normal a partir
del porcentaje que elijas.

**Bits:** poné el mínimo en Efectos → Activar; sirve un mensaje como `Cheer100 espejo`.
**Puntos del canal sin la app:** la recompensa tiene que **pedir texto**. Canjeala una vez con
Efectos prendido y, en el juego, andá a Efectos → Activar → "Usar último canje".
Los pagos (bits o puntos) no se pierden por cooldown: esperan hasta que entres a un nivel
(máximo 20 en espera; no se guardan si cerrás el juego o apagás el módulo).

## Chat en pantalla

Recorta las letras repetidas (`JAAAAAAAAA`), si querés pasa a minúsculas los mensajes a puro grito, junta los mensajes iguales con un contador y destaca
los que te nombran, los que traen bits, a quien escribe por primera vez y los que usan las palabras
que elijas. Cada cosa se ajusta en
Chat → Mensajes (los bits se destacan siempre). Si el chat va muy rápido, en Chat → Opciones
podés mostrar solo a subs, VIPs y mods.

## Level requests

Cada pedido se completa con **nombre, creador, dificultad, estrellas, largo y tipo de rate** desde el
servidor de GD, de a un nivel cada 2 segundos. Los demons suman el tier de [GDDL](https://gdladder.com). Los extremes muestran, en
su lugar, el puesto en [AREDL](https://aredl.net) y el enjoyment de **EDEL** (de 0 a 100) que publica
la misma API; "(pendiente)" aparece cuando AREDL lo marca así. Si un nivel no tiene alguno de esos
datos, se omite. En los extremes de plataforma se consulta la lista AREPL. Se puede apagar en
Pedidos → Datos.

- **Sonido:** opcionalmente suena algo corto cuando llega un pedido y no estás en un nivel.
- **Contar en el chat:** con la app, avisa qué nivel abrís y quién lo pidió, y lo festeja cuando lo
  completás en modo normal.
- **Canjes primero:** los pedidos pagados con puntos pasan delante de los gratis.
- **No repetir jugados:** un nivel que ya abriste no se vuelve a aceptar hasta cerrar el juego.
- **Filtros:** podés aceptar solo niveles con rate, rechazar los de plataforma o poner un largo
  máximo (hasta Medio o hasta Largo). Se aplican cuando
  llegan los datos del nivel, así que necesitan "Nombre, creador y dificultad".
- El ID se encuentra aunque venga como `#128` o con texto alrededor, mientras haya un solo número
  que pueda ser un ID.

En la cola también podés copiar un ID o la lista entera, y **Saltar** un nivel al final.

**Abrir** y **Al azar** sacan el pedido y abren la búsqueda del juego con ese ID. No funcionan desde
adentro de un nivel o del editor, para no hacerte perder progreso.

## Moderación

En la sección Moderación: usuarios bloqueados (se ignoran en todos los módulos), palabras bloqueadas
(`spam*` tapa todo lo que empiece así) y ocultar links. Las palabras y los links solo afectan lo que se **muestra** en el chat en pantalla. Los bots
conocidos se ocultan con "usuarios ocultos".

## App opcional (Windows)

Sirve para **responder en el chat** con tu cuenta y para **recibir canjes de puntos sin texto** y
elegir qué hace cada recompensa. El mod funciona sin ella.

1. Registrá una aplicación en la [consola de Twitch](https://dev.twitch.tv/console/apps): URL de
   redirección `http://localhost`, tipo de cliente **Public**. Pegá el Client ID en la app.
2. Tocá "Iniciar sesión con Twitch" e ingresá el código en la página que se abre.
3. Tocá "Copiar código" en la app y, en el juego, andá a App → "Pegar código de la app".
4. Elegí qué hace cada recompensa. Con **Probar** mandás un canje de mentira al juego, sin gastar
   puntos. Lo que el juego conteste a esa prueba queda en el registro de la app y no se publica.

La app instalada puede **abrirse minimizada al iniciar Windows** (casilla en "Conectar el juego"), así
no te la olvidás antes de un directo.

- Los canjes de puntos del canal requieren ser Afiliado o Partner.
- Con la app conectada, el "ID de canje" del mod no se usa: las recompensas se eligen en la app.
- La app tiene que quedar abierta. Un canje hecho con la app cerrada no se recupera. Si la app está
  abierta y el juego no, se guarda 5 minutos.
- La app **no devuelve puntos**: si un canje no se puede cumplir y las respuestas están activadas, el
  mod avisa en el chat para que los devuelvas desde Twitch.
- Permisos que pide: leer canjes (`channel:read:redemptions`) y escribir en el chat
  (`user:write:chat`). No usa secreto de cliente.
- La sesión se guarda cifrada con el almacén del sistema. El juego se conecta solo por
  `127.0.0.1` y con el código de vinculación. **No muestres ese código en el directo.**

## Si algo no anda

| Qué pasa | Qué mirar |
|---|---|
| No aparece ningún mensaje | Que el canal esté bien escrito (Inicio) y el módulo prendido. `!chatoff` lo deja oculto hasta `!chaton` |
| Un mensaje no sale en pantalla | Los comandos `!`, los links, las palabras bloqueadas y los usuarios ocultos se filtran. También fijate si está "Mostrar solo a subs" |
| `!fx` no hace nada | El módulo Efectos (viene apagado), que estés dentro de un nivel, las esperas, "solo en práctica" y "Proteger run desde" |
| `!req` no agrega | Que la cola esté abierta y no se haya llegado a los límites. Sin la app, el mod no puede contestar por qué |
| El mod no responde en el chat | Responder necesita la app abierta, conectada y con "Responder en el chat" activado |
| La app no se conecta | El juego abierto, el mismo puerto en los dos lados, el código pegado y la misma cuenta que el canal del mod |

## Instalar

**Con el asistente (Windows):** ejecutá `GDTwitch-Instalador-<versión>.exe`. Primero tenés que tener
Geode instalado. Busca el juego en tus bibliotecas de Steam; la app es opcional. No pide permisos de
administrador y se desinstala desde "Aplicaciones" de Windows. El instalador no está firmado, así
que Windows SmartScreen puede avisar ("Más información" → "Ejecutar de todas formas").

**Android:** copiá `carlos.gd-twitch.geode` a la carpeta de mods de Geode. Usá el paquete completo,
que sirve para celulares de 32 y 64 bits. Al volver al juego desde otra app, el chat se reconecta.

**Alternativa sin asistente:** poné el `.geode` junto a `installer/instalar.ps1` y ejecutá
`powershell -ExecutionPolicy Bypass -File instalar.ps1`.

## Compilar

**Con GitHub Actions:** el workflow `Compilar` corre en cada push y deja estos artifacts:

| Artifact | Contenido |
|---|---|
| `gd-twitch-instalador` | Asistente de Windows (mod + app) |
| `gd-twitch-completo` | Un `.geode` para Windows, Android64 y Android32 |
| `gd-twitch-Windows`, `-Android64`, `-Android32` | Un `.geode` por plataforma |
| `gd-twitch-app-windows` | La app sin instalador |

**El mod en tu PC (Windows, no WSL):** con Geode CLI, el SDK y Visual Studio Build Tools:
`geode build`.

**La app** (Node 22.12 o más nuevo): `cd app && npm ci`, y después `npm start`, `npm test` o
`npm run dist`.

**Pruebas del mod (WSL2):** `sh tests/run.sh`, o `SANITIZE=thread sh tests/run.sh`.
`tests/e2e.mjs` conecta el cliente C++ del mod con el servidor de la app (los pasos están en el
workflow).

## Cómo se conecta

El mod lee el chat de forma anónima por IRC (`irc.chat.twitch.tv:6667`), sin token.

- El login anónimo (`justinfan`) no figura en la documentación de Twitch: es muy usado, pero
  podría dejar de funcionar. Twitch además recomienda EventSub para proyectos nuevos.
- El puerto 6667 va sin cifrar. No viaja ninguna credencial, pero alguien que intercepte tu red
  podría falsificar mensajes (incluso de moderador).
- Las fuentes de GD no dibujan emojis ni otros alfabetos; los acentos se muestran sin tilde.

## Estructura

    src/core/      lógica sin dependencias del juego (IRC, red, puente, cola, efectos, moderación)
    src/modules/   un archivo por módulo; Module.hpp es la base
    src/ui/        botón del mod y ventanas
    resources/     ícono del botón
    app/           app opcional (Electron + TypeScript)
    installer/     asistente NSIS, su prueba y el script de PowerShell

Para sumar un módulo: heredar de `Module`, agregar `module-<id>` en `mod.json` y registrarlo en
`App` (`modules()`). El protocolo entre el mod y la app está descrito en `src/core/Bridge.hpp`.
HECHO CON INTELIGENCIA ARTIFICIAL GENERATIVA
