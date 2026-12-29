#!/usr/bin/env node
import fs from 'node:fs';
import readline from 'node:readline/promises';
import { NAMES } from './agents.mjs';
import { connect, connected, disconnect, found, TARGETS } from './connect.mjs';
import { admin, home, serve } from './server.mjs';
import { install, logFile, uninstall } from './service.mjs';
import { Sessions } from './sessions.mjs';

const paint = (code) => (text) => (process.stdout.isTTY ? `\x1b[${code}m${text}\x1b[0m` : text);
const teal = paint('38;2;53;201;184');
const bold = paint(1);
const dim = paint(2);

const pause = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

async function start() {
  // Sem console (Windows, no login), o que seria impresso vai para o arquivo.
  if (process.argv.includes('--log')) {
    fs.mkdirSync(home(), { recursive: true });
    console.log = console.error = (...args) => fs.appendFileSync(logFile(), args.map(String).join(' ') + '\n');
  }
  let server;
  const sessions = new Sessions();
  const stop = () => {
    server?.stop();
    sessions.stop();
    setTimeout(() => process.exit(0), 100); // tempo de avisar a rede que saiu
  };
  sessions.start();
  server = await serve(sessions, { onStop: stop });
  console.log(`agentdeck na porta ${server.port}`);
  process.on('SIGTERM', stop).on('SIGINT', stop);
}

async function pair() {
  const { fingerprint } = await admin('GET', '/state');
  console.log(`${teal('◆')} Esperando a telinha… ${dim(`certificado ${fingerprint.slice(0, 11)} · Ctrl+C sai`)}`);
  const rl = readline.createInterface({ input: process.stdin, output: process.stdout });
  rl.on('SIGINT', () => process.exit(0));
  const seen = new Set();
  for (;;) {
    for (const request of await admin('GET', '/pairs')) {
      if (seen.has(request.id)) continue;
      seen.add(request.id);
      console.log(`\n  ${bold(`${request.code.slice(0, 3)} ${request.code.slice(3)}`)}   ${dim(`${request.name}, ${request.ip}`)}\n`);
      const yes = /^s(im)?$/i.test((await rl.question('  A telinha mostra este código? [s/N] ')).trim());
      const { ok } = await admin('POST', `/pairs/${request.id}/${yes ? 'approve' : 'deny'}`);
      if (!ok) console.log('  O código expirou. A telinha já vai mostrar outro.');
      else if (yes) {
        console.log(`  ${teal('◆')} Pareada!`);
        rl.close();
        return;
      } else console.log('  Recusado.');
    }
    await pause(800);
  }
}

async function status() {
  const state = await admin('GET', '/state');
  if (!state.sessions.length) console.log(dim('Nenhuma sessão aberta.'));
  for (const s of state.sessions) console.log(`${teal('●')} ${bold(s.project)}  ${s.agent === 'claude' ? '' : dim(s.agentName) + '  '}${s.statusText}  ${dim(s.name)}`);
  console.log(dim('\nAparelhos:'), state.devices.map((d) => `${d.name} (${d.id})`).join(', ') || 'nenhum');
  const linked = Object.keys(TARGETS).filter(connected).map((ia) => NAMES[ia]);
  if (linked.length) console.log(dim('Outras IAs:'), linked.join(', '));
}

function link() {
  if (arg) {
    const changed = connect(arg);
    console.log(`${teal('◆')} ${NAMES[arg]} ${changed ? 'ligado' : 'já estava ligado'}. Vale para as sessões abertas a partir de agora.`);
    if (TARGETS[arg].experimental) console.log(dim('  Experimental: feito pela documentação, ainda não testado com o programa de verdade.'));
    if (TARGETS[arg].note) console.log(`  ${TARGETS[arg].note}`);
    return;
  }
  for (const ia of Object.keys(TARGETS)) {
    console.log(`  ${ia.padEnd(10)} ${connected(ia) ? 'ligado' : found(ia) ? 'encontrado, desligado' : dim('não encontrado')}`);
  }
}

function unlink() {
  console.log(disconnect(arg) ? `${NAMES[arg]} desligado.` : `${NAMES[arg]} não estava ligado.`);
}

const [command, arg] = process.argv.slice(2);
const commands = {
  start, pair, status, connect: link, disconnect: unlink,
  install: async () => {
    await install();
    console.log(`${teal('◆')} agentdeck rodando, e inicia sozinho no login.`);
    if (process.platform === 'win32') console.log(dim('  Se o Windows perguntar, permita o Node.js em redes privadas.'));
  },
  uninstall: async () => {
    await uninstall();
    for (const ia of Object.keys(TARGETS)) if (disconnect(ia)) console.log(`${NAMES[ia]} desligado.`);
    console.log(`Serviço removido. Chaves e aparelhos continuam em ${home()}.`);
  },
  revoke: async () => console.log((await admin('POST', `/revoke/${arg}`)).ok ? 'Acesso revogado.' : 'Aparelho não encontrado.'),
};
if (!commands[command]) {
  console.log(`${teal('◆')} ${bold('agentdeck')}

  install      liga a ponte agora e em todo login
  pair         aprova uma telinha
  status       sessões e aparelhos
  revoke <id>  tira o acesso de um aparelho

  connect [ia]     mostra também: codex, gemini, cursor, grok, windsurf
  disconnect <ia>  desfaz

  uninstall    desliga a ponte
  start        roda em primeiro plano`);
  process.exit(command ? 1 : 0);
}
try {
  await commands[command]();
} catch (error) {
  console.error(error.message);
  process.exit(1);
}
