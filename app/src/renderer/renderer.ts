// Se compila como script suelto (sin módulos). Todo texto externo entra con textContent.

interface ViewState {
  clientId: string;
  login?: string;
  loggingIn?: { userCode: string };
  loggedIn: boolean;
  rewards: { id: string; title: string; cost: number; needsInput: boolean }[];
  rewardsError: string;
  mappings: Record<string, string>;
  actions: { id: string; label: string; needsInput: boolean }[];
  repliesEnabled: boolean;
  port: number;
  pairingToken: string;
  bridgeError: string;
  gameChannel?: string;
  eventsStatus: string;
  eventsOk: boolean;
  log: string[];
  autoStart: boolean;
  autoStartAvailable: boolean;
}

interface Api {
  state(): Promise<ViewState>;
  run(name: string, value?: unknown): Promise<string>;
  onState(listener: (state: ViewState) => void): void;
}

const api = (window as unknown as { gdt: Api }).gdt;
const $ = <T extends HTMLElement = HTMLElement>(id: string) => document.getElementById(id) as T;
let rewardsKey = "";

async function run(name: string, value?: unknown): Promise<void> {
  $("error").hidden = true;
  const problem = await api.run(name, value);
  if (problem) {
    $("error").textContent = problem;
    $("error").hidden = false;
    window.scrollTo(0, 0);
  }
}

// no pisar lo que el usuario está escribiendo
function fill(id: string, value: string): void {
  const input = $<HTMLInputElement>(id);
  if (document.activeElement !== input && input.dataset.saved !== value) {
    input.value = value;
    input.dataset.saved = value;
  }
}

function renderRewards(state: ViewState): void {
  const key = JSON.stringify([state.rewards, state.mappings, state.loggedIn]);
  if (key === rewardsKey) return;
  rewardsKey = key;
  const list = $("rewards");
  list.replaceChildren();
  if (!state.rewards.length) {
    const empty = document.createElement("p");
    empty.className = "muted";
    empty.textContent = state.loggedIn ? "No hay recompensas personalizadas." : "Iniciá sesión para verlas.";
    list.append(empty);
  }
  for (const reward of state.rewards) {
    const row = document.createElement("div");
    row.className = "reward";
    const name = document.createElement("span");
    name.textContent = `${reward.title} (${reward.cost} puntos)`;
    const select = document.createElement("select");
    select.setAttribute("aria-label", `Acción para ${reward.title}`);
    for (const action of state.actions) select.add(new Option(action.label, action.id));
    select.value = state.mappings[reward.id] ?? "ignore";
    select.addEventListener("change", () => void run("setMapping", { rewardId: reward.id, action: select.value }));
    row.append(name, select);
    if (select.value !== "ignore") {
      const test = document.createElement("button");
      test.className = "secondary small";
      test.textContent = "Probar";
      test.setAttribute("aria-label", `Probar ${reward.title} en el juego`);
      test.addEventListener("click", () => void run("testReward", reward.id));
      row.append(test);
    }
    if (!reward.needsInput && state.actions.find((a) => a.id === select.value)?.needsInput) {
      const warning = document.createElement("p");
      warning.className = "warning";
      warning.textContent = "Esta acción necesita texto: activá en Twitch que el espectador tenga que escribirlo.";
      row.append(warning);
    }
    list.append(row);
  }
}

function render(state: ViewState): void {
  $("setup").hidden = state.loggedIn || !!state.loggingIn;
  $("activation").hidden = !state.loggingIn;
  $("account").hidden = !state.loggedIn;
  $("user-code").textContent = state.loggingIn?.userCode ?? "";
  $("account-name").textContent = state.login ? `Conectado como ${state.login}` : "Sesión guardada";
  $("events-status").textContent = state.eventsStatus;
  fill("client-id", state.clientId);
  fill("port", String(state.port));
  $<HTMLButtonElement>("login").disabled = !state.clientId;
  $<HTMLInputElement>("replies").checked = state.repliesEnabled;
  $<HTMLInputElement>("auto-start").checked = state.autoStart;
  $("auto-start-row").hidden = !state.autoStartAvailable;

  $("game-status").textContent =
    state.bridgeError || (state.gameChannel ? `Juego conectado (#${state.gameChannel})` : "Esperando al juego...");
  $("chip-game").className = state.gameChannel ? "chip on" : "chip";
  $("chip-events").className = state.eventsOk ? "chip on" : "chip";

  $("rewards-error").hidden = !state.rewardsError;
  $("rewards-error").textContent = state.rewardsError;
  renderRewards(state);

  const log = $("log");
  const text = state.log.join("\n") || "Todavía no pasó nada.";
  if (log.textContent !== text) {
    log.textContent = text;
    log.scrollTop = log.scrollHeight;
  }
}

for (const button of document.querySelectorAll<HTMLButtonElement>("button[data-run]")) {
  button.addEventListener("click", () => void run(button.dataset.run!));
}
$("save-client-id").addEventListener("click", () => void run("setClientId", $<HTMLInputElement>("client-id").value));
$("login").addEventListener("click", () => void run("login"));
$("save-port").addEventListener("click", () => void run("setPort", Number($<HTMLInputElement>("port").value)));
$("replies").addEventListener("change", () => void run("setReplies", $<HTMLInputElement>("replies").checked));
$("auto-start").addEventListener("change", () => void run("setAutoStart", $<HTMLInputElement>("auto-start").checked));
$("regenerate").addEventListener("click", () => {
  if (confirm("Vas a tener que pegar el código nuevo en el juego. ¿Seguir?")) void run("regenerateToken");
});

api.onState(render);
void api.state().then(render);
