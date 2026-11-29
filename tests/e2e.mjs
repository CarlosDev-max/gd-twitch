// El cliente C++ del mod contra el servidor TypeScript de la app.
// Uso: node tests/e2e.mjs <ruta de bridge_probe>   (con la app ya compilada)
import { spawn } from "node:child_process";
import assert from "node:assert/strict";
import { createRequire } from "node:module";

const require = createRequire(import.meta.url);
const { BridgeServer } = require("../app/dist/src/core/bridgeServer.js");

const probe = process.argv[2];
const token = "0123456789abcdef0123456789abcdef";
const wait = (ms) => new Promise((r) => setTimeout(r, ms));

function run(port, code, channel) {
  const child = spawn(probe, [String(port), code, channel]);
  const out = { text: "", done: new Promise((r) => child.on("close", r)) };
  child.stdout.on("data", (d) => (out.text += d));
  return out;
}

const said = [];
const statuses = [];
const bridge = new BridgeServer({
  token: () => token,
  expectedChannel: () => "carlos",
  onSay: (text, to) => said.push([text, to]),
  onStatus: (channel) => statuses.push(channel),
});
const port = await bridge.listen(0);

// un canje que llega antes de que se abra el juego
assert.equal(bridge.sendRedeem({ id: "1", login: "ana", displayName: "Ana", action: "request", input: "128" }), "waiting");
const game = run(port, token, "carlos");
await wait(1500);
assert.equal(bridge.sendRedeem({ id: "2", login: "beto", displayName: "Beto\tX", action: "effect:viewer", input: "dark\nflip" }), "sent");
await wait(2500); // con pings cada 200 ms y corte a los 1500 ms, sigue conectado solo si hay PONG
assert.equal(bridge.channel, "carlos");
await game.done;
await wait(200);

assert.match(game.text, /STATE connected/);
assert.equal(game.text.match(/STATE connected/g).length, 1, "se cortó y reconectó:\n" + game.text);
assert.match(game.text, /GOT 1\|ana\|Ana\|request\|128/);
assert.match(game.text, /GOT 2\|beto\|Beto X\|effect:viewer\|dark flip/);
assert.deepEqual(said, [["@ana listo /ban x OK", "abc-123"], ["@beto listo /ban x OK", "abc-123"]]);
assert.deepEqual(statuses, ["carlos", undefined]);

const wrong = run(port, "f".repeat(32), "carlos");
await wait(1000);
assert.match(wrong.text, /STATE denied/);
assert.doesNotMatch(wrong.text, /STATE connected/);
await wrong.done;

await bridge.close();
console.log("puente de punta a punta: OK");
