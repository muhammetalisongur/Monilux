// The panel, the day and the entrances. Nothing is loaded from elsewhere, nothing is stored.
"use strict";
const calm = matchMedia("(prefers-reduced-motion: reduce)").matches;
const $ = (id) => document.getElementById(id);
const root = document.documentElement;

const sliders = [0, 1, 2].map((i) => $("m" + i));
const screens = [...document.querySelectorAll(".screen")];
const link = $("link"), warm = $("warm"), off = $("off");
const pressed = (button) => button.getAttribute("aria-pressed") === "true";
const press = (button, on) => button.setAttribute("aria-pressed", String(on));

function draw() {
  const dark = pressed(off);
  let sum = 0;
  sliders.forEach((slider, i) => {
    const value = Number(slider.value);
    sum += value;
    slider.style.setProperty("--fill", `calc(${value}% + ${10 - value / 5}px)`);  // to the middle of the knob
    slider.previousElementSibling.textContent = value + "%";
    screens[i].style.setProperty("--level", value / 100);
    screens[i].style.setProperty("--on", dark ? 0 : 1);
    screens[i].style.setProperty("--warm", pressed(warm) && !dark ? .55 : 0);
  });
  root.style.setProperty("--light", dark ? 0 : sum / 300);
}

// Moves the sliders to their targets; a new move or a hand on the panel takes over.
let moving = 0;
function glide(targets, time) {
  cancelAnimationFrame(moving);
  const from = sliders.map((slider) => Number(slider.value)), start = performance.now();
  const step = (now) => {
    const part = calm ? 1 : Math.max(0, Math.min(1, (now - start) / time)), eased = part * part * (3 - 2 * part);
    sliders.forEach((slider, i) => { slider.value = Math.round(from[i] + (targets[i] - from[i]) * eased); });
    draw();
    if (part < 1) moving = requestAnimationFrame(step);
  };
  step(start);
}

sliders.forEach((slider) => slider.addEventListener("input", () => {
  cancelAnimationFrame(moving);
  press(off, false);
  if (pressed(link)) sliders.forEach((other) => { other.value = slider.value; });
  draw();
}));
document.querySelector(".panel").addEventListener("pointerdown", () => cancelAnimationFrame(moving));
document.querySelectorAll("[data-profile]").forEach((button) => button.addEventListener("click", () => {
  const values = button.dataset.profile.split(",").map(Number);
  press(off, false);
  press(link, false);
  press(warm, values[3] === 1);
  glide(values, 700);
}));
link.addEventListener("click", () => {
  press(link, !pressed(link));
  if (pressed(link)) glide(sliders.map(() => Number(sliders[1].value)), 400);
});
for (const button of [warm, off]) button.addEventListener("click", () => { press(button, !pressed(button)); draw(); });

const sky = document.querySelector(".stars");
for (let i = 0; i < 70; ++i) {
  const star = document.createElement("i");
  star.style.cssText = `left:${Math.random() * 100}%;top:${Math.random() * 100}%;animation-delay:${-Math.random() * 8}s`;
  sky.append(star);
}

// The page opens at night and the sun comes up once.
if (calm) {
  draw();
} else {
  sliders.forEach((slider) => { slider.value = 6; });
  draw();
  setTimeout(() => { if (sliders.every((slider) => slider.value === "6")) glide([80, 88, 80], 3200); }, 500);
}

// A day: 20% at night, 80% by day, with a slow change at 7:00 and 19:00.
const time = $("time"), dot = $("dot"), clock = document.querySelector(".clock"), chart = clock.querySelector("svg"), line = clock.querySelector(".line");
const length = line.getTotalLength();
function height(x) {  // of the line at x, by halving
  let low = 0, high = length;
  for (let i = 0; i < 18; ++i) {
    const middle = (low + high) / 2;
    if (line.getPointAtLength(middle).x < x) low = middle; else high = middle;
  }
  return line.getPointAtLength(low).y;
}
function drawTime() {
  const minutes = Number(time.value), x = minutes / 1439 * 960, y = height(x);
  const level = Math.round(20 + (176 - y) / 132 * 60), day = minutes >= 420 && minutes < 1140;
  dot.style.left = chart.getBoundingClientRect().left - clock.getBoundingClientRect().left - clock.clientLeft + x / 960 * chart.clientWidth + "px";
  dot.style.top = chart.getBoundingClientRect().top - clock.getBoundingClientRect().top - clock.clientTop + y / 220 * chart.clientHeight + "px";
  dot.style.setProperty("--now", level / 100);
  const shown = Math.floor(minutes / 60) + ":" + String(minutes % 60).padStart(2, "0");
  $("hour").textContent = shown;
  $("state").textContent = `Brightness ${level}%, ` + (day ? "light theme" : "dark theme, night light");
  time.setAttribute("aria-valuetext", `${shown}, ${$("state").textContent}`);
}
time.addEventListener("input", () => { running = false; drawTime(); });
addEventListener("resize", drawTime);
let running = false;
function runDay() {
  running = true;
  const start = performance.now();
  const step = (now) => {
    if (!running) return;
    const part = Math.max(0, Math.min(1, (now - start) / 4500));
    time.value = 240 + part * 960;
    drawTime();
    if (part < 1) requestAnimationFrame(step);
  };
  requestAnimationFrame(step);
}
drawTime();

const watcher = new IntersectionObserver((entries) => entries.forEach((entry) => {
  if (!entry.isIntersecting) return;
  watcher.unobserve(entry.target);
  entry.target.classList.add("seen");
  if (entry.target === clock && !calm) runDay();
}), { threshold: .2 });
document.querySelectorAll(".reveal").forEach((element) => watcher.observe(element));
