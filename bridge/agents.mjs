// Sessões das IAs que avisam por hooks (ver connect.mjs).
import { execFileSync } from 'node:child_process';
import path from 'node:path';

export const NAMES = { codex: 'Codex', gemini: 'Gemini', cursor: 'Cursor', grok: 'Grok', windsurf: 'Windsurf' };

const MIN = 60_000;
const REST_MS = 30 * MIN; // parada: sai da tela, e volta no próximo evento
const SILENT_MS = 10 * MIN; // "pensando" sem nenhum evento: foi interrompida sem avisar
const LOST_MS = 6 * 60 * MIN; // trabalhando ou esperando sem nenhum evento
const MAX_ACTIONS = 10;
const SHELL = /^-?(ba|z|da|fi|k|tc|c)?sh$/;

/** O processo da IA: o primeiro acima do hook que não é um shell. Só macOS e Linux. */
export function ownerOf(pid) {
  if (process.platform === 'win32' || !Number.isInteger(pid)) return null;
  try {
    const table = new Map();
    for (const line of execFileSync('ps', ['-axo', 'pid=,ppid=,comm='], { encoding: 'utf8', maxBuffer: 8 << 20 }).split('\n')) {
      const m = /^\s*(\d+)\s+(\d+)\s+(.*)$/.exec(line);
      if (m) table.set(Number(m[1]), { parent: Number(m[2]), name: path.basename(m[3].trim()) });
    }
    for (let at = pid; at > 1 && table.has(at); at = table.get(at).parent) if (!SHELL.test(table.get(at).name)) return at;
  } catch {}
  return null;
}

function alive(pid) {
  try {
    process.kill(pid, 0);
    return true;
  } catch (error) {
    return error.code === 'EPERM';
  }
}

export class Agents {
  constructor({ owner = ownerOf, running = alive } = {}) {
    Object.assign(this, { owner, running, map: new Map() });
  }

  handle(event, pickColor, now = Date.now()) {
    if (!NAMES[event.ia] || !event.session) return false;
    let s = this.map.get(event.session);
    // O Grok também roda os hooks do Cursor: vale quem contou primeiro.
    if (s && s.ia !== event.ia) return false;
    if (event.kind === 'end') return this.map.delete(event.session);
    if (!s) {
      s = { ia: event.ia, pid: this.owner(event.ppid), title: '', actions: [], subagents: 0, message: null, pending: null, startedAt: now, color: pickColor() };
      this.map.set(event.session, s);
      this.set(s, 'idle', 'Parado', now);
    }
    s.seen = now;
    if (event.cwd) s.cwd = event.cwd;
    const say = event.say ?? { now: 'Trabalhando', done: 'Trabalhou', detail: '' };
    switch (event.kind) {
      case 'start':
        // Limpar a conversa troca o id sem encerrar a anterior.
        if (event.source === 'clear' && s.pid) for (const [id, o] of this.map) if (o !== s && o.pid === s.pid && o.cwd === s.cwd) this.map.delete(id);
        break;
      case 'prompt':
        s.title ||= event.message;
        this.close(s);
        this.set(s, 'thinking', 'Pensando…', now);
        break;
      case 'pre':
        this.push(s, { call: event.call, name: event.name, at: now, ok: true, open: true, now: say.now, done: say.done, detail: say.detail });
        if (event.name === 'AskUserQuestion') this.ask(s, 'Tem uma pergunta', say.detail, now);
        else this.set(s, 'working', say.now, now);
        break;
      case 'post':
      case 'fail': {
        const action = s.actions.find((a) => a.open && (event.call ? a.call === event.call : a.name === event.name));
        if (action) Object.assign(action, { open: false, ok: event.kind === 'post' });
        else this.push(s, { at: now, ok: event.kind === 'post', open: false, now: say.now, done: say.done });
        if (s.status === 'done') break; // chegou depois do fim do turno
        const next = s.actions.find((a) => a.open);
        this.set(s, next ? 'working' : 'thinking', next ? next.now : 'Pensando…', now);
        break;
      }
      case 'permission': {
        // O Gemini avisa sem dizer qual ferramenta: é a que está aberta.
        const about = event.say ?? s.actions.findLast((a) => a.open);
        this.ask(s, 'Quer permissão', about ? about.detail || about.now : event.message, now);
        break;
      }
      case 'message':
        s.message = event.message || s.message;
        break;
      case 'stop':
        s.message = event.message || s.message;
        this.close(s);
        this.set(s, 'done', 'Concluído', now);
        break;
      case 'error':
        this.close(s);
        this.set(s, 'error', 'Parou com erro', now);
        break;
      case 'interrupt':
        this.close(s);
        this.set(s, 'idle', 'Interrompido', now);
        break;
      case 'sub+': s.subagents++; break;
      case 'sub-': s.subagents = Math.max(0, s.subagents - 1); break;
    }
    return true;
  }

  set(s, status, text, now) {
    if (s.status !== status) s.since = now;
    Object.assign(s, { status, text, pending: null });
  }

  ask(s, title, detail, now) {
    this.set(s, 'needs_you', title, now);
    s.pending = { title, detail: detail ?? '' };
  }

  push(s, action) {
    s.actions.push(action);
    if (s.actions.length > MAX_ACTIONS) s.actions.shift();
  }

  close(s) {
    for (const a of s.actions) a.open = false;
    s.subagents = 0;
  }

  colors() {
    return [...this.map.values()].map((s) => s.color);
  }

  list(now = Date.now()) {
    const out = [];
    for (const [id, s] of this.map) {
      const quiet = now - s.seen;
      if (s.status === 'thinking' && quiet > SILENT_MS) this.set(s, 'idle', 'Parado', now);
      const resting = ['idle', 'done', 'error'].includes(s.status);
      if ((s.pid && !this.running(s.pid)) || quiet > (resting ? REST_MS : LOST_MS)) {
        this.map.delete(id);
        continue;
      }
      out.push({
        id: `${s.ia}:${id}`,
        agent: s.ia,
        agentName: NAMES[s.ia],
        name: s.title,
        project: path.basename(s.cwd ?? '') || 'sessão',
        color: s.color,
        status: s.status,
        statusText: s.text,
        ...(s.pending && { pending: s.pending }),
        statusSince: s.since,
        startedAt: s.startedAt,
        subagents: s.subagents,
        lastMessage: s.message,
        actions: s.actions.map((a) => ({ at: a.at, ok: a.ok, text: a.open ? a.now : a.done })),
      });
    }
    return out;
  }
}
