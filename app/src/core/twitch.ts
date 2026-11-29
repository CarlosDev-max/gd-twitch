// Llamadas HTTP a Twitch. `fetch` se inyecta para poder probarlas sin red.

export type Fetch = typeof fetch;

export const SCOPES = ["channel:read:redemptions", "user:write:chat"];
export const REDEMPTION_EVENT = "channel.channel_points_custom_reward_redemption.add";

export class TwitchError extends Error {
  constructor(
    readonly status: number,
    message: string,
  ) {
    super(message);
  }
}

export interface Tokens {
  accessToken: string;
  refreshToken: string;
  /** Momento (ms) en que vence el token de acceso */
  expiresAt: number;
}

export interface DeviceCode {
  deviceCode: string;
  userCode: string;
  verificationUri: string;
  expiresIn: number;
  interval: number;
}

export interface Identity {
  userId: string;
  login: string;
  scopes: string[];
}

export interface Reward {
  id: string;
  title: string;
  cost: number;
  needsInput: boolean;
}

type Json = Record<string, any>;

async function readJson(response: Response): Promise<Json> {
  const body = (await response.json().catch(() => ({}))) as Json;
  if (!response.ok) throw new TwitchError(response.status, String(body.message ?? `HTTP ${response.status}`));
  return body;
}

function form(fields: Record<string, string>): RequestInit {
  return {
    method: "POST",
    headers: { "Content-Type": "application/x-www-form-urlencoded" },
    body: new URLSearchParams(fields).toString(),
    signal: AbortSignal.timeout(15_000),
  };
}

function toTokens(body: Json, now: number): Tokens {
  if (typeof body.access_token !== "string" || typeof body.refresh_token !== "string") {
    throw new TwitchError(502, "Twitch devolvió una respuesta sin tokens");
  }
  return {
    accessToken: body.access_token,
    refreshToken: body.refresh_token,
    expiresAt: now + Number(body.expires_in ?? 0) * 1000,
  };
}

export async function startDeviceFlow(fetch: Fetch, clientId: string): Promise<DeviceCode> {
  const body = await readJson(
    await fetch("https://id.twitch.tv/oauth2/device", form({ client_id: clientId, scopes: SCOPES.join(" ") })),
  );
  return {
    deviceCode: String(body.device_code),
    userCode: String(body.user_code),
    verificationUri: String(body.verification_uri),
    expiresIn: Number(body.expires_in),
    interval: Number(body.interval) || 5,
  };
}

export interface PollClock {
  now: () => number;
  sleep: (ms: number) => Promise<void>;
}

/** Espera a que el usuario autorice el código en su navegador. */
export async function pollDeviceFlow(
  fetch: Fetch,
  clientId: string,
  device: DeviceCode,
  clock: PollClock,
  cancelled: () => boolean,
): Promise<Tokens> {
  const deadline = clock.now() + device.expiresIn * 1000;
  let interval = device.interval * 1000;
  while (clock.now() < deadline) {
    await clock.sleep(interval);
    if (cancelled()) throw new TwitchError(0, "Inicio de sesión cancelado");
    try {
      const response = await fetch(
        "https://id.twitch.tv/oauth2/token",
        form({
          client_id: clientId,
          scopes: SCOPES.join(" "),
          device_code: device.deviceCode,
          grant_type: "urn:ietf:params:oauth:grant-type:device_code",
        }),
      );
      return toTokens(await readJson(response), clock.now());
    } catch (error) {
      if (!(error instanceof TwitchError)) continue; // corte de red: se reintenta
      if (error.message === "slow_down") interval += 5000;
      else if (error.message !== "authorization_pending") throw error;
    }
  }
  throw new TwitchError(0, "El código venció. Probá de nuevo.");
}

export async function refreshTokens(fetch: Fetch, clientId: string, refreshToken: string, now: number): Promise<Tokens> {
  const response = await fetch(
    "https://id.twitch.tv/oauth2/token",
    form({ client_id: clientId, grant_type: "refresh_token", refresh_token: refreshToken }),
  );
  return toTokens(await readJson(response), now);
}

export async function validateToken(fetch: Fetch, accessToken: string): Promise<Identity> {
  const body = await readJson(
    await fetch("https://id.twitch.tv/oauth2/validate", {
      headers: { Authorization: `OAuth ${accessToken}` },
      signal: AbortSignal.timeout(15_000),
    }),
  );
  return { userId: String(body.user_id), login: String(body.login), scopes: body.scopes ?? [] };
}

export async function revokeToken(fetch: Fetch, clientId: string, token: string): Promise<void> {
  await fetch("https://id.twitch.tv/oauth2/revoke", form({ client_id: clientId, token }));
}

async function helix(fetch: Fetch, clientId: string, token: string, path: string, body?: Json): Promise<Json> {
  const response = await fetch(`https://api.twitch.tv/helix/${path}`, {
    method: body ? "POST" : "GET",
    headers: {
      Authorization: `Bearer ${token}`,
      "Client-Id": clientId,
      ...(body ? { "Content-Type": "application/json" } : {}),
    },
    body: body ? JSON.stringify(body) : undefined,
    signal: AbortSignal.timeout(15_000),
  });
  return readJson(response);
}

export async function getRewards(fetch: Fetch, clientId: string, token: string, userId: string): Promise<Reward[]> {
  const body = await helix(fetch, clientId, token, `channel_points/custom_rewards?broadcaster_id=${encodeURIComponent(userId)}`);
  return ((body.data ?? []) as Json[]).map((r) => ({
    id: String(r.id),
    title: String(r.title),
    cost: Number(r.cost),
    needsInput: Boolean(r.is_user_input_required),
  }));
}

export async function subscribeRedemptions(
  fetch: Fetch,
  clientId: string,
  token: string,
  userId: string,
  sessionId: string,
): Promise<void> {
  await helix(fetch, clientId, token, "eventsub/subscriptions", {
    type: REDEMPTION_EVENT,
    version: "1",
    condition: { broadcaster_user_id: userId },
    transport: { method: "websocket", session_id: sessionId },
  });
}

export async function sendChatMessage(
  fetch: Fetch,
  clientId: string,
  token: string,
  userId: string,
  message: string,
  replyTo: string,
): Promise<void> {
  const body = await helix(fetch, clientId, token, "chat/messages", {
    broadcaster_id: userId,
    sender_id: userId,
    message,
    ...(replyTo ? { reply_parent_message_id: replyTo } : {}),
  });
  const result = (body.data ?? [])[0];
  if (result && result.is_sent === false) {
    throw new TwitchError(200, String(result.drop_reason?.message ?? "Twitch no publicó el mensaje"));
  }
}
