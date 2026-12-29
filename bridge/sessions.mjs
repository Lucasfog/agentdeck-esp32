// Junta o registro de sessões abertas do Claude Code com o andamento de cada transcrito.
// Só leitura: nada é instalado nem alterado no Claude Code. As outras IAs chegam por `hook`.
import { execFileSync } from 'node:child_process';
import { EventEmitter } from 'node:events';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { Agents } from './agents.mjs';
import { Transcript } from './transcript.mjs';

const COLORS = ['#A6D94A', '#4FB3F6', '#A98BFA', '#2FA84F', '#F47FB6', '#3FD2C7', '#F2C94C', '#D9D4C7'];
const SUBAGENT_FRESH_MS = 30_000;

export const claudeDir = () => process.env.CLAUDE_CONFIG_DIR ?? path.join(os.homedir(), '.claude');

/** Confere se o pid ainda é o mesmo processo: o sistema reaproveita números. */
function sameProcess(entry) {
  try {
    process.kill(entry.pid, 0);
  } catch (error) {
    if (error.code !== 'EPERM') return false;
  }
  if (process.platform !== 'darwin' || !entry.procStart) return true;
  try {
    const start = execFileSync('ps', ['-o', 'lstart=', '-p', String(entry.pid)], { encoding: 'utf8', env: { ...process.env, TZ: 'UTC', LC_ALL: 'C' } });
    return Math.abs(Date.parse(start) - Date.parse(entry.procStart)) < 5000;
  } catch {
    return false;
  }
}

function alive(pid) {
  try {
    process.kill(pid, 0);
    return true;
  } catch (error) {
    return error.code === 'EPERM';
  }
}

export function pendingFor(waitingFor, action) {
  if (action?.name === 'AskUserQuestion') return { title: 'Tem uma pergunta', detail: action.detail };
  if (action?.name === 'ExitPlanMode') return { title: 'Quer aprovar um plano', detail: '' };
  if (/permission/i.test(waitingFor ?? '')) return { title: 'Quer permissão', detail: action?.detail || action?.now || '' };
  return { title: 'Espera você', detail: action?.now ?? '' };
}

/** Estado de uma sessão a partir do registro e do transcrito. `prev` é o estado anterior dela. */
export function statusOf(entry, transcript, prev) {
  const action = transcript?.current ?? null;
  if (entry.status === 'waiting') {
    const pending = pendingFor(entry.waitingFor, action);
    return { status: 'needs_you', statusText: pending.title, pending };
  }
  if (entry.status === 'busy') {
    return action ? { status: 'working', statusText: action.now } : { status: 'thinking', statusText: 'Pensando…' };
  }
  if (transcript?.error === 'rate_limit') return { status: 'no_tokens', statusText: 'Sem tokens' };
  if (transcript?.error) return { status: 'error', statusText: 'Erro na API' };
  const worked = prev && prev !== 'idle';
  return worked ? { status: 'done', statusText: 'Concluído' } : { status: 'idle', statusText: 'Parado' };
}

export class Sessions extends EventEmitter {
  constructor({ dir = claudeDir(), check = sameProcess, agents = new Agents() } = {}) {
    super();
    this.setMaxListeners(0);
    this.dir = dir;
    this.check = check;
    this.agents = agents;
    this.known = new Map(); // pid -> { ok, sessionId, color, transcript, status, since }
    this.rev = 1;
    this.list = [];
    this.serialized = '[]';
  }

  start(intervalMs = 700) {
    this.poll();
    this.timer = setInterval(() => this.poll(), intervalMs);
  }

  stop() {
    clearInterval(this.timer);
  }

  findTranscript(id) {
    const root = path.join(this.dir, 'projects');
    try {
      for (const project of fs.readdirSync(root)) {
        const file = path.join(root, project, `${id}.jsonl`);
        if (fs.existsSync(file)) return new Transcript(file);
      }
    } catch {}
    return null;
  }

  subagents(transcript, now) {
    if (!transcript) return 0;
    const dir = path.join(transcript.file.replace(/\.jsonl$/, ''), 'subagents');
    try {
      return fs.readdirSync(dir).filter((f) => f.endsWith('.jsonl') && now - fs.statSync(path.join(dir, f)).mtimeMs < SUBAGENT_FRESH_MS).length;
    } catch {
      return 0;
    }
  }

  color() {
    const used = [...this.known.values()].filter((k) => k.ok).map((k) => k.color).concat(this.agents.colors());
    const count = (c) => used.filter((u) => u === c).length;
    return COLORS.reduce((best, c) => (count(c) < count(best) ? c : best));
  }

  /** Evento de outra IA. Publica na hora, sem esperar a próxima volta. */
  hook(event, now = Date.now()) {
    const ok = this.agents.handle(event, () => this.color(), now);
    if (ok) this.poll(now);
    return ok;
  }

  poll(now = Date.now()) {
    const entries = [];
    try {
      for (const name of fs.readdirSync(path.join(this.dir, 'sessions'))) {
        if (!/^\d+\.json$/.test(name)) continue;
        try {
          entries.push(JSON.parse(fs.readFileSync(path.join(this.dir, 'sessions', name), 'utf8')));
        } catch {} // arquivo no meio de uma escrita: vale na próxima volta
      }
    } catch {}

    const seen = new Set();
    const list = [];
    for (const entry of entries) {
      if (!entry.pid || !entry.sessionId) continue;
      seen.add(entry.pid);
      let known = this.known.get(entry.pid);
      if (!known || known.startedAt !== entry.startedAt) {
        known = { ok: this.check(entry), startedAt: entry.startedAt };
        if (known.ok) known.color = this.color();
        this.known.set(entry.pid, known);
      }
      if (!known.ok || (this.check === sameProcess && !alive(entry.pid))) continue;
      if (known.sessionId !== entry.sessionId) Object.assign(known, { sessionId: entry.sessionId, transcript: null }); // /clear troca o id
      known.transcript ??= this.findTranscript(entry.sessionId);
      known.transcript?.update();

      const state = statusOf(entry, known.transcript, known.status);
      if (state.status !== known.status) {
        known.since = known.status === undefined ? (entry.statusUpdatedAt ?? now) : now;
        known.status = state.status;
      }
      const project = path.basename(entry.cwd ?? '') || 'sessão';
      list.push({
        id: entry.sessionId,
        agent: 'claude',
        agentName: 'Claude Code',
        name: entry.name ?? '',
        project,
        color: known.color,
        ...state,
        statusSince: known.since,
        startedAt: entry.startedAt ?? now,
        subagents: entry.status === 'busy' ? this.subagents(known.transcript, now) : 0,
        lastMessage: known.transcript?.lastMessage ?? null,
        actions: (known.transcript?.actions ?? []).map((a) => ({ at: a.at, ok: a.ok, text: a.open ? a.now : a.done })),
      });
    }
    for (const pid of this.known.keys()) if (!seen.has(pid)) this.known.delete(pid);
    list.push(...this.agents.list(now));
    list.sort((a, b) => a.startedAt - b.startedAt);

    const serialized = JSON.stringify(list);
    if (serialized === this.serialized) return;
    this.serialized = serialized;
    this.list = list;
    this.rev++;
    this.emit('change');
  }

  snapshot() {
    return { rev: this.rev, server: { time: Date.now() }, sessions: this.list };
  }

  /** Espera algo mudar em relação a `rev`, por até `ms`. */
  async after(rev, ms) {
    if (rev === this.rev && ms > 0) {
      await new Promise((resolve) => {
        const finish = () => {
          clearTimeout(timer);
          this.off('change', finish);
          resolve();
        };
        const timer = setTimeout(finish, ms);
        this.on('change', finish);
      });
    }
    return this.snapshot();
  }
}
