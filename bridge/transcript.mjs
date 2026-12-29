// Acompanha o transcrito (.jsonl) de uma sessão, lendo só o que foi acrescentado.
import fs from 'node:fs';
import { describe, short } from './describe.mjs';
import { plain } from './hooks.mjs';

const FIRST_READ = 512 * 1024;
const MAX_ACTIONS = 10;

export class Transcript {
  constructor(file) {
    this.file = file;
    this.offset = null;
    this.rest = Buffer.alloc(0);
    this.reset();
  }

  reset() {
    this.actions = []; // { id, name, at, ok, open, now, done, detail }
    this.lastMessage = null;
    this.error = null; // 'rate_limit' ou outro erro da API que encerrou o turno
  }

  /** Ferramenta em andamento, se houver. Com várias pedidas juntas, a mais antiga é a que está rodando. */
  get current() {
    return this.actions.find((a) => a.open) ?? null;
  }

  update() {
    let fd;
    try {
      fd = fs.openSync(this.file, 'r');
    } catch {
      return;
    }
    try {
      const size = fs.fstatSync(fd).size;
      if (this.offset === null || size < this.offset) {
        this.offset = Math.max(0, size - FIRST_READ);
        this.skipPartial = this.offset > 0;
        this.rest = Buffer.alloc(0);
        this.reset();
      }
      if (size === this.offset) return;
      const chunk = Buffer.alloc(size - this.offset);
      const read = fs.readSync(fd, chunk, 0, chunk.length, this.offset);
      this.offset += read;
      const data = Buffer.concat([this.rest, chunk.subarray(0, read)]);
      const end = data.lastIndexOf(10);
      this.rest = Buffer.from(data.subarray(end + 1));
      const lines = data.subarray(0, end + 1).toString('utf8').split('\n');
      if (this.skipPartial && end >= 0) {
        lines.shift();
        this.skipPartial = false;
      }
      for (const line of lines) this.line(line);
    } finally {
      fs.closeSync(fd);
    }
  }

  line(text) {
    // Descarta cedo os registros grandes que não interessam.
    if (!text.includes('"type":"assistant"') && !text.includes('"type":"user"')) return;
    let entry;
    try {
      entry = JSON.parse(text);
    } catch {
      return;
    }
    if (entry.isSidechain || (entry.type !== 'assistant' && entry.type !== 'user')) return;
    const content = entry.message?.content;
    const at = Date.parse(entry.timestamp) || 0;
    const blocks = Array.isArray(content) ? content : [{ type: 'text', text: content }];
    if (entry.type === 'assistant') {
      this.error = entry.isApiErrorMessage ? String(entry.error ?? 'api') : null;
      for (const block of blocks) {
        if (block.type === 'text' && block.text?.trim()) this.lastMessage = short(plain(block.text), 240);
        if (block.type !== 'tool_use') continue;
        this.actions.push({ id: block.id, name: block.name, at, ok: true, open: true, ...describe(block.name, block.input) });
        if (this.actions.length > MAX_ACTIONS) this.actions.shift();
      }
      return;
    }
    let result = false;
    for (const block of blocks) {
      if (block.type !== 'tool_result') continue;
      result = true;
      const action = this.actions.find((a) => a.id === block.tool_use_id);
      if (action) Object.assign(action, { open: false, ok: !block.is_error });
    }
    if (!result && !entry.isMeta) {
      // Prompt novo (ou interrupção): nada do turno anterior continua rodando.
      this.error = null;
      for (const action of this.actions) action.open = false;
    }
  }
}
