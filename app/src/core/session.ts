import { type Fetch, type Identity, type Tokens, TwitchError, refreshTokens, validateToken } from "./twitch";

export interface TokenStore {
  load(): Tokens | undefined;
  save(tokens: Tokens | undefined): void;
}

/**
 * Mantiene vivo el inicio de sesión. Los tokens de renovación de Twitch sirven una sola vez,
 * así que nunca puede haber dos renovaciones a la vez y el token nuevo se guarda enseguida.
 */
export class Session {
  identity: Identity | undefined;
  private tokens: Tokens | undefined;
  private refreshing: Promise<Tokens> | undefined;
  private generation = 0;

  constructor(
    private readonly fetch: Fetch,
    private readonly clientId: () => string,
    private readonly store: TokenStore,
    private readonly onExpired: () => void,
    private readonly now: () => number = Date.now,
  ) {
    this.tokens = store.load();
  }

  get hasTokens(): boolean {
    return this.tokens !== undefined;
  }

  adopt(tokens: Tokens): void {
    this.generation++;
    this.tokens = tokens;
    this.identity = undefined;
    this.store.save(tokens);
  }

  clear(): void {
    this.generation++;
    this.tokens = undefined;
    this.identity = undefined;
    this.store.save(undefined);
  }

  currentRefreshToken(): string | undefined {
    return this.tokens?.refreshToken;
  }

  async accessToken(): Promise<string> {
    if (!this.tokens) throw new TwitchError(401, "No iniciaste sesión");
    if (this.tokens.expiresAt - this.now() < 60_000) return (await this.refresh()).accessToken;
    return this.tokens.accessToken;
  }

  refresh(): Promise<Tokens> {
    if (this.refreshing) return this.refreshing;
    const current = this.tokens;
    if (!current) return Promise.reject(new TwitchError(401, "No iniciaste sesión"));
    const generation = this.generation;
    this.refreshing = refreshTokens(this.fetch, this.clientId(), current.refreshToken, this.now())
      .then((next) => {
        if (generation !== this.generation) throw new TwitchError(401, "La sesión cambió");
        this.tokens = next;
        this.store.save(next);
        return next;
      })
      .catch((error) => {
        // Solo un rechazo de Twitch cierra la sesión; un corte de internet no
        if (generation === this.generation && error instanceof TwitchError && (error.status === 400 || error.status === 401)) {
          this.clear();
          this.onExpired();
        }
        throw error;
      })
      .finally(() => {
        this.refreshing = undefined;
      });
    return this.refreshing;
  }

  /** Ejecuta una llamada y, si Twitch rechaza el token, lo renueva y reintenta una vez. */
  async call<T>(run: (accessToken: string) => Promise<T>): Promise<T> {
    const token = await this.accessToken();
    try {
      return await run(token);
    } catch (error) {
      if (!(error instanceof TwitchError) || error.status !== 401) throw error;
      return run((await this.refresh()).accessToken);
    }
  }

  /** Twitch pide validar al abrir la app y cada hora. */
  async validate(): Promise<Identity> {
    const identity = await this.call((token) => validateToken(this.fetch, token));
    this.identity = identity;
    return identity;
  }
}
