// The page of Monilux: nothing is loaded from elsewhere; only the language and the theme are remembered, in this browser.
"use strict";
const calm = matchMedia("(prefers-reduced-motion: reduce)").matches;
const root = document.documentElement;
const $ = (id) => document.getElementById(id);
const all = (query, from = document) => [...from.querySelectorAll(query)];
const later = [];  // what has to be written anew in another language
let T = {};

// A run can be stopped: every wait of a stopped one throws.
class Run {
  wait(ms) {
    return new Promise((done, fail) => {
      if (this.over) return fail(this);  // stopped while it was busy with something else
      this.fail = fail;
      this.timer = setTimeout(done, calm ? Math.min(ms, 900) : ms);
    });
  }
  stop() {
    this.over = true;
    clearTimeout(this.timer);
    this.fail?.(this);
  }
}
const visible = (element, enter, leave, share = .35) => new IntersectionObserver((entries) => {
  const last = entries[entries.length - 1];
  (last.isIntersecting ? enter : leave)();
}, { threshold: share }).observe(element);

// Times and numbers as the chosen language writes them, with the digits of the program.
const clockText = (minutes) => new Intl.DateTimeFormat(root.lang + "-u-nu-latn", { hour: "numeric", minute: "2-digit", timeZone: "UTC" }).format(minutes * 60000);
const percent = (value) => root.lang === "tr" ? "%" + value : value + "%";  // as in the program
const megabytes = (value) => new Intl.NumberFormat(root.lang + "-u-nu-latn", { minimumFractionDigits: 1, maximumFractionDigits: 1 }).format(value) + " MB";

const once = (element, act) => {
  const watcher = new IntersectionObserver((entries) => { if (entries.some((entry) => entry.isIntersecting)) { watcher.disconnect(); act(); } }, { threshold: .4 });
  watcher.observe(element);
};

// ---------------------------------------------------------------- monitors

const LAND = (night) => night
  ? '<rect width="320" height="180" fill="#141233"/><g fill="#fff"><circle cx="40" cy="30" r="1"/><circle cx="92" cy="52" r="1.2"/><circle cx="140" cy="22" r=".9"/><circle cx="270" cy="34" r="1.2"/><circle cx="182" cy="48" r=".9"/><circle cx="300" cy="66" r="1"/></g><circle cx="228" cy="50" r="15" fill="#e9e4ff"/><circle cx="221" cy="46" r="13" fill="#141233"/><path d="M0 118l52-40 40 30 46-46 62 58 40-26 80 48v38H0z" fill="#2c2560"/><path d="M0 146c60-26 110-18 160-4s110 12 160-8v46H0z" fill="#1b1740"/>'
  : '<defs><linearGradient id="land" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#5b86e8"/><stop offset=".6" stop-color="#f7b58c"/><stop offset="1" stop-color="#ffe0ad"/></linearGradient></defs><rect width="320" height="180" fill="url(#land)"/><circle cx="212" cy="88" r="20" fill="#fff6dc"/><path d="M0 118l52-40 40 30 46-46 62 58 40-26 80 48v38H0z" fill="#8a69ba"/><path d="M0 146c60-26 110-18 160-4s110 12 160-8v46H0z" fill="#4f3c85"/>';
const land = (night) => `<svg class="land ${night ? "night" : "noon"}" viewBox="0 0 320 180" preserveAspectRatio="xMidYMid slice">${LAND(night)}</svg>`;
const VIEWS = `
  <div class="view win"><b></b><i></i><i></i><i></i><i></i><i></i></div>
  <div class="view video"><em></em><b></b></div>
  <div class="view game"><s></s><s></s><s></s><em></em><b></b></div>
  <div class="view slides"><b></b><i></i><i></i><i></i><i></i></div>
  <div class="view other">${icon("game")}</div>
  <div class="view locked">${icon("lock")}<b data-clock="444">7:24</b></div>
  <div class="view wipe"><em></em></div>`;

// A number that goes to its new value together with what it stands for.
function count(element, value, ms = 450) {
  cancelAnimationFrame(element.counting);
  const from = element.shown ?? value, begun = performance.now();
  const step = (time) => {
    const part = ease(time - begun, ms);
    element.shown = from + (value - from) * part;
    element.textContent = percent(Math.round(element.shown));
    if (part < 1) element.counting = requestAnimationFrame(step);
  };
  if (calm || Math.abs(value - from) < 7) step(begun + ms); else step(begun);
}
const ease = (past, ms) => { const part = Math.max(0, Math.min(1, past / ms)); return 1 - (1 - part) ** 2; };

class Desk {
  constructor(element, count = 3) {
    this.element = element;
    element.innerHTML = Array.from({ length: count }, () => `<div class="mon"><div class="glass">${land(false)}${land(true)}${VIEWS}<u class="bar"></u><div class="toast"></div><u class="warm"></u><u class="shade"></u><u class="black"></u><span class="tag"></span></div><div class="waves"><s></s><s></s><s></s></div></div>`).join("");
    this.monitors = all(".mon", element);
    this.start();
  }
  start() {
    this.state = {};
    this.set({ level: 80, on: true, view: "win", sound: 0, warm: 0, dark: false, tag: "", toast: "", lit: false, extra: 0, tint: 0 });
  }
  // One value for all, or a list with one for each.
  set(values) {
    Object.assign(this.state, values);
    this.monitors.forEach((monitor, i) => {
      const of = (key) => Array.isArray(this.state[key]) ? this.state[key][i] : this.state[key];
      const style = monitor.style, level = of("level") / 100;
      style.setProperty("--shade", ((1 - level) * .86 + of("extra") * .11).toFixed(3));
      style.setProperty("--warm", of("warm"));
      style.setProperty("--sound", of("sound") / 100);
      style.setProperty("--tint", of("tint"));
      monitor.classList.toggle("off", !of("on"));
      monitor.classList.toggle("dark", Boolean(of("dark")));
      monitor.classList.toggle("lit", Boolean(of("lit")));
      monitor.classList.toggle("loud", of("sound") > 0 && Boolean(of("on")));
      monitor.dataset.view = of("view");
      const tag = of("tag"), label = monitor.querySelector(".tag"), before = monitor.level ?? of("level");
      if (typeof tag === "string" && tag) { cancelAnimationFrame(label.counting); label.textContent = tag; }
      else if (tag !== "") {  // true: the brightness, a number: something else
        if (!monitor.classList.contains("tagged")) label.shown = tag === true ? before : tag;
        count(label, tag === true ? of("level") : tag);
      }
      monitor.level = of("level");
      monitor.classList.toggle("tagged", tag !== "");
      const toast = of("toast");
      monitor.classList.toggle("told", toast !== "");
      if (toast !== "") monitor.querySelector(".toast").innerHTML = `<img src="images/icon.png" alt=""><span></span>`, monitor.querySelector(".toast span").textContent = toast;
    });
  }
}

// ---------------------------------------------------------------- the panel: a copy of the one in the program, with its rules

const desk = new Desk($("desk"));
const panel = $("panel");
const start = [80, 88, 80];
const sources = ["HDMI", "USB-C", "DP"];
const now = {
  level: [6, 6, 6], goal: [6, 6, 6], dim: [0, 0, 0], contrast: [75, 70, 75], volume: [60, 40, 60], input: [0, 1, 0], on: [true, true, true],
  order: [0, 1, 2], together: [false, false, false], marked: -1, open: -1, group: false, one: false,
  night: false, focus: false, present: false, sound: false, off: false, hold: 0, until: 0, drawer: false, profile: "",
};
// A fresh install shows few buttons (at_first in features.cpp); these are put there one by one.
const EXTRAS = { sound: "sound_all", present: "present", night: "night_light", hold: "pause_schedule", undo: "undo_level", profiles: "page_profiles" };
const added = new Set();
const kept = { undo: null, at: 0, timer: 0, focus: null, present: null, profile: null };  // what is given back later
const TOOLS = ["off", "theme", "one", "focus", "present", "sound", "night", "hold", "undo", "settings"];
const FACES = { off: "power", one: "link", focus: "eye", present: "present", sound: "sound", night: "warm", hold: "pause", undo: "undo", settings: "gear" };
const PROFILES = { work: { icon: "work", level: [80, 88, 80], night: false }, film: { icon: "film", level: [5, 45, 5], night: true }, game: { icon: "game", level: [30, 100, 30], night: false } };
const LINES = [["dim", "dim", "dimming_short"], ["contrast", "contrast", "contrast"], ["volume", "sound", "volume_short"]];

const cardOf = (key) => `<div class="card" data-key="${key}">
    <div class="head"><svg class="ray" viewBox="-12 -12 24 24" aria-hidden="true"></svg><label for="l${key}"></label><button type="button" class="tie" data-l="pair_join" aria-pressed="false">${icon("link")}</button><output for="l${key}"></output>${key === "all" ? "" : `<button type="button" class="more" aria-expanded="false">${icon("down")}</button>`}</div>
    <div class="bar2"><input class="level" id="l${key}" type="range" min="0" max="100"></div>
    ${key === "all" || key === "group" ? "" : `<div class="extra"><div><div class="deep">
      ${LINES.map(([of, picture, text]) => `<div class="line2">${icon(picture)}<span data-t="${text}"></span><input data-of="${of}" type="range" min="0" max="100" data-l="${text}"><output></output></div>`).join("")}
      <div class="ports">${sources.map((port, n) => `<button type="button" data-port="${n}">${icon("monitor")}${port}</button>`).join("")}<button type="button" class="kill">${icon("power")}<span></span></button></div>
    </div></div></div>`}
  </div>`;
panel.innerHTML = `<div class="cards">${["all", "group", 0, 1, 2].map(cardOf).join("")}</div>
  <div class="chips">${Object.entries(PROFILES).map(([id, p]) => `<button type="button" data-profile="${id}">${icon(p.icon)}<span data-t="profile_${id}"></span></button>`).join("")}</div>
  <div class="foot"><div class="drawer"><div><p></p><div class="holds">${[1, 2, 3, 4, 0].map((n) => `<button type="button" data-hold="${n}"></button>`).join("")}</div></div></div>
    <div class="tools">${TOOLS.map((id) => `<button type="button" data-tool="${id}">${icon(FACES[id] ?? "moon")}</button>`).join("")}</div></div>
  <svg class="hand" viewBox="0 0 24 24" aria-hidden="true"><path d="M5 2v17l4.5-4 2.8 6.5 3-1.3-2.8-6.3H19z" fill="#fff" stroke="#15122a" stroke-width="1.3" stroke-linejoin="round"/></svg>`;
const cardBox = panel.querySelector(".cards");
const card = Object.fromEntries(all(".card", panel).map((element) => [element.dataset.key, element]));
const tool = (id) => panel.querySelector(`[data-tool=${id}]`);

// Fewer than two that belong together are no group.
const members = () => { const found = now.order.filter((i) => now.together[i]); return found.length > 1 ? found : []; };
const covers = (key) => key === "all" ? [0, 1, 2] : key === "group" ? members() : [Number(key)];
function shownCards() {
  if (now.one) return ["all"];
  const group = members(), keys = [];
  for (const i of now.order) {
    if (!group.includes(i)) keys.push(String(i));
    else if (i === group[0]) keys.push("group", ...(now.group ? group.map(String) : []));
  }
  return keys;
}
const monitorName = (i) => `${T.monitor} ${i + 1}`;
const cardName = (key) => key === "all" || (key === "group" && members().length === 3) ? T.all_monitors : covers(key).map(monitorName).join(" + ");
const cardLevel = (key) => { const list = covers(key); return list.reduce((sum, i) => sum + now.level[i], 0) / (list.length || 1); };

function press(button, on) { button.setAttribute("aria-pressed", String(on)); }
function write(element, text) { if (element.textContent !== text) element.textContent = text; }
function call(button, key, text = T[key]) {  // its name, also in the bubble
  button.dataset.l = key;
  if (button.getAttribute("aria-label") !== text) button.setAttribute("aria-label", text);
}
function fill(slider, value) {
  slider.value = value;
  slider.style.setProperty("--p", value);
  slider.style.setProperty("--fill", `calc(${value}% + ${(50 - value) * .18}px)`);  // to the middle of the knob
}
function sunOf(level) {  // grows and warms up with the level
  let rays = "";
  for (let n = 0; n < 8; ++n) {
    const x = Math.cos(n * Math.PI / 4), y = Math.sin(n * Math.PI / 4), from = 5.5 + level, to = from + .5 + 2.5 * level;
    rays += `M${(x * from).toFixed(2)} ${(y * from).toFixed(2)}L${(x * to).toFixed(2)} ${(y * to).toFixed(2)}`;
  }
  return `<circle r="${(2.5 + 1.5 * level).toFixed(2)}"/><path d="${rays}"/>`;
}
const canUndo = () => kept.undo !== null && kept.undo.some(([level, dim], i) => Math.round(now.goal[i]) !== level || Math.round(now.dim[i]) !== dim);
const holdText = () => !now.hold ? T.pause_schedule : now.until ? `${T.hold_until} ${clockText(now.until)}` : T.hold_on;

function drawPanel() {
  const group = members(), keys = shownCards();
  keys.forEach((key, at) => { card[key].style.order = at; });
  for (const [key, element] of Object.entries(card)) {
    element.hidden = !keys.includes(key);
    if (element.hidden) continue;
    const level = cardLevel(key), shown = Math.round(level);
    write(element.querySelector("label"), cardName(key));
    write(element.querySelector(".head output"), percent(shown));
    fill(element.querySelector(".level"), shown);
    const ray = element.querySelector(".ray");
    ray.innerHTML = sunOf(level / 100);
    ray.style.setProperty("--p", shown);
    const i = Number(key), joined = key === "all" || key === "group" || group.includes(i), marked = now.marked === i, tie = element.querySelector(".tie");
    const open = key === "group" ? now.group : now.open === i;
    press(tie, joined || marked);
    tie.classList.toggle("marked", marked);
    call(tie, joined ? "pair_split" : marked ? "pair_next" : "pair_join");
    if (key === "all") continue;
    element.classList.toggle("open", open);
    const more = element.querySelector(".more");
    more.setAttribute("aria-expanded", String(open));
    more.setAttribute("aria-label", cardName(key));
    if (key === "group") continue;
    for (const line of all(".line2", element)) {
      const slider = line.querySelector("input"), value = Math.round(now[slider.dataset.of][i]);
      fill(slider, value);
      write(line.querySelector("output"), percent(value));
    }
    all("[data-port]", element).forEach((button, n) => press(button, now.input[i] === n));
    press(element.querySelector(".kill"), !now.on[i]);
    write(element.querySelector(".kill span"), `${T.turn_off} / ${T.turn_on}`);
  }
  for (const id of ["one", "focus", "present", "sound", "night"]) press(tool(id), now[id]);
  press(tool("off"), now.off);
  press(tool("hold"), now.hold > 0);
  call(tool("off"), "screens_off");
  call(tool("theme"), "toggle_theme");
  call(tool("one"), now.one ? "each_monitor" : "linked");
  call(tool("focus"), "focus_mode");
  call(tool("present"), "present");
  call(tool("sound"), "sound_all");
  call(tool("night"), now.night ? "night_turn_off" : "night_turn_on");
  call(tool("hold"), "pause_schedule", holdText());
  call(tool("undo"), "undo_level");
  call(tool("settings"), "settings");
  for (const id in EXTRAS) if (id !== "profiles") tool(id).hidden = !added.has(id) || (id === "undo" && !canUndo());
  panel.querySelector(".chips").hidden = !added.has("profiles");
  const face = root.dataset.theme === "light" ? "sun" : "moon";  // what is on now
  if (tool("theme").dataset.face !== face) { tool("theme").dataset.face = face; tool("theme").innerHTML = icon(face); }
  tool("hold").classList.toggle("drawn", now.drawer);
  tool("hold").setAttribute("aria-expanded", String(now.drawer));
  const drawer = panel.querySelector(".drawer");
  drawer.classList.toggle("open", now.drawer);
  drawer.inert = !now.drawer;
  write(drawer.querySelector("p"), now.hold ? holdText() : T.hold_ask);
  const holds = [T.resume, `1 ${T.hours_short}`, `3 ${T.hours_short}`, T.hold_morning, T.hold_resumed];
  all("[data-hold]", drawer).forEach((button) => {
    const n = Number(button.dataset.hold);
    write(button, holds[n]);
    button.hidden = n === 0 && !now.hold;
    press(button, now.hold > 0 && now.hold === n);
  });
  all("[data-profile]", panel).forEach((button) => press(button, now.profile === button.dataset.profile));
  hint.refresh();

  // And the monitors above it.
  desk.set({ level: now.level, extra: now.dim.map((value) => value / 100), on: now.on.map((on) => on && !now.off), warm: now.night ? 1 : 0, dark: root.dataset.theme === "dark", sound: now.sound ? now.volume : 0,
    lit: [0, 1, 2].map((i) => !now.off && now.on[i] && (now.focus ? i === 1 : now.one || now.marked === i || group.includes(i))),
    view: now.input.map((source, i) => source !== (i === 1 ? 1 : 0) ? "other" : now.present && i === 1 ? "slides" : now.profile === "film" && i === 1 ? "video" : now.profile === "game" && i === 1 ? "game" : "win"), tint: now.contrast.map((value, i) => (value - (i === 1 ? 70 : 75)) / 100) });
  const light = now.off ? 0 : now.level.reduce((sum, value, i) => sum + (now.on[i] ? value : 0), 0);
  root.style.setProperty("--light", (light / 300).toFixed(3));
}

// Cards that come, go or change places glide there, and the panel grows with them.
function rearrange(change) {
  const before = new Map(Object.entries(card).filter(([, element]) => !element.hidden).map(([key, element]) => [key, element.getBoundingClientRect().top]));
  const tall = cardBox.offsetHeight, places = new Map(Object.values(card).map((element) => [element, element.offsetTop]));
  change();
  drawPanel();
  if (calm) return;
  const timing = { duration: 260, easing: "cubic-bezier(.2, .8, .2, 1)" };
  for (const [key, element] of Object.entries(card)) {
    if (element.hidden) {
      if (!before.has(key)) continue;
      const leaving = element.cloneNode(true);  // fades out where it stood, instead of leaving a hole
      leaving.hidden = false;
      leaving.inert = true;
      leaving.removeAttribute("data-key");
      all("[id]", leaving).forEach((one) => one.removeAttribute("id"));
      leaving.classList.add("leaving");
      leaving.style.top = places.get(element) + "px";
      cardBox.append(leaving);
      leaving.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 200, fill: "forwards" }).finished.finally(() => leaving.remove());
      continue;
    }
    const moved = before.has(key) ? before.get(key) - element.getBoundingClientRect().top : 0;
    if (!before.has(key)) element.animate([{ opacity: 0, transform: "translateY(-18px)" }, { opacity: 1, transform: "none" }], timing);
    else if (Math.abs(moved) > 1) element.animate([{ transform: `translateY(${moved}px)` }, { transform: "none" }], timing);
  }
  hint.follow();
  if (Math.abs(cardBox.offsetHeight - tall) > 1) cardBox.animate([{ height: tall + "px", overflow: "clip" }, { height: cardBox.offsetHeight + "px", overflow: "clip" }], timing);
}
function add(id) {
  if (added.has(id)) return;
  added.add(id);
  drawPanel();
  if (calm) return;
  const timing = { duration: 420, easing: "cubic-bezier(.3, 1.5, .5, 1)" };
  if (id !== "profiles") return tool(id).animate([{ opacity: 0, transform: "scale(.3)" }, { opacity: 1, transform: "none" }], timing);
  const chips = panel.querySelector(".chips");
  chips.animate([{ height: 0, paddingBottom: 0, overflow: "clip" }, { height: chips.offsetHeight + "px", overflow: "clip" }], { duration: 260, easing: "cubic-bezier(.2, .8, .2, 1)" });
  all("button", chips).forEach((button, n) => button.animate([{ opacity: 0, transform: "translateY(12px)" }, { opacity: 1, transform: "none" }], { ...timing, delay: 80 * n, fill: "backwards" }));
}
// Whoever takes over gets the rest of the buttons too. The profiles push the row below them down,
// so they wait until nobody is pointing at it.
let arriving = 0;
function arrive() {
  clearTimeout(arriving);
  const next = Object.keys(EXTRAS).find((id) => !added.has(id));
  if (!next) return;
  arriving = setTimeout(() => {
    if (demo.run) return;
    if (next !== "profiles" || !panel.querySelector(".foot").matches(":hover, :focus-within")) add(next);
    arrive();
  }, next === "sound" ? 1500 : 450);
}
function say(text) {
  const line = $("say"), words = line.firstElementChild, before = line.offsetWidth;
  words.removeAttribute("data-t");
  if (words.textContent === text) return;
  words.textContent = text;
  if (calm) return;
  // The dark ground stays and only grows to its new width; fading it would let the bright sun through.
  const side = Math.max(0, (line.offsetWidth - before) / 2), timing = { duration: 240, easing: "cubic-bezier(.2, .8, .2, 1)" };
  line.animate([{ clipPath: `inset(0 ${side}px round 12px)` }, { clipPath: "inset(0 0px round 12px)" }], timing);
  words.animate([{ opacity: 0, transform: "translateY(6px)" }, { opacity: 1, transform: "none" }], timing);
}

const saySwitch = (name, on) => say(on ? name : `${name}: ${T.state_off}`);

// Values glide to where they go; the next move takes over from where they are.
let gliding = 0;
function glide(targets, ms = 700) {
  cancelAnimationFrame(gliding);
  if (calm) ms = 1;
  now.goal = [...targets];
  const from = [...now.level], begun = performance.now();
  return new Promise((done) => {
    const step = (time) => {
      const part = Math.max(0, Math.min(1, (time - begun) / ms)), eased = part * part * (3 - 2 * part);
      now.level = from.map((value, i) => value + (targets[i] - value) * eased);
      drawPanel();
      if (part < 1) gliding = requestAnimationFrame(step); else done();
    };
    gliding = requestAnimationFrame(step);
  });
}
// Moves within three seconds are one change, which can be taken back for half a minute.
function remember() {
  if (!kept.undo || performance.now() - kept.at > 3000) kept.undo = now.goal.map((level, i) => [Math.round(level), Math.round(now.dim[i])]);
  kept.at = performance.now();
  clearTimeout(kept.timer);
  kept.timer = setTimeout(() => { kept.undo = null; drawPanel(); }, 30000);
}
function setLevel(key, value) {
  remember();
  cancelAnimationFrame(gliding);
  now.off = false;
  now.profile = "";
  now.level = [...now.goal];
  for (const i of covers(key)) {
    now.level[i] = value;
    now.on[i] = true;
    kept.focus?.delete(i);
  }
  now.goal = [...now.level];
  drawPanel();
}
function undo() {
  if (!canUndo()) return;
  const back = kept.undo;
  kept.undo = now.goal.map((level, i) => [Math.round(level), Math.round(now.dim[i])]);  // what is given up
  kept.at = -Infinity;
  now.dim = back.map(([, dim]) => dim);
  now.profile = "";
  glide(back.map(([level]) => level), 260);
}
function useProfile(id) {
  now.off = false;
  now.on = [true, true, true];
  if (now.profile === id && kept.profile) {  // the one in use gives back what was before it
    now.profile = "";
    now.night = kept.profile.night;
    glide(kept.profile.level);
    kept.profile = null;
    saySwitch(T["profile_" + id], false);
    return;
  }
  setFocus(false);
  setPresent(false);
  if (!now.profile) kept.profile = { level: [...now.goal], night: now.night };
  now.profile = id;
  now.night = PROFILES[id].night;
  glide(PROFILES[id].level);
  say(T["profile_" + id]);
}
function setFocus(on) {  // the middle one is the one in use
  if (on === now.focus) return;
  if (on) {
    setPresent(false);
    now.profile = "";
    kept.focus = new Map([0, 2].filter((i) => now.goal[i] > 20).map((i) => [i, now.goal[i]]));
    glide(now.goal.map((level, i) => kept.focus.has(i) ? 20 : level), 350);
  } else {
    glide(now.goal.map((level, i) => kept.focus?.get(i) ?? level), 350);
    kept.focus = null;
  }
  now.focus = on;
}
function setPresent(on) {  // raises what is darker
  if (on === now.present) return;
  if (on) {
    setFocus(false);
    kept.present = now.goal.map((level) => [level, Math.max(level, 80)]);
    glide(kept.present.map(([, level]) => level), 350);
  } else {
    glide(now.goal.map((level, i) => level === kept.present[i][1] ? kept.present[i][0] : level), 350);
    kept.present = null;
  }
  now.present = on;
}
// Every screen goes dark until the mouse or a key wakes them. The panel stays here: on the page it is
// not on one of those screens.
const WAKES = ["pointermove", "pointerdown", "keydown", "wheel"];
let sleeping = 0, wokenAt = -Infinity;
function wake(event) {
  if (event.type !== "wheel") wokenAt = performance.now();  // the click it belongs to must not turn them off again
  screensOn();
}
function screensOff() {
  if (now.off) return screensOn();
  if (performance.now() - wokenAt < 700) return;
  now.off = true;
  say(T.screens_off);
  drawPanel();
  sleeping = setTimeout(() => WAKES.forEach((kind) => addEventListener(kind, wake, { capture: true, passive: true })), 1200);
}
function screensOn() {
  clearTimeout(sleeping);
  WAKES.forEach((kind) => removeEventListener(kind, wake, true));
  now.off = false;
  drawPanel();
  say(T.p_try);
}
function openDrawer(on) {
  clearTimeout(openDrawer.timer);
  now.drawer = on;
  drawPanel();
}
function chooseHold(choice) {
  const clock = new Date(), minutes = clock.getHours() * 60 + clock.getMinutes();
  now.hold = choice;
  now.until = choice === 1 ? (minutes + 60) % 1440 : choice === 2 ? (minutes + 180) % 1440 : choice === 3 ? 420 : 0;
  drawPanel();
  say(choice ? holdText() : T.resume);
  clearTimeout(openDrawer.timer);
  openDrawer.timer = setTimeout(() => openDrawer(false), 900);
}
function useTool(id) {
  if (id === "settings") return $("inside").scrollIntoView();
  if (id === "theme") return chooseTheme(root.dataset.theme === "dark" ? "light" : "dark");
  if (id === "undo") { say(T.undo_level); return undo(); }
  if (id === "hold") return openDrawer(!now.drawer);
  if (id === "off") return screensOff();
  if (id === "one") rearrange(() => { now.one = !now.one; });
  if (id === "focus") setFocus(!now.focus);
  if (id === "present") setPresent(!now.present);
  if (id === "sound" || id === "night") now[id] = !now[id];
  drawPanel();
  if (id === "one") say(now.one ? T.linked : members().length ? cardName("group") : T.each_monitor);
  else saySwitch(T[{ focus: "focus_mode", present: "present", sound: "sound_all", night: "night_light" }[id]], now[id]);
}
// The first one is marked, the second joins it, further ones come along. On the shared card the
// button parts them all, on one of its monitors only that one. All of them together are the one
// slider for all.
function pair(key) {
  const i = Number(key), group = members(), member = group.includes(i);
  if (Number.isInteger(i) && !member && !group.length && (now.marked < 0 || now.marked === i)) {
    now.marked = now.marked < 0 ? i : -1;
    drawPanel();
    return say(T[now.marked < 0 ? "pair_join" : "pair_next"]);
  }
  rearrange(() => {
    if (key === "all" || key === "group" || (member && group.length < 3)) { now.together = [false, false, false]; now.group = false; }
    else if (member) now.together[i] = false;
    else if (group.length) now.together[i] = true;
    else { now.together = [0, 1, 2].map((n) => n === i || n === now.marked); now.open = -1; now.group = false; }
    now.marked = -1;
    now.one = now.together.every(Boolean);
    if (now.one) { now.together = [false, false, false]; now.group = false; now.open = -1; }
  });
  say(now.one ? T.linked : members().length ? cardName("group") : T.pair_split);
}
function expand(key) {  // one open card at a time; a group stays open around its monitors
  if (key === "all") return;
  rearrange(() => {
    const i = Number(key);
    if (key === "group") { now.group = !now.group; now.open = -1; return; }
    if (!members().includes(i)) now.group = false;
    now.open = now.open === i ? -1 : i;
  });
}

// Says what the pointed button does, in a bubble above it, as in the program.
const hint = {
  of: null, bubble: document.createElement("div"),
  show(button) {
    if (!button || !button.getClientRects().length || button.closest("[inert]") || button.getAttribute("aria-expanded") === "true") return this.hide();
    this.of = button;
    write(this.bubble, button.getAttribute("aria-label"));
    this.bubble.classList.add("on");
    const box = button.getBoundingClientRect(), frame = panel.contains(button) ? panel.getBoundingClientRect() : { left: 0, right: root.clientWidth };
    const wide = this.bubble.offsetWidth, high = this.bubble.offsetHeight;
    const left = Math.max(frame.left + 8, Math.min(frame.right - 8 - wide, (box.left + box.right) / 2 - wide / 2));
    const top = box.top - high - 5 > 60 ? box.top - high - 5 : box.bottom + 5;
    this.bubble.style.transform = `translate(${Math.round(left)}px, ${Math.round(top)}px)`;
  },
  refresh() { if (this.of) this.show(this.of); },
  follow(until = performance.now() + 320) {  // the button moves with the panel, or away from the pointer
    if (!this.of) return;
    if (!demo.run && !this.of.matches(":hover, :focus-visible")) return this.hide();
    this.show(this.of);
    if (performance.now() < until) requestAnimationFrame(() => this.follow(until));
  },
  hide() { this.of = null; this.bubble.classList.remove("on"); },
};
hint.bubble.className = "hint";
hint.bubble.setAttribute("aria-hidden", "true");
document.body.append(hint.bubble);
const named = (target) => target.closest?.("button[data-l]") ?? null;
document.addEventListener("pointerover", (event) => { if (event.pointerType !== "touch" && named(event.target) !== hint.of) hint.show(named(event.target)); });
document.addEventListener("focusin", (event) => { if (event.target.matches(":focus-visible")) hint.show(named(event.target)); });
const hovers = matchMedia("(hover: hover)");
document.addEventListener("focusout", () => hint.show(hovers.matches ? document.querySelector("button[data-l]:hover") : null));  // the pointed one keeps its bubble
root.addEventListener("pointerleave", () => hint.hide());
addEventListener("scroll", () => hint.hide(), { passive: true });

// The cards can be put in another order: a header is taken and carried up or down.
let carried = false;
function carry(event, key) {
  if (event.button || event.pointerType === "touch" || event.target.closest("button.tie") || now.one) return;
  const blocks = shownCards().filter((one) => one === "group" || !members().includes(Number(one)));
  const mine = key === "group" || members().includes(Number(key)) ? "group" : key;
  const parts = (one) => one === "group" ? ["group", ...(now.group ? members().map(String) : [])].map((part) => card[part]) : [card[one]];
  const from = blocks.indexOf(mine), gap = parseFloat(getComputedStyle(cardBox).rowGap) || 0;
  const heights = blocks.map((one) => { const own = parts(one); return own.at(-1).getBoundingClientRect().bottom - own[0].getBoundingClientRect().top; });
  const y = event.clientY;
  let place = from, on = false;
  const move = (e) => {
    const moved = e.clientY - y;
    if (!on && Math.abs(moved) < 6) return;
    if (!on) { on = true; hint.hide(); parts(mine).forEach((part) => part.classList.add("lifted")); }
    const tops = [];
    heights.reduce((top, high, n) => { tops[n] = top; return top + high + gap; }, 0);
    place = from;
    const top = tops[from] + moved, bottom = top + heights[from];
    blocks.forEach((one, n) => {
      const middle = tops[n] + heights[n] / 2;
      if (n < from && top < middle) --place;
      if (n > from && bottom > middle) ++place;
    });
    const order = blocks.map((one, n) => n).filter((n) => n !== from);
    order.splice(place, 0, from);
    let next = 0;
    for (const n of order) {
      const shift = n === from ? moved : next - tops[n];
      parts(blocks[n]).forEach((part) => { part.style.transform = shift ? `translateY(${shift}px)` : ""; });
      next += heights[n] + gap;
    }
  };
  const up = () => {
    ["pointermove", "pointerup", "pointercancel"].forEach((kind) => removeEventListener(kind, kind === "pointermove" ? move : up));
    if (!on) return;
    carried = true;
    setTimeout(() => { carried = false; }, 0);
    const order = blocks.filter((one) => one !== mine);
    order.splice(place, 0, mine);
    rearrange(() => {
      now.order = order.flatMap((one) => covers(one));
      Object.values(card).forEach((element) => { element.style.transition = "none"; element.style.transform = ""; element.classList.remove("lifted"); });
    });
    requestAnimationFrame(() => Object.values(card).forEach((element) => { element.style.transition = ""; }));
  };
  addEventListener("pointermove", move);
  addEventListener("pointerup", up);
  addEventListener("pointercancel", up);
}

for (const [key, element] of Object.entries(card)) {
  const i = Number(key), head = element.querySelector(".head"), level = element.querySelector(".level");
  level.addEventListener("input", () => setLevel(key, Number(level.value)));
  element.addEventListener("wheel", (event) => {  // over the slider the wheel turned is under the pointer
    const slider = event.target.closest(".line2")?.querySelector("input") ?? (event.target.closest(".head, .bar2") ? level : null);
    if (!slider) return;
    event.preventDefault();
    demo.stop();
    slider.value = Math.max(0, Math.min(100, Number(slider.value) - Math.sign(event.deltaY) * 5));
    slider.dispatchEvent(new Event("input"));
  }, { passive: false });
  head.addEventListener("click", (event) => { if (!carried && !event.target.closest(".tie")) { event.preventDefault(); expand(key); } });
  head.addEventListener("pointerdown", (event) => carry(event, key));
  element.querySelector(".tie")?.addEventListener("click", () => pair(key));
  all(".line2 input", element).forEach((slider) => slider.addEventListener("input", () => {
    if (slider.dataset.of === "dim") remember(); else if (slider.dataset.of === "volume") pulse(i);
    now.profile = "";
    now[slider.dataset.of][i] = Number(slider.value);
    drawPanel();
  }));
  all("[data-port]", element).forEach((button) => button.addEventListener("click", () => { now.input[i] = Number(button.dataset.port); drawPanel(); say(`${T.input}: ${button.textContent.trim()}`); }));
  element.querySelector(".kill")?.addEventListener("click", () => { now.on[i] = !now.on[i]; drawPanel(); saySwitch(monitorName(i), now.on[i]); });
}
// The sound of one monitor is heard for a moment while its volume moves.
const heard = [];
function pulse(i) {
  const monitor = desk.monitors[i];
  clearTimeout(heard[i]);
  requestAnimationFrame(() => { monitor.style.setProperty("--sound", now.volume[i] / 100); monitor.classList.add("loud"); });
  heard[i] = setTimeout(drawPanel, 900);
}
all("[data-profile]", panel).forEach((button) => button.addEventListener("click", () => useProfile(button.dataset.profile)));
all("[data-tool]", panel).forEach((button) => button.addEventListener("click", () => useTool(button.dataset.tool)));
all("[data-hold]", panel).forEach((button) => button.addEventListener("click", () => chooseHold(Number(button.dataset.hold))));
panel.addEventListener("keydown", (event) => { if (event.key === "Escape" && now.drawer) openDrawer(false); });

let touched = false;
// The demo: a hand goes through the panel. The first touch of a person ends it.
const demo = {
  run: null,
  async play() {
    this.stop();
    const run = this.run = new Run(), hand = panel.querySelector(".hand");
    showPlaying($("demo"), true);
    panel.classList.add("shown");
    const move = (element, part = .5) => {
      const box = element.getBoundingClientRect(), from = panel.getBoundingClientRect(), x = document.dir === "rtl" && part !== .5 ? 1 - part : part;
      hand.style.transform = `translate(${box.left - from.left + box.width * x}px, ${box.top - from.top + box.height / 2}px)`;
    };
    const click = async (element, act) => {
      move(element);
      await run.wait(620);
      hint.show(named(element));
      if (hint.of) await run.wait(650);  // time to read the bubble
      hand.classList.add("down");
      element.classList.add("hit");
      act();
      await run.wait(180);
      hand.classList.remove("down");
      element.classList.remove("hit");
      await run.wait(420);
      hint.hide();
    };
    const drag = async (key, value) => {
      const slider = card[key].querySelector(".level"), from = cardLevel(key), on = (level) => .02 + level / 100 * .96;
      move(slider, on(from));
      await run.wait(620);
      hand.classList.add("down", "drag");
      for (let n = 1; n <= 24; ++n) {
        const at = from + (value - from) * (n / 24) ** 1.3;
        setLevel(key, at);
        move(slider, on(at));
        await run.wait(28);
      }
      hand.classList.remove("down", "drag");
      await run.wait(300);
    };
    const head = (key) => card[key].querySelector(".more"), tie = (key) => card[key].querySelector(".tie"), port = (n) => card[0].querySelector(`[data-port="${n}"]`);
    try {
      setFocus(false);
      setPresent(false);
      clearTimeout(arriving);
      added.clear();
      rearrange(() => Object.assign(now, { open: -1, group: false, one: false, night: false, sound: false, off: false, drawer: false, hold: 0, profile: "", marked: -1, dim: [0, 0, 0], on: [true, true, true], input: [0, 1, 0], order: [0, 1, 2], together: [false, false, false] }));
      await glide(start, 400);
      say(T.brightness);
      await drag(0, 25);
      await drag(0, 80);
      for (const id of ["sound", "present", "night", "hold", "undo"]) {  // now more is put on the panel
        add(id);
        if (tool(id).hidden) continue;  // undo comes with the first change
        say(T[EXTRAS[id]]);
        await run.wait(650);
      }
      await click(head(0), () => expand("0"));
      say([T.dimming, T.contrast, T.volume, T.input].join(" · "));
      await run.wait(900);
      await click(port(1), () => { now.input[0] = 1; drawPanel(); say(`${T.input}: USB-C`); });
      await run.wait(900);
      await click(port(0), () => { now.input[0] = 0; drawPanel(); });
      await click(head(0), () => expand("0"));
      await click(tie(0), () => pair("0"));
      await click(tie(2), () => pair("2"));
      await drag("group", 35);
      await drag("group", 80);
      await click(tie(1), () => pair("1"));
      await drag("all", 45);
      await click(tool("one"), () => useTool("one"));
      await click(tool("focus"), () => useTool("focus"));
      await run.wait(900);
      await click(tool("focus"), () => useTool("focus"));
      await click(tool("undo"), () => useTool("undo"));
      await click(tool("sound"), () => useTool("sound"));
      await run.wait(1300);
      await click(tool("sound"), () => useTool("sound"));
      add("profiles");
      say(T.page_profiles);
      await run.wait(1100);
      await click(panel.querySelector("[data-profile=film]"), () => useProfile("film"));
      await run.wait(1300);
      await click(tool("off"), () => { now.off = true; drawPanel(); say(T.screens_off); });
      await run.wait(900);
      now.off = false;
      await click(panel.querySelector("[data-profile=work]"), () => useProfile("work"));
      await run.wait(900);
      say(T.p_try);
      this.stop();
    } catch (stopped) {
      if (stopped !== run) throw stopped;
    }
  },
  stop() {
    if (!this.run) return;
    this.run.stop();
    this.run = null;
    panel.classList.remove("shown");
    all(".hit", panel).forEach((element) => element.classList.remove("hit"));
    panel.querySelector(".hand").classList.remove("down", "drag");
    hint.hide();
    if (now.off) { now.off = false; drawPanel(); }
    showPlaying($("demo"), false);
    arrive();
  },
};
function showPlaying(button, on) {
  button.classList.toggle("on", on);
  button.querySelector(".icon").outerHTML = icon(on ? "stop" : "play");
  const words = button.querySelector("[data-t]");
  if (words) words.dataset.t = on ? "p_stop" : "p_play", words.textContent = T[words.dataset.t];
  else button.dataset.l = on ? "p_stop" : "p_play", name(button);
}
$("demo").addEventListener("click", () => {
  touched = true;
  if (demo.run) return demo.stop();
  if (panel.getBoundingClientRect().bottom > innerHeight) document.querySelector(".hero .desk").scrollIntoView({ block: "start" });
  demo.play();
});
panel.addEventListener("pointerdown", () => { touched = true; if (demo.run) demo.stop(); else if (!arriving) arrive(); }, true);
panel.addEventListener("keydown", () => { touched = true; if (demo.run) demo.stop(); else if (!arriving) arrive(); }, true);
visible($("top"), () => {}, () => demo.stop(), .05);

// ---------------------------------------------------------------- the stage

const stage = $("stage"), scenery = new Desk(stage.querySelector(".desk")), prop = stage.querySelector(".prop");
const keys = (...names) => `<div class="keys">${names.map((key) => `<kbd>${key}</kbd>`).join("<i>+</i>")}</div>`;
const meter = (picture, value) => `<div class="meter">${icon(picture)}<span><b style="width:${value}%"></b></span><output>${percent(value)}</output></div>`;
const note = (picture, text) => show(`<div class="note">${icon(picture)}${text}</div>`);
const show = (html) => { prop.innerHTML = html; };
const measure = (value, text) => {
  const bar = prop.querySelector(".meter b"), output = prop.querySelector(".meter output");
  bar.style.width = value + "%";
  cancelAnimationFrame(output.counting);
  if (text !== undefined) { output.textContent = text; return; }
  const follow = () => {  // reads where the knob is
    const at = bar.offsetWidth / bar.parentElement.offsetWidth * 100;
    const there = Math.abs(at - value) < 1 || !bar.isConnected;
    output.textContent = percent(Math.round(there ? value : at));
    if (!there) output.counting = requestAnimationFrame(follow);
  };
  follow();
};
const hold = async (run) => {
  prop.querySelector(".keys").classList.add("down");
  await run.wait(260);
};
const letGo = () => prop.querySelector(".keys").classList.remove("down");

// Each one gets a clean desk and tells its story once.
const SCENES = [
  ["wheel", "mouse", "wheel", "wheel_on", async (s, run) => {
    show(`<div class="tray"><i></i><i></i><img src="images/icon.png" alt=""><b>${clockText(444)}</b></div><div class="roll">${icon("mouse")}</div>`);
    s.set({ tag: true });
    await run.wait(900);
    for (const goal of [30, 95, 70]) {
      const from = s.state.level, up = goal > from;
      prop.querySelector(".roll").className = "roll " + (up ? "up" : "low");
      for (let v = from; up ? v <= goal : v >= goal; v += up ? 5 : -5) { s.set({ level: v }); await run.wait(75); }
      prop.querySelector(".roll").className = "roll";
      await run.wait(700);
    }
  }],
  ["one", "link", "linked", "about_panel_link", async (s, run) => {
    show(meter("sun", 80));
    s.set({ level: [30, 80, 55], tag: true });
    await run.wait(1100);
    for (const value of [80, 35, 90]) { s.set({ level: value, lit: true }); measure(value); await run.wait(1300); }
  }],
  ["match", "equal", "match", "match_detail", async (s, run) => {
    show(meter("sun", 70));
    s.set({ level: [38, 92, 60], tag: percent(70), tint: [-.15, .1, 0] });
    await run.wait(2100);
    show(`<div class="note">${icon("check")}${T.match_on}</div>`);
    s.set({ level: 70, tint: 0, lit: true });
    await run.wait(2400);
  }],
  ["sound", "sound", "sound_all", "sound_all_detail", async (s, run) => {
    show(meter("sound", 40));
    s.set({ view: ["win", "video", "win"], sound: [0, 60, 0] });
    await run.wait(1700);
    s.set({ sound: 40, tag: percent(40) });
    await run.wait(1500);
    measure(90); s.set({ sound: 90, tag: 90 });
    await run.wait(1500);
    measure(60); s.set({ sound: [20, 60, 100], tag: [20, 60, 100] });
    await run.wait(2000);
  }],
  ["input", "input", "input", "about_input", async (s, run) => {
    const ports = (at) => show(`<div class="switch">${sources.slice(0, 2).map((port, n) => `<b class="${n === at ? "on" : ""}">${port}</b>`).join("")}</div>`);
    ports(1); s.set({ tag: ["", "USB-C", ""] });
    await run.wait(1300);
    ports(0); s.set({ on: [true, false, true], tag: "" });
    await run.wait(650);
    s.set({ on: true, view: ["win", "other", "win"], tag: ["", "HDMI", ""] });
    await run.wait(2100);
    ports(1); s.set({ on: [true, false, true], tag: "" });
    await run.wait(650);
    s.set({ on: true, view: "win", tag: ["", "USB-C", ""] });
    await run.wait(1300);
  }],
  ["dimming", "dim", "dimming", "about_dimming", async (s, run) => {
    show(meter("dim", 0));
    s.set({ level: 40, tag: true });
    await run.wait(800);
    s.set({ level: 0 });
    await run.wait(1300);
    for (const value of [40, 85]) { measure(value); s.set({ extra: value / 100 }); await run.wait(1200); }
    measure(0); s.set({ extra: 0, level: 60 });
    await run.wait(900);
  }],
  ["key", "key", "key_power", "about_power", async (s, run) => {
    show(keys("Ctrl", "Alt", "F9"));
    await run.wait(1000);
    await hold(run); s.set({ on: [false, true, false] });
    await run.wait(300); letGo();
    await run.wait(1700);
    await hold(run); s.set({ on: true });
    await run.wait(300); letGo();
    await run.wait(1500);
  }],
  ["lock", "lock", "power_lock", "p_lock_text", async (s, run) => {
    show(keys("Win", "L"));
    await run.wait(900);
    await hold(run); s.set({ view: "locked" });
    await run.wait(300); letGo();
    await run.wait(900);
    s.set({ on: [false, true, false] });
    await run.wait(2100);
    s.set({ view: "win", on: true });
    await run.wait(1500);
  }],
  ["focus", "eye", "focus_mode", "about_panel_focus", async (s, run) => {
    for (const at of [1, 0, 2, 1]) {
      note("eye", `${T.monitor} ${at + 1}`);
      s.set({ level: [0, 1, 2].map((i) => i === at ? 90 : 18), lit: [0, 1, 2].map((i) => i === at) });
      await run.wait(1450);
    }
  }],
  ["present", "present", "present", "present_detail", async (s, run) => {
    note("cup", T.break_reminder);
    s.set({ level: 45, toast: ["", "", T.break_reminder] });
    await run.wait(1500);
    note("present", T.present);
    s.set({ level: 100, view: ["win", "slides", "win"], toast: ["", T.present_text, ""], lit: [false, true, false] });
    await run.wait(2700);
    s.set({ toast: "" });
    await run.wait(1100);
    note("again", percent(45));
    s.set({ level: 45, view: "win", lit: false });
    await run.wait(1100);
  }],
  ["idle", "timer", "idle_dim", "idle_detail", async (s, run) => {
    show(`<div class="count">${icon("mouse")}<b></b></div>`);
    for (const left of ["0:03", "0:02", "0:01", "0:00"]) { prop.querySelector("b").textContent = left; await run.wait(620); }
    s.set({ level: 12 });
    await run.wait(2100);
    prop.querySelector(".count").classList.add("shake"); prop.querySelector("b").textContent = "0:03"; s.set({ level: 80 });
    await run.wait(1500);
  }],
  ["game", "game", "game", "about_game", async (s, run) => {
    show(`<div class="note">${icon("work")}${T.profile_work}</div>`);
    s.set({ level: 70, tag: true });
    await run.wait(1300);
    show(`<div class="note">${icon("game")}${T.profile_game}</div>`);
    s.set({ level: [15, 100, 15], view: ["win", "game", "win"] });
    await run.wait(3000);
    show(`<div class="note">${icon("work")}${T.profile_work}</div>`);
    s.set({ level: 70, view: "win" });
    await run.wait(1200);
  }],
  ["night", "warm", "night_light", "about_night_light", async (s, run) => {
    show(meter("warm", 0));
    s.set({ level: 70 });
    await run.wait(800);
    for (const value of [35, 70, 100, 48]) { measure(value); s.set({ warm: value / 100 }); await run.wait(950); }
  }],
  ["theme", "picture", "theme", "about_wallpaper", async (s, run) => {
    const flip = (dark) => show(`<div class="flip ${dark ? "dark" : ""}">${icon("sun")}<span></span>${icon("moon")}</div>`);
    flip(false);
    await run.wait(1200);
    prop.querySelector(".flip").classList.add("dark"); s.set({ dark: true });
    await run.wait(2300);
    prop.querySelector(".flip").classList.remove("dark"); s.set({ dark: false });
    await run.wait(1500);
  }],
  ["break", "cup", "break_reminder", "break_detail", async (s, run) => {
    show(`<div class="ring"><svg viewBox="0 0 48 48"><circle cx="24" cy="24" r="20"/><circle class="go" cx="24" cy="24" r="20" pathLength="1"/></svg>${icon("cup")}</div>`);
    await run.wait(700);
    s.set({ toast: ["", T.break_text, ""] });
    prop.querySelector(".ring").classList.add("run");
    await run.wait(4200);
    s.set({ toast: "" });
    await run.wait(700);
  }],
  ["awake", "awake", "awake", "about_awake", async (s, run) => {
    show(`<div class="count">${icon("timer")}<b></b></div>`);
    s.set({ view: ["win", "video", "win"], lit: [false, true, false] });
    for (const left of ["0:10", "0:20", "0:30", "0:40", "0:50", "1:00"]) { prop.querySelector("b").textContent = left; await run.wait(520); }
    s.set({ level: [12, 80, 12] });
    await run.wait(1700);
    s.set({ level: 80 });
    await run.wait(700);
  }],
  ["group", "group", "group", "about_group", async (s, run) => {
    show(meter("sun", 70));
    s.set({ level: [70, 90, 70], tag: true, lit: [true, false, true] });
    await run.wait(1000);
    for (const value of [25, 95, 50]) { measure(value); s.set({ level: [value, 90, value] }); await run.wait(1300); }
  }],
  ["attached", "plug", "attached", "about_attached", async (s, run) => {
    show(`<div class="lead">${icon("plug")}</div>`);
    scenery.element.classList.add("apart");
    s.set({ level: 40, on: [true, true, false] });
    await run.wait(1500);
    scenery.element.classList.remove("apart");
    prop.firstChild.classList.add("in");
    await run.wait(700);
    s.set({ on: true });
    await run.wait(700);
    show(`<div class="note">${icon("work")}${T.profile_work}</div>`);
    s.set({ level: 85, lit: true, tag: true });
    await run.wait(2000);
  }],
  ["battery", "battery", "battery", "about_battery", async (s, run) => {
    show(`<div class="cell"><u></u>${icon("plug")}</div>`);
    s.set({ level: 90, tag: true });
    await run.wait(1200);
    prop.querySelector(".cell").classList.add("free");
    await run.wait(500);
    s.set({ level: 45 });
    await run.wait(2300);
    prop.querySelector(".cell").classList.remove("free");
    s.set({ level: 90 });
    await run.wait(1200);
  }],
  ["sensor", "sensor", "light_auto", "about_light_sensor", async (s, run) => {
    show(`<div class="lamp">${icon("sun")}</div>`);
    for (const value of [20, 60, 100, 35]) { prop.firstChild.style.setProperty("--glow", value / 100); s.set({ level: value, tag: true }); await run.wait(1250); }
  }],
  ["command", "terminal", "command_line", "about_commands", async (s, run) => {
    show('<div class="shell"><span></span></div>');
    const line = prop.querySelector("span");
    const type = async (text) => {
      line.textContent = "";
      for (const letter of text) { line.textContent += letter; await run.wait(38); }
      await run.wait(250);
    };
    await type("Monilux.exe --set 40"); s.set({ level: 40, tag: true });
    await run.wait(1100);
    await type("Monilux.exe --profile Work"); s.set({ level: 85, lit: true });
    await run.wait(1500);
  }],
  ["clean", "clean", "cleaning", "about_cleaning", async (s, run) => {
    show(`<div class="keys still"><kbd>Q</kbd><kbd>W</kbd><kbd>E</kbd><kbd>R</kbd><kbd>T</kbd><em>${icon("lock")}</em></div>`);
    s.set({ view: "wipe" });
    await run.wait(700);
    prop.querySelector(".keys").classList.add("shut");
    await run.wait(4200);
    s.set({ view: "win" });
    prop.querySelector(".keys").classList.remove("shut");
    await run.wait(900);
  }],
];
const LENGTH = { wheel: 5800, one: 5000, match: 4500, sound: 6700, input: 6000, dimming: 5400, key: 5320, lock: 5960, focus: 5800, present: 6400, idle: 6100, game: 5500, night: 4600, theme: 5000, break: 5600, clean: 5800, awake: 5520, group: 4900, attached: 4900, battery: 5200, sensor: 5000, command: 4850 };

const picks = $("picks");
picks.innerHTML = SCENES.map(([id, picture, title]) => `<button type="button" data-scene="${id}" aria-pressed="false">${icon(picture)}<span data-t="${title}"></span><u></u></button>`).join("");
const show2 = {
  at: 0, run: null, wanted: !calm, seen: false,
  name() {
    const scene = SCENES[this.at];
    stage.querySelector("h3").textContent = T[scene[2]];
    stage.querySelector("p").textContent = T[scene[3]];
    all("button", picks).forEach((button, i) => press(button, i === this.at));
  },
  async play(at = this.at) {
    this.halt();
    const run = this.run = new Run();
    showPlaying($("run"), true);
    try {
      for (;; at = (at + 1) % SCENES.length) {
        this.at = at;
        const [id, , , , tell] = SCENES[at], button = picks.children[at];
        this.name();
        button.style.setProperty("--length", LENGTH[id] + 500 + "ms");
        button.classList.add("runs");
        scenery.element.classList.remove("apart");
        scenery.start();
        stage.dataset.scene = id;
        await tell(scenery, run);
        await run.wait(500);
        button.classList.remove("runs");
        if (calm) return this.halt();
      }
    } catch (stopped) {
      if (stopped !== run) throw stopped;
    }
  },
  halt() {
    this.run?.stop();
    this.run = null;
    all(".runs", picks).forEach((button) => button.classList.remove("runs"));
    showPlaying($("run"), false);
  },
};
[...picks.children].forEach((button, i) => button.addEventListener("click", () => {
  show2.wanted = true;
  show2.play(i);
  if (stage.getBoundingClientRect().top < 0) stage.scrollIntoView({ block: "start" });
}));
$("run").addEventListener("click", () => { show2.wanted = !show2.run; if (show2.run) show2.halt(); else show2.play(); });
later.push(() => show2.run ? show2.play() : show2.name());

// ---------------------------------------------------------------- the two looks of Windows

const PAPERS = {
  hills: (night) => LAND(night),
  sky: (night) => night
    ? '<rect width="320" height="180" fill="#0d1030"/><ellipse cx="170" cy="90" rx="230" ry="34" transform="rotate(-24 170 90)" fill="#5b4bb0" opacity=".35"/><ellipse cx="170" cy="90" rx="190" ry="15" transform="rotate(-24 170 90)" fill="#b59be8" opacity=".3"/>' + Array.from({ length: 60 }, (_, n) => `<circle cx="${n * 73 % 320}" cy="${n * 47 % 180}" r="${.4 + n % 4 * .25}" fill="#fff"/>`).join("")
    : '<rect width="320" height="180" fill="#7db7f2"/><rect y="90" width="320" height="90" fill="#b9dafa" opacity=".6"/><g fill="#fff"><path d="M30 78a14 14 0 0 1 26-7 17 17 0 0 1 32 4 11 11 0 0 1 2 21H34a10 10 0 0 1-4-18z"/><path opacity=".85" d="M196 52a12 12 0 0 1 22-6 15 15 0 0 1 28 4 9 9 0 0 1 2 18h-48a9 9 0 0 1-4-16z"/><path opacity=".7" d="M140 134a16 16 0 0 1 30-8 20 20 0 0 1 37 5 12 12 0 0 1 2 24h-64a12 12 0 0 1-5-21z"/></g>',
  waves: (night) => (night ? ["#120f2e", "#2a1f63", "#4a2f8f", "#7b3f9e", "#b5507f"] : ["#fff1dc", "#ffd3a1", "#ffae7a", "#f08a86", "#b678c4"]).map((colour, n) => n ? `<path fill="${colour}" d="M0 ${40 + n * 27}c60-${34 - n * 4} 110 ${26 - n * 2} 170 0s100-${24 + n * 2} 150 0v180H0z"/>` : `<rect width="320" height="180" fill="${colour}"/>`).join(""),
  blends: (night) => `<defs><radialGradient id="b1${night}"><stop stop-color="${night ? "#7c3aed" : "#ffb35c"}"/><stop offset="1" stop-color="${night ? "#7c3aed" : "#ffb35c"}" stop-opacity="0"/></radialGradient><radialGradient id="b2${night}"><stop stop-color="${night ? "#0ea5b7" : "#ff7ea8"}"/><stop offset="1" stop-color="${night ? "#0ea5b7" : "#ff7ea8"}" stop-opacity="0"/></radialGradient></defs><rect width="320" height="180" fill="${night ? "#0c0a24" : "#fdeee6"}"/><circle cx="80" cy="40" r="150" fill="url(#b1${night})"/><circle cx="270" cy="150" r="150" fill="url(#b2${night})"/>`,
};
const COLOURS = ["#ff9234", "#8b5cf6", "#0ea5b7", "#e0457b", "#3fa34d"];
const vista = $("vista"), swap = $("swap");
const layer = (night) => `<div class="layer ${night ? "late" : "early"}"><div class="papers">${Object.values(PAPERS).map((paper) => `<svg viewBox="0 0 320 180" preserveAspectRatio="xMidYMid slice">${paper(night)}</svg>`).join("")}</div>
  <div class="app"><header><img src="images/icon.png" alt="">Monilux<i></i></header><aside><b data-t="page_general"></b><b data-t="day_night"></b><b data-t="page_profiles"></b><b data-t="page_keys"></b></aside><div class="rows"><p><span data-t="toggle_theme"></span><em class="on"></em></p><p><span data-t="focus_mode"></span><em></em></p><p><span data-t="night_light"></span><em class="on"></em></p><p class="slide"><span data-t="brightness"></span><u></u></p><p class="last"><strong data-t="settings"></strong></p></div></div>
  <div class="task"><i class="win4"></i><i></i><i></i><i></i><img src="images/icon.png" alt=""><b data-clock="${night ? 1140 : 420}"></b></div></div>`;
vista.innerHTML = layer(false) + layer(true) + '<svg class="pointer" viewBox="0 0 24 24"><path d="M5 2v17l4.5-4 2.8 6.5 3-1.3-2.8-6.3H19z" stroke-width="1.3" stroke-linejoin="round"/></svg>';
swap.innerHTML = icon("sun") + "<span></span>" + icon("moon");
const look = {
  night: false, kind: 0, tint: [0, 1], timer: 0, own: false,
  draw() {
    vista.classList.toggle("night", this.night);
    swap.classList.toggle("dark", this.night);
    press(swap, this.night);
    all(".papers", vista).forEach((papers) => [...papers.children].forEach((paper, n) => paper.classList.toggle("on", n === this.kind)));
    all(".layer", vista).forEach((one, n) => one.style.setProperty("--accent", COLOURS[this.tint[n]]));
    [...$("kinds").children].forEach((button, n) => press(button, n === this.kind));
    [...$("dots").children].forEach((button, n) => press(button, n === this.tint[Number(this.night)]));
  },
  play() {  // until somebody takes over
    clearInterval(this.timer);
    if (this.own || calm) return;
    let beat = 0;
    this.timer = setInterval(() => { if (++beat % 2) this.night = !this.night; else this.kind = (this.kind + 1) % 4; this.draw(); }, 2300);
  },
  take(change) { this.own = true; clearInterval(this.timer); change(); this.draw(); },
};
$("kinds").innerHTML = ["hills", "sky", "waves", "blends"].map((kind) => `<button type="button"><svg viewBox="0 0 320 180" preserveAspectRatio="xMidYMid slice" aria-hidden="true">${PAPERS[kind](false).replaceAll("false", "small")}</svg><span data-t="wallpaper_${kind}"></span></button>`).join("");
$("dots").innerHTML = COLOURS.map((colour) => `<button type="button" style="--dot:${colour}" data-l="accent"></button>`).join("");
swap.addEventListener("click", () => look.take(() => { look.night = !look.night; }));
[...$("kinds").children].forEach((button, n) => button.addEventListener("click", () => look.take(() => { look.kind = n; })));
[...$("dots").children].forEach((button, n) => button.addEventListener("click", () => look.take(() => { look.tint[Number(look.night)] = n; })));
look.draw();
visible(vista, () => look.play(), () => clearInterval(look.timer), .3);

// ---------------------------------------------------------------- the recording
// 40 s of Monilux 1.0.0 after a fresh start, four readings a second: private memory in MB, processor time as the
// share of one core. The panel was opened at 6 s and closed at 14 s.
const MEMORY = [[0, 3.21], [6.01, 3.26], [6.26, 11.29], [6.51, 10.34], [14.26, 5.17], [17.26, 4.52], [40, 4.53]];
const PROCESSOR = [[0, 0], [6.01, 0], [6.26, 31.3], [6.51, 0], [14.01, 0], [14.26, 6.3], [14.51, 0], [40, 0]];
const SHOWN = 24;
const reading = (list, time) => list.findLast((entry) => entry[0] <= time)[1];
function graph(canvas, list, top, time) {
  const wide = canvas.clientWidth, high = canvas.clientHeight, more = devicePixelRatio || 1;
  if (canvas.width !== Math.round(wide * more)) { canvas.width = Math.round(wide * more); canvas.height = Math.round(high * more); }
  const c = canvas.getContext("2d"), style = getComputedStyle(root);
  c.setTransform(more, 0, 0, more, 0, 0);
  c.clearRect(0, 0, wide, high);
  c.strokeStyle = style.getPropertyValue("--line");
  c.lineWidth = 1;
  c.beginPath();
  const slide = (time * 22) % 44;
  for (let x = wide - slide; x > 0; x -= 44) { c.moveTo(x, 0); c.lineTo(x, high); }
  for (let y = 1; y < 4; ++y) { c.moveTo(0, high * y / 4); c.lineTo(wide, high * y / 4); }
  c.stroke();
  const x = (t) => t / SHOWN * wide, y = (value) => high - 4 - value / top * (high - 14);
  c.beginPath();
  c.moveTo(0, y(list[0][1]));
  let last = list[0][1];
  for (const [t, value] of list.slice(1)) {
    if (t > time) break;
    c.lineTo(x(t), y(last));
    c.lineTo(x(t) + 2, y(value));
    last = value;
  }
  c.lineTo(x(time), y(last));
  const paint = c.createLinearGradient(0, 0, wide, 0);
  paint.addColorStop(0, "#8b5cf6");
  paint.addColorStop(1, "#ff9234");
  c.strokeStyle = paint;
  c.lineWidth = 2.5;
  c.lineJoin = "round";
  c.stroke();
  c.lineTo(x(time), high);
  c.lineTo(0, high);
  c.globalAlpha = .18;
  c.fillStyle = paint;
  c.fill();
  c.globalAlpha = 1;
  c.fillStyle = "#ff9234";
  c.beginPath();
  c.arc(x(time), y(last), 4.5, 0, 7);
  c.fill();
}
let recording = 0, at = SHOWN;
function drawRecord(time) {
  at = time;
  graph($("mem-graph"), MEMORY, 14, time);
  graph($("cpu-graph"), PROCESSOR, 100, time);
  $("mem").textContent = megabytes(reading(MEMORY, time));
  $("cpu").textContent = percent(Math.round(reading(PROCESSOR, time)));
  const phase = time < 6.01 ? 0 : time < 14.01 ? 1 : 2;
  all(".phases li").forEach((item, i) => item.classList.toggle("on", i === phase));
}
function playRecord() {
  cancelAnimationFrame(recording);
  if (calm) return drawRecord(SHOWN);
  const begun = performance.now();
  const step = (time) => {
    const part = Math.max(0, Math.min(1, (time - begun) / 10000));
    drawRecord(part * SHOWN);
    if (part < 1) recording = requestAnimationFrame(step);
  };
  recording = requestAnimationFrame(step);
}
$("record").addEventListener("click", playRecord);

// ---------------------------------------------------------------- a day: 20% at night, 80% by day

const time = $("time"), dot = $("dot"), clock = document.querySelector(".clock"), box = clock.querySelector(".line"), chart = clock.querySelector(".line > svg"), curve = clock.querySelector(".curve");
const today = new Desk(clock.querySelector(".desk"), 1), length = curve.getTotalLength();
function height(x) {  // of the curve at x, by halving
  let low = 0, high = length;
  for (let i = 0; i < 18; ++i) {
    const middle = (low + high) / 2;
    if (curve.getPointAtLength(middle).x < x) low = middle; else high = middle;
  }
  return curve.getPointAtLength(low).y;
}
function drawTime() {
  const minutes = Number(time.value), x = minutes / 1439 * 960, y = height(x);
  const level = Math.round(20 + (176 - y) / 132 * 60), dark = minutes < 420 || minutes >= 1140;
  dot.style.left = chart.getBoundingClientRect().left - box.getBoundingClientRect().left + x / 960 * chart.clientWidth + "px";
  dot.style.top = chart.getBoundingClientRect().top - box.getBoundingClientRect().top + y / 220 * chart.clientHeight + "px";
  const shown = clockText(minutes);
  $("hour").textContent = shown;
  $("state").textContent = [`${T.brightness} ${percent(level)}`, dark ? T.tab_dark : T.tab_light, ...(dark ? [T.night_light] : [])].join(" · ");
  time.setAttribute("aria-valuetext", `${shown}, ${$("state").textContent}`);
  today.set({ level, dark, warm: dark ? .8 : 0, tag: percent(level) });
}
let dayRun = 0;
function playDay() {
  cancelAnimationFrame(dayRun);
  const begun = performance.now();
  const step = (when) => {
    const part = calm ? 1 : Math.max(0, Math.min(1, (when - begun) / 9000));
    time.value = 240 + part * 1080;
    drawTime();
    if (part < 1) dayRun = requestAnimationFrame(step);
  };
  dayRun = requestAnimationFrame(step);
}
time.addEventListener("input", () => { cancelAnimationFrame(dayRun); drawTime(); });
$("run-day").addEventListener("click", playDay);
later.push(drawTime);

// ---------------------------------------------------------------- pages, questions

const PAGES = [["general", "gear", "page_general"], ["monitors", "monitor", "page_monitors"], ["day", "sun", "day_night"], ["profiles", "star", "page_profiles"], ["keys", "key", "page_keys"], ["features", "list", "page_features"]];
const tabs = document.querySelector(".tabs"), shots = document.querySelector(".shots");
tabs.innerHTML = PAGES.map(([, picture, text]) => `<button type="button" aria-pressed="false">${icon(picture)}<span data-t="${text}"></span></button>`).join("");
const pairs = shots.querySelector(".pairs"), cut = $("cut");
pairs.innerHTML = PAGES.map(([id, , text]) => `<div class="pair"><img width="996" height="933" data-alt="${text}" alt="" loading="lazy"><img class="bright" width="996" height="933" alt="" loading="lazy"></div>`).join("");
// One half light, one half dark: the line between them can be pulled.
function cutAt(value) { cut.value = value; shots.style.setProperty("--cut", value + "%"); }
let sweep = 0;
function sweepOnce() {
  if (calm) return;
  const begun = performance.now();
  const step = (when) => {
    const part = Math.max(0, Math.min(1, (when - begun) / 3600));
    cutAt(50 + Math.sin(part * Math.PI * 2) * 46 * (1 - part * .3));
    if (part < 1) sweep = requestAnimationFrame(step); else cutAt(50);
  };
  sweep = requestAnimationFrame(step);
}
cut.addEventListener("input", () => { cancelAnimationFrame(sweep); cutAt(Number(cut.value)); });
cutAt(50);
once(shots, sweepOnce);
function turnTo(at) {
  [...tabs.children].forEach((button, i) => press(button, i === at));
  [...pairs.children].forEach((image, i) => { image.classList.toggle("on", i === at); image.classList.toggle("past", i < at); image.setAttribute("aria-hidden", String(i !== at)); });
}
[...tabs.children].forEach((button, i) => button.addEventListener("click", () => turnTo(i)));
turnTo(0);
if (!calm) {
  shots.addEventListener("pointermove", (event) => {
    const area = shots.getBoundingClientRect();
    shots.style.setProperty("--x", ((event.clientX - area.left) / area.width - .5).toFixed(3));
    shots.style.setProperty("--y", ((event.clientY - area.top) / area.height - .5).toFixed(3));
  });
  shots.addEventListener("pointerleave", () => { shots.style.setProperty("--x", 0); shots.style.setProperty("--y", 0); });
}

all(".ask").forEach((ask, i, others) => {
  const button = ask.querySelector("button"), answer = ask.querySelector(":scope > div");
  answer.id = "answer" + i;
  button.setAttribute("aria-controls", answer.id);
  const open = (on) => { ask.classList.toggle("open", on); button.setAttribute("aria-expanded", String(on)); answer.inert = !on; };
  open(false);
  ask.shut = () => open(false);
  button.addEventListener("click", () => {
    const on = !ask.classList.contains("open");
    others.forEach((other) => other.shut());
    open(on);
  });
});

// The commands of the package managers: the button copies the one beside it and says so for a moment.
all(".commands button").forEach((button) => {
  const text = button.previousElementSibling, picture = button.firstElementChild;
  let back = 0;
  const turn = (done) => {
    button.classList.toggle("done", done);
    picture.innerHTML = icon(done ? "check" : "copy");
    call(button, done ? "p_copied" : "p_copy");
    if (hint.of === button) hint.refresh();
  };
  button.addEventListener("click", async () => {
    try { await navigator.clipboard.writeText(text.textContent); } catch { getSelection().selectAllChildren(text); return; }
    turn(true);
    clearTimeout(back);
    back = setTimeout(() => turn(false), 2000);
  });
});

// ---------------------------------------------------------------- theme and language

function name(element) {
  element.setAttribute("aria-label", T[element.dataset.l] ?? "");
}
function menu(host, entries, chosen, choose) {
  const button = host.querySelector("button"), list = host.querySelector("ul");
  const open = (on) => { list.hidden = !on; button.setAttribute("aria-expanded", String(on)); };
  host.fill = () => {
    list.innerHTML = "";
    for (const [id, text, tongue] of entries()) {
      const item = document.createElement("li"), pick = document.createElement("button");
      pick.type = "button";
      pick.textContent = text;
      if (tongue) pick.lang = tongue;
      press(pick, id === chosen());
      pick.addEventListener("click", () => { open(false); button.focus(); choose(id); });
      item.append(pick);
      list.append(item);
    }
  };
  button.addEventListener("click", () => { host.fill(); open(list.hidden); if (!list.hidden) (list.querySelector("[aria-pressed=true]") ?? list.querySelector("button")).focus(); });
  host.addEventListener("keydown", (event) => {
    if (event.key === "Escape") { open(false); button.focus(); }
    const move = { ArrowDown: 1, ArrowUp: -1 }[event.key], picks = all("button", list);
    if (move && !list.hidden) { event.preventDefault(); picks[(picks.indexOf(document.activeElement) + move + picks.length) % picks.length].focus(); }
  });
  document.addEventListener("pointerdown", (event) => { if (!host.contains(event.target)) open(false); });
  host.addEventListener("focusout", (event) => { if (event.relatedTarget && !host.contains(event.relatedTarget)) open(false); });
}

const system = matchMedia("(prefers-color-scheme: light)");
const themeChosen = () => localStorage.getItem("theme") ?? "auto";
function chooseTheme(choice, atOnce = calm) {
  if (choice === "auto") localStorage.removeItem("theme"); else localStorage.setItem("theme", choice);
  const turn = () => {
    root.dataset.theme = choice === "auto" ? system.matches ? "light" : "dark" : choice;
    document.querySelector("meta[name=theme-color]").content = root.dataset.theme === "light" ? "#fbf8ff" : "#17132b";
    $("themes").querySelector(".round .icon").outerHTML = icon(root.dataset.theme === "light" ? "sun" : "moon");
    drawPanel();
    drawRecord(at);
  };
  if (document.startViewTransition && !atOnce) document.startViewTransition(turn); else turn();
}
system.addEventListener("change", () => { if (themeChosen() === "auto") chooseTheme("auto"); });
menu($("themes"), () => [["auto", T.theme_auto], ["light", T.tab_light], ["dark", T.tab_dark]], themeChosen, chooseTheme);

const LANGUAGES = [["en", "English"], ["tr", "Türkçe"], ["de", "Deutsch"], ["es", "Español"], ["fr", "Français"], ["pt-BR", "Português (Brasil)"], ["ru", "Русский"], ["ar", "العربية"], ["hi", "हिन्दी"], ["ja", "日本語"], ["zh-Hans", "简体中文"]];
let language = "en";
function preferred() {
  const known = (tag) => LANGUAGES.find(([id]) => id.toLowerCase() === tag.toLowerCase())?.[0] ?? LANGUAGES.find(([id]) => id.split("-")[0] === tag.split("-")[0].toLowerCase())?.[0];
  for (const tag of [new URLSearchParams(location.search).get("lang"), localStorage.getItem("language"), ...navigator.languages]) {
    const found = tag && known(tag);
    if (found) return found;
  }
  return "en";
}
async function changeLanguage(id) {
  localStorage.setItem("language", id);
  demo.stop();
  if (document.startViewTransition && !calm) await document.startViewTransition(() => speak(id)).finished; else await speak(id);
}
async function speak(id) {
  const answer = await fetch(`texts/${id}.json`);
  if (!answer.ok) throw new Error(`texts/${id}.json: ${answer.status}`);
  T = await answer.json();
  language = id;
  root.lang = id;
  document.dir = id === "ar" ? "rtl" : "ltr";
  $("say").firstElementChild.dataset.t = "p_try";  // the last words were in the old language
  all("[data-t]").forEach((element) => { element.textContent = T[element.dataset.t]; });
  all("[data-l]").forEach(name);
  all(".stop").forEach((element) => { element.textContent = { ja: "。", "zh-Hans": "。", hi: "। " }[id] ?? ". "; });
  all("[data-clock]").forEach((element) => { element.textContent = clockText(Number(element.dataset.clock)); });
  all("[data-mb]").forEach((element) => { element.textContent = megabytes(Number(element.dataset.mb)); });
  all(".pair").forEach((pair, i) => { ["dark", "light"].forEach((shade, n) => { pair.children[n].src = `images/pages/${id}-${PAGES[i][0]}-${shade}.webp`; }); });
  all("[data-alt]").forEach((element) => { element.alt = "Monilux: " + T[element.dataset.alt]; });
  drawPanel();
  document.title = "Monilux – " + T.p_title;
  later.forEach((write) => write());
}
menu($("languages"), () => LANGUAGES.map(([id, text]) => [id, text, id]), () => language, changeLanguage);

// ---------------------------------------------------------------- entrances

const sky = document.querySelector(".stars");
for (let i = 0; i < 80; ++i) {
  const star = document.createElement("i");
  star.style.cssText = `left:${Math.random() * 100}%;top:${Math.random() * 100}%;animation-delay:${-Math.random() * 8}s`;
  sky.append(star);
}
// The menu shows where the reader is: the last of its sections that has come up to the upper part of the window.
const places = all('.top nav a[href^="#"]').map((link) => ({ link, section: document.querySelector(link.hash) }));
let aimed = null;  // the pressed one, also when the page is too short to bring its section up
function mark() {
  const ended = innerHeight + scrollY >= root.scrollHeight - 2;
  const here = aimed ?? (ended ? places.at(-1) : places.findLast(({ section }) => section.getBoundingClientRect().top < innerHeight * .4));
  places.forEach((place) => { if (place === here) place.link.setAttribute("aria-current", "true"); else place.link.removeAttribute("aria-current"); });
}
document.addEventListener("click", (event) => {
  const link = event.target.closest?.('a[href^="#"]');
  if (link) { aimed = places.find((place) => place.link.hash === link.hash) ?? null; mark(); }
});
["wheel", "touchmove", "keydown", "pointerdown"].forEach((kind) => addEventListener(kind, () => { aimed = null; }, { passive: true }));
addEventListener("scroll", mark, { passive: true });
addEventListener("resize", mark);
mark();

const riser = new IntersectionObserver((entries) => entries.forEach((entry) => {
  if (!entry.isIntersecting) return;
  riser.unobserve(entry.target);
  entry.target.classList.add("seen");
}), { threshold: .12 });
all(".rise").forEach((element) => riser.observe(element));

(async () => {
  await speak(preferred()).catch(() => speak("en"));
  chooseTheme(themeChosen(), true);
  drawRecord(SHOWN);
  void root.offsetWidth;  // the monitors are dark at once, without a change to be seen
  root.classList.add("ready");
  addEventListener("resize", () => { drawTime(); drawRecord(at); });
  visible(stage, () => { if (show2.wanted && !show2.run) show2.play(); }, () => show2.halt());
  document.addEventListener("visibilitychange", () => { if (document.hidden) { demo.stop(); show2.halt(); } else if (show2.wanted && stage.getBoundingClientRect().top < innerHeight && stage.getBoundingClientRect().bottom > 0) show2.play(); });
  if (calm) {
    now.level = [...start];
    now.goal = [...start];
    drawPanel();
    return;
  }
  drawRecord(0);
  once(document.querySelector(".meters"), playRecord);
  once(clock, playDay);
  // The page opens at night, the sun comes up, and the hand shows once what can be done.
  drawPanel();
  await new Promise((done) => setTimeout(done, 400));
  if (touched || demo.run) return;
  await glide(start, 2600);
  once(panel, () => { if (!touched && !demo.run) demo.play(); });
})();
