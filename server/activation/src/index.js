// Chained Up Audio activation server.
//   POST /mint      {email}        (Authorization: Bearer ADMIN_TOKEN) -> {code}
//   POST /activate  {email, code}  -> {signature}  (base64 Ed25519 sig the Hub writes into license.cualic)
// The signature is over the same message license.rs email_lifetime_message() and the plug-ins check.

const CROCKFORD = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
const EMAIL_RE = /^[^@\s]+@[^@\s]+\.[^@\s]+$/;

// the Hub lowercases ASCII only (Rust to_ascii_lowercase)
const normEmail = (e) => String(e ?? "").trim().replace(/[A-Z]/g, (c) => c.toLowerCase());
const normCode = (c) => String(c ?? "").trim().toUpperCase();
const json = (body, status = 200) => Response.json(body, { status });

function randomCode() {
  // 15 Crockford chars = 75 random bits
  const bytes = crypto.getRandomValues(new Uint8Array(15));
  return "CUAP-" + Array.from(bytes, (b) => CROCKFORD[b & 31]).join("");
}

async function sign(env, email) {
  const seed = env.SIGNING_KEY.trim().match(/../g).map((h) => parseInt(h, 16));
  // PKCS#8 wrapper for a raw 32-byte Ed25519 seed
  const pkcs8 = new Uint8Array([0x30, 0x2e, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, 0x70, 0x04, 0x22, 0x04, 0x20, ...seed]);
  const key = await crypto.subtle.importKey("pkcs8", pkcs8, { name: "Ed25519" }, false, ["sign"]);
  const msg = new TextEncoder().encode(`cua-v2|lifetime|${email}|all`);
  const sig = new Uint8Array(await crypto.subtle.sign({ name: "Ed25519" }, key, msg));
  return btoa(String.fromCharCode(...sig));
}

async function tokenOk(request, env) {
  const got = new TextEncoder().encode(request.headers.get("Authorization") ?? "");
  const want = new TextEncoder().encode(`Bearer ${env.ADMIN_TOKEN}`);
  if (got.length !== want.length) return false;
  return crypto.subtle.timingSafeEqual(got, want);
}

export default {
  async fetch(request, env) {
    const { pathname } = new URL(request.url);
    if (request.method !== "POST") return json({ error: "Not found." }, 404);
    let body;
    try {
      body = await request.json();
    } catch {
      return json({ error: "Bad request." }, 400);
    }
    const email = normEmail(body.email);
    if (!EMAIL_RE.test(email)) return json({ error: "Enter a valid email address." }, 400);

    if (pathname === "/mint") {
      if (!(await tokenOk(request, env))) return json({ error: "Unauthorized." }, 401);
      const code = randomCode();
      await env.DB.prepare("INSERT INTO codes (code, email, created_at) VALUES (?, ?, ?)")
        .bind(code, email, new Date().toISOString())
        .run();
      return json({ code });
    }

    if (pathname === "/activate") {
      const row = await env.DB.prepare("SELECT email, revoked FROM codes WHERE code = ?").bind(normCode(body.code)).first();
      if (!row || row.email !== email) return json({ error: "License key does not match this email address." }, 403);
      if (row.revoked) return json({ error: "This license key has been revoked." }, 403);
      await env.DB.prepare("UPDATE codes SET activations = activations + 1, last_activated_at = ? WHERE code = ?")
        .bind(new Date().toISOString(), normCode(body.code))
        .run();
      return json({ signature: await sign(env, email) });
    }

    return json({ error: "Not found." }, 404);
  },
};
