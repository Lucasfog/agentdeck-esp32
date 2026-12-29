// Separado do servidor para o aviso dos hooks (hook.mjs) abrir rápido.
import { createHash } from 'node:crypto';
import os from 'node:os';
import path from 'node:path';

export const windows = process.platform === 'win32';
export const home = () => process.env.AGENTDECK_ESP32_HOME ?? path.join(os.homedir(), '.agentdeck-esp32');
// No Windows, um named pipe: só o dono e administradores conseguem escrever nele.
export const socketPath = () =>
  windows ? `\\\\.\\pipe\\agentdeck-esp32-${createHash('sha256').update(home()).digest('hex').slice(0, 16)}` : path.join(home(), 'admin.sock');
