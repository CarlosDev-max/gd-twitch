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
    return { minimized: window.isMinimized(), visible: window.isVisible() };
  });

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

  ({ app, box } = await open(["--minimizado"]));
  await until(async () => (await windowState(app)).minimized, "con --minimizado arranca minimizada");
  check((await windowState(app)).visible, "la ventana minimizada sigue estando en la barra de tareas");
  await app.evaluate(({ BrowserWindow }) => BrowserWindow.getAllWindows()[0].restore());
  await until(async () => !(await windowState(app)).minimized, "se puede restaurar");
  check(await box.isChecked(), "recuerda que la opción está activada");
  await app.close();
})().catch((error) => {
  console.error(error.message || error);
  process.exit(1);
});
