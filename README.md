HECHO CON INTELIGENCIA ARTIFICIAL GENERATIVA
# GD Twitch (v0.1.0)

Mod de Geode (GD 2.2091, Geode 6) para Windows y Android64.

> Estado: compila en GitHub Actions para Windows y Android64, y la lógica en `src/core` tiene
> pruebas en Linux. **Todavía no se probó dentro del juego.**

## Módulos

| Módulo | Qué hace | Por defecto |
|---|---|---|
| Chat en pantalla | Overlay con el chat; respeta bans, timeouts y mensajes borrados | Prendido |
| Efectos del chat | El chat te complica el nivel | Apagado |
| Level requests | Cola de niveles pedidos por el chat | Prendido |

Se prenden y apagan desde el botón **TTV** (menú principal y pausa) o desde los ajustes del mod.
Con todos apagados, el mod no se conecta a Twitch.

## Comandos del chat

| Comando | Quién | Qué hace |
|---|---|---|
| `!fx <efecto>` | Todos (si está activado), con cooldown | Activa un efecto |
| `!req <id>` / `!request <id>` | Todos o solo subs y mods | Pide un nivel |
| `!unreq` | Quien pidió | Borra su último pedido |
| `!reqopen`, `!reqclose` | Streamer y mods | Abre o cierra la cola |
| `!reqdel <id>`, `!reqclear` | Streamer y mods | Borra un pedido o toda la cola |

Efectos: `voltear`/`flip`, `espejo`/`mirror`, `inclinar`/`tilt`, `zoom`, `temblor`/`shake`,
`oscuridad`/`dark`, `invisible`. Son solo visuales: no tocan físicas, hitboxes ni velocidad.
Igual, si estás grabando un récord para una lista, apagá el módulo.

**Bits:** poné el mínimo en ajustes; sirve un mensaje como `Cheer100 espejo`.
**Puntos del canal:** la recompensa tiene que **pedir texto**. Canjeala una vez con Efectos
prendido, tocá "Copiar ID de canje" y pegalo en ajustes. El espectador escribe el efecto.
Los pagos (bits o puntos) no se pierden por cooldown: esperan hasta que entres a un nivel
(máximo 20 en espera; no se guardan si cerrás el juego o apagás el módulo).

En la cola, **Abrir** saca el pedido y abre la búsqueda del juego con ese ID. No funciona desde
adentro de un nivel o del editor, para no hacerte perder progreso.

## Compilar

**Con GitHub Actions:** subí la carpeta a un repo; el workflow `Compilar mod` corre las pruebas y
deja el `.geode` en los artifacts.

**En tu PC (Windows, no WSL):** con Geode CLI, el SDK y Visual Studio Build Tools:

    geode build

**Pruebas (WSL2):** `sh tests/run.sh`, o `SANITIZE=thread sh tests/run.sh`.

## Instalar (Windows)

Poné `carlos.gd-twitch.geode` junto a `installer/instalar.ps1` y ejecutá:

    powershell -ExecutionPolicy Bypass -File instalar.ps1

## Cómo se conecta

Lee el chat de forma anónima por IRC (`irc.chat.twitch.tv:6667`), sin token.

- El login anónimo (`justinfan`) no figura en la documentación de Twitch: es muy usado, pero
  podría dejar de funcionar. Twitch además recomienda EventSub para proyectos nuevos.
- El puerto 6667 va sin cifrar. No viaja ninguna credencial, pero alguien que intercepte tu red
  podría falsificar mensajes (incluso de moderador).
- No puede escribir en el chat, así que no responde "tu nivel se agregó".
- Las fuentes de GD no dibujan emojis ni otros alfabetos; los acentos se muestran sin tilde.

## Estructura

    src/core/      lógica sin dependencias del juego (IRC, red, cola, efectos)
    src/modules/   un archivo por módulo; Module.hpp es la base
    src/ui/        botón TTV, panel y cola

Para sumar un módulo: heredar de `Module`, agregar `module-<id>` en `mod.json` y registrarlo en
`App` (`modules()`).

## Pendiente: app externa (opcional)

Todavía no existe. Serviría para lo que necesita iniciar sesión con Twitch: responder en el chat,
leer canjes sin texto, crear encuestas y predicciones. El mod tiene que seguir funcionando sin ella.
HECHO CON INTELIGENCIA ARTIFICIAL GENERATIVA
