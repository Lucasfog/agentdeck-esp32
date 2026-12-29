// Anúncio na rede local (mDNS). No macOS usa o `dns-sd` do sistema; no Windows e no Linux, o
// respondedor abaixo, que só conhece este serviço e não depende de Bonjour nem de Avahi.
import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import dgram from 'node:dgram';
import os from 'node:os';

const GROUP = '224.0.0.251';
const MDNS_PORT = 5353;
const TYPE = { A: 1, PTR: 12, TXT: 16, SRV: 33, ANY: 255 };
const FLUSH = 0x8001; // classe IN, e quem recebe troca o que tinha guardado

export const SERVICE = ['_agentdeck-esp32', '_tcp', 'local'];

function encodeName(labels) {
  return Buffer.concat([...labels.map((l) => Buffer.concat([Buffer.from([Buffer.byteLength(l)]), Buffer.from(l)])), Buffer.from([0])]);
}

function readName(packet, offset) {
  const labels = [];
  let end = null;
  for (let hops = 0; hops < 64; hops++) {
    const n = packet.readUInt8(offset);
    if ((n & 0xc0) === 0xc0) {
      end ??= offset + 2;
      offset = packet.readUInt16BE(offset) & 0x3fff;
    } else if (n === 0) {
      return { labels, end: end ?? offset + 1 };
    } else {
      if (offset + 1 + n > packet.length) break;
      labels.push(packet.toString('utf8', offset + 1, offset + 1 + n));
      offset += 1 + n;
    }
  }
  throw new RangeError('nome inválido');
}

export function readQuestions(packet) {
  if (packet.readUInt16BE(2) & 0x8000) return []; // é uma resposta
  const out = [];
  let offset = 12;
  for (let i = packet.readUInt16BE(4); i > 0; i--) {
    const { labels, end } = readName(packet, offset);
    out.push({ labels, type: packet.readUInt16BE(end), raw: packet.subarray(offset, end + 4) });
    offset = end + 4;
  }
  return out;
}

function record(labels, type, cls, ttl, data) {
  const head = Buffer.alloc(10);
  head.writeUInt16BE(type, 0);
  head.writeUInt16BE(cls, 2);
  head.writeUInt32BE(ttl, 4);
  head.writeUInt16BE(data.length, 8);
  return Buffer.concat([encodeName(labels), head, data]);
}

/** Resposta completa: PTR, SRV, TXT e A de uma vez, para o aparelho não precisar perguntar de novo. */
export function buildResponse({ instance, host, port, fp, address, ttl = 120, id = 0, question = null }) {
  const full = [instance, ...SERVICE];
  const srv = Buffer.alloc(6);
  srv.writeUInt16BE(port, 4);
  const txt = Buffer.from(`fp=${fp}`);
  const header = Buffer.alloc(12);
  header.writeUInt16BE(id, 0);
  header.writeUInt16BE(0x8400, 2);
  header.writeUInt16BE(question ? 1 : 0, 4);
  header.writeUInt16BE(4, 6);
  // Quem pergunta de uma porta comum (consulta simples) não entende o bit de troca.
  const cls = question ? 1 : FLUSH;
  return Buffer.concat([
    header,
    question ?? Buffer.alloc(0),
    record(SERVICE, TYPE.PTR, 1, ttl, encodeName(full)),
    record(full, TYPE.SRV, cls, ttl, Buffer.concat([srv, encodeName(host)])),
    record(full, TYPE.TXT, cls, ttl, Buffer.concat([Buffer.from([txt.length]), txt])),
    record(host, TYPE.A, cls, ttl, Buffer.from(address.split('.').map(Number))),
  ]);
}

/** O fim vem do certificado: dois computadores com o mesmo nome não se atropelam. */
function instanceName(fp) {
  let host = os.hostname().replace(/\.local$/, '');
  while (Buffer.byteLength(host) > 45) host = host.slice(0, -1);
  return `Agentdeck ${host} ${fp.slice(0, 4)}`;
}

const toInt = (ip) => ip.split('.').reduce((n, part) => ((n << 8) | Number(part)) >>> 0, 0);
export const sameSubnet = (a, b, mask) => (toInt(a) & toInt(mask)) === (toInt(b) & toInt(mask));

function localInterfaces() {
  return Object.values(os.networkInterfaces()).flat().filter((i) => i.family === 'IPv4' && !i.internal);
}

export function respond(port, fp, { interfaces = localInterfaces, log = console.error } = {}) {
  const hostname = os.hostname().replace(/\.local$/, '');
  const instance = instanceName(fp);
  const host = [`agentdeck-${createHash('sha256').update(hostname + fp).digest('hex').slice(0, 8)}`, 'local'];
  const wanted = [SERVICE, [instance, ...SERVICE], host].map((l) => l.join('.').toLowerCase());
  const sockets = new Map(); // endereço -> soquete preso àquela interface

  function open({ address, netmask }) {
    const socket = dgram.createSocket({ type: 'udp4', reuseAddr: true });
    sockets.set(address, socket);
    const packet = (extra) => buildResponse({ instance, host, port, fp, address, ...extra });
    socket.announce = (ttl, done) => socket.send(packet({ ttl }), MDNS_PORT, GROUP, done);
    socket.on('error', (error) => {
      log(`[mdns] ${address}: ${error.message}`);
      sockets.delete(address);
      try {
        socket.close();
      } catch {}
    });
    socket.on('message', (message, from) => {
      // Cada interface responde só à própria rede, com o endereço que o aparelho consegue alcançar.
      if (!sameSubnet(from.address, address, netmask)) return;
      let questions;
      try {
        questions = readQuestions(message);
      } catch {
        return; // pacote quebrado
      }
      const mine = questions.find((q) => wanted.includes(q.labels.join('.').toLowerCase()) && Object.values(TYPE).includes(q.type));
      if (!mine) return;
      if (from.port === MDNS_PORT) socket.send(packet(), MDNS_PORT, GROUP, () => {});
      else socket.send(packet({ id: message.readUInt16BE(0), question: encodeQuestion(mine), ttl: 10 }), from.port, from.address, () => {});
    });
    socket.bind(MDNS_PORT, () => {
      try {
        socket.addMembership(GROUP, address);
        socket.setMulticastInterface(address);
        socket.setMulticastTTL(255);
        socket.announce(120, () => {});
      } catch (error) {
        socket.emit('error', error);
      }
    });
  }

  // Acompanha troca de Wi-Fi, cabo e VPN.
  function refresh() {
    const now = interfaces();
    for (const [address, socket] of sockets) {
      if (now.some((i) => i.address === address)) continue;
      sockets.delete(address);
      socket.close();
    }
    for (const i of now) if (!sockets.has(i.address)) open(i);
  }
  refresh();
  const timer = setInterval(refresh, 15_000);
  timer.unref();

  return () => {
    clearInterval(timer);
    for (const socket of sockets.values()) {
      const close = () => {
        try {
          socket.close();
        } catch {}
      };
      try {
        socket.announce(0, close); // TTL 0: avisa que saiu
      } catch {
        close();
      }
    }
    sockets.clear();
  };
}

const encodeQuestion = (q) => {
  const tail = Buffer.alloc(4);
  tail.writeUInt16BE(q.type, 0);
  tail.writeUInt16BE(1, 2);
  return Buffer.concat([encodeName(q.labels), tail]);
};

export function advertise(port, fingerprint) {
  const fp = fingerprint.replaceAll(':', '').slice(0, 16).toLowerCase();
  if (process.platform !== 'darwin' || process.env.AGENTDECK_ESP32_MDNS === 'js') return respond(port, fp);
  const name = instanceName(fp);
  // O `sh` encerra o anúncio se este processo morrer.
  const child = spawn('/bin/sh', ['-c', '"$@" & pid=$!; cat >/dev/null; kill "$pid"', 'sh', 'dns-sd', '-R', name, '_agentdeck-esp32._tcp', 'local', String(port), `fp=${fp}`], { stdio: ['pipe', 'ignore', 'ignore'] });
  child.on('error', () => console.error('[mdns] não consegui anunciar na rede'));
  child.stdin.on('error', () => {});
  return () => child.stdin.end();
}
