// Certificado autoassinado (EC P-256) montado à mão em DER: o Node não gera X.509 e o Windows não traz openssl.
import { generateKeyPairSync, randomBytes, sign } from 'node:crypto';

function der(tag, ...parts) {
  const body = Buffer.concat(parts);
  const n = body.length;
  const size = n < 128 ? [n] : n < 256 ? [0x81, n] : [0x82, n >> 8, n & 255];
  return Buffer.concat([Buffer.from([tag, ...size]), body]);
}
const seq = (...parts) => der(0x30, ...parts);
const ECDSA_SHA256 = seq(der(0x06, Buffer.from('2a8648ce3d040302', 'hex')));

function name(cn) {
  return seq(der(0x31, seq(der(0x06, Buffer.from('550403', 'hex')), der(0x0c, Buffer.from(cn)))));
}
// UTCTime vale até 2049, bem além dos 10 anos do certificado.
const utc = (date) => der(0x17, Buffer.from(date.toISOString().replace(/[-:T]/g, '').slice(2, 14) + 'Z'));

export function selfSigned(cn, now = new Date()) {
  const { privateKey, publicKey } = generateKeyPairSync('ec', { namedCurve: 'P-256' });
  const serial = randomBytes(8);
  serial[0] = (serial[0] & 0x7f) | 0x40; // positivo e sem zero à esquerda
  const start = new Date(now.getTime() - 86_400_000);
  const end = new Date(now.getTime() + 3650 * 86_400_000);
  const body = seq(
    der(0xa0, der(0x02, Buffer.from([2]))), // v3
    der(0x02, serial),
    ECDSA_SHA256,
    name(cn),
    seq(utc(start), utc(end)),
    name(cn),
    publicKey.export({ type: 'spki', format: 'der' }),
  );
  const signature = sign('sha256', body, privateKey);
  const cert = seq(body, ECDSA_SHA256, der(0x03, Buffer.from([0]), signature));
  const lines = cert.toString('base64').match(/.{1,64}/g).join('\n');
  return {
    key: privateKey.export({ type: 'pkcs8', format: 'pem' }),
    cert: `-----BEGIN CERTIFICATE-----\n${lines}\n-----END CERTIFICATE-----\n`,
  };
}
