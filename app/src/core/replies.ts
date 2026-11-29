/** Limpia un mensaje antes de publicarlo con la cuenta del streamer. */
export function sanitizeReply(text: string): string {
  const clean = text.replace(/[\u0000-\u001f\u007f]+/g, " ").trim().slice(0, 450);
  // nunca se publica algo que Twitch o un bot puedan tomar como comando
  return /^[!/.\\]/.test(clean) ? "" : clean;
}

interface Pending {
  text: string;
  replyTo: string;
}

/** Cola de respuestas con pausa entre mensajes para no pasarse del límite del chat. */
export class ReplyQueue {
  private pending: Pending[] = [];
  private busy = false;

  constructor(
    private readonly send: (text: string, replyTo: string) => Promise<void>,
    private readonly onError: (reason: string) => void,
    private readonly sleep: (ms: number) => Promise<void> = (ms) => new Promise((r) => setTimeout(r, ms)),
    private readonly gapMs = 1600,
  ) {}

  push(text: string, replyTo: string): void {
    const clean = sanitizeReply(text);
    if (!clean) return;
    this.pending.push({ text: clean, replyTo: /^[A-Za-z0-9-]{0,64}$/.test(replyTo) ? replyTo : "" });
    while (this.pending.length > 20) this.pending.shift();
    void this.drain();
  }

  clear(): void {
    this.pending = [];
  }

  private async drain(): Promise<void> {
    if (this.busy) return;
    this.busy = true;
    let next: Pending | undefined;
    while ((next = this.pending.shift())) {
      try {
        await this.send(next.text, next.replyTo);
      } catch (error) {
        this.onError(error instanceof Error ? error.message : String(error));
      }
      await this.sleep(this.gapMs);
    }
    this.busy = false;
  }
}
