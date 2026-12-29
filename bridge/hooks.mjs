// Traduz o evento de cada IA para um vocabulário só. O texto já sai curto e mascarado.
import { describe, short } from './describe.mjs';

const KINDS = {
  sessionstart: 'start', sessionend: 'end',
  userpromptsubmit: 'prompt', beforesubmitprompt: 'prompt', beforeagent: 'prompt',
  pretooluse: 'pre', beforetool: 'pre',
  posttooluse: 'post', aftertool: 'post',
  posttoolusefailure: 'fail', permissiondenied: 'fail',
  permissionrequest: 'permission', notification: 'permission',
  stop: 'stop', afteragent: 'stop', stopfailure: 'error', interrupt: 'interrupt',
  subagentstart: 'sub+', subagentstop: 'sub-', afteragentresponse: 'message',
};

const TOOLS = {
  Bash: 'bash shell exec exec_command shell_command local_shell unified_exec run_shell_command run_terminal_cmd run_terminal_command',
  Read: 'read read_file read_many_files view_file',
  Edit: 'edit multiedit replace apply_patch strreplace str_replace search_replace edit_file',
  Write: 'write write_file create_file',
  Grep: 'grep glob ls grep_search search_file_content codebase_search file_search list_directory list_dir',
  WebSearch: 'web_search websearch google_web_search',
  WebFetch: 'web_fetch webfetch',
  Agent: 'task agent spawn_agent run_subagent',
  AskUserQuestion: 'askuserquestion ask_user ask_user_question request_user_input',
};
const TOOL = new Map(Object.entries(TOOLS).flatMap(([to, names]) => names.split(' ').map((n) => [n, to])));

/** Nome e parâmetros de uma ferramenta, nos nomes que o describe conhece. */
export function tool(name, raw) {
  let input = raw;
  if (typeof raw === 'string') {
    try {
      input = JSON.parse(raw);
    } catch {
      input = { command: raw };
    }
  }
  if (!input || typeof input !== 'object') input = {};
  const known = TOOL.get(String(name).toLowerCase()) ?? String(name);
  const command = input.command ?? input.cmd;
  const text = Array.isArray(command) ? command.join(' ') : command;
  const patched = known === 'Edit' && /^\*\*\* (?:Add|Update|Delete) File: (.+)$/m.exec(String(text ?? input.input ?? input.patch ?? ''))?.[1];
  return [known, {
    ...input,
    command: text,
    file_path: patched || (input.file_path ?? input.path ?? input.target_file ?? input.absolute_path ?? input.filePath ?? input.paths?.[0]),
    pattern: input.pattern ?? input.query ?? input.dir_path ?? input.path,
    url: input.url ?? /https?:\/\/\S+/.exec(input.prompt ?? '')?.[0],
  }];
}

/** Devolve null quando o evento não interessa à telinha. */
export function normalize(ia, data, env = {}) {
  const event = String(data.hook_event_name ?? data.hookEventName ?? env.GROK_HOOK_EVENT ?? '');
  let kind = KINDS[event.replace(/_/g, '').toLowerCase()];
  const session = data.session_id ?? data.sessionId ?? data.conversation_id ?? env.GROK_SESSION_ID;
  if (!kind || !session) return null;
  if (/^notification$/i.test(event) && !/permission|approv/i.test(`${data.notification_type ?? data.notificationType ?? ''} ${data.message ?? ''}`)) return null;
  if (kind === 'stop' && data.status === 'error') kind = 'error';
  if (kind === 'stop' && data.status === 'aborted') kind = 'interrupt';

  const out = {
    ia, kind,
    session: String(session).slice(0, 100),
    cwd: String(data.cwd || data.workspaceRoot || data.workspace_roots?.[0] || env.DEVIN_PROJECT_DIR || env.PWD || '').slice(0, 500),
  };
  const name = data.tool_name ?? data.toolName ?? data.details?.toolName;
  if (name) {
    const [known, input] = tool(name, data.tool_input ?? data.toolInput);
    Object.assign(out, { name: known, say: describe(known, input), call: data.tool_use_id ?? data.toolUseId });
    const response = data.tool_response;
    if (kind === 'post' && (response?.error || response?.success === false)) out.kind = 'fail';
  }
  if (kind === 'permission' && !out.say) out.message = short(data.message);
  if (kind === 'prompt') out.message = short(data.prompt, 60);
  if (kind === 'stop' || kind === 'message') out.message = short(plain(data.last_assistant_message ?? data.prompt_response ?? data.text), 240);
  if (kind === 'start') out.source = data.source;
  return out;
}

export function plain(markdown) {
  return String(markdown ?? '')
    .replace(/```[\s\S]*?(```|$)/g, ' ')
    .replace(/\[([^\]]+)\]\([^)]*\)/g, '$1')
    .replace(/^[#>\-*\s]+/gm, '')
    .replace(/[*`]/g, '');
}

/** "Sem opinião" no formato de cada IA. Texto solto na saída viraria contexto ou bloqueio. */
export function reply(ia, data) {
  if (ia === 'cursor') return /^beforeSubmitPrompt$/i.test(data?.hook_event_name ?? '') ? '{"continue":true}' : '{}';
  return ia === 'gemini' ? '{}' : '';
}
