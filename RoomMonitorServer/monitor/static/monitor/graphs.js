// Draws one line graph for each measurement on a room's page.
const GRAPHS = [
  { key: "temperature", title: "Temperature", unit: "°F", digits: 1, minSpan: 4 },
  { key: "humidity", title: "Humidity", unit: "%", digits: 0, minSpan: 10 },
  { key: "dew_point", title: "Dew point", unit: "°F", digits: 1, minSpan: 4 },
  { key: "pressure", title: "Pressure", unit: "kPa", digits: 1, minSpan: 1 },
  { key: "light", title: "Light", unit: "raw count", digits: 0, minSpan: 20 },
  { key: "sound", title: "Sound", unit: "relative dB", digits: 0, minSpan: 10 },
];
const HEIGHT = 180, LEFT = 44, RIGHT = 10, TOP = 12, BOTTOM = 24;
const section = document.getElementById("history");
const holder = document.getElementById("graphs");
let data = null;
let range = "day";

function svg(name, attributes, parent) {
  const node = document.createElementNS("http://www.w3.org/2000/svg", name);
  for (const key in attributes) node.setAttribute(key, attributes[key]);
  parent.append(node);
  return node;
}

function element(name, text, parent, className) {
  const node = document.createElement(name);
  if (text) node.textContent = text;
  if (className) node.className = className;
  parent.append(node);
  return node;
}

// Round steps that give about four gridlines.
function scale(values, minSpan) {
  let low = Math.min(...values), high = Math.max(...values);
  const extra = Math.max(0, minSpan - (high - low)) / 2;
  low -= extra; high += extra;
  const rough = (high - low) / 4;
  const power = 10 ** Math.floor(Math.log10(rough));
  const step = [1, 2, 5, 10].map((n) => n * power).find((n) => n >= rough);
  const first = Math.floor(low / step), last = Math.ceil(high / step);
  const ticks = [];
  for (let i = first; i <= last; i++) ticks.push(i * step);
  return { low: first * step, high: last * step, ticks, digits: step < 1 ? Math.ceil(-Math.log10(step)) : 0 };
}

// Midnights, or every few hours for a day.
function timeTicks(start, end, narrow) {
  const ticks = [];
  const t = new Date(start * 1000);
  t.setHours(0, 0, 0, 0);
  while (t / 1000 <= end) {
    if (t / 1000 >= start) ticks.push(new Date(t));
    if (range === "day") t.setHours(t.getHours() + (narrow ? 6 : 3));
    else t.setDate(t.getDate() + (range === "month" ? 7 : narrow ? 2 : 1));
  }
  return ticks;
}

function tickLabel(t) {
  if (range === "day") return t.toLocaleTimeString([], { hour: "numeric" });
  return t.toLocaleDateString([], { month: "short", day: "numeric" });
}

function drawGraph(graph) {
  const values = data.series[graph.key];
  const known = values.filter((v) => v !== null);
  if (!known.length) return;

  const box = element("div", "", holder, "graph");
  const heading = element("h2", graph.title + " ", box);
  element("span", graph.unit, heading);

  const width = box.clientWidth - 24;
  const { times } = data;
  const start = times[0], end = times[times.length - 1];
  const axis = scale(known, graph.minSpan);
  const x = (t) => LEFT + ((t - start) / (end - start)) * (width - LEFT - RIGHT);
  const y = (v) => TOP + ((axis.high - v) / (axis.high - axis.low)) * (HEIGHT - TOP - BOTTOM);
  const show = (v) => `${v.toFixed(graph.digits)} ${graph.unit}`.replace(" °", "°").replace(" %", "%");

  const picture = svg("svg", {
    viewBox: `0 0 ${width} ${HEIGHT}`, role: "img", tabindex: 0,
    "aria-label": `${graph.title} over the last ${range}: low ${show(Math.min(...known))}, high ${show(Math.max(...known))}. Use the arrow keys to read values.`,
  }, box);
  for (const tick of axis.ticks) {
    svg("line", { class: "grid", x1: LEFT, x2: width - RIGHT, y1: y(tick), y2: y(tick) }, picture);
    svg("text", { x: LEFT - 8, y: y(tick) + 4, "text-anchor": "end" }, picture).textContent = tick.toFixed(axis.digits);
  }
  for (const tick of timeTicks(start, end, width < 560)) {
    const at = x(tick / 1000);
    if (at < LEFT + 14 || at > width - RIGHT - 14) continue;
    svg("text", { x: at, y: HEIGHT - 6, "text-anchor": "middle" }, picture).textContent = tickLabel(tick);
  }

  // A gap in the data breaks the line. A lone point still shows as a dot.
  let path = "", drawing = false;
  values.forEach((v, i) => {
    if (v !== null) path += `${drawing ? "L" : "M"}${x(times[i]).toFixed(1)} ${y(v).toFixed(1)}`;
    if (v !== null && !drawing && (values[i + 1] ?? null) === null) path += "h0.01";
    drawing = v !== null;
  });
  svg("path", { class: "data", d: path }, picture);

  const cursor = svg("line", { class: "cursor", y1: TOP, y2: HEIGHT - BOTTOM }, picture);
  const dot = svg("circle", { class: "dot", r: 5 }, picture);
  const tip = element("div", "", box, "tip");
  const tipValue = element("strong", "", tip);
  const tipTime = element("span", "", tip);
  const points = values.map((v, i) => i).filter((i) => values[i] !== null);
  let current = points.length - 1;

  function hide() {
    for (const node of [cursor, dot]) node.style.display = "none";
    tip.hidden = true;
  }
  function point(n) {
    current = Math.max(0, Math.min(points.length - 1, n));
    const i = points[current], at = x(times[i]);
    for (const node of [cursor, dot]) node.style.display = "";
    cursor.setAttribute("x1", at); cursor.setAttribute("x2", at);
    dot.setAttribute("cx", at); dot.setAttribute("cy", y(values[i]));
    tipValue.textContent = show(values[i]);
    tipTime.textContent = new Date(times[i] * 1000).toLocaleString([], { month: "short", day: "numeric", hour: "numeric", minute: "2-digit" });
    tip.hidden = false;
    const left = at + 24 + tip.offsetWidth > width ? at - tip.offsetWidth : at + 24;
    tip.style.left = `${Math.max(4, left)}px`;
  }
  function follow(event) {
    const at = event.clientX - picture.getBoundingClientRect().left;
    let best = 0;
    points.forEach((i, n) => {
      if (Math.abs(x(times[i]) - at) < Math.abs(x(times[points[best]]) - at)) best = n;
    });
    point(best);
  }
  picture.addEventListener("pointermove", follow);
  picture.addEventListener("pointerdown", follow);
  picture.addEventListener("pointerleave", hide);
  picture.addEventListener("focus", () => { if (picture.matches(":focus-visible")) point(points.length - 1); });
  picture.addEventListener("blur", hide);
  picture.addEventListener("keydown", (event) => {
    const move = { ArrowLeft: -1, ArrowRight: 1 }[event.key];
    if (move) { event.preventDefault(); point(current + move); }
  });
  hide();
}

function draw() {
  if (!data) return;
  holder.replaceChildren();
  GRAPHS.forEach(drawGraph);
  if (!holder.children.length) element("p", "No readings in this period yet.", holder, "empty");
}

async function load() {
  const wanted = range;
  try {
    const response = await fetch(`${section.dataset.url}?range=${wanted}`, { cache: "no-store" });
    if (!response.ok) throw new Error(response.status);
    const fresh = await response.json();
    if (wanted !== range) return;   // another range was chosen meanwhile
    data = fresh;
  } catch {
    document.getElementById("offline").hidden = false;
    return;
  }
  draw();
  const body = document.getElementById("days");
  body.replaceChildren();
  for (const day of data.days) {
    const row = element("tr", "", body);
    element("td", day.date, row);
    for (const v of [day.low, day.high, day.average]) element("td", `${v.toFixed(1)}°`, row);
    element("td", day.humidity === null ? "" : `${Math.round(day.humidity)}%`, row);
  }
}

section.querySelectorAll("[data-range]").forEach((button) => {
  button.addEventListener("click", () => {
    range = button.dataset.range;
    section.querySelectorAll("[data-range]").forEach((b) => b.setAttribute("aria-pressed", b === button));
    load();
  });
});
let lastWidth = innerWidth;
addEventListener("resize", () => { if (innerWidth !== lastWidth) { lastWidth = innerWidth; draw(); } });
// Wait while someone is reading a graph, so it isn't redrawn under them.
setInterval(() => { if (!document.hidden && !holder.querySelector(".tip:not([hidden])")) load(); }, 60000);
load();
