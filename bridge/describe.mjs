// Traduz o uso de uma ferramenta em uma frase curta: "Editando auth.ts" / "Editou auth.ts".
import path from 'node:path';

const SECRETS = [
  /\b(sk|pk|ghp|gho|ghs|github_pat|xox[abpr]|glpat|AKIA|AIza)[-_A-Za-z0-9]{10,}/g,
  /\beyJ[\w-]{10,}\.[\w-]+\.[\w-]*/g,
];

export function mask(text) {
  let out = text;
  for (const re of SECRETS) out = out.replace(re, '•••');
  return out
    .replace(/(bearer\s+)[^\s"']+/gi, '$1•••')
    .replace(/((?:token|secret|password|passwd|senha|api[-_]?key)["']?\s*[=:]\s*["']?)[^\s"'&]+/gi, '$1•••')
    .replace(/(--(?:token|password|secret|api-key)\s+)\S+/gi, '$1•••')
    .replace(/(:\/\/[^\s:/@]+:)[^\s@/]+@/g, '$1•••@');
}

export function short(text, max = 200) {
  const line = mask(String(text ?? '')).replace(/\s+/g, ' ').trim();
  const chars = [...line];
  return chars.length > max ? chars.slice(0, max - 1).join('') + '…' : line;
}

function command(input) {
  const text = String(input.command ?? '').trim().replace(/^(?:cd\s+\S+\s*(?:&&|;|\n)\s*|\w+=[^\s;&"'$(]*(?:\s*(?:&&|;)\s*|\s+))+(?=\S)/, '');
  return short(text.split('\n')[0], 120);
}

const file = (input) => path.basename(String(input.file_path ?? input.notebook_path ?? input.path ?? 'arquivo'));

/** Devolve [agora, feito, detalhe do pedido]. */
export function describe(name, input = {}) {
  const say = (now, done, what = '', detail = what) => {
    const tail = what ? ` ${short(what, 120)}` : '';
    return { now: now + tail, done: done + tail, detail: short(detail) };
  };
  switch (name) {
    case 'Read': return say('Lendo', 'Leu', file(input));
    case 'Edit':
    case 'MultiEdit':
    case 'NotebookEdit': return say('Editando', 'Editou', file(input));
    case 'Write': return say('Escrevendo', 'Escreveu', file(input));
    case 'Bash':
    case 'PowerShell': return say('Rodando', 'Rodou', command(input));
    case 'Grep':
    case 'Glob': return say('Buscando', 'Buscou', input.pattern ?? '');
    case 'WebSearch': return say('Pesquisando', 'Pesquisou', input.query ?? '');
    case 'WebFetch': return say('Abrindo', 'Abriu', String(input.url ?? '').replace(/^https?:\/\//, '').split(/[/?#]/)[0]);
    case 'Agent':
    case 'Task': return say('Delegando', 'Delegou', input.description ?? '');
    case 'Skill': return say('Usando a skill', 'Usou a skill', input.skill ?? '');
    case 'AskUserQuestion': return say('Perguntando', 'Perguntou', input.questions?.[0]?.question ?? '');
    case 'ExitPlanMode': return say('Mostrando o plano', 'Mostrou o plano');
  }
  if (/^(Task|Todo)/.test(name)) return say('Organizando tarefas', 'Organizou tarefas');
  const mcp = /^mcp__(.+?)__(.+)$/.exec(name);
  return say('Usando', 'Usou', mcp ? `${mcp[1].replace(/^(plugin|claude_ai)_/, '')}: ${mcp[2]}` : name);
}
