// Liga e desliga os hooks nas outras IAs. Só acrescenta ou tira as linhas do agentdeck.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { NAMES } from './agents.mjs';
import { home, windows } from './paths.mjs';

const script = fileURLToPath(new URL('./hook.mjs', import.meta.url));
const OURS = /bridge[\\/]+hook\.mjs/;

const user = (...parts) => path.join(os.homedir(), ...parts);
const nested = (timeout) => (command) => ({ hooks: [{ type: 'command', command, timeout }] });
const CLAUDE_LIKE = ['SessionStart', 'SessionEnd', 'UserPromptSubmit', 'PreToolUse', 'PostToolUse', 'Stop'];

export const TARGETS = {
  codex: {
    dir: () => process.env.CODEX_HOME ?? user('.codex'),
    file: 'hooks.json',
    events: [...CLAUDE_LIKE, 'PermissionRequest', 'SubagentStart', 'SubagentStop', 'Interrupt'],
    entry: nested(3),
    note: 'Falta aprovar: abra o Codex, digite /hooks e confie nos hooks do agentdeck.',
  },
  gemini: {
    dir: () => path.join(process.env.GEMINI_CLI_HOME ?? os.homedir(), '.gemini'),
    file: 'settings.json',
    events: ['SessionStart', 'SessionEnd', 'BeforeAgent', 'AfterAgent', 'BeforeTool', 'AfterTool', 'Notification'],
    entry: nested(3000), // o único em milissegundos
  },
  cursor: {
    dir: () => user('.cursor'),
    file: 'hooks.json',
    // Só eventos passivos: nos de permissão, uma resposta fora do formato bloqueia a ação.
    events: ['sessionStart', 'sessionEnd', 'beforeSubmitPrompt', 'postToolUse', 'postToolUseFailure', 'afterAgentResponse', 'stop'],
    entry: (command) => ({ command, timeout: 3 }),
    base: { version: 1 },
    experimental: true,
  },
  grok: {
    dir: () => process.env.GROK_HOME ?? user('.grok'),
    file: path.join('hooks', 'agentdeck-esp32.json'), // arquivo só nosso
    events: [...CLAUDE_LIKE, 'PostToolUseFailure', 'PermissionDenied', 'StopFailure', 'Notification', 'SubagentStart', 'SubagentStop'],
    entry: nested(3),
    experimental: true,
  },
  windsurf: {
    dir: () => (windows ? path.join(process.env.APPDATA ?? user('AppData', 'Roaming'), 'devin') : user('.config', 'devin')),
    file: 'config.json',
    events: [...CLAUDE_LIKE, 'PermissionRequest'],
    entry: nested(3),
    experimental: true,
  },
};

const shellQuote = (s) => `'${s.replace(/'/g, `'\\''`)}'`;
// No Windows o comando pode cair no cmd ou no PowerShell. Começar por `node`, sem aspas, serve nos dois.
export const command = (ia) => (windows ? `node "${script}" ${ia}` : `${shellQuote(process.execPath)} ${shellQuote(script)} ${ia}`);

const isOurs = (entry) => [entry, ...(Array.isArray(entry?.hooks) ? entry.hooks : [])].some((h) => OURS.test(h?.command ?? ''));

/** Tira só o que é nosso, mesmo que alguém tenha juntado outro hook no mesmo grupo. */
function strip(hooks) {
  for (const [event, list] of Object.entries(hooks)) {
    if (!Array.isArray(list) || !list.some(isOurs)) continue;
    const kept = list.flatMap((entry) => {
      if (!isOurs(entry)) return [entry];
      const rest = (entry.hooks ?? []).filter((h) => !OURS.test(h?.command ?? ''));
      return rest.length ? [{ ...entry, hooks: rest }] : [];
    });
    if (kept.length) hooks[event] = kept;
    else delete hooks[event];
  }
}

function target(ia) {
  const t = Object.hasOwn(TARGETS, ia ?? '') && TARGETS[ia];
  if (!t) throw new Error(`use um destes: ${Object.keys(TARGETS).join(', ')}`);
  return { ...t, path: path.join(t.dir(), t.file) };
}

function load(file) {
  let text;
  try {
    text = fs.readFileSync(file, 'utf8');
  } catch (error) {
    if (error.code === 'ENOENT') return { text: null, json: null };
    throw error;
  }
  let json;
  try {
    json = JSON.parse(text.replace(/^\uFEFF/, '') || '{}');
  } catch {}
  const plain = (v) => v && typeof v === 'object' && !Array.isArray(v);
  if (!plain(json) || (json.hooks !== undefined && !plain(json.hooks))) throw new Error(`não entendi ${file}, então não mexi nele`);
  return { text, json };
}

function save(ia, file, before, json) {
  // Escreve no arquivo de verdade quando ele é um link (dotfiles).
  const real = before === null ? file : fs.realpathSync(file);
  if (before !== null) {
    const dir = path.join(home(), 'backups');
    fs.mkdirSync(dir, { recursive: true, mode: 0o700 });
    fs.writeFileSync(path.join(dir, `${ia}-${new Date().toISOString().replace(/[:.]/g, '-')}.json`), before, { mode: 0o600 });
  }
  fs.mkdirSync(path.dirname(real), { recursive: true });
  const temp = `${real}.agentdeck-${process.pid}`;
  fs.writeFileSync(temp, JSON.stringify(json, null, 2) + '\n', { mode: before === null ? 0o600 : fs.statSync(real).mode & 0o777 });
  fs.renameSync(temp, real);
}

export function connected(ia) {
  try {
    const { json } = load(target(ia).path);
    return Object.values(json?.hooks ?? {}).some((list) => Array.isArray(list) && list.some(isOurs));
  } catch {
    return false;
  }
}

export const found = (ia) => fs.existsSync(target(ia).dir());

/** Devolve true se alterou algo. */
export function connect(ia) {
  const t = target(ia);
  if (!found(ia)) throw new Error(`não achei o ${NAMES[ia]} neste computador (${t.dir()})`);
  const { text, json } = load(t.path);
  const next = structuredClone(json ?? t.base ?? {});
  for (const [key, value] of Object.entries(t.base ?? {})) next[key] ??= value;
  next.hooks ??= {};
  strip(next.hooks);
  for (const event of t.events) {
    if (next.hooks[event] !== undefined && !Array.isArray(next.hooks[event])) throw new Error(`não entendi ${t.path}, então não mexi nele`);
    // No fim da lista: os hooks que já estavam lá mantêm a posição.
    (next.hooks[event] ??= []).push(t.entry(command(ia)));
  }
  if (JSON.stringify(sorted(json)) === JSON.stringify(sorted(next))) return false;
  save(ia, t.path, text, next);
  return true;
}

// `strip` e `push` podem trocar a ordem dos eventos sem mudar nada de verdade.
const sorted = (json) => json && { ...json, hooks: Object.fromEntries(Object.entries(json.hooks ?? {}).sort(([a], [b]) => (a < b ? -1 : 1))) };

export function disconnect(ia) {
  const t = target(ia);
  if (!connected(ia)) return false;
  const { text, json } = load(t.path);
  strip(json.hooks);
  if (!Object.keys(json.hooks).length) delete json.hooks;
  if (ia === 'grok' && !Object.keys(json).length) fs.rmSync(t.path);
  else save(ia, t.path, text, json);
  return true;
}
