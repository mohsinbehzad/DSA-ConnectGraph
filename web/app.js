import { drawGraph } from "./graph.js";

// ---------------------------------------------------------------- helpers
// Builds an element. Text is always added as text, never as HTML, so names and posts cannot inject markup.
function h(tag, props, ...children) {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(props || {})) {
    if (v === undefined || v === null || v === false) continue;
    if (k.startsWith("on")) e.addEventListener(k.slice(2), v);
    else if (k === "class") e.className = v;
    else e.setAttribute(k, v === true ? "" : v);
  }
  e.append(...children.flat(Infinity).filter(c => c !== null && c !== undefined && c !== false));
  return e;
}
const $ = s => document.querySelector(s);
const plural = (n, one, many = one + "s") => `${n} ${n === 1 ? one : many}`;
const number = n => n.toLocaleString("en");

// The account belongs to the tab: open two tabs to be two people.
let me = sessionStorage.getItem("me");
const setMe = id => {
  me = id === null ? null : String(id);
  if (me === null) sessionStorage.removeItem("me");
  else sessionStorage.setItem("me", me);
};

class ApiError extends Error {}
async function call(method, path, params = {}) {
  const body = new URLSearchParams(params);
  if (me !== null && !body.has("me")) body.set("me", me);
  let res;
  try {
    res = method === "GET" ? await fetch(`/api/${path}?${body}`)
                           : await fetch(`/api/${path}`, { method, body, headers: { "X-ConnectGraph": "1" } });
  } catch {
    throw new ApiError("Cannot reach the server. Is connectgraph_web still running?");
  }
  const data = await res.json().catch(() => ({}));
  if (!res.ok) throw new ApiError(data.error || "Something went wrong.");
  if (res.headers.has("X-Not-Saved")) toast("Done, but the data file could not be written.");
  return data;
}
const get = (path, params) => call("GET", path, params);
const post = (path, params) => call("POST", path, params);

let toastTimer;
function toast(message, canUndo) {
  const box = $("#toast");
  box.replaceChildren(h("span", null, message), canUndo ? h("button", { onclick: undo }, "Undo") : "");
  box.classList.add("show");
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => box.classList.remove("show"), canUndo ? 7000 : 4000);
}

// Runs an action, shows its message and refreshes the page. Buttons are disabled meanwhile.
async function act(path, params, { canUndo = false, button } = {}) {
  if (button) button.disabled = true;
  try {
    const r = await post(path, params);
    if (r.message) toast(r.message, canUndo && r.ok);
    await render({ keepScroll: true });
  } catch (e) {
    toast(e.message);
  } finally {
    if (button) button.disabled = false;
  }
}
const undo = e => act("undo", {}, { button: e.currentTarget });

// ---------------------------------------------------------------- shared pieces
const avatar = p => h("span", { class: "avatar", "aria-hidden": "true" }, p.name.split(" ").slice(0, 2).map(w => [...w][0]).join("").toUpperCase());
const nameLink = p => h("a", { class: "name", href: `#/user/${p.id}` }, p.name);

function relationButtons(p, full = false) {
  const go = (path, opts) => e => act(path, { user: p.id }, { ...opts, button: e.currentTarget });
  const block = full && p.relation !== "self" && p.relation !== "blocked"
    ? h("button", { class: "plain danger", onclick: go("block", { canUndo: true }) }, "Block") : null;
  const main = {
    none: () => h("button", { onclick: go("request") }, "Add friend"),
    sent: () => h("span", { class: "hint" }, "Request sent"),
    received: () => [h("button", { class: "primary", onclick: go("accept", { canUndo: true }) }, "Accept"),
                     h("button", { onclick: go("reject") }, "Decline")],
    friend: () => full ? h("button", { onclick: go("remove", { canUndo: true }) }, "Remove friend") : h("span", { class: "hint" }, "Friend"),
    blocked: () => h("button", { onclick: go("unblock", { canUndo: true }) }, "Unblock"),
    unavailable: () => h("span", { class: "hint" }, "Not available"),
    self: () => h("span", { class: "hint" }, "You"),
  }[p.relation]();
  return h("div", { class: "row" }, main, block);
}
const personRow = (p, detail) => h("li", { class: "person" }, avatar(p),
  h("div", { class: "who" }, nameLink(p), h("span", { class: "hint" }, detail || `@${p.username} · ${p.city}`)), relationButtons(p));

function reasons(hit) {
  const r = [];
  if (hit.mutual) r.push(plural(hit.mutual, "mutual friend"));
  if (hit.sameCity) r.push("same city");
  if (hit.shared) r.push(plural(hit.shared, "shared interest"));
  return r.length ? r.join(" · ") : `@${hit.person.username} · ${hit.person.city}`;
}

function postCard(p, onDelete) {
  const card = h("article", { class: "card post" });
  const fill = data => {
    const send = async (path, params, button) => {
      button.disabled = true;
      try {
        const r = await post(path, { post: data.id, ...params });
        if (r.post) fill(r.post);
        else { toast(r.message); button.disabled = false; }
        return r.ok;
      } catch (e) {
        toast(e.message);
        button.disabled = false;
      }
    };
    const draft = card.querySelector("input")?.value || "";
    const input = h("input", { placeholder: "Write a comment", "aria-label": "Write a comment", maxlength: 280, autocomplete: "off" });
    input.value = draft;
    const old = data.comments.length - 3;
    const comments = h("ul", { class: "comments" });
    const show = all => comments.replaceChildren(
      ...(old > 0 && !all ? [h("li", null, h("button", { class: "plain", onclick: () => show(true) }, `Show ${plural(old, "earlier comment")}`))] : []),
      ...data.comments.slice(all ? 0 : -3).map(c => h("li", null, h("a", { class: "name", href: `#/user/${c.author}` }, c.name), " ", c.text)));
    show(false);
    let armed = false;
    const remove = data.author.relation === "self" && h("button", { class: "plain danger", onclick: e => {
      if (!armed) { armed = true; e.currentTarget.textContent = "Delete for good?"; return; }
      onDelete(data.id, e.currentTarget);
    } }, "Delete");
    card.replaceChildren(
      h("div", { class: "person" }, avatar(data.author), h("div", { class: "who" }, nameLink(data.author),
        h("span", { class: "hint" }, data.author.relation === "self" ? "You" : data.author.city))),
      h("p", { class: "text" }, data.text),
      h("div", { class: "row between" },
        h("button", { class: data.liked ? "on like" : "like", "aria-pressed": String(data.liked), onclick: async e => {
          if (await send("like", {}, e.currentTarget)) card.querySelector(".like").focus();
        } }, data.liked ? "Liked" : "Like", data.likes ? ` · ${data.likes}` : ""), remove || ""),
      data.comments.length ? comments : "",
      h("form", { class: "inline", onsubmit: async e => {
        e.preventDefault();
        const text = input.value;
        if (!text.trim()) return input.focus();
        input.value = "";
        if (!(await send("comment", { text }, e.submitter || card.querySelector("form button")))) input.value = text;
        card.querySelector("input").focus();
      } }, input, h("button", null, "Comment")));
  };
  fill(p);
  return card;
}
const deletePost = (id, button) => act("delete", { post: id }, { button });

const empty = (...text) => h("p", { class: "hint" }, ...text);
const title = text => h("h1", { tabindex: -1 }, text);

// ---------------------------------------------------------------- pages
// A page returns { body, traces, ready }. `ready` runs once the page is on screen.
let feedSize = 10;
async function feedPage() {
  const [feed, sug] = await Promise.all([get("feed", { k: feedSize }), get("suggestions", { k: 5 })]);
  const text = h("textarea", { placeholder: "Share something with your friends", "aria-label": "New post", maxlength: 280 });
  const body = [title("Feed"), h("div", { class: "columns" },
    h("div", { class: "stack" },
      h("form", { class: "card stack", onsubmit: e => {
        e.preventDefault();
        if (!text.value.trim()) return text.focus();
        act("post", { text: text.value }, { button: e.submitter });
      } }, text, h("div", { class: "row between" }, h("span", { class: "hint" }, "Only friends can see your posts."), h("button", { class: "primary" }, "Post"))),
      feed.posts.length ? feed.posts.map(p => postCard(p, deletePost)) : empty("No posts yet. Write the first one, or add friends to see theirs."),
      feed.more && h("button", { onclick: () => { feedSize += 10; render({ keepScroll: true }); } }, "Show older posts")),
    h("aside", { class: "card" }, h("h2", null, "People you may know"),
      sug.hits.length ? h("ul", { class: "list" }, sug.hits.map(x => personRow(x.person, reasons(x)))) : empty("No suggestions right now.")))];
  return { body, traces: [feed.trace, sug.trace] };
}

const people = { q: "", page: 0, letter: "" };
async function peoplePage() {
  const results = h("div", { class: "card stack" });
  const input = h("input", { type: "search", placeholder: "Search by name, even with a typo", "aria-label": "Search people", autocomplete: "off", spellcheck: "false" });
  input.value = people.q;
  let turn = 0;
  async function update() {
    const mine = ++turn;
    try {
      if (people.q.trim()) {
        const r = await get("search", { q: people.q });
        if (mine !== turn) return;
        results.replaceChildren(
          r.correctedTo ? h("p", null, `Nobody matches “${r.correctedFrom}”. Showing results for `, h("strong", null, r.correctedTo), ".") : "",
          r.hits.length ? h("ul", { class: "list" }, r.hits.map(x => personRow(x.person, reasons(x)))) : empty("Nobody found. Try the first letters of a name."));
        if (results.isConnected) showTraces([r.trace]);
        return [r.trace];
      }
      const r = await get("directory", people.letter ? { prefix: people.letter } : { page: people.page });
      if (mine !== turn) return;
      people.page = r.page;
      const turnPage = d => () => { people.letter = ""; people.page += d; update(); };
      results.replaceChildren(
        h("div", { class: "letters", role: "group", "aria-label": "Jump to a letter" }, [..."abcdefghijklmnopqrstuvwxyz"].map(c =>
          h("button", { "aria-pressed": String(c === people.letter), "aria-label": `Jump to ${c.toUpperCase()}`, onclick: () => { people.letter = c; update(); } }, c.toUpperCase()))),
        people.letter ? h("p", { class: "hint" }, `${plural(r.matches, "username")} ${r.matches === 1 ? "starts" : "start"} with ${people.letter.toUpperCase()}.`) : "",
        h("ul", { class: "list" }, r.people.map(p => personRow(p))),
        h("div", { class: "row between" }, h("button", { disabled: r.page === 0, onclick: turnPage(-1) }, "Previous"),
          h("span", { class: "hint" }, `Page ${r.page + 1} of ${r.pages}`),
          h("button", { disabled: r.page + 1 >= r.pages, onclick: turnPage(1) }, "Next")));
      if (results.isConnected) showTraces([r.trace]);
      return [r.trace];
    } catch (e) {
      if (mine === turn) results.replaceChildren(h("p", { class: "error" }, e.message));
    }
  }
  input.addEventListener("input", () => { people.q = input.value; update(); });
  const traces = await update();
  return { body: [title("People"), input, results], traces: traces || [] };
}

async function requestsPage() {
  const r = await get("inbox");
  return { body: [title("Friend requests"), h("div", { class: "card" }, r.people.length
    ? h("ul", { class: "list" }, r.people.map(p => personRow(p, `${plural(p.mutual, "mutual friend")} · ${p.city}`)))
    : empty("No requests waiting. ", h("a", { href: "#/people" }, "Find people to add"), "."))], traces: [r.trace] };
}

const route = { to: "", kind: "bfs" };
async function connectionsPage() {
  const g = await get("graph");
  const box = h("div", { class: "card graph-wrap" });
  const out = h("div", { class: "stack", "aria-live": "polite" });
  const select = h("select", { "aria-label": "Show how you are connected to" }, h("option", { value: "" }, "Choose a person"),
    g.nodes.filter(n => String(n.id) !== me).sort((a, b) => a.name.localeCompare(b.name)).map(n => h("option", { value: n.id }, `${n.name}, ${n.city}`)));
  let graph, turn = 0;
  async function showRoute() {
    const mine = ++turn;
    select.value = route.to;
    if (!route.to) {
      graph.highlight(null);
      out.replaceChildren(empty("Choose a person above or in the graph to see how you are connected."));
      return showTraces([g.trace]);
    }
    try {
      const r = await get("path", { to: route.to });
      if (mine !== turn || !box.isConnected) return;
      showTraces(r.trace);
      if (!r.connected) {
        graph.highlight([Number(route.to)]);
        return out.replaceChildren(h("p", null, `You and ${r.to.name} are in separate communities, so no chain of friends links you.`));
      }
      const option = (kind, name, big, small) => h("button", { class: "choice", "aria-pressed": String(route.kind === kind), onclick: () => { route.kind = kind; draw(); } },
        h("span", { class: "hint" }, name), h("strong", null, big), h("span", { class: "hint" }, small),
        h("span", { class: "steps" }, r[kind].people.map((p, i) => i ? p.name : "You").join(" → ")));
      const hops = x => plural(x.ids.length - 1, "step"), km = x => `${number(Math.round(x.km))} km`;
      const draw = () => {
        graph.highlight(r[route.kind].ids);
        const focused = out.contains(document.activeElement);
        out.replaceChildren(h("div", { class: "choices" }, option("bfs", "Fewest steps (BFS)", hops(r.bfs), km(r.bfs)),
          option("dijkstra", "Shortest distance (Dijkstra)", km(r.dijkstra), hops(r.dijkstra))));
        if (focused) out.querySelector("[aria-pressed=true]").focus();
      };
      draw();
    } catch (e) {
      if (mine === turn) out.replaceChildren(h("p", { class: "error" }, e.message));
    }
  }
  select.addEventListener("change", () => { route.to = select.value; showRoute(); });
  if (!g.nodes.some(n => String(n.id) === route.to)) route.to = "";
  return {
    body: [title("Connections"),
      h("p", { class: "hint" }, `Each dot is a person and each line a friendship. Colours mark the ${plural(g.communities, "separate community", "separate communities")}.`,
        g.total > g.nodes.length ? ` Showing ${g.nodes.length} of ${number(g.total)} people, starting with those closest to you.` : ""),
      select, out, box],
    traces: [g.trace],
    ready: () => {
      graph = drawGraph(box, g, Number(me), id => { route.to = String(id) === me ? "" : String(id); showRoute(); });
      showRoute();
    },
  };
}

async function insightsPage() {
  const s = await get("stats");
  const tile = (name, value) => h("div", null, h("dt", null, name), h("dd", null, value));
  const top = Math.max(1, ...s.influencers.map(p => p.friends)), tried = s.cacheHits + s.cacheMisses;
  return { body: [title("Insights"),
    h("dl", { class: "card tiles", style: "margin:0" }, tile("People", number(s.users)), tile("Friendships", number(s.friendships)), tile("Friends per person", s.avgFriends.toFixed(1)),
      tile("Posts", number(s.posts)), tile("Likes", number(s.likes)), tile("Comments", number(s.comments))),
    h("div", { class: "halves" },
      h("section", { class: "card" }, h("h2", null, "Most connected people"), h("ol", { class: "list" }, s.influencers.map(p =>
        h("li", null, h("div", { class: "row between" }, nameLink(p), h("span", { class: "hint" }, plural(p.friends, "friend"))),
          h("div", { class: "bar", style: `width:${(100 * p.friends) / top}%` }))))),
      h("section", { class: "card" }, h("h2", null, plural(s.communities, "community", "communities")), h("ol", { class: "list" }, s.communityList.map(c =>
        h("li", { class: "row between" }, h("span", null, c.size === 1 ? "" : "Includes ", nameLink(c.first)), h("span", { class: "hint" }, plural(c.size, "person", "people"))))),
        s.communities > s.communityList.length && empty(`The ${s.communityList.length} largest are shown.`))),
    h("section", { class: "card" }, h("h2", null, "Inside the data structures"), h("dl", { class: "tiles", style: "margin:0" },
      tile("AVL tree height", s.avlHeight), tile("AVL rotations", number(s.avlRotations)), tile("Trie nodes", number(s.trieNodes)),
      tile("Cached searches", `${s.cacheSize} / 64`), tile("Cache hit rate", tried ? `${Math.round((100 * s.cacheHits) / tried)}%` : "–")))],
    traces: [s.trace] };
}

async function activityPage() {
  const r = await get("activity");
  return { body: [title("Activity"), h("div", { class: "card" }, r.items.length ? h("ul", { class: "list" }, r.items.map(t => h("li", null, t)))
    : empty("Nothing yet. New friendships, likes and comments appear here until the server stops."))], traces: [r.trace] };
}

async function userPage(id) {
  const r = await get("profile", { user: id }), p = r.person, self = p.relation === "self";
  const block = (name, list) => list.length > 0 && h("section", { class: "card" }, h("h2", null, name), h("ul", { class: "list" }, list.map(x => personRow(x))));
  return { body: [
    h("div", { class: "person" }, avatar(p), h("div", { class: "who" }, title(p.name), h("span", { class: "hint" }, `@${p.username} · ${p.city} · ${plural(p.friends, "friend")}`)), relationButtons(p, true)),
    p.interests.length > 0 && h("ul", { class: "tags", "aria-label": "Interests" }, p.interests.map(i => h("li", null, i))),
    h("div", { class: "columns" },
      h("div", { class: "stack" }, !r.visible ? empty("Only friends can see these posts.") : r.posts.length ? r.posts.map(x => postCard(x, deletePost)) : empty("No posts yet.")),
      h("div", { class: "stack" },
        !self && (block(`${plural(r.mutual.length, "mutual friend")}`, r.mutual) || h("p", { class: "hint" }, "No mutual friends.")),
        block(self ? "Your friends" : "All friends", r.friends), block("Blocked", r.blocked)))], traces: [r.trace] };
}

// ---------------------------------------------------------------- shell
const pages = { feed: ["Feed", feedPage], people: ["People", peoplePage], requests: ["Requests", requestsPage],
                connections: ["Connections", connectionsPage], insights: ["Insights", insightsPage], activity: ["Activity", activityPage] };

function showTraces(traces) {
  const us = t => (t.us < 1 ? "under 1 µs" : t.us < 1000 ? `${t.us.toFixed(t.us < 10 ? 1 : 0)} µs` : `${(t.us / 1000).toFixed(1)} ms`);
  $(".hood")?.replaceChildren(...traces.map(t => h("span", null, h("b", null, t.structure), `: ${t.what}, ${us(t)}`)));
}

function buildShell() {
  $("#app").replaceChildren(h("div", { class: "shell" },
    h("div", { class: "side" }, h("div", { class: "brand" }, h("img", { src: "icon.svg", alt: "" }), "ConnectGraph"),
      h("nav", { "aria-label": "Main" }, h("ul", null, Object.entries(pages).map(([key, [name]]) => h("li", null, h("a", { href: `#/${key}`, "data-page": key }, name))))),
      h("div", { class: "account" })),
    h("main", null, h("div", { class: "view" }), h("footer", { class: "hood", "aria-label": "Data structures used for this page" }))));
}

async function refreshAccount() {
  const r = await get("me"), link = $("nav [data-page=requests]"), box = $(".account");
  if (!box) return;
  link.replaceChildren("Requests", r.pending ? h("span", { class: "badge", "aria-label": `${r.pending} waiting` }, r.pending) : "");
  const key = JSON.stringify(r);
  if (box.dataset.key === key) return;  // leave the buttons alone while nothing changed
  box.dataset.key = key;
  box.replaceChildren(h("div", { class: "person" }, avatar(r.person), h("div", { class: "who" }, nameLink(r.person), h("span", { class: "hint" }, `@${r.person.username}`))),
    h("button", { disabled: r.undo === 0, onclick: undo, title: "Undo your last friend or block change" }, "Undo"),
    h("button", { onclick: () => { setMe(null); history.replaceState(null, "", "#/"); render(); } }, "Log out"));
}

let turn = 0, lastRoute = "";
async function render({ keepScroll = false } = {}) {
  const mine = ++turn;
  if (me === null) return loginPage();
  const [, key = "feed", id] = location.hash.split("/");
  if (!$(".shell")) buildShell();
  try {
    await refreshAccount();
  } catch (e) {
    if (mine !== turn) return;
    if (e.message.startsWith("Bad or missing value: me")) { setMe(null); return loginPage(); }  // the data file was reset
    return $(".view").replaceChildren(h("p", { class: "error" }, e.message), h("div", null, h("button", { onclick: () => render() }, "Try again")));
  }
  let page;
  try {
    page = await (key === "user" ? userPage(id) : (pages[key] || pages.feed)[1]());
  } catch (e) {
    page = { body: [h("p", { class: "error" }, e.message), h("div", null, h("button", { onclick: () => render() }, "Try again"))], traces: [] };
  }
  if (mine !== turn || me === null) return;  // the user has moved on
  for (const a of document.querySelectorAll("nav a")) {
    if (a.dataset.page === (pages[key] ? key : key === "user" ? "" : "feed")) a.setAttribute("aria-current", "page");
    else a.removeAttribute("aria-current");
  }
  $(".view").replaceChildren(...page.body.filter(Boolean));
  showTraces(page.traces);
  page.ready?.();
  document.title = `${$(".view h1")?.textContent || "ConnectGraph"} – ConnectGraph`;
  if (!keepScroll) {
    window.scrollTo(0, 0);
    if (lastRoute && lastRoute !== location.hash) $(".view h1")?.focus({ preventScroll: true });
  }
  lastRoute = location.hash;
}

// ---------------------------------------------------------------- log in / sign up
async function loginPage(signingUp = false) {
  document.title = "ConnectGraph";
  const error = h("p", { class: "error", role: "alert" });
  const enter = id => { setMe(id); feedSize = 10; Object.assign(people, { q: "", page: 0, letter: "" }); route.to = ""; $("#app").replaceChildren(); location.hash = "#/feed"; render(); };
  const submit = fn => async e => {
    e.preventDefault();
    const button = e.submitter;
    error.textContent = "";
    if (button) button.disabled = true;
    try { enter((await fn(Object.fromEntries(new FormData(e.target)))).id); }
    catch (x) { error.textContent = x.message; if (button) button.disabled = false; }
  };
  const field = (name, label, attrs = {}) => h("label", null, label, h("input", { name, autocomplete: "off", ...attrs }));
  let form;
  if (signingUp) {
    const cities = await get("cities").then(r => r.cities, e => { error.textContent = e.message; return []; });
    form = h("form", { class: "card", onsubmit: submit(v => post("signup", v)) }, h("h2", null, "Create an account"),
      field("name", "Full name", { required: true, maxlength: 60 }), field("username", "Username", { required: true, maxlength: 30, pattern: "\\S+", title: "No spaces", autocapitalize: "none" }),
      h("label", null, "City", h("select", { name: "city", required: true }, h("option", { value: "" }, "Choose a city"), cities.map(c => h("option", null, c)))),
      field("interests", "Interests, separated by commas", { placeholder: "cricket, coding" }), error,
      h("button", { class: "primary" }, "Create account"), h("button", { type: "button", class: "plain", onclick: () => loginPage() }, "I already have an account"));
  } else {
    form = h("form", { class: "card", onsubmit: submit(v => get("login", v)) }, h("h2", null, "Log in"),
      field("username", "Username", { required: true, autocapitalize: "none", spellcheck: "false", placeholder: "Mohsin_Behzad" }),
      h("p", { class: "hint" }, "No password needed. In the demo network, try Mohsin_Behzad."), error,
      h("button", { class: "primary" }, "Log in"), h("button", { type: "button", class: "plain", onclick: () => loginPage(true) }, "Create an account"));
  }
  if (me !== null) return;
  $("#app").replaceChildren(h("main", { class: "login" }, h("div", { class: "intro" }, h("div", { class: "brand", style: "padding:0" }, h("img", { src: "icon.svg", alt: "" }), "ConnectGraph"),
    h("h1", null, "See how everyone is connected"),
    h("p", null, "A small social network running on hand-written data structures. The bottom of every page shows which ones did the work, and how fast.")), form));
  form.querySelector("input").focus();
}

addEventListener("hashchange", () => render());
let resizeTimer, lastWidth = innerWidth;
addEventListener("resize", () => {
  if (innerWidth === lastWidth) return;
  lastWidth = innerWidth;
  clearTimeout(resizeTimer);
  resizeTimer = setTimeout(() => { if (location.hash === "#/connections") render({ keepScroll: true }); }, 250);
});
// Other tabs may be other people: keep the request badge current.
setInterval(() => { if (me !== null && !document.hidden) refreshAccount().catch(() => {}); }, 4000);
render();
