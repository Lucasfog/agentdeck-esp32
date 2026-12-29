import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { test } from 'node:test';
import { fileURLToPath } from 'node:url';

const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'agentdeck-ia-'));
for (const k of ['HOME', 'USERPROFILE']) process.env[k] = tmp;
process.env.APPDATA = path.join(tmp, 'roaming');
process.env.AGENTDECK_ESP32_HOME = path.join(tmp, 'cd');
for (const k of ['CODEX_HOME', 'GEMINI_CLI_HOME', 'GROK_HOME']) delete process.env[k];
const { Agents } = await import('../agents.mjs');
const { command, connect, connected, disconnect, TARGETS } = await import('../connect.mjs');
const { normalize } = await import('../hooks.mjs');
const { serve } = await import('../server.mjs');
const { Sessions } = await import('../sessions.mjs');
test.after(() => fs.rmSync(tmp, { recursive: true, force: true }));

const quiet = () => new Agents({ owner: () => null });
const make = () => {
  const sessions = new Sessions({ dir: path.join(tmp, 'nada'), agents: quiet() });
  let now = 1000;
  const say = (ia, data, env) => {
    const event = normalize(ia, data, env);
    if (event) sessions.hook(event, (now += 1000));
    return sessions.list[0];
  };
  return { sessions, say, later: (ms) => (sessions.poll((now += ms)), sessions.list) };
};

test('Codex: um turno com permissão, erro e fim', () => {
  const { say, sessions } = make();
  const base = { session_id: 'c1', cwd: '/x/loja' };
  const ev = (hook_event_name, extra) => say('codex', { ...base, hook_event_name, ...extra });
  assert.equal(ev('SessionStart', { source: 'startup' }).status, 'idle');
  const s = ev('UserPromptSubmit', { prompt: 'Corrige o login' });
  assert.deepEqual([s.agent, s.agentName, s.project, s.name, s.status], ['codex', 'Codex', 'loja', 'Corrige o login', 'thinking']);
  const tool = { tool_name: 'Bash', tool_use_id: 'a', tool_input: { command: 'TOKEN=abc npm test --token xyz123' } };
  assert.equal(ev('PreToolUse', tool).statusText, 'Rodando npm test --token •••');
  assert.deepEqual(ev('PermissionRequest', tool).pending, { title: 'Quer permissão', detail: 'npm test --token •••' });
  assert.equal(ev('PostToolUse', { ...tool, tool_response: 'ok' }).status, 'thinking');
  assert.equal(sessions.list[0].pending, undefined);
  ev('PreToolUse', { tool_name: 'apply_patch', tool_use_id: 'b', tool_input: { command: '*** Begin Patch\n*** Update File: src/a.ts\n@@' } });
  assert.equal(sessions.list[0].statusText, 'Editando a.ts');
  assert.equal(ev('SubagentStart', { agent_id: 'z' }).subagents, 1);
  const end = ev('Stop', { last_assistant_message: '**Pronto**' });
  assert.deepEqual([end.status, end.lastMessage, end.subagents], ['done', 'Pronto', 0]);
  assert.equal(ev('PostToolUse', { tool_name: 'x', tool_use_id: 'tarde' }).status, 'done');
  assert.equal(ev('Interrupt').status, 'idle');
  assert.equal(ev('SessionEnd'), undefined);
});

test('Gemini, Cursor, Grok e Windsurf falam cada um do seu jeito', () => {
  let t = make();
  t.say('gemini', { session_id: 'g', cwd: '/x/a', hook_event_name: 'BeforeAgent', prompt: 'oi' });
  assert.equal(t.say('gemini', { session_id: 'g', hook_event_name: 'BeforeTool', tool_name: 'read_file', tool_input: { file_path: '/x/a/b.md' } }).statusText, 'Lendo b.md');
  assert.equal(t.say('gemini', { session_id: 'g', hook_event_name: 'Notification', notification_type: 'ToolPermission', message: 'Posso?' }).pending.detail, 'b.md');
  t.say('gemini', { session_id: 'g', hook_event_name: 'AfterTool', tool_name: 'read_file', tool_input: {}, tool_response: { error: 'x' } });
  assert.equal(t.sessions.list[0].actions[0].ok, false);
  assert.equal(t.say('gemini', { session_id: 'g', hook_event_name: 'AfterAgent', prompt_response: 'Feito' }).lastMessage, 'Feito');

  t = make();
  const c = { conversation_id: 'k', workspace_roots: ['/x/site'] };
  assert.equal(t.say('cursor', { ...c, hook_event_name: 'beforeSubmitPrompt', prompt: 'oi' }).project, 'site');
  assert.equal(t.say('cursor', { ...c, hook_event_name: 'postToolUse', tool_name: 'Shell', tool_input: { command: 'ls' } }).actions[0].text, 'Rodou ls');
  assert.equal(t.say('cursor', { ...c, hook_event_name: 'stop', status: 'error' }).status, 'error');

  t = make();
  const g = { sessionId: 'r', cwd: '/x/api' };
  assert.equal(t.say('grok', { ...g, hookEventName: 'PreToolUse', toolName: 'Bash', toolInput: { command: 'make' } }).statusText, 'Rodando make');
  assert.equal(t.say('grok', { ...g, hookEventName: 'Notification', message: 'Task finished' }).status, 'working');
  assert.equal(t.say('grok', { ...g, hookEventName: 'Notification', message: 'Waiting for approval' }).status, 'needs_you');
  t.say('cursor', { conversation_id: 'r', hook_event_name: 'stop' }); // o mesmo evento, pelo hook do Cursor
  assert.deepEqual(t.sessions.list.map((s) => [s.agent, s.status]), [['grok', 'needs_you']]);

  t = make();
  const w = { session_id: 'w', hook_event_name: 'PermissionRequest', tool_name: 'exec', tool_input: { command: 'rm x' } };
  const s = t.say('windsurf', w, { DEVIN_PROJECT_DIR: '/x/app' });
  assert.deepEqual([s.project, s.pending.detail], ['app', 'rm x']);
});

test('sessões abandonadas saem da tela', () => {
  const t = make();
  t.say('codex', { session_id: 'c', cwd: '/x/y', hook_event_name: 'UserPromptSubmit', prompt: 'oi' });
  assert.equal(t.later(11 * 60_000)[0].status, 'idle');
  assert.equal(t.later(20 * 60_000).length, 0);
  const dead = new Agents({ owner: () => 5, running: () => false });
  dead.handle({ ia: 'codex', session: 'x', kind: 'prompt' }, () => '#fff');
  assert.equal(dead.list().length, 0);
  assert.equal(quiet().handle({ ia: 'outra', session: 'x', kind: 'prompt' }, () => '#fff'), false);
});

test('ligar e desligar preserva o que é dos outros', () => {
  const read = (f) => JSON.parse(fs.readFileSync(f, 'utf8'));
  assert.throws(() => connect('codex'), /não achei/);
  assert.throws(() => connect('constructor'), /use um destes/);
  for (const ia of Object.keys(TARGETS)) {
    const t = TARGETS[ia];
    const file = path.join(t.dir(), t.file);
    const other = ia === 'cursor' ? { command: 'outro' } : { hooks: [{ type: 'command', command: 'outro' }] };
    const original = { version: 1, tema: 'x', hooks: { [t.events[0]]: [other], Alheio: [other] } };
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, JSON.stringify(original));
    assert.equal(connect(ia), true, ia);
    assert.equal(connect(ia), false, ia);
    assert.ok(connected(ia));
    const after = read(file);
    assert.deepEqual(after.hooks[t.events[0]][0], other);
    for (const e of t.events) assert.equal(JSON.stringify(after.hooks[e]).split('hook.mjs').length, 2, `${ia} ${e}`);
    assert.equal(disconnect(ia), true);
    assert.equal(disconnect(ia), false);
    assert.deepEqual(read(file), original);
  }
  assert.ok(fs.readdirSync(path.join(tmp, 'cd/backups')).length >= 5);
  const f = path.join(TARGETS.gemini.dir(), 'settings.json');
  fs.writeFileSync(f, '{ // comentário\n}');
  assert.throws(() => connect('gemini'), /não mexi/);
  assert.equal(fs.readFileSync(f, 'utf8'), '{ // comentário\n}');
});

const script = fileURLToPath(new URL('../hook.mjs', import.meta.url));
const run = (ia, input) => new Promise((resolve) => {
  const p = spawn(process.execPath, [script, ia], { stdio: ['pipe', 'pipe', 'pipe'] });
  let out = '';
  p.stdout.on('data', (d) => (out += d));
  p.stderr.on('data', (d) => (out += d));
  p.on('close', (code) => resolve([code, out]));
  p.stdin.end(input);
});

test('o aviso de verdade chega à ponte e nunca atrapalha', async () => {
  const prompt = JSON.stringify({ session_id: 'v', conversation_id: 'v', cwd: '/x/real', hook_event_name: 'beforeSubmitPrompt', prompt: 'oi' });
  assert.deepEqual(await run('codex', prompt), [0, '']); // ponte desligada
  assert.deepEqual(await run('gemini', 'isto não é json'), [0, '{}']);
  assert.deepEqual(await run('cursor', prompt), [0, '{"continue":true}']);
  const sessions = new Sessions({ dir: path.join(tmp, 'nada') });
  const server = await serve(sessions, { port: 0, mdns: false });
  try {
    assert.deepEqual(await run('codex', prompt), [0, '']);
    assert.deepEqual(sessions.list.map((s) => [s.agent, s.project]), [['codex', 'real']]);
  } finally {
    server.stop();
  }
  assert.match(command('codex'), /hook\.mjs['"] codex$/);
});
