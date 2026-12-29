#!/usr/bin/env node
// Aviso que as outras IAs rodam a cada evento: conta à ponte o que houve e sai.
// Nunca bloqueia nem decide nada: sai sempre com 0, mesmo com a ponte desligada.
import http from 'node:http';
import { normalize, reply } from './hooks.mjs';
import { socketPath } from './paths.mjs';

const ia = process.argv[2] ?? '';
let data = {};

function finish() {
  process.stdout.write(reply(ia, data), () => process.exit(0));
}
process.on('uncaughtException', finish).on('unhandledRejection', finish);
setTimeout(finish, 1500);

let text = '';
process.stdin.setEncoding('utf8');
for await (const chunk of process.stdin) text += chunk;
data = JSON.parse(text.replace(/^\uFEFF/, ''));
const event = normalize(ia, data, process.env);
if (!event) finish();
else {
  const req = http.request({ socketPath: socketPath(), path: '/hook', method: 'POST' }, (res) => res.resume().on('end', finish));
  req.on('error', finish);
  req.end(JSON.stringify({ ...event, ppid: process.ppid }));
}
