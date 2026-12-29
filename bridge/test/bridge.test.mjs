import assert from 'node:assert/strict';
import fs from 'node:fs';
import https from 'node:https';
import os from 'node:os';
import path from 'node:path';
import { test } from 'node:test';
import { describe, mask } from '../describe.mjs';

const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'agentdeck-'));
process.env.AGENTDECK_ESP32_HOME = path.join(tmp, 'home');
const { Sessions } = await import('../sessions.mjs');
const { admin, isPrivate, serve } = await import('../server.mjs');
test.after(() => fs.rmSync(tmp, { recursive: true, force: true }));

function fake(name) {
  const dir = path.join(tmp, name);
  fs.mkdirSync(path.join(dir, 'sessions'), { recursive: true });
  fs.mkdirSync(path.join(dir, 'projects/-x'), { recursive: true });
  const log = path.join(dir, 'projects/-x/s1.jsonl');
  fs.writeFileSync(log, '');
  const entry = { pid: 1, sessionId: 's1', cwd: '/x/loja', name: 'Login', startedAt: 5, status: 'busy' };
  const set = (extra) => fs.writeFileSync(path.join(dir, 'sessions/1.json'), JSON.stringify(Object.assign(entry, extra)));
  const add = (type, content, extra = {}) => fs.appendFileSync(log, JSON.stringify({ type, message: { content }, timestamp: '2026-01-01T00:00:00Z', ...extra }) + '\n');
  set({});
  const sessions = new Sessions({ dir, check: () => true });
  const view = () => (sessions.poll(), sessions.list[0]);
  return { dir, log, set, add, sessions, view };
}

test('uma sessão do começo ao fim', () => {
  const f = fake('fluxo');
  assert.equal(f.view().status, 'thinking');
  f.add('assistant', [{ type: 'tool_use', id: 't', name: 'Bash', input: { command: 'cd /x && npm test' } }]);
  assert.equal(f.view().statusText, 'Rodando npm test');
  f.set({ status: 'waiting', waitingFor: 'permission prompt' });
  assert.deepEqual(f.view().pending, { title: 'Quer permissão', detail: 'npm test' });
  assert.equal(f.view().status, 'needs_you');
  f.set({ status: 'busy', waitingFor: undefined });
  f.add('user', [{ type: 'tool_result', tool_use_id: 't', is_error: true }]);
  assert.equal(f.view().status, 'thinking');
  assert.deepEqual(f.view().actions.map((a) => [a.text, a.ok]), [['Rodou npm test', false]]);
  f.add('assistant', [{ type: 'text', text: '**Pronto**, veja `a.ts`' }]);
  f.set({ status: 'idle' });
  assert.equal(f.view().status, 'done');
  assert.equal(f.view().status, 'done');
  assert.equal(f.view().lastMessage, 'Pronto, veja a.ts');
  fs.rmSync(path.join(f.dir, 'sessions/1.json'));
  assert.equal(f.view(), undefined);
});

test('erros da API, perguntas e sessão já parada ao ligar', () => {
  const f = fake('erros');
  f.set({ status: 'idle' });
  assert.equal(f.view().status, 'idle');
  f.add('assistant', [{ type: 'text', text: 'limite' }], { isApiErrorMessage: true, error: 'rate_limit' });
  assert.equal(f.view().status, 'no_tokens');
  f.add('user', 'tenta de novo');
  f.add('assistant', [{ type: 'tool_use', id: 'q', name: 'AskUserQuestion', input: { questions: [{ question: 'Qual cor?' }] } }]);
  f.set({ status: 'waiting', waitingFor: 'input needed' });
  assert.deepEqual(f.view().pending, { title: 'Tem uma pergunta', detail: 'Qual cor?' });
});

test('linha pela metade só vale quando completa; arquivos quebrados são ignorados', () => {
  const f = fake('parcial');
  const line = JSON.stringify({ type: 'assistant', message: { content: [{ type: 'text', text: 'ação' }] } });
  const bytes = Buffer.from(line + '\n');
  const cut = bytes.indexOf(0xc3) + 1; // no meio do "ç"
  fs.appendFileSync(f.log, bytes.subarray(0, cut));
  assert.equal(f.view().lastMessage, null);
  fs.appendFileSync(f.log, bytes.subarray(cut));
  assert.equal(f.view().lastMessage, 'ação');
  fs.writeFileSync(path.join(f.dir, 'sessions/2.json'), '{"pid":');
  f.sessions.poll();
  assert.equal(f.sessions.list.length, 1);
});

test('segredos não vão para a tela', () => {
  assert.equal(mask('curl -H "Authorization: Bearer abc.def"'), 'curl -H "Authorization: Bearer •••"');
  assert.equal(mask('API_KEY=123 x --password hunter2'), 'API_KEY=••• x --password •••');
  assert.equal(mask('git clone https://eu:segredo@x.com'), 'git clone https://eu:•••@x.com');
  assert.equal(describe('mcp__figma__get', {}).now, 'Usando figma: get');
});

test('o comando aparece sem o preâmbulo', () => {
  const now = (command) => describe('Bash', { command }).now;
  assert.equal(now('cd ~/x; S=/tmp/a; npm test'), 'Rodando npm test');
  assert.equal(now('S=/tmp/a\nnpm test'), 'Rodando npm test');
  assert.equal(now('CI=1 npm test'), 'Rodando npm test');
  assert.equal(now('A="x y" npm test'), 'Rodando A="x y" npm test');
  assert.equal(now('cd x'), 'Rodando cd x');
});

test('só a rede local entra', () => {
  for (const ip of ['192.168.0.9', '::ffff:10.0.0.1', '127.0.0.1', '172.20.0.1']) assert.ok(isPrivate(ip), ip);
  for (const ip of ['8.8.8.8', '172.32.0.1', '2001:db8::1', '']) assert.ok(!isPrivate(ip), ip);
});

test('pareamento, long-poll e acesso negado', async () => {
  const f = fake('api');
  f.sessions.poll();
  const server = await serve(f.sessions, { port: 0, mdns: false });
  const call = (method, url, { body, token } = {}) => new Promise((resolve, reject) => {
    const headers = token ? { authorization: `Bearer ${token}` } : {};
    const req = https.request({ host: '127.0.0.1', port: server.port, path: url, method, headers, rejectUnauthorized: false }, async (res) => {
      let text = '';
      for await (const chunk of res) text += chunk;
      resolve({ status: res.statusCode, body: JSON.parse(text) });
    });
    req.on('error', reject).end(body && JSON.stringify(body));
  });
  try {
    assert.equal((await call('GET', '/v1/snapshot')).status, 401);
    const { requestId, code } = (await call('POST', '/v1/pair', { body: { deviceName: 'T' } })).body;
    assert.match(code, /^\d{6}$/);
    const waiting = call('GET', `/v1/pair/${requestId}?wait=10`);
    assert.equal((await admin('GET', '/pairs'))[0].code, code);
    await admin('POST', `/pairs/${requestId}/approve`);
    const { state, token } = (await waiting).body;
    assert.equal(state, 'approved');
    const { rev, server: info } = (await call('GET', '/v1/snapshot', { token })).body;
    assert.ok(info.name && !info.name.includes('.'));
    const next = call('GET', `/v1/snapshot?after=${rev}&wait=10`, { token });
    setTimeout(() => (f.set({ name: 'Outro nome' }), f.sessions.poll()), 100);
    assert.equal((await next).body.sessions[0].name, 'Outro nome');
    const { devices } = await admin('GET', '/state');
    await admin('POST', `/revoke/${devices[0].id}`);
    assert.equal((await call('GET', '/v1/snapshot', { token })).status, 401);
  } finally {
    server.stop();
  }
});
