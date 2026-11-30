// Prueba en Windows (solo CI) de "abrir al iniciar Windows" sobre la app ya instalada:
//   node probar-arranque.js <ruta a GDTwitch.exe>
// Deja la opción activada para comprobar después que el desinstalador la limpia.
const { _electron } = require("playwright-core");
const { execFileSync } = require("node:child_process");

const executablePath = process.argv[2];
const RUN_KEY = "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";

function runValue() {
  try {
    return execFileSync("reg", ["query", RUN_KEY, "/v", "GDTwitch"], { encoding: "utf8", stdio: "pipe" });
  } catch {
    return "";
  }
}

function check(condition, what) {
  if (!condition) throw new Error(`FALLO: ${what}`);
  console.log(`ok  ${what}`);
}

async function until(test, what) {
  for (let i = 0; i < 100; i++) {
    if (await test()) return check(true, what);
    await new Promise((resolve) => setTimeout(resolve, 100));
  }
  check(false, what);
}

async function open(args) {
  const app = await _electron.launch({ executablePath, args });
  const page = await app.firstWindow();
  await page.waitForLoadState("load");
  return { app, page, box: page.locator("#auto-start") };
}

const windowState = (app) =>
  app.evaluate(({ BrowserWindow }) => {
    const window = BrowserWindow.getAllWindows()[0];
    return {
      minimized: window.isMinimized(),
      electronVisible: window.isVisible(),
      handle: window.getNativeWindowHandle().readBigUInt64LE(0).toString(),
    };
  });

/** Le pregunta a Windows. Una ventana con botón en la barra de tareas está visible, aunque esté minimizada. */
function win32(handle) {
  const script = `
Add-Type -Name User32 -Namespace Prueba -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool IsWindowVisible(System.IntPtr h);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool IsIconic(System.IntPtr h);
'@
$h = [System.IntPtr]::new([long]${handle})
"visible=$([Prueba.User32]::IsWindowVisible($h)) minimizada=$([Prueba.User32]::IsIconic($h))"`;
  const encoded = Buffer.from(script, "utf16le").toString("base64");
  return execFileSync("powershell", ["-NoProfile", "-EncodedCommand", encoded], { encoding: "utf8", stdio: "pipe" }).trim();
}

async function report(app, label) {
  const state = await windowState(app);
  const windows = win32(state.handle);
  console.log(`--  ${label}: electron(minimized=${state.minimized} visible=${state.electronVisible}) windows(${windows})`);
  return windows;
}

(async () => {
  let { app, page, box } = await open([]);
  check(!(await windowState(app)).minimized, "abierta a mano no arranca minimizada");
  await box.waitFor({ state: "visible", timeout: 10000 });
  check(!(await box.isChecked()) && runValue() === "", "la casilla empieza apagada");

  await box.click();
  await until(() => runValue().includes("GDTwitch.exe"), "al marcarla se anota en el registro");
  check(runValue().includes("--minimizado"), "se anota con --minimizado");
  // recargar obliga a preguntarle a Windows de nuevo cómo quedó
  await page.reload();
  await until(() => box.isChecked(), "la casilla sigue marcada al volver a consultar");

  await box.click();
  await until(() => runValue() === "", "al desmarcarla se borra del registro");
  await page.reload();
  await until(async () => !(await box.isChecked()), "la casilla queda apagada");
  await box.click();
  await until(() => runValue() !== "", "se puede volver a activar");
  await app.close();

  // referencia: una ventana que se mostró normalmente y después se minimizó
  ({ app } = await open([]));
  await app.evaluate(({ BrowserWindow }) => BrowserWindow.getAllWindows()[0].minimize());
  await until(async () => (await windowState(app)).minimized, "minimizada a mano");
  const reference = await report(app, "referencia (a mano)");
  await app.close();

  ({ app, box } = await open(["--minimizado"]));
  await until(async () => (await windowState(app)).minimized, "con --minimizado arranca minimizada");
  const started = await report(app, "con --minimizado");
  check(started === reference && started.includes("visible=True"),
    "la ventana minimizada sigue estando en la barra de tareas");

  // solo informativo: qué pasa si se minimiza una ventana que nunca se mostró
  const hidden = await app.evaluate(async ({ BrowserWindow }) => {
    const window = new BrowserWindow({ show: false });
    window.minimize();
    await new Promise((resolve) => setTimeout(resolve, 800));
    const handle = window.getNativeWindowHandle().readBigUInt64LE(0).toString();
    return { handle, minimized: window.isMinimized(), electronVisible: window.isVisible() };
  });
  console.log(`--  sin mostrar y minimizada: electron(minimized=${hidden.minimized} visible=${hidden.electronVisible}) windows(${win32(hidden.handle)})`);
  await app.evaluate(({ BrowserWindow }) => {
    for (const extra of BrowserWindow.getAllWindows().slice(0)) if (extra.getTitle() !== "GD Twitch") extra.destroy();
  });

  await app.evaluate(({ BrowserWindow }) => BrowserWindow.getAllWindows()[0].restore());
  await until(async () => !(await windowState(app)).minimized, "se puede restaurar");
  check(await box.isChecked(), "recuerda que la opción está activada");
  await app.close();
})().catch((error) => {
  console.error(error.message || error);
  process.exit(1);
});
