import { test } from "node:test";
import assert from "node:assert/strict";
import { connect, type Socket } from "node:net";
import { mkdtempSync, readFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

import { BridgeServer } from "../src/core/bridgeServer";
import { EventSub, type SocketLike } from "../src/core/eventsub";
import { ReplyQueue, sanitizeReply } from "../src/core/replies";
import { Session } from "../src/core/session";
import { Controller, loadSettings } from "../src/core/controller";
import { restoreBounds } from "../src/core/windowState";
import { decode, encode } from "../src/core/protocol";
import { type Fetch, type Tokens, TwitchError, pollDeviceFlow, sendChatMessage } from "../src/core/twitch";
import { readJsonFile, writeJsonFile } from "../src/main/store";

const TOKEN = "0123456789abcdef0123456789abcdef";
const wait = (ms: number) => new Promise((r) => setTimeout(r, ms));

async function until(check: () => boolean, what: string): Promise<void> {
  for (let i = 0; i < 200; i++) {
    if (check()) return;
    await wait(10);
  }
  assert.fail(`no pasó: ${what}`);
}

function reply(status: number, body: unknown): Response {
  return new Response(JSON.stringify(body), { status, headers: { "Content-Type": "application/json" } });
}

function client(port: number) {
  const socket: Socket = connect(port, "127.0.0.1");
  const result = { socket, text: "", closed: false };
  socket.setEncoding("utf8");
  socket.on("data", (d: string) => (result.text += d));
  socket.on("error", () => {});
  socket.on("close", () => (result.closed = true));
  return result;
}

test("protocolo: un campo no puede inyectar líneas ni campos", () => {
  const line = encode(["REDEEM", "a\tb\r\nOK"]);
  assert.equal(line, "REDEEM\ta b  OK");
  assert.deepEqual(decode(line), ["REDEEM", "a b  OK"]);
});

test("puente: código, canal, ping, respuestas y canjes pendientes", async () => {
  const said: string[][] = [];
  const bridge = new BridgeServer({
    token: () => TOKEN,
    expectedChannel: () => "carlos",
    onSay: (text, to) => said.push([text, to]),
    onStatus: () => {},
  });
  const port = await bridge.listen(0);
  try {
    // llega antes de que el juego se conecte: queda guardado
    assert.equal(bridge.sendRedeem({ id: "r1", login: "ana", displayName: "Ana", action: "request", input: "128" }), "waiting");

    for (const bad of [
      `HELLO\t${"f".repeat(32)}\t1\tcarlos\n`,
      `HELLO\t${TOKEN}\t1\totro\n`,
      `HELLO\t${TOKEN}\t2\tcarlos\n`,
    ]) {
      const c = client(port);
      c.socket.write(bad);
      await until(() => c.closed, "corte tras HELLO inválido");
      assert.equal(c.text, "DENY\n");
    }
    for (const bad of ["GET / HTTP/1.1\r\nHost: x\r\n\r\n", "SAY\thola\t\n", "x".repeat(1000)]) {
      const c = client(port);
      c.socket.write(bad);
      await until(() => c.closed, "corte sin respuesta");
      assert.equal(c.text, "");
    }
    assert.equal(said.length, 0);

    const game = client(port);
    game.socket.write(`HELLO\t${TOKEN}\t1\tcarlos\n`);
    await until(() => game.text.includes("REDEEM"), "canje guardado");
    assert.equal(game.text, "OK\nREDEEM\tr1\tana\tAna\trequest\t128\n");
    assert.equal(bridge.channel, "carlos");
    game.socket.write("PING\nSAY\t@ana listo\tabc\n");
    await until(() => said.length === 1 && game.text.includes("PONG"), "ping y say");
    assert.deepEqual(said[0], ["@ana listo", "abc"]);
    assert.equal(bridge.sendRedeem({ id: "r2", login: "b", displayName: "B", action: "effect:dark", input: "" }), "sent");

    bridge.disconnect();
    await until(() => game.closed, "desconexión");
    assert.equal(bridge.channel, undefined);
  } finally {
    await bridge.close();
  }
});

test("puente: los canjes viejos no se entregan y un HELLO lento se corta", async () => {
  let now = 0;
  const bridge = new BridgeServer({
    token: () => TOKEN, expectedChannel: () => undefined, onSay: () => {}, onStatus: () => {},
    now: () => now, helloTimeoutMs: 50,
  });
  const port = await bridge.listen(0);
  try {
    bridge.sendRedeem({ id: "viejo", login: "a", displayName: "A", action: "request", input: "1" });
    now = 6 * 60_000;
    const game = client(port);
    game.socket.write(`HELLO\t${TOKEN}\t1\tcualquiera\n`);
    await until(() => game.text.includes("OK"), "ok");
    await wait(30);
    assert.equal(game.text, "OK\n");
    const mute = client(port);
    await until(() => mute.closed, "timeout de HELLO");
  } finally {
    await bridge.close();
  }
});

test("respuestas: nunca salen comandos y se respeta la pausa", async () => {
  for (const bad of ["/ban alguien", "!reqclear", ".timeout x", "  /me hola", "\n/ban x"]) assert.equal(sanitizeReply(bad), "");
  assert.equal(sanitizeReply("hola\r\n/ban x"), "hola /ban x");
  assert.equal(sanitizeReply("a".repeat(600)).length, 450);

  const sent: string[][] = [];
  const sleeps: number[] = [];
  const queue = new ReplyQueue(async (t, r) => void sent.push([t, r]), () => {}, async (ms) => void sleeps.push(ms));
  queue.push("uno", "id-1");
  queue.push("dos", "no valido\t");
  await until(() => sent.length === 2, "dos envíos");
  assert.deepEqual(sent, [["uno", "id-1"], ["dos", ""]]);
  assert.ok(sleeps.length >= 1 && sleeps.every((ms) => ms === 1600));
});

test("login con código: espera la autorización y corta ante un error real", async () => {
  const answers = [reply(400, { status: 400, message: "authorization_pending" }),
    reply(200, { access_token: "a", refresh_token: "r", expires_in: 100 })];
  const clock = { now: () => 1000, sleep: async () => {} };
  const device = { deviceCode: "d", userCode: "u", verificationUri: "https://www.twitch.tv/activate", expiresIn: 600, interval: 5 };
  const tokens = await pollDeviceFlow(async () => answers.shift()!, "cid", device, clock, () => false);
  assert.deepEqual(tokens, { accessToken: "a", refreshToken: "r", expiresAt: 101_000 });
  await assert.rejects(
    pollDeviceFlow(async () => reply(400, { message: "invalid device code" }), "cid", device, clock, () => false),
    /invalid device code/);
  await assert.rejects(pollDeviceFlow(async () => reply(200, {}), "cid", device, clock, () => true), /cancelado/);
});

test("sesión: una sola renovación a la vez y el token nuevo se guarda", async () => {
  let saved: Tokens | undefined = { accessToken: "viejo", refreshToken: "r1", expiresAt: 0 };
  let calls = 0;
  const fetch: Fetch = async (_url, init) => {
    calls++;
    assert.match(String(init?.body), /refresh_token=r1/);
    assert.doesNotMatch(String(init?.body), /client_secret/);
    await wait(20);
    return reply(200, { access_token: "nuevo", refresh_token: "r2", expires_in: 14_400 });
  };
  const session = new Session(fetch, () => "cid", { load: () => saved, save: (t) => void (saved = t) }, () => assert.fail("no venció"));
  const [a, b, c] = await Promise.all([session.accessToken(), session.accessToken(), session.accessToken()]);
  assert.deepEqual([a, b, c, calls, saved?.refreshToken], ["nuevo", "nuevo", "nuevo", 1, "r2"]);
});

test("sesión: un corte de red no cierra la sesión; un rechazo sí", async () => {
  let saved: Tokens | undefined = { accessToken: "x", refreshToken: "r", expiresAt: 0 };
  let expired = 0;
  let mode: "red" | "rechazo" = "red";
  const session = new Session(
    async () => {
      if (mode === "red") throw new TypeError("fetch failed");
      return reply(400, { message: "Invalid refresh token" });
    },
    () => "cid", { load: () => saved, save: (t) => void (saved = t) }, () => expired++);
  await assert.rejects(session.accessToken());
  assert.ok(saved && expired === 0);
  mode = "rechazo";
  await assert.rejects(session.accessToken());
  assert.deepEqual([saved, expired, session.hasTokens], [undefined, 1, false]);
});

test("chat: detecta un mensaje que Twitch descartó", async () => {
  await assert.rejects(
    sendChatMessage(async () => reply(200, { data: [{ is_sent: false, drop_reason: { message: "bloqueado" } }] }), "c", "t", "1", "hola", ""),
    /bloqueado/);
});

class FakeSocket implements SocketLike {
  onmessage: SocketLike["onmessage"] = null;
  onclose: SocketLike["onclose"] = null;
  onerror: SocketLike["onerror"] = null;
  closed = false;
  constructor(readonly url: string) {}
  close() { this.closed = true; }
  send(type: string, payload: unknown = {}, extra: object = {}) {
    this.onmessage?.({ data: JSON.stringify({ metadata: { message_type: type, ...extra }, payload }) });
  }
}

function eventsub(subscribe: (id: string) => Promise<void>) {
  const sockets: FakeSocket[] = [];
  const timers: { run: () => void; ms: number; dead: boolean }[] = [];
  const redemptions: string[] = [];
  const statuses: string[] = [];
  const events = new EventSub({
    createSocket: (url) => { const s = new FakeSocket(url); sockets.push(s); return s; },
    subscribe,
    onRedemption: (e) => redemptions.push(`${e.userLogin}:${e.rewardId}:${e.input}`),
    onStatus: (s) => statuses.push(s),
    timers: {
      set: (run, ms) => { const t = { run, ms, dead: false }; timers.push(t); return t; },
      clear: (t) => { if (t) (t as { dead: boolean }).dead = true; },
    },
  });
  const fire = () => { const t = timers.filter((x) => !x.dead).at(-1)!; t.dead = true; t.run(); };
  return { events, sockets, redemptions, statuses, fire };
}

const welcome = { session: { id: "s1", keepalive_timeout_seconds: 10 } };
const notification = { event: { id: "e", user_login: "ana", user_name: "Ana", user_input: "128", reward: { id: "rw", title: "Nivel" } } };
const meta = { message_id: "m1", subscription_type: "channel.channel_points_custom_reward_redemption.add" };

test("eventsub: se suscribe, no repite canjes y migra sin suscribirse de nuevo", async () => {
  const subscribed: string[] = [];
  const t = eventsub(async (id) => void subscribed.push(id));
  t.events.start();
  const first = t.sockets[0]!;
  first.send("session_welcome", welcome);
  await wait(5);
  first.send("notification", notification, meta);
  first.send("notification", notification, meta);
  assert.deepEqual([subscribed, t.redemptions], [["s1"], ["ana:rw:128"]]);

  first.send("session_reconnect", { session: { reconnect_url: "wss://eventsub.wss.twitch.tv/ws?x=1" } });
  const second = t.sockets[1]!;
  assert.equal(first.closed, false);
  second.send("session_welcome", welcome);
  assert.deepEqual([first.closed, subscribed.length], [true, 1]);
  second.send("notification", notification, { ...meta, message_id: "m2" });
  assert.equal(t.redemptions.length, 2);
  t.events.stop();
  assert.equal(second.closed, true);
});

test("eventsub: reconecta si deja de responder y no insiste sin permiso", async () => {
  const subscribed: string[] = [];
  const t = eventsub(async (id) => void subscribed.push(id));
  t.events.start();
  t.sockets[0]!.send("session_welcome", welcome);
  await wait(5);
  t.fire(); // vence el keepalive
  assert.equal(t.sockets[0]!.closed, true);
  t.fire(); // termina la espera
  assert.equal(t.sockets.length, 2);
  t.sockets[1]!.send("session_welcome", welcome);
  await wait(5);
  assert.equal(subscribed.length, 2);
  t.events.stop();

  const denied = eventsub(async () => { throw new TwitchError(403, "no sos afiliado"); });
  denied.events.start();
  denied.sockets[0]!.send("session_welcome", welcome);
  await wait(5);
  assert.equal(denied.sockets[0]!.closed, true);
  assert.match(denied.statuses.at(-1)!, /no permite.*afiliado/);
});

test("ajustes: se corrigen los valores rotos", () => {
  const s = loadSettings({ port: 5, pairingToken: "corto", mappings: { a: "request", b: "rm -rf" } });
  assert.match(s.pairingToken, /^[0-9a-f]{32}$/);
  assert.deepEqual([s.port, s.mappings, s.repliesEnabled], [47832, { a: "request" }, true]);
  const dir = mkdtempSync(join(tmpdir(), "gdt-"));
  writeJsonFile(join(dir, "sub", "a.json"), s);
  assert.deepEqual(readJsonFile(join(dir, "sub", "a.json")), s);
  assert.equal(readJsonFile(join(dir, "no.json")), undefined);
  assert.ok(readFileSync(join(dir, "sub", "a.json"), "utf8").includes("pairingToken"));
});

test("de punta a punta: login, canje al juego y respuesta al chat", async () => {
  const requests: { url: string; body: string }[] = [];
  const fetch: Fetch = async (input, init) => {
    const url = String(input);
    requests.push({ url, body: String(init?.body ?? "") });
    if (url.endsWith("/oauth2/device"))
      return reply(200, { device_code: "d", user_code: "ABCD", verification_uri: "https://www.twitch.tv/activate", expires_in: 60, interval: 1 });
    if (url.endsWith("/oauth2/token")) return reply(200, { access_token: "a", refresh_token: "r", expires_in: 14_400 });
    if (url.endsWith("/oauth2/validate"))
      return reply(200, { user_id: "42", login: "carlos", scopes: ["channel:read:redemptions", "user:write:chat"] });
    if (url.includes("custom_rewards"))
      return reply(200, { data: [{ id: "rw", title: "Nivel", cost: 100, is_user_input_required: true }] });
    if (url.endsWith("eventsub/subscriptions")) return reply(202, { data: [{}] });
    if (url.endsWith("chat/messages")) return reply(200, { data: [{ is_sent: true }] });
    throw new Error(`url inesperada ${url}`);
  };
  const sockets: FakeSocket[] = [];
  const opened: string[] = [];
  let saved: Tokens | undefined;
  const settings = loadSettings({ clientId: "abcdefghij1234567890", port: 40000 + Math.floor(Math.random() * 20000) });
  const controller = new Controller({
    fetch, settings, saveSettings: () => {},
    tokens: { load: () => saved, save: (t) => void (saved = t) },
    createSocket: (url) => { const s = new FakeSocket(url); sockets.push(s); return s; },
    openUrl: (u) => opened.push(u), onChange: () => {}, sleep: async () => {},
  });
  try {
    await controller.start();
    await controller.login();
    assert.deepEqual(opened, ["https://www.twitch.tv/activate"]);
    assert.deepEqual([controller.getState().login, controller.getState().rewards.length, saved?.refreshToken], ["carlos", 1, "r"]);
    controller.setMapping("rw", "request");
    assert.throws(() => controller.setMapping("rw", "otra"));

    sockets[0]!.send("session_welcome", welcome);
    await until(() => controller.getState().eventsOk, "suscripción");
    const subscription = JSON.parse(requests.find((r) => r.url.endsWith("eventsub/subscriptions"))!.body);
    assert.deepEqual(subscription, {
      type: "channel.channel_points_custom_reward_redemption.add", version: "1",
      condition: { broadcaster_user_id: "42" }, transport: { method: "websocket", session_id: "s1" },
    });

    const game = client(settings.port);
    game.socket.write(`HELLO\t${settings.pairingToken}\t1\tcarlos\n`);
    await until(() => game.text.includes("OK"), "juego conectado");
    sockets[0]!.send("notification", notification, meta);
    await until(() => game.text.includes("REDEEM\te\tana\tAna\trequest\t128"), "canje en el juego");
    game.socket.write("SAY\t@ana agregue el nivel 128\t\n");
    await until(() => requests.some((r) => r.url.endsWith("chat/messages")), "respuesta");
    assert.deepEqual(JSON.parse(requests.find((r) => r.url.endsWith("chat/messages"))!.body),
      { broadcaster_id: "42", sender_id: "42", message: "@ana agregue el nivel 128" });

    // el botón "Probar" llega al juego, pero la respuesta no se publica en el chat
    controller.testReward("rw");
    await until(() => game.text.includes("\tprueba\tPrueba\trequest\t128"), "canje de prueba");
    game.socket.write("SAY\t@prueba agregue el nivel 128\t\n");
    await until(() => controller.getState().log.some((l) => l.includes("no se publica")), "respuesta de prueba");
    await wait(30);
    assert.equal(requests.filter((r) => r.url.endsWith("chat/messages")).length, 1);
    controller.setMapping("rw", "ignore");
    assert.throws(() => controller.testReward("rw"));
  } finally {
    await controller.stop();
  }
});

test("ventana: solo se restaura si queda a la vista", () => {
  const screens = [{ x: 0, y: 0, width: 1920, height: 1040 }];
  const good = { x: 100, y: 50, width: 760, height: 780 };
  assert.deepEqual(restoreBounds(good, screens), good);
  assert.equal(restoreBounds({ ...good, x: 4000 }, screens), undefined);
  assert.equal(restoreBounds({ ...good, y: -500 }, screens), undefined);
  assert.equal(restoreBounds({ ...good, width: 10 }, screens), undefined);
  assert.equal(restoreBounds(undefined, screens), undefined);
  assert.equal(restoreBounds({ x: "1" }, screens), undefined);
});
