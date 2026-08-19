// Kryptopz License Activator - Cloudflare Worker
// Endpoints:
//   POST /activate  { hwid, payload, signature } -> { status, token, expires_in }
//   GET  /check     ?token=<jwt>                 -> { ok, expires_at }
//
// Verifies the RSA-2048/PKCS1v15/SHA256 signature of the offline license payload
// (KRY1|<HWID>|<epoch>) using the public key embedded at build time, then issues
// a short-lived JWT (HMAC-SHA256) that the Injector caches as token.jwt.
// Security: the JWT_SECRET lives in Cloudflare Secrets (NOT in this repo).
// The license.lic file itself is NOT consumed here - only payload+signature.

export interface Env {
  JWT_SECRET: string;
  PUBLIC_KEY: string; // PEM text, set in wrangler.toml [vars]
  ACTIVATION_TTL_SECONDS?: string; // optional override, default 15 days
}

const TOKEN_TTL_DEFAULT = 1296000; // 15 days
const MAX_BODY = 4096;

const corsHeaders = {
  'Access-Control-Allow-Origin': '*',
  'Access-Control-Allow-Methods': 'POST, GET, OPTIONS',
  'Access-Control-Allow-Headers': 'Content-Type',
};

function json(body: unknown, status = 200): Response {
  return new Response(JSON.stringify(body), {
    status,
    headers: { 'Content-Type': 'application/json', ...corsHeaders },
  });
}

// ---- base64url helpers (WebCrypto compatible) ----
function b64urlEncode(data: Uint8Array): string {
  let s = '';
  for (const b of data) s += String.fromCharCode(b);
  return btoa(s).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}
function b64urlDecode(str: string): Uint8Array {
  const b64 = str.replace(/-/g, '+').replace(/_/g, '/');
  const pad = b64.length % 4 ? '='.repeat(4 - (b64.length % 4)) : '';
  const bin = atob(b64 + pad);
  const out = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
  return out;
}

// ---- JWT signing (HMAC-SHA256) ----
async function hmacKey(secret: string): Promise<CryptoKey> {
  return crypto.subtle.importKey(
    'raw',
    new TextEncoder().encode(secret),
    { name: 'HMAC', hash: 'SHA-256' },
    false,
    ['sign', 'verify'],
  );
}

async function hmacSign(secret: string, data: string): Promise<string> {
  const key = await hmacKey(secret);
  const sig = await crypto.subtle.sign('HMAC', key, new TextEncoder().encode(data));
  return b64urlEncode(new Uint8Array(sig));
}

async function makeJwt(secret: string, claims: Record<string, unknown>): Promise<string> {
  const header = b64urlEncode(new TextEncoder().encode(JSON.stringify({ alg: 'HS256', typ: 'JWT' })));
  const payload = b64urlEncode(new TextEncoder().encode(JSON.stringify(claims)));
  const body = `${header}.${payload}`;
  const sig = await hmacSign(secret, body);
  return `${body}.${sig}`;
}

async function verifyJwt(secret: string, token: string): Promise<Record<string, unknown> | null> {
  const parts = token.split('.');
  if (parts.length !== 3) return null;
  const body = `${parts[0]}.${parts[1]}`;
  const sig = await hmacSign(secret, body);
  if (sig !== parts[2]) return null;
  try {
    return JSON.parse(new TextDecoder().decode(b64urlDecode(parts[1]))) as Record<string, unknown>;
  } catch {
    return null;
  }
}

// ---- RSA public key import from PEM (SPKI) ----
async function importPublicKey(pem: string): Promise<CryptoKey> {
  const cleaned = pem.replace(/-----BEGIN PUBLIC KEY-----/g, '').replace(/-----END PUBLIC KEY-----/g, '').replace(/\s+/g, '');
  const der = binaryToUint8(cleaned);
  return crypto.subtle.importKey(
    'spki',
    der.buffer,
    { name: 'RSASSA-PKCS1-v1_5', hash: 'SHA-256' },
    false,
    ['verify'],
  );
}

function binaryToUint8(b64: string): Uint8Array {
  const bin = atob(b64);
  const out = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
  return out;
}

// Parse "KRY1|<HWID>|<epoch>"
function parsePayload(payload: string): { hwid: string; epoch: number } | null {
  const parts = payload.split('|');
  if (parts.length !== 3) return null;
  if (parts[0] !== 'KRY1') return null;
  const hwid = parts[1].trim().toLowerCase();
  if (!/^[0-9a-f]{8,64}$/.test(hwid)) return null;
  const epoch = Number(parts[2]);
  if (!Number.isFinite(epoch) || epoch <= 0) return null;
  return { hwid, epoch };
}

async function handleActivate(request: Request, env: Env): Promise<Response> {
  if (request.headers.get('content-length') && Number(request.headers.get('content-length')) > MAX_BODY) {
    return json({ error: 'payload_too_large' }, 413);
  }
  let body: { hwid?: string; payload?: string; signature?: string };
  try {
    body = (await request.json()) as typeof body;
  } catch {
    return json({ error: 'invalid_json' }, 400);
  }
  const hwid = (body.hwid ?? '').trim().toLowerCase();
  const payload = body.payload ?? '';
  const signature = body.signature ?? '';
  if (!hwid || !payload || !signature) return json({ error: 'missing_fields' }, 400);

  const parsed = parsePayload(payload);
  if (!parsed) return json({ error: 'invalid_payload' }, 401);
  if (parsed.hwid !== hwid) return json({ error: 'wrong_hwid' }, 401);

  const now = Math.floor(Date.now() / 1000);
  if (parsed.epoch <= now) return json({ error: 'expired' }, 401);

  // Verify offline RSA signature (KRY1|<HWID>|<epoch>) with the embedded public key.
  const key = await importPublicKey(env.PUBLIC_KEY);
  const data = new TextEncoder().encode(payload);
  let valid: boolean;
  try {
    valid = await crypto.subtle.verify(
      { name: 'RSASSA-PKCS1-v1_5', hash: 'SHA-256' },
      key,
      binaryToUint8(signature).buffer,
      data,
    );
  } catch {
    return json({ error: 'bad_signature' }, 401);
  }
  if (!valid) return json({ error: 'bad_signature' }, 401);

  // Signature OK and HWID matches -> issue JWT.
  const ttl = env.ACTIVATION_TTL_SECONDS ? Number(env.ACTIVATION_TTL_SECONDS) : TOKEN_TTL_DEFAULT;
  const exp = now + ttl;
  const jti = crypto.randomUUID();
  const token = await makeJwt(env.JWT_SECRET, {
    sub: hwid,
    iat: now,
    exp,
    jti,
  });

  return json({ status: 'activated', token, expires_in: ttl, expires_at: exp });
}

async function handleCheck(request: Request, env: Env): Promise<Response> {
  const url = new URL(request.url);
  const token = url.searchParams.get('token') ?? '';
  if (!token) return json({ error: 'missing_token' }, 400);

  const claims = await verifyJwt(env.JWT_SECRET, token);
  if (!claims) return json({ error: 'invalid_token' }, 401);

  const exp = Number(claims.exp ?? 0);
  const now = Math.floor(Date.now() / 1000);
  if (exp <= now) return json({ error: 'expired' }, 401);

  return json({ ok: true, expires_at: exp });
}

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    if (request.method === 'OPTIONS') {
      return new Response(null, { status: 204, headers: corsHeaders });
    }
    const url = new URL(request.url);
    if (url.pathname === '/activate' && request.method === 'POST') {
      return handleActivate(request, env);
    }
    if (url.pathname === '/check' && request.method === 'GET') {
      return handleCheck(request, env);
    }
    return json({ error: 'not_found' }, 404);
  },
};