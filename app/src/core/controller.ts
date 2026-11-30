import { randomBytes } from "node:crypto";
import { ACTIONS, isAction } from "./actions";
import { BridgeServer } from "./bridgeServer";
import { EventSub, type EventSubOptions, type RedemptionEvent } from "./eventsub";
import { ReplyQueue } from "./replies";
import { Session, type TokenStore } from "./session";
import {
  type Fetch,
  type Reward,
  SCOPES,
  TwitchError,
  getRewards,
  pollDeviceFlow,
  revokeToken,
  sendChatMessage,
  startDeviceFlow,
  subscribeRedemptions,
} from "./twitch";

export interface Settings {
  clientId: string;
  pairingToken: string;
  port: number;
  repliesEnabled: boolean;
  mappings: Record<string, string>;
}

export const DEFAULT_PORT = 47832;

/** Usuario de mentira de los botones de prueba (el de la app y "Pedido de prueba" del mod). */
const TEST_LOGIN = "prueba";

export function newPairingToken(): string {
  return randomBytes(16).toString("hex");
}

/** Completa y corrige lo que se haya leído del disco. */
export function loadSettings(raw: unknown): Settings {
  const data = (raw && typeof raw === "object" ? raw : {}) as Partial<Settings>;
  const mappings: Record<string, string> = {};
  for (const [id, action] of Object.entries(data.mappings ?? {})) {
    if (isAction(action)) mappings[id] = action;
  }
  return {
    clientId: typeof data.clientId === "string" ? data.clientId : "",
    pairingToken: /^[0-9a-f]{32}$/.test(data.pairingToken ?? "") ? data.pairingToken! : newPairingToken(),
    port: validPort(data.port) ? data.port : DEFAULT_PORT,
    repliesEnabled: data.repliesEnabled !== false,
    mappings,
  };
}

function validPort(port: unknown): port is number {
  return typeof port === "number" && Number.isInteger(port) && port >= 1024 && port <= 65535;
}

export interface AppState {
  clientId: string;
  login: string | undefined;
  loggingIn: { userCode: string; verificationUri: string } | undefined;
  loggedIn: boolean;
  rewards: Reward[];
  rewardsError: string;
  mappings: Record<string, string>;
  actions: typeof ACTIONS;
  repliesEnabled: boolean;
  port: number;
  pairingToken: string;
  bridgeError: string;
  gameChannel: string | undefined;
  eventsStatus: string;
  eventsOk: boolean;
  log: string[];
}

export interface ControllerDeps {
  fetch: Fetch;
  settings: Settings;
  saveSettings: (settings: Settings) => void;
  tokens: TokenStore;
  createSocket: EventSubOptions["createSocket"];
  openUrl: (url: string) => void;
  onChange: () => void;
  sleep?: (ms: number) => Promise<void>;
}

const message = (error: unknown) => (error instanceof Error ? error.message : String(error));

export class Controller {
  private readonly session: Session;
  private readonly bridge: BridgeServer;
  private readonly events: EventSub;
  private readonly replies: ReplyQueue;
  private rewards: Reward[] = [];
  private rewardsError = "";
  private bridgeError = "";
  private eventsStatus = "Iniciá sesión para recibir canjes";
  private eventsOk = false;
  private loggingIn: AppState["loggingIn"];
  private loginAttempt = 0;
  private log: string[] = [];
  private hourly: ReturnType<typeof setInterval> | undefined;
  private readonly sleep: (ms: number) => Promise<void>;

  constructor(private readonly deps: ControllerDeps) {
    const settings = deps.settings;
    this.sleep = deps.sleep ?? ((ms) => new Promise((r) => setTimeout(r, ms)));
    this.session = new Session(
      deps.fetch,
      () => settings.clientId,
      deps.tokens,
      () => {
        this.stopTwitch();
        this.note("La sesión de Twitch venció. Iniciá sesión de nuevo.");
      },
    );
    this.bridge = new BridgeServer({
      token: () => settings.pairingToken,
      expectedChannel: () => this.session.identity?.login,
      onSay: (text, replyTo) => {
        // existe una cuenta real con ese nombre: las respuestas de prueba se quedan en el registro
        if (text.startsWith(`@${TEST_LOGIN} `)) return this.note(`Respuesta de prueba (no se publica): ${text}`);
        if (settings.repliesEnabled && this.session.identity) this.replies.push(text, replyTo);
      },
      onStatus: (channel) => this.note(channel ? `El juego se conectó (#${channel})` : "El juego se desconectó"),
    });
    this.events = new EventSub({
      createSocket: deps.createSocket,
      subscribe: async (sessionId) => {
        const userId = this.requireUserId();
        await this.session.call((token) => subscribeRedemptions(deps.fetch, settings.clientId, token, userId, sessionId));
      },
      onRedemption: (event) => this.redeem(event),
      onStatus: (status, ok) => {
        this.eventsStatus = status;
        this.eventsOk = ok;
        this.deps.onChange();
      },
    });
    this.replies = new ReplyQueue(
      async (text, replyTo) => {
        const userId = this.requireUserId();
        await this.session.call((token) =>
          sendChatMessage(deps.fetch, settings.clientId, token, userId, text, replyTo),
        );
      },
      (reason) => this.note(`No se pudo responder en el chat: ${reason}`),
      this.sleep,
    );
  }

  async start(): Promise<void> {
    this.deps.saveSettings(this.deps.settings);
    await this.listen();
    if (this.session.hasTokens && this.deps.settings.clientId) await this.connectTwitch();
    this.hourly = setInterval(() => {
      if (this.session.identity) this.session.validate().catch((e) => this.note(`No se pudo validar la sesión: ${message(e)}`));
      else if (this.session.hasTokens) void this.connectTwitch();
    }, 60 * 60_000);
  }

  async stop(): Promise<void> {
    clearInterval(this.hourly);
    this.loginAttempt++;
    this.stopTwitch();
    await this.bridge.close();
  }

  getState(): AppState {
    const s = this.deps.settings;
    return {
      clientId: s.clientId,
      login: this.session.identity?.login,
      loggingIn: this.loggingIn,
      loggedIn: this.session.hasTokens,
      rewards: this.rewards,
      rewardsError: this.rewardsError,
      mappings: s.mappings,
      actions: ACTIONS,
      repliesEnabled: s.repliesEnabled,
      port: s.port,
      pairingToken: s.pairingToken,
      bridgeError: this.bridgeError,
      gameChannel: this.bridge.channel,
      eventsStatus: this.eventsStatus,
      eventsOk: this.eventsOk,
      log: this.log,
    };
  }

  setClientId(value: string): void {
    const clientId = value.trim();
    if (!/^[a-z0-9]{10,64}$/i.test(clientId)) throw new Error("Ese Client ID no parece válido");
    if (this.session.hasTokens && clientId !== this.deps.settings.clientId) throw new Error("Primero cerrá la sesión");
    this.deps.settings.clientId = clientId;
    this.save();
  }

  /** Empieza el inicio de sesión con código; termina cuando el usuario autoriza en el navegador. */
  async login(): Promise<void> {
    const { clientId } = this.deps.settings;
    if (!clientId) throw new Error("Primero pegá el Client ID");
    const attempt = ++this.loginAttempt;
    const device = await startDeviceFlow(this.deps.fetch, clientId);
    if (attempt !== this.loginAttempt) return;
    this.loggingIn = { userCode: device.userCode, verificationUri: device.verificationUri };
    this.deps.onChange();
    this.deps.openUrl(device.verificationUri);
    try {
      const tokens = await pollDeviceFlow(
        this.deps.fetch,
        clientId,
        device,
        { now: Date.now, sleep: this.sleep },
        () => attempt !== this.loginAttempt,
      );
      if (attempt !== this.loginAttempt) return;
      this.session.adopt(tokens);
    } catch (error) {
      if (attempt !== this.loginAttempt) return;
      throw error;
    } finally {
      if (attempt === this.loginAttempt) this.loggingIn = undefined;
      this.deps.onChange();
    }
    await this.connectTwitch();
  }

  cancelLogin(): void {
    this.loginAttempt++;
    this.loggingIn = undefined;
    this.deps.onChange();
  }

  async logout(): Promise<void> {
    const token = this.session.currentRefreshToken() ? await this.session.accessToken().catch(() => undefined) : undefined;
    this.stopTwitch();
    this.session.clear();
    this.note("Sesión cerrada");
    if (token) await revokeToken(this.deps.fetch, this.deps.settings.clientId, token).catch(() => {});
  }

  async refreshRewards(): Promise<void> {
    if (!this.session.identity) return this.connectTwitch();
    const userId = this.requireUserId();
    try {
      this.rewards = await this.session.call((token) =>
        getRewards(this.deps.fetch, this.deps.settings.clientId, token, userId),
      );
      this.rewardsError = "";
    } catch (error) {
      this.rewards = [];
      this.rewardsError =
        error instanceof TwitchError && error.status === 403
          ? `Twitch no deja leer las recompensas (hace falta ser Afiliado o Partner): ${error.message}`
          : `No se pudieron leer las recompensas: ${message(error)}`;
    }
    this.deps.onChange();
  }

  setMapping(rewardId: string, action: string): void {
    if (!this.rewards.some((r) => r.id === rewardId) || !isAction(action)) throw new Error("Opción inválida");
    if (action === "ignore") delete this.deps.settings.mappings[rewardId];
    else this.deps.settings.mappings[rewardId] = action;
    this.save();
  }

  /** Manda al juego un canje de mentira, para probar una recompensa sin gastar puntos. */
  testReward(rewardId: string): void {
    const reward = this.rewards.find((r) => r.id === rewardId);
    const action = this.deps.settings.mappings[rewardId];
    if (!reward || !action) throw new Error("Primero elegí qué hace esa recompensa");
    // sin juego no se manda: quedaría en espera y aparecería de sorpresa más tarde
    if (!this.bridge.channel) throw new Error("El juego no está conectado");
    this.bridge.sendRedeem({
      id: `prueba-${randomBytes(6).toString("hex")}`,
      login: TEST_LOGIN,
      displayName: "Prueba",
      action,
      input: action === "request" ? "128" : action === "effect:viewer" ? "azar" : "",
    });
    this.note(`Prueba enviada: "${reward.title}"`);
  }

  setReplies(enabled: boolean): void {
    this.deps.settings.repliesEnabled = enabled;
    if (!enabled) this.replies.clear();
    this.save();
  }

  regenerateToken(): void {
    this.deps.settings.pairingToken = newPairingToken();
    this.bridge.disconnect();
    this.save();
  }

  async setPort(port: number): Promise<void> {
    if (!validPort(port)) throw new Error("El puerto tiene que estar entre 1024 y 65535");
    this.deps.settings.port = port;
    this.save();
    await this.bridge.close();
    await this.listen();
  }

  private async listen(): Promise<void> {
    try {
      await this.bridge.listen(this.deps.settings.port);
      this.bridgeError = "";
    } catch (error) {
      this.bridgeError = `No se pudo abrir el puerto ${this.deps.settings.port}: ${message(error)}`;
    }
    this.deps.onChange();
  }

  private async connectTwitch(): Promise<void> {
    try {
      const identity = await this.session.validate();
      const missing = SCOPES.filter((scope) => !identity.scopes.includes(scope));
      if (missing.length) {
        this.session.clear();
        throw new Error(`Faltan permisos (${missing.join(", ")}). Iniciá sesión de nuevo.`);
      }
      // si el juego conectado es de otro canal, se lo corta
      if (this.bridge.channel && this.bridge.channel !== identity.login) this.bridge.disconnect();
      this.note(`Sesión iniciada como ${identity.login}`);
    } catch (error) {
      this.eventsStatus = `No se pudo conectar con Twitch: ${message(error)}`;
      this.eventsOk = false;
      this.note(this.eventsStatus);
      return;
    }
    await this.refreshRewards();
    if (this.session.identity) this.events.start();
  }

  private stopTwitch(): void {
    this.events.stop();
    this.replies.clear();
    this.rewards = [];
    this.rewardsError = "";
    this.eventsStatus = "Iniciá sesión para recibir canjes";
    this.eventsOk = false;
    this.deps.onChange();
  }

  private requireUserId(): string {
    const userId = this.session.identity?.userId;
    if (!userId) throw new TwitchError(401, "No iniciaste sesión");
    return userId;
  }

  private redeem(event: RedemptionEvent): void {
    const action = this.deps.settings.mappings[event.rewardId];
    if (!action) return;
    const result = this.bridge.sendRedeem({
      id: event.id,
      login: event.userLogin,
      displayName: event.userName,
      action,
      input: event.input,
    });
    this.note(
      `${event.userName} canjeó "${event.rewardTitle}"` +
        (result === "sent" ? "" : " (el juego no está conectado; queda guardado 5 minutos)"),
    );
  }

  private save(): void {
    this.deps.saveSettings(this.deps.settings);
    this.deps.onChange();
  }

  private note(text: string): void {
    const time = new Date().toLocaleTimeString("es-AR", { hour12: false });
    this.log = [...this.log, `${time}  ${text}`].slice(-100);
    this.deps.onChange();
  }
}
