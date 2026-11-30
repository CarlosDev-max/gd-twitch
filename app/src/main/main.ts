import { app, BrowserWindow, clipboard, ipcMain, safeStorage, screen, shell } from "electron";
import { rmSync } from "node:fs";
import { join } from "node:path";
import { Controller, loadSettings } from "../core/controller";
import type { SocketLike } from "../core/eventsub";
import type { TokenStore } from "../core/session";
import { restoreBounds } from "../core/windowState";
import { readJsonFile, writeJsonFile } from "./store";

const TWITCH_SOCKET_HOST = "eventsub.wss.twitch.tv";
/** Con este argumento la app arranca minimizada: es como la abre Windows al iniciar sesión. */
const MINIMIZED_ARG = "--minimizado";

/** Solo la app instalada se puede anotar para abrirse con Windows. */
const autoStartAvailable = () => app.isPackaged && process.platform === "win32";

function autoStartEnabled(): boolean {
  return autoStartAvailable() && app.getLoginItemSettings().executableWillLaunchAtLogin;
}

/** Lo que ve la ventana: el estado del controlador más lo que solo sabe este proceso. */
function viewState(c: Controller) {
  return { ...c.getState(), autoStart: autoStartEnabled(), autoStartAvailable: autoStartAvailable() };
}

function isTwitchUrl(raw: string): boolean {
  try {
    const url = new URL(raw);
    return url.protocol === "https:" && (url.hostname === "twitch.tv" || url.hostname.endsWith(".twitch.tv"));
  } catch {
    return false;
  }
}

/** Los tokens se guardan cifrados con el almacén del sistema (DPAPI en Windows). */
function tokenStore(path: string): TokenStore {
  return {
    load() {
      const saved = readJsonFile(path);
      if (!saved?.data || !safeStorage.isEncryptionAvailable()) return undefined;
      try {
        return JSON.parse(safeStorage.decryptString(Buffer.from(saved.data, "base64")));
      } catch {
        return undefined;
      }
    },
    save(tokens) {
      // sin cifrado disponible no se escriben: la sesión dura hasta cerrar la app
      if (!tokens || !safeStorage.isEncryptionAvailable()) return rmSync(path, { force: true });
      writeJsonFile(path, { data: safeStorage.encryptString(JSON.stringify(tokens)).toString("base64") });
    },
  };
}

let window: BrowserWindow | undefined;
let controller: Controller | undefined;

function publish(): void {
  if (controller && window && !window.isDestroyed()) window.webContents.send("state", viewState(controller));
}

function createWindow(boundsPath: string): void {
  const saved = restoreBounds(
    readJsonFile(boundsPath),
    screen.getAllDisplays().map((display) => display.workArea),
  );
  window = new BrowserWindow({
    width: 760,
    height: 780,
    ...saved,
    minWidth: 520,
    minHeight: 500,
    title: "GD Twitch",
    show: !process.argv.includes(MINIMIZED_ARG),
    backgroundColor: "#15131c",
    autoHideMenuBar: true,
    webPreferences: {
      preload: join(__dirname, "preload.js"),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
    },
  });
  if (process.argv.includes(MINIMIZED_ARG)) {
    // minimizar una ventana que nunca se mostró la deja oculta, sin botón en la barra de tareas
    window.showInactive();
    window.minimize();
  }
  window.on("close", () => {
    if (window) writeJsonFile(boundsPath, window.getNormalBounds());
  });
  window.webContents.setWindowOpenHandler(() => ({ action: "deny" }));
  window.webContents.on("will-navigate", (event) => event.preventDefault());
  void window.loadFile(join(__dirname, "..", "renderer", "index.html"));
}

async function handle(c: Controller, name: string, value: unknown): Promise<void> {
  switch (name) {
    case "setClientId": return c.setClientId(String(value));
    case "login": return c.login();
    case "cancelLogin": return c.cancelLogin();
    case "logout": return c.logout();
    case "refreshRewards": return c.refreshRewards();
    case "setMapping": {
      const mapping = value as { rewardId: string; action: string };
      return c.setMapping(String(mapping.rewardId), String(mapping.action));
    }
    case "testReward": return c.testReward(String(value));
    case "setReplies": return c.setReplies(value === true);
    case "regenerateToken": return c.regenerateToken();
    case "setPort": return c.setPort(Number(value));
    case "copyToken": return clipboard.writeText(c.getState().pairingToken);
    case "copyLog": return clipboard.writeText(c.getState().log.join("\n"));
    case "copyUserCode": return clipboard.writeText(c.getState().loggingIn?.userCode ?? "");
    case "openActivation": {
      const uri = c.getState().loggingIn?.verificationUri;
      if (uri && isTwitchUrl(uri)) await shell.openExternal(uri);
      return;
    }
    case "openConsole": return shell.openExternal("https://dev.twitch.tv/console/apps");
    case "setAutoStart": {
      if (!autoStartAvailable()) throw new Error("Solo funciona con la app instalada en Windows");
      // el nombre es el del valor en el registro; el desinstalador lo borra
      app.setLoginItemSettings({ openAtLogin: value === true, name: "GDTwitch", args: [MINIMIZED_ARG] });
      return publish();
    }
    default: throw new Error("Acción desconocida");
  }
}

async function main(): Promise<void> {
  if (!app.requestSingleInstanceLock()) return app.quit();
  app.on("second-instance", () => {
    if (window?.isMinimized()) window.restore();
    window?.show();
    window?.focus();
  });
  app.on("window-all-closed", () => app.quit());

  await app.whenReady();
  const folder = app.getPath("userData");
  const settingsPath = join(folder, "ajustes.json");
  controller = new Controller({
    fetch: (input, init) => fetch(input, init),
    settings: loadSettings(readJsonFile(settingsPath)),
    saveSettings: (settings) => writeJsonFile(settingsPath, settings),
    tokens: tokenStore(join(folder, "sesion.json")),
    createSocket: (url) => {
      if (new URL(url).hostname !== TWITCH_SOCKET_HOST) throw new Error("Dirección de EventSub inesperada");
      // los tipos del DOM son más estrictos que lo poco que usa EventSub
      return new WebSocket(url) as unknown as SocketLike;
    },
    openUrl: (url) => {
      if (isTwitchUrl(url)) void shell.openExternal(url);
    },
    onChange: publish,
  });

  ipcMain.handle("state", () => viewState(controller!));
  ipcMain.handle("action", async (_event, name: unknown, value: unknown) => {
    try {
      await handle(controller!, String(name), value);
      return "";
    } catch (error) {
      return error instanceof Error ? error.message : String(error);
    }
  });

  createWindow(join(folder, "ventana.json"));
  await controller.start();
}

app.on("will-quit", () => void controller?.stop());
void main();
