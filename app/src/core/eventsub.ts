import { REDEMPTION_EVENT, TwitchError } from "./twitch";

export const EVENTSUB_URL = "wss://eventsub.wss.twitch.tv/ws";

export interface SocketLike {
  onmessage: ((event: { data: unknown }) => void) | null;
  onclose: ((event: { code?: number }) => void) | null;
  onerror: ((event: unknown) => void) | null;
  close(): void;
}

export interface RedemptionEvent {
  id: string;
  userLogin: string;
  userName: string;
  input: string;
  rewardId: string;
  rewardTitle: string;
}

export interface Timers {
  set: (run: () => void, ms: number) => unknown;
  clear: (handle: unknown) => void;
}

export interface EventSubOptions {
  createSocket: (url: string) => SocketLike;
  subscribe: (sessionId: string) => Promise<void>;
  onRedemption: (event: RedemptionEvent) => void;
  onStatus: (status: string, ok: boolean) => void;
  timers?: Timers;
}

const BACKOFF_MS = [1000, 2000, 5000, 10_000, 30_000];

/** Conexión de EventSub por WebSocket para recibir los canjes de puntos. */
export class EventSub {
  private current: SocketLike | undefined;
  private incoming: SocketLike | undefined;
  private running = false;
  private attempts = 0;
  private keepaliveMs = 15_000;
  private watchdog: unknown;
  private retry: unknown;
  private readonly seen = new Set<string>();
  private readonly timers: Timers;

  constructor(private readonly options: EventSubOptions) {
    this.timers = options.timers ?? {
      set: (run, ms) => setTimeout(run, ms),
      clear: (handle) => clearTimeout(handle as NodeJS.Timeout),
    };
  }

  start(): void {
    this.stop();
    this.running = true;
    this.attempts = 0;
    this.open();
  }

  stop(): void {
    this.running = false;
    this.timers.clear(this.watchdog);
    this.timers.clear(this.retry);
    this.drop(this.incoming);
    this.drop(this.current);
    this.incoming = this.current = undefined;
  }

  private drop(socket: SocketLike | undefined): void {
    if (!socket) return;
    socket.onmessage = socket.onclose = socket.onerror = null;
    try {
      socket.close();
    } catch {
      // ya estaba cerrado
    }
  }

  private open(): void {
    this.options.onStatus("Conectando con Twitch...", false);
    this.current = this.attach(EVENTSUB_URL, false);
    // si ni siquiera llega la bienvenida, se reintenta
    this.arm(15_000);
  }

  private attach(url: string, isMigration: boolean): SocketLike {
    const socket = this.options.createSocket(url);
    socket.onmessage = (event) => this.handle(socket, String(event.data), isMigration);
    socket.onerror = () => {};
    socket.onclose = (event) => {
      if (socket === this.incoming) this.incoming = undefined;
      else if (socket === this.current && !this.incoming) this.reconnect(`se cortó (${event.code ?? "?"})`);
    };
    return socket;
  }

  private arm(ms: number): void {
    this.timers.clear(this.watchdog);
    this.watchdog = this.timers.set(() => this.reconnect("Twitch dejó de responder"), ms);
  }

  private reconnect(reason: string): void {
    if (!this.running) return;
    this.timers.clear(this.watchdog);
    this.timers.clear(this.retry);
    this.drop(this.incoming);
    this.drop(this.current);
    this.incoming = this.current = undefined;
    const delay = BACKOFF_MS[Math.min(this.attempts++, BACKOFF_MS.length - 1)]!;
    this.options.onStatus(`Canjes: ${reason}. Reintentando...`, false);
    this.retry = this.timers.set(() => this.open(), delay);
  }

  private fail(message: string): void {
    this.stop();
    this.options.onStatus(message, false);
  }

  private handle(socket: SocketLike, raw: string, isMigration: boolean): void {
    let message: any;
    try {
      message = JSON.parse(raw);
    } catch {
      return;
    }
    const type = message?.metadata?.message_type;
    if (socket === this.current || type === "session_welcome") this.arm(this.keepaliveMs);

    if (type === "session_welcome") {
      const session = message.payload?.session;
      this.keepaliveMs = (Number(session?.keepalive_timeout_seconds ?? 10) + 5) * 1000;
      this.arm(this.keepaliveMs);
      if (isMigration && socket === this.incoming) {
        // las suscripciones pasan solas a la conexión nueva
        this.drop(this.current);
        this.current = socket;
        this.incoming = undefined;
        this.options.onStatus("Escuchando canjes", true);
        return;
      }
      this.options.subscribe(String(session?.id)).then(
        () => {
          if (socket !== this.current) return;
          this.attempts = 0;
          this.options.onStatus("Escuchando canjes", true);
        },
        (error) => {
          if (socket !== this.current) return;
          const reason = error instanceof Error ? error.message : String(error);
          // sin permiso (por ejemplo, canal que no es Afiliado) no tiene sentido insistir
          if (error instanceof TwitchError && (error.status === 401 || error.status === 403)) {
            this.fail(`Twitch no permite escuchar canjes: ${reason}`);
          } else {
            this.reconnect(reason);
          }
        },
      );
    } else if (type === "session_reconnect") {
      const url = String(message.payload?.session?.reconnect_url ?? "");
      if (url.startsWith("wss://") && !this.incoming) this.incoming = this.attach(url, true);
    } else if (type === "revocation") {
      this.fail(`Twitch canceló la suscripción (${message.payload?.subscription?.status ?? "sin detalle"})`);
    } else if (type === "notification") {
      const messageId = String(message.metadata.message_id);
      if (this.seen.has(messageId)) return;
      this.seen.add(messageId);
      if (this.seen.size > 500) this.seen.delete(this.seen.values().next().value!);
      if (message.metadata.subscription_type !== REDEMPTION_EVENT) return;
      const event = message.payload?.event;
      if (!event?.reward?.id) return;
      this.options.onRedemption({
        id: String(event.id),
        userLogin: String(event.user_login),
        userName: String(event.user_name),
        input: String(event.user_input ?? ""),
        rewardId: String(event.reward.id),
        rewardTitle: String(event.reward.title ?? ""),
      });
    }
  }
}
