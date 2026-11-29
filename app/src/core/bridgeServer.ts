import { createServer, type Server, type Socket } from "node:net";
import { timingSafeEqual } from "node:crypto";
import { decode, encode } from "./protocol";

export interface Redeem {
  id: string;
  login: string;
  displayName: string;
  action: string;
  input: string;
}

export interface BridgeOptions {
  token: () => string;
  /** Canal de la cuenta con la que se inició sesión; undefined si todavía no hay sesión. */
  expectedChannel: () => string | undefined;
  onSay: (text: string, replyTo: string) => void;
  onStatus: (channel: string | undefined) => void;
  now?: () => number;
  helloTimeoutMs?: number;
  idleTimeoutMs?: number;
}

const MAX_LINE = 4096;
const MAX_HELLO = 256;
const MAX_WAITING = 50;
const WAITING_TTL_MS = 5 * 60_000;

/** Servidor local al que se conecta el mod. Solo escucha en 127.0.0.1. */
export class BridgeServer {
  private server: Server | undefined;
  private readonly sockets = new Set<Socket>();
  private active: { socket: Socket; channel: string } | undefined;
  private waiting: { line: string; at: number }[] = [];

  constructor(private readonly options: BridgeOptions) {}

  listen(port: number): Promise<number> {
    return new Promise((resolve, reject) => {
      const server = createServer((socket) => this.accept(socket));
      server.once("error", reject);
      server.listen(port, "127.0.0.1", () => {
        server.off("error", reject);
        server.on("error", () => {});
        this.server = server;
        const address = server.address();
        resolve(typeof address === "object" && address ? address.port : port);
      });
    });
  }

  close(): Promise<void> {
    for (const socket of this.sockets) socket.destroy();
    this.sockets.clear();
    this.setActive(undefined);
    const server = this.server;
    this.server = undefined;
    return new Promise((resolve) => (server ? server.close(() => resolve()) : resolve()));
  }

  get channel(): string | undefined {
    return this.active?.channel;
  }

  /** Corta el juego conectado, por ejemplo si cambió el código o la cuenta. */
  disconnect(): void {
    this.active?.socket.destroy();
    this.setActive(undefined);
  }

  /** Devuelve "sent" si salió al juego, o "waiting" si queda guardado hasta que se conecte. */
  sendRedeem(redeem: Redeem): "sent" | "waiting" {
    const line = encode(["REDEEM", redeem.id, redeem.login, redeem.displayName, redeem.action, redeem.input.slice(0, 500)]);
    if (this.active) {
      this.active.socket.write(line + "\n");
      return "sent";
    }
    this.waiting.push({ line, at: this.now() });
    if (this.waiting.length > MAX_WAITING) this.waiting.shift();
    return "waiting";
  }

  private now(): number {
    return (this.options.now ?? Date.now)();
  }

  private setActive(next: { socket: Socket; channel: string } | undefined): void {
    if (this.active === next) return;
    this.active = next;
    this.options.onStatus(next?.channel);
  }

  private tokenMatches(candidate: string): boolean {
    const expected = Buffer.from(this.options.token());
    const given = Buffer.from(candidate);
    return expected.length > 0 && expected.length === given.length && timingSafeEqual(expected, given);
  }

  private accept(socket: Socket): void {
    this.sockets.add(socket);
    socket.setEncoding("utf8");
    let buffer = "";
    let authorized = false;
    const helloTimer = setTimeout(() => socket.destroy(), this.options.helloTimeoutMs ?? 5000);

    socket.on("error", () => socket.destroy());
    socket.on("close", () => {
      clearTimeout(helloTimer);
      this.sockets.delete(socket);
      if (this.active?.socket === socket) this.setActive(undefined);
    });
    socket.on("timeout", () => socket.destroy());

    socket.on("data", (chunk: string) => {
      if (socket.destroyed || socket.writableEnded) return;
      buffer += chunk;
      if (buffer.length > (authorized ? MAX_LINE * 4 : MAX_HELLO)) return void socket.destroy();
      let end: number;
      while ((end = buffer.indexOf("\n")) >= 0) {
        const line = buffer.slice(0, end).replace(/\r$/, "");
        buffer = buffer.slice(end + 1);
        if (line.length > MAX_LINE) return void socket.destroy();
        const fields = decode(line);
        if (!authorized) {
          // Cualquier otra cosa (por ejemplo un navegador mandando HTTP) se corta sin responder
          if (fields[0] !== "HELLO" || fields.length < 4) return void socket.destroy();
          const [, token = "", version, channel = ""] = fields;
          const expected = this.options.expectedChannel();
          if (version !== "1" || !this.tokenMatches(token) || (expected !== undefined && channel !== expected)) {
            socket.end("DENY\n");
            return;
          }
          authorized = true;
          clearTimeout(helloTimer);
          socket.setTimeout(this.options.idleTimeoutMs ?? 40_000);
          this.active?.socket.destroy();
          socket.write("OK\n");
          this.setActive({ socket, channel });
          this.flush(socket);
        } else if (fields[0] === "PING") {
          socket.write("PONG\n");
        } else if (fields[0] === "SAY" && fields.length >= 3 && this.active?.socket === socket) {
          this.options.onSay(fields[1] ?? "", fields[2] ?? "");
        }
      }
    });
  }

  private flush(socket: Socket): void {
    const fresh = this.waiting.filter((w) => this.now() - w.at < WAITING_TTL_MS);
    this.waiting = [];
    for (const item of fresh) socket.write(item.line + "\n");
  }
}
