// Draws the friendship graph as SVG. The layout is a simple force simulation:
// nodes push apart, every friendship pulls together, and a weak pull keeps all of it near the centre.
const NS = "http://www.w3.org/2000/svg";
const el = (tag, attrs = {}) => {
  const e = document.createElementNS(NS, tag);
  for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
  return e;
};

function layout(nodes, edges, width, height) {
  const n = nodes.length, index = new Map(nodes.map((d, i) => [d.id, i]));
  const ideal = 0.85 * Math.sqrt((width * height) / Math.max(n, 1));
  const order = [...nodes.keys()].sort((a, b) => nodes[a].group - nodes[b].group || a - b);
  const x = [], y = [];
  order.forEach((i, k) => {                       // start on a circle, community by community
    const a = (2 * Math.PI * k) / n;
    x[i] = Math.cos(a) * width * 0.35;
    y[i] = Math.sin(a) * height * 0.35;
  });
  for (let step = 0, rounds = 350; step < rounds; ++step) {
    const dx = new Array(n).fill(0), dy = new Array(n).fill(0);
    for (let i = 0; i < n; ++i) {
      for (let j = i + 1; j < n; ++j) {
        const ex = x[i] - x[j], ey = y[i] - y[j], d2 = Math.max(ex * ex + ey * ey, 1), f = (ideal * ideal) / d2;
        // Separate communities only push when close, so they do not drift off and squeeze the rest.
        if (nodes[i].group !== nodes[j].group && d2 > ideal * ideal * 2) continue;
        dx[i] += ex * f; dy[i] += ey * f; dx[j] -= ex * f; dy[j] -= ey * f;
      }
      dx[i] -= x[i] * 0.3 * (height / width); dy[i] -= y[i] * 0.3 * (width / height);
    }
    for (const [a, b] of edges) {
      const i = index.get(a), j = index.get(b), ex = x[i] - x[j], ey = y[i] - y[j], f = (0.45 * Math.hypot(ex, ey)) / ideal;
      dx[i] -= ex * f; dy[i] -= ey * f; dx[j] += ex * f; dy[j] += ey * f;
    }
    const limit = ideal * 0.5 * (1 - step / rounds) + 0.5;  // smaller and smaller moves, so it settles
    for (let i = 0; i < n; ++i) {
      const d = Math.hypot(dx[i], dy[i]) || 1, m = Math.min(d, limit);
      x[i] += (dx[i] / d) * m; y[i] += (dy[i] / d) * m;
    }
  }
  const fit = (v, size, pad) => {                 // stretch to fill the drawing area
    const lo = Math.min(...v), span = Math.max(...v) - lo;
    return v.map(p => (span < 1 ? size / 2 : pad + ((p - lo) / span) * (size - 2 * pad)));
  };
  const fx = fit(x, width, 55), fy = fit(y, height, 38);
  return nodes.map((_, i) => ({ x: fx[i], y: fy[i] }));
}

export function drawGraph(box, data, me, onPick) {
  const width = Math.max(box.clientWidth, 320), height = Math.max(Math.min(window.innerHeight * 0.62, 600), 300);
  const pos = layout(data.nodes, data.edges, width, height);
  const svg = el("svg", { class: "graph", viewBox: `0 0 ${width} ${height}`, role: "group", "aria-label": "Friendship graph" });
  const index = new Map(data.nodes.map((d, i) => [d.id, i]));
  const big = data.nodes.length > 60 || width < 560;  // too crowded for every name

  const lines = data.edges.map(([a, b]) => {
    const line = el("line");
    svg.append(line);
    return { a, b, line };
  });
  const nodes = data.nodes.map((d, i) => {
    const r = (big ? 5 : 8) + Math.min(d.degree, 12) * 0.7;
    const g = el("g", { class: "node", tabindex: 0, role: "button", "aria-label": `${d.name}, ${d.city}, ${d.degree} friends` });
    const label = el("text", { y: r + 15 });
    const title = el("title");
    title.textContent = `${d.name} · ${d.city} · ${d.degree} friend${d.degree === 1 ? "" : "s"}`;
    g.append(title, el("circle", { r, class: d.group < 4 ? `g${d.group}` : "gx" }), label);
    svg.append(g);
    let start = null, moved = false;
    g.addEventListener("pointerdown", e => {
      start = { x: e.clientX, y: e.clientY, px: pos[i].x, py: pos[i].y };
      moved = false;
      g.setPointerCapture(e.pointerId);
    });
    g.addEventListener("pointermove", e => {
      if (!start) return;
      const k = width / svg.clientWidth, mx = e.clientX - start.x, my = e.clientY - start.y;
      if (Math.hypot(mx, my) > 4) moved = true;
      if (!moved) return;
      pos[i] = { x: start.px + mx * k, y: start.py + my * k };
      place();
    });
    g.addEventListener("pointerup", () => {
      if (start && !moved) onPick(d.id);
      start = null;
    });
    g.addEventListener("pointercancel", () => { start = null; });
    g.addEventListener("keydown", e => {
      if (e.key === "Enter" || e.key === " ") { e.preventDefault(); onPick(d.id); }
    });
    return { d, g, label };
  });

  function place() {
    for (const { a, b, line } of lines) {
      const p = pos[index.get(a)], q = pos[index.get(b)];
      line.setAttribute("x1", p.x); line.setAttribute("y1", p.y); line.setAttribute("x2", q.x); line.setAttribute("y2", q.y);
    }
    nodes.forEach(({ g }, i) => g.setAttribute("transform", `translate(${pos[i].x},${pos[i].y})`));
  }

  // route = user ids along the path; null shows the plain graph
  function highlight(route) {
    const on = new Set(route || []), steps = new Set();
    for (let i = 1; route && i < route.length; ++i) steps.add(`${route[i - 1]}-${route[i]}`).add(`${route[i]}-${route[i - 1]}`);
    for (const { a, b, line } of lines) {
      const hit = steps.has(`${a}-${b}`);
      line.setAttribute("class", hit ? "route" : route ? "dim" : "");
    }
    for (const { d, g, label } of nodes) {
      const key = on.has(d.id) || d.id === me;
      g.setAttribute("class", `node${key ? " key" : route ? " dim" : ""}`);
      label.textContent = d.id === me ? "You" : !big || key ? d.name.split(" ")[0] : "";
    }
  }
  place();
  highlight(null);
  box.replaceChildren(svg);
  return { highlight };
}
