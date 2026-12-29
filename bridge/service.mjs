// Início automático no login: LaunchAgent (macOS), systemd do usuário (Linux) ou pasta Inicializar (Windows).
// Nenhum deles pede administrador.
import { execFileSync, spawn } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { admin, home } from './server.mjs';

const LABEL = 'dev.agentdeck-esp32.bridge';
const cli = fileURLToPath(new URL('./cli.mjs', import.meta.url));
export const logFile = () => path.join(home(), 'agentdeck-esp32.log');
const pause = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

function run(cmd, args, quiet = false) {
  try {
    execFileSync(cmd, args, { stdio: 'pipe' });
    return true;
  } catch (error) {
    if (quiet) return false;
    throw new Error(`${cmd} falhou: ${String(error.stderr ?? '').trim() || error.message}`);
  }
}

const xml = (s) => s.replace(/&/g, '&amp;').replace(/</g, '&lt;');
export const plist = (node, script, log) => `<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>Label</key><string>${LABEL}</string>
  <key>ProgramArguments</key><array><string>${xml(node)}</string><string>${xml(script)}</string><string>start</string></array>
  <key>RunAtLoad</key><true/>
  <key>KeepAlive</key><true/>
  <key>ThrottleInterval</key><integer>30</integer>
  <key>StandardOutPath</key><string>${xml(log)}</string>
  <key>StandardErrorPath</key><string>${xml(log)}</string>
</dict></plist>
`;

const quote = (s) => `"${s.replace(/[\\"]/g, '\\$&').replace(/%/g, '%%').replace(/\$/g, '$$$$')}"`;
export const unit = (node, script) => `[Unit]
Description=agentdeck

[Service]
ExecStart=${quote(node)} ${quote(script)} start
Restart=always
RestartSec=30

[Install]
WantedBy=default.target
`;

/** Abre o node sem janela de console. Em VBScript, aspas dentro do texto são dobradas. */
export const vbs = (node, script) => `CreateObject("WScript.Shell").Run """${node}"" ""${script}"" start --log", 0, False\r\n`;

const services = {
  darwin: {
    file: () => path.join(os.homedir(), 'Library/LaunchAgents', `${LABEL}.plist`),
    async install(file) {
      const domain = `gui/${process.getuid()}`;
      run('launchctl', ['bootout', `${domain}/${LABEL}`], true);
      fs.writeFileSync(file, plist(process.execPath, cli, logFile()));
      // O launchd demora um instante para soltar a versão anterior.
      for (let i = 0; !run('launchctl', ['bootstrap', domain, file], true); i++) {
        if (i >= 10) throw new Error('o launchd não aceitou o serviço');
        await pause(500);
      }
    },
    uninstall: () => run('launchctl', ['bootout', `gui/${process.getuid()}/${LABEL}`], true),
  },
  linux: {
    file: () => path.join(process.env.XDG_CONFIG_HOME ?? path.join(os.homedir(), '.config'), 'systemd/user/agentdeck-esp32.service'),
    install(file) {
      if (!run('systemctl', ['--user', 'show-environment'], true)) {
        throw new Error('o systemd do usuário não está disponível. Rode "./agentdeck start" pelo gerenciador que você usa');
      }
      fs.writeFileSync(file, unit(process.execPath, cli));
      run('systemctl', ['--user', 'daemon-reload']);
      run('systemctl', ['--user', 'enable', 'agentdeck-esp32']);
      run('systemctl', ['--user', 'restart', 'agentdeck-esp32']);
    },
    uninstall: () => run('systemctl', ['--user', 'disable', '--now', 'agentdeck-esp32'], true),
  },
  win32: {
    file: () => path.join(process.env.APPDATA ?? path.join(os.homedir(), 'AppData/Roaming'), 'Microsoft/Windows/Start Menu/Programs/Startup/agentdeck-esp32.vbs'),
    async install(file) {
      await stopRunning();
      // UTF-16 com BOM: é como o wscript aceita acentos no caminho, como C:\Users\João.
      fs.writeFileSync(file, '\ufeff' + vbs(process.execPath, cli), 'utf16le');
      spawn('wscript.exe', [file], { detached: true, stdio: 'ignore', windowsHide: true }).unref();
    },
    uninstall: () => stopRunning(),
  },
};

async function stopRunning() {
  if (!(await admin('POST', '/stop').catch(() => null))) return;
  for (let i = 0; i < 20 && (await admin('GET', '/state').catch(() => null)); i++) await pause(250);
}

function service() {
  const found = services[process.platform];
  if (!found) throw new Error(`início automático não disponível em ${process.platform}. Use "./agentdeck start"`);
  return found;
}

export async function install() {
  const target = service();
  fs.mkdirSync(home(), { recursive: true, mode: 0o700 });
  fs.mkdirSync(path.dirname(target.file()), { recursive: true });
  await target.install(target.file());
  for (let i = 0; i < 30; i++) {
    await pause(500);
    if (await admin('GET', '/state').catch(() => null)) return;
  }
  throw new Error(process.platform === 'linux' ? 'a ponte não subiu; veja: journalctl --user -u agentdeck-esp32' : `a ponte não subiu; veja ${logFile()}`);
}

export async function uninstall() {
  const target = service();
  await target.uninstall();
  fs.rmSync(target.file(), { force: true });
}
