import assert from 'node:assert/strict';
import { X509Certificate } from 'node:crypto';
import dgram from 'node:dgram';
import os from 'node:os';
import { test } from 'node:test';
import tls from 'node:tls';
import { selfSigned } from '../cert.mjs';
import { buildResponse, readQuestions, respond, sameSubnet, SERVICE } from '../mdns.mjs';
import { plist, unit, vbs } from '../service.mjs';

test('certificado próprio é válido e serve para TLS', async () => {
  for (let i = 0; i < 20; i++) {
    const { cert } = selfSigned('agentdeck');
    const x = new X509Certificate(cert);
    assert.ok(x.verify(x.publicKey));
    assert.equal(x.subject, 'CN=agentdeck');
    assert.ok(Date.parse(x.validFrom) < Date.now() && Date.parse(x.validTo) > Date.now() + 3600 * 86_400_000);
  }
  const server = tls.createServer(selfSigned('agentdeck'), (s) => s.end('oi')).listen(0, '127.0.0.1');
  await new Promise((resolve) => server.once('listening', resolve));
  const client = tls.connect({ port: server.address().port, host: '127.0.0.1', rejectUnauthorized: false });
  let text = '';
  for await (const chunk of client) text += chunk;
  server.close();
  assert.equal(text, 'oi');
});

const question = () => {
  const name = Buffer.concat([...SERVICE.map((l) => Buffer.from([l.length, ...Buffer.from(l)])), Buffer.from([0, 0, 12, 0, 1])]);
  return Buffer.concat([Buffer.from([0x12, 0x34, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0]), name]);
};

test('mDNS lê perguntas e aguenta pacotes quebrados', () => {
  assert.deepEqual(readQuestions(question())[0].labels, SERVICE);
  const loop = Buffer.concat([question().subarray(0, 12), Buffer.from([0xc0, 12, 0, 12, 0, 1])]);
  assert.throws(() => readQuestions(loop));
  assert.throws(() => readQuestions(question().subarray(0, 20)));
  const reply = buildResponse({ instance: 'X', host: ['x', 'local'], port: 47870, fp: 'ab', address: '192.168.0.9' });
  assert.deepEqual(readQuestions(reply), []);
  assert.deepEqual([...reply.subarray(-4)], [192, 168, 0, 9]);
  assert.ok(sameSubnet('192.168.0.1', '192.168.0.200', '255.255.255.0'));
  assert.ok(!sameSubnet('192.168.1.1', '192.168.0.200', '255.255.255.0'));
});

test('mDNS responde na rede de verdade', async (t) => {
  const net = Object.values(os.networkInterfaces()).flat().find((i) => i.family === 'IPv4' && !i.internal);
  if (!net) return t.skip('sem rede');
  const errors = [];
  const stop = respond(47999, 'abcdef0123456789', { interfaces: () => [net], log: (e) => errors.push(e) });
  const client = dgram.createSocket('udp4');
  try {
    await new Promise((resolve) => client.bind(0, net.address, resolve));
    client.setMulticastInterface(net.address);
    const got = new Promise((resolve) => client.on('message', (m) => m.includes('fp=abcdef0123456789') && resolve(m)));
    const timer = setInterval(() => client.send(question(), 5353, '224.0.0.251'), 300);
    const reply = await Promise.race([got, new Promise((resolve) => setTimeout(resolve, 6000))]);
    clearInterval(timer);
    assert.ok(reply, `sem resposta: ${errors}`);
    assert.equal(reply.readUInt16BE(0), 0x1234);
    assert.ok(reply.includes('fp=abcdef0123456789'));
  } finally {
    client.close();
    stop();
  }
});

test('arquivos de início automático protegem caminhos estranhos', () => {
  assert.match(plist('/a&b/node', '/x.mjs', '/l'), /<string>\/a&amp;b\/node<\/string>/);
  assert.match(unit('/opt/n 1/node', '/50%/cli.mjs'), /ExecStart="\/opt\/n 1\/node" "\/50%%\/cli.mjs" start/);
  assert.equal(vbs('C:\\P F\\node.exe', 'C:\\João\\cli.mjs'), 'CreateObject("WScript.Shell").Run """C:\\P F\\node.exe"" ""C:\\João\\cli.mjs"" start --log", 0, False\r\n');
});
