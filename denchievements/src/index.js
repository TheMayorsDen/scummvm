import tentacle from "../../vmach-sets/vmach_tentacle.json";

// Server-side source of truth for achievement ids and points.
const SETS = { tentacle };

const enc = new TextEncoder();
const hex = (buf) => [...new Uint8Array(buf)].map((b) => b.toString(16).padStart(2, "0")).join("");
const sha256 = async (s) => hex(await crypto.subtle.digest("SHA-256", enc.encode(s)));
const rand = (n) => hex(crypto.getRandomValues(new Uint8Array(n)));
const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));

async function sign(env, text) {
  const key = await crypto.subtle.importKey("raw", enc.encode(env.SESSION_SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  return hex(await crypto.subtle.sign("HMAC", key, enc.encode(text)));
}
function cookies(req) {
  const out = {};
  for (const p of (req.headers.get("Cookie") || "").split(";")) {
    const i = p.indexOf("=");
    if (i > 0) out[p.slice(0, i).trim()] = p.slice(i + 1).trim();
  }
  return out;
}
const setCookie = (name, value, maxAge) =>
  `${name}=${value}; Path=/; HttpOnly; Secure; SameSite=Lax; Max-Age=${maxAge}`;

async function sessionUser(req, env) {
  const c = cookies(req).sess;
  if (!c) return null;
  const [uid, exp, sig] = c.split(".");
  if (!uid || !exp || !sig || Number(exp) < Date.now() / 1000) return null;
  if ((await sign(env, `${uid}.${exp}`)) !== sig) return null;
  return env.DB.prepare("SELECT id, name FROM users WHERE id = ?").bind(uid).first();
}
async function makeSession(env, uid) {
  const exp = Math.floor(Date.now() / 1000) + 30 * 86400;
  return `${uid}.${exp}.${await sign(env, `${uid}.${exp}`)}`;
}
async function apiUser(req, env) {
  const m = /^Bearer (\S+)$/.exec(req.headers.get("Authorization") || "");
  if (!m) return null;
  return env.DB.prepare("SELECT id, name FROM users WHERE key_hash = ?").bind(await sha256(m[1])).first();
}

const json = (obj, status = 200) =>
  new Response(JSON.stringify(obj), { status, headers: { "Content-Type": "application/json" } });
const page = (title, body, headers = {}) =>
  new Response(
    `<!doctype html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>${esc(title)}</title><style>
body{font-family:system-ui,sans-serif;max-width:720px;margin:2rem auto;padding:0 1rem;background:#14161a;color:#e8e8e8}
a{color:#7aa2ff}table{width:100%;border-collapse:collapse}td,th{padding:.4rem;border-bottom:1px solid #2a2e36;text-align:left}
code{background:#23272f;padding:.2rem .4rem;border-radius:4px;word-break:break-all}.btn{display:inline-block;background:#5865f2;color:#fff;padding:.5rem 1rem;border-radius:6px;text-decoration:none;border:0;font-size:1rem;cursor:pointer}
.dim{color:#8a8f98}</style></head><body><p><a href="/">Denchievements</a> &middot; <a href="/account">Account</a></p>${body}</body></html>`,
    { headers: { "Content-Type": "text/html; charset=utf-8", ...headers } }
  );

function pointsFor(game, id) {
  const set = SETS[game];
  const a = set && set.achievements.find((x) => x.id === id);
  return a ? { title: a.title, points: a.points } : null;
}

async function leaderboard(env) {
  const { results } = await env.DB.prepare(
    "SELECT u.name, k.game, k.ach_id FROM unlocks k JOIN users u ON u.id = k.user_id"
  ).all();
  const totals = {};
  for (const r of results) {
    const p = pointsFor(r.game, r.ach_id);
    if (!p) continue;
    const t = (totals[r.name] ||= { points: 0, count: 0 });
    t.points += p.points;
    t.count++;
  }
  const rows = Object.entries(totals).sort((a, b) => b[1].points - a[1].points).slice(0, 50);
  return page(
    "Denchievements",
    `<h1>Denchievements</h1><p class="dim">Achievements for point-and-click games in ScummVM.</p>
<table><tr><th>#</th><th>Player</th><th>Points</th><th>Unlocked</th></tr>${rows
      .map(([n, t], i) => `<tr><td>${i + 1}</td><td><a href="/u/${encodeURIComponent(n)}">${esc(n)}</a></td><td>${t.points}</td><td>${t.count}</td></tr>`)
      .join("") || '<tr><td colspan="4" class="dim">No unlocks yet.</td></tr>'}</table>`
  );
}

async function profile(env, name) {
  const user = await env.DB.prepare("SELECT id, name FROM users WHERE name = ?").bind(name).first();
  if (!user) return page("Not found", "<h1>Player not found</h1>");
  const { results } = await env.DB.prepare("SELECT game, ach_id, ts FROM unlocks WHERE user_id = ? ORDER BY ts DESC").bind(user.id).all();
  let total = 0;
  const rows = results.map((r) => {
    const p = pointsFor(r.game, r.ach_id);
    if (!p) return "";
    total += p.points;
    return `<tr><td>${esc(p.title)}</td><td>${esc(r.game)}</td><td>${p.points}</td><td class="dim">${new Date(r.ts * 1000).toISOString().slice(0, 10)}</td></tr>`;
  });
  return page(`${user.name} - Denchievements`, `<h1>${esc(user.name)}</h1><p>${total} points</p><table><tr><th>Achievement</th><th>Game</th><th>Pts</th><th>Date</th></tr>${rows.join("")}</table>`);
}

async function account(req, env, newKey) {
  const user = await sessionUser(req, env);
  if (!user) return page("Account", `<h1>Account</h1><p><a class="btn" href="/login">Sign in with Discord</a></p>`);
  return page(
    "Account",
    `<h1>${esc(user.name)}</h1>
${newKey ? `<p>Your API key (shown once, copy it now):</p><p><code>${esc(newKey)}</code></p>` : `<p class="dim">Your API key is hidden. Generate a new one below if you've lost it.</p>`}
<form method="post" action="/account/key"><button class="btn">Generate new API key</button></form>
<p><a href="/u/${encodeURIComponent(user.name)}">View my profile</a> &middot; <a href="/logout">Sign out</a></p>`
  );
}

export default {
  async fetch(req, env) {
    const url = new URL(req.url);
    const path = url.pathname;

    if (path === "/") return leaderboard(env);
    if (path.startsWith("/u/")) return profile(env, decodeURIComponent(path.slice(3)));

    if (path === "/login") {
      const state = rand(16);
      const q = new URLSearchParams({
        client_id: env.DISCORD_CLIENT_ID,
        redirect_uri: `${url.origin}/callback`,
        response_type: "code",
        scope: "identify",
        state,
      });
      return new Response(null, {
        status: 302,
        headers: { Location: `https://discord.com/oauth2/authorize?${q}`, "Set-Cookie": setCookie("st", state, 600) },
      });
    }

    if (path === "/callback") {
      const code = url.searchParams.get("code");
      if (!code || url.searchParams.get("state") !== cookies(req).st) return page("Error", "<h1>Sign-in failed</h1><p>Please try again.</p>");
      const tok = await fetch("https://discord.com/api/oauth2/token", {
        method: "POST",
        headers: { "Content-Type": "application/x-www-form-urlencoded" },
        body: new URLSearchParams({
          client_id: env.DISCORD_CLIENT_ID,
          client_secret: env.DISCORD_CLIENT_SECRET,
          grant_type: "authorization_code",
          code,
          redirect_uri: `${url.origin}/callback`,
        }),
      }).then((r) => r.json());
      if (!tok.access_token) return page("Error", "<h1>Sign-in failed</h1>");
      const me = await fetch("https://discord.com/api/users/@me", { headers: { Authorization: `Bearer ${tok.access_token}` } }).then((r) => r.json());
      if (!me.id) return page("Error", "<h1>Sign-in failed</h1>");
      const name = (me.global_name || me.username || "player").slice(0, 32);
      const existing = await env.DB.prepare("SELECT id FROM users WHERE id = ?").bind(me.id).first();
      if (!existing) {
        let unique = name, n = 1;
        while (await env.DB.prepare("SELECT 1 FROM users WHERE name = ?").bind(unique).first()) unique = `${name}${++n}`;
        await env.DB.prepare("INSERT INTO users (id, name, created) VALUES (?, ?, ?)").bind(me.id, unique, Math.floor(Date.now() / 1000)).run();
      }
      return new Response(null, {
        status: 302,
        headers: { Location: "/account", "Set-Cookie": setCookie("sess", await makeSession(env, me.id), 30 * 86400) },
      });
    }

    if (path === "/logout") {
      return new Response(null, { status: 302, headers: { Location: "/", "Set-Cookie": setCookie("sess", "", 0) } });
    }

    if (path === "/account" && req.method === "GET") return account(req, env, null);

    if (path === "/account/key" && req.method === "POST") {
      const user = await sessionUser(req, env);
      if (!user) return new Response(null, { status: 302, headers: { Location: "/login" } });
      const key = "dch_" + rand(24);
      await env.DB.prepare("UPDATE users SET key_hash = ? WHERE id = ?").bind(await sha256(key), user.id).run();
      return account(req, env, key);
    }

    if (path === "/api/me" && req.method === "GET") {
      const u = await apiUser(req, env);
      return u ? json({ ok: true, name: u.name }) : json({ ok: false, error: "bad key" }, 401);
    }

    if (path === "/api/unlock" && req.method === "POST") {
      const u = await apiUser(req, env);
      if (!u) return json({ ok: false, error: "bad key" }, 401);
      let body;
      try { body = await req.json(); } catch { return json({ ok: false, error: "bad json" }, 400); }
      const p = pointsFor(String(body.game), String(body.id));
      if (!p) return json({ ok: false, error: "unknown achievement" }, 400);
      const r = await env.DB.prepare("INSERT OR IGNORE INTO unlocks (user_id, game, ach_id, ts) VALUES (?, ?, ?, ?)")
        .bind(u.id, String(body.game), String(body.id), Math.floor(Date.now() / 1000)).run();
      return json({ ok: true, new: r.meta.changes > 0, title: p.title, points: p.points });
    }

    return page("Not found", "<h1>Not found</h1>");
  },
};
