// API da telinha: HTTPS na rede local, só leitura, com token por aparelho.
// A administração (parear, revogar) só existe num socket local, fora da rede.
import { createHash, randomBytes, randomInt, X509Certificate } from 'node:crypto';
import fs from 'node:fs';
import http from 'node:http';
import https from 'node:https';
import os from 'node:os';
import path from 'node:path';
import { selfSigned } from './cert.mjs';
import { advertise } from './mdns.mjs';
import { home, socketPath, windows } from './paths.mjs';

const PAIR_TTL_MS = 120_000;
const MAX_WAIT_SEC = 30;

export { home, socketPath };
export const PORT = Number(process.env.AGENTDECK_ESP32_PORT ?? 47870);

const hash = (token) => createHash('sha256').update(token).digest('hex');

/** Nome curto deste computador na telinha. */
export const computerName = () => (process.env.AGENTDECK_ESP32_NAME || os.hostname().split('.')[0]).slice(0, 24);

export function isPrivate(address = '') {
  const ip = address.replace(/^::ffff:/, '');
  const [a, b] = ip.split('.').map(Number);
  return ip === '::1' || a === 127 || a === 10 || (a === 172 && b >= 16 && b <= 31) || (a === 192 && b === 168) || (a === 169 && b === 254);
}

export function ensureTls() {
  fs.mkdirSync(home(), { recursive: true, mode: 0o700 });
  const key = path.join(home(), 'key.pem');
  const cert = path.join(home(), 'cert.pem');
  if (!fs.existsSync(key) || !fs.existsSync(cert)) {
    const made = selfSigned('agentdeck');
    fs.writeFileSync(key, made.key, { mode: 0o600 });
    fs.writeFileSync(cert, made.cert);
  }
  const pem = fs.readFileSync(cert, 'utf8');
  return { key: fs.readFileSync(key, 'utf8'), cert: pem, fingerprint: new X509Certificate(pem).fingerprint256 };
}

export class Devices {
  constructor(file = path.join(home(), 'devices.json')) {
    this.file = file;
    try {
      this.list = JSON.parse(fs.readFileSync(file, 'utf8'));
    } catch {
      this.list = [];
    }
  }
  save() {
    fs.writeFileSync(this.file, JSON.stringify(this.list, null, 2) + '\n', { mode: 0o600 });
  }
  add(name) {
    const token = randomBytes(32).toString('base64url');
    this.list.push({ id: randomBytes(3).toString('hex'), name, hash: hash(token), addedAt: Date.now() });
    this.save();
    return token;
  }
  verify(token) {
    const wanted = hash(token);
    return this.list.some((d) => d.hash === wanted);
  }
  revoke(id) {
    const before = this.list.length;
    this.list = this.list.filter((d) => d.id !== id);
    this.save();
    return this.list.length < before;
  }
}

export class Pairing {
  constructor(devices, ttl = PAIR_TTL_MS) {
    Object.assign(this, { devices, ttl, requests: new Map() });
  }
  sweep() {
    const now = Date.now();
    for (const r of this.requests.values()) {
      if (r.state === 'pending' && now >= r.expiresAt) this.settle(r, 'expired');
      if (now > r.expiresAt + this.ttl) this.requests.delete(r.id);
    }
  }
  pending() {
    this.sweep();
    return [...this.requests.values()].filter((r) => r.state === 'pending').map(({ id, name, code, ip }) => ({ id, name, code, ip }));
  }
  create(name, ip) {
    // Um aparelho que reinicia pede de novo: o pedido novo substitui o antigo do mesmo endereço.
    for (const r of this.requests.values()) if (r.ip === ip && r.state === 'pending') this.settle(r, 'expired');
    if (this.pending().length >= 3) return null;
    const request = {
      id: randomBytes(12).toString('base64url'),
      name: String(name ?? '').replace(/[^\p{L}\p{N} ._-]/gu, '').slice(0, 40) || 'telinha',
      code: String(randomInt(1_000_000)).padStart(6, '0'),
      ip,
      expiresAt: Date.now() + this.ttl,
      state: 'pending',
      waiters: [],
    };
    this.requests.set(request.id, request);
    return request;
  }
  settle(request, state) {
    if (state === 'approved') request.token = this.devices.add(request.name);
    request.state = state;
    for (const wake of request.waiters.splice(0)) wake();
  }
  decide(id, approve) {
    this.sweep();
    const request = this.requests.get(id);
    if (request?.state !== 'pending') return false;
    this.settle(request, approve ? 'approved' : 'denied');
    return true;
  }
  async wait(id, ms) {
    this.sweep();
    const request = this.requests.get(id);
    if (!request) return null;
    if (request.state === 'pending') {
      await new Promise((resolve) => {
        const timer = setTimeout(resolve, Math.min(ms, Math.max(0, request.expiresAt - Date.now() + 5)));
        request.waiters.push(() => (clearTimeout(timer), resolve()));
      });
      this.sweep();
    }
    return { state: request.state, token: request.token };
  }
}

function send(res, status, body) {
  if (res.destroyed) return;
  const payload = JSON.stringify(body);
  res.writeHead(status, { 'content-type': 'application/json; charset=utf-8', 'content-length': Buffer.byteLength(payload), 'cache-control': 'no-store' });
  res.end(payload);
}

async function readJson(req, max = 4096) {
  let text = '';
  for await (const chunk of req) {
    text += chunk;
    if (text.length > max) throw new Error('grande demais');
  }
  return JSON.parse(text || '{}');
}

export function publicHandler(sessions, devices, pairing) {
  return async (req, res) => {
    try {
      const ip = req.socket.remoteAddress ?? '';
      if (!isPrivate(ip)) return req.socket.destroy();
      const url = new URL(req.url, 'https://agentdeck');
      const wait = Math.min(Math.max(Number(url.searchParams.get('wait')) || 0, 0), MAX_WAIT_SEC) * 1000;
      if (req.method === 'POST' && url.pathname === '/v1/pair') {
        const request = pairing.create((await readJson(req)).deviceName, ip);
        if (!request) return send(res, 429, { error: 'too_many_pending' });
        console.log(`[pair] ${request.name} (${ip}) quer parear: rode "./agentdeck pair"`);
        return send(res, 200, { requestId: request.id, code: request.code, name: computerName() });
      }
      const match = /^\/v1\/pair\/([\w-]+)$/.exec(url.pathname);
      if (req.method === 'GET' && match) {
        const status = await pairing.wait(match[1], wait);
        return status ? send(res, 200, status) : send(res, 404, { error: 'not_found' });
      }
      const token = /^Bearer (\S+)$/.exec(req.headers.authorization ?? '')?.[1];
      if (!token || !devices.verify(token)) return send(res, 401, { error: 'unauthorized' });
      if (req.method === 'GET' && url.pathname === '/v1/snapshot') {
        const after = url.searchParams.get('after');
        const state = after === null ? sessions.snapshot() : await sessions.after(Number(after), wait);
        return send(res, 200, { ...state, server: { ...state.server, name: computerName() } });
      }
      send(res, 404, { error: 'not_found' });
    } catch {
      send(res, 400, { error: 'bad_request' });
    }
  };
}

function adminHandler(sessions, devices, pairing, tls, onStop) {
  return (req, res) => {
    const [, what, id, verb] = req.url.split('/');
    if (what === 'hook' && req.method === 'POST') {
      return readJson(req, 32_768).then((event) => send(res, 200, { ok: sessions.hook(event) })).catch(() => send(res, 400, { ok: false }));
    }
    if (what === 'state') {
      return send(res, 200, { ...sessions.snapshot(), fingerprint: tls.fingerprint, devices: devices.list.map(({ id, name, addedAt }) => ({ id, name, addedAt })) });
    }
    if (what === 'pairs' && !id) return send(res, 200, pairing.pending());
    if (what === 'pairs' && req.method === 'POST') return send(res, 200, { ok: pairing.decide(id, verb === 'approve') });
    if (what === 'revoke' && req.method === 'POST') return send(res, 200, { ok: devices.revoke(id) });
    if (what === 'stop' && req.method === 'POST') {
      send(res, 200, { ok: true });
      return setTimeout(onStop, 50);
    }
    send(res, 404, { error: 'not_found' });
  };
}

export async function serve(sessions, { port = PORT, mdns = true, onStop = () => {} } = {}) {
  const tls = ensureTls();
  const devices = new Devices();
  const pairing = new Pairing(devices);
  const api = https.createServer({ key: tls.key, cert: tls.cert }, publicHandler(sessions, devices, pairing));
  await new Promise((resolve, reject) => api.once('error', reject).listen(port, '0.0.0.0', resolve));
  // Só depois de conseguir a porta: assim uma segunda cópia não derruba o socket da primeira.
  if (!windows) fs.rmSync(socketPath(), { force: true });
  const admin = http.createServer(adminHandler(sessions, devices, pairing, tls, onStop));
  await new Promise((resolve, reject) => admin.once('error', reject).listen(socketPath(), resolve));
  if (!windows) fs.chmodSync(socketPath(), 0o600);
  const stopMdns = mdns ? advertise(api.address().port, tls.fingerprint) : () => {};
  return {
    port: api.address().port,
    fingerprint: tls.fingerprint,
    stop() {
      stopMdns();
      for (const server of [api, admin]) {
        server.close();
        server.closeAllConnections();
      }
    },
  };
}

export function admin(method, url) {
  return new Promise((resolve, reject) => {
    const req = http.request({ socketPath: socketPath(), path: url, method }, async (res) => {
      let text = '';
      for await (const chunk of res) text += chunk;
      resolve(JSON.parse(text));
    });
    req.on('error', () => reject(new Error('a ponte não está rodando. Use: ./agentdeck install')));
    req.end();
  });
}
