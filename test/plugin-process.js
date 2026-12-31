'use strict';

const path = require('node:path');
const { spawn } = require('node:child_process');

const PLUGIN_DIR = path.resolve(__dirname, '..');
const EXE = path.join(PLUGIN_DIR, 'winshun-games.exe');

function startPlugin(envOverrides = {}) {
  // Unit fixtures are Steam-only unless a test explicitly enables more
  // sources. This keeps registry/file fixtures deterministic on real PCs.
  const env = { ...process.env, GAMES_SOURCES: 'steam', ...envOverrides };
  for (const [key, value] of Object.entries(envOverrides)) {
    if (value === undefined) delete env[key];
  }
  const child = spawn(EXE, [], {
    cwd: PLUGIN_DIR,
    env,
    stdio: ['pipe', 'pipe', 'pipe'],
    windowsHide: true,
  });
  const stdoutLines = [];
  const rawStdout = [];
  const pending = new Map();
  let stdoutBuffer = '';
  let stderr = '';
  let exited = false;
  let exitInfo = null;
  const exitWaiters = [];

  child.stdout.on('data', (chunk) => {
    rawStdout.push(chunk);
    stdoutBuffer += chunk.toString('utf8');
    let index;
    while ((index = stdoutBuffer.indexOf('\n')) >= 0) {
      const line = stdoutBuffer.slice(0, index);
      stdoutBuffer = stdoutBuffer.slice(index + 1);
      if (!line.trim()) continue;
      let message;
      try {
        message = JSON.parse(line);
      } catch {
        stdoutLines.push({ __parseError: line });
        continue;
      }
      stdoutLines.push(message);
      if (message && Object.prototype.hasOwnProperty.call(message, 'id') && pending.has(message.id)) {
        const waiter = pending.get(message.id);
        pending.delete(message.id);
        clearTimeout(waiter.timer);
        waiter.resolve(message);
      }
    }
  });
  child.stderr.on('data', (chunk) => {
    stderr += chunk.toString('utf8');
  });
  child.on('exit', (code, signal) => {
    exited = true;
    exitInfo = { code, signal };
    for (const waiter of pending.values()) {
      clearTimeout(waiter.timer);
      waiter.reject(new Error(`plugin exited before answering (code=${code}, signal=${signal}); stderr=${stderr}`));
    }
    pending.clear();
    for (const resolve of exitWaiters.splice(0)) resolve(exitInfo);
  });

  function sendRaw(text) {
    child.stdin.write(text);
  }

  function request(id, method, params) {
    const payload = { jsonrpc: '2.0', id, method };
    if (params !== undefined) payload.params = params;
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        pending.delete(id);
        reject(new Error(`timeout waiting for id ${id} (${method}); stdout=${rawStdout.map((b) => b.toString('utf8')).join('')} stderr=${stderr}`));
      }, 5000);
      pending.set(id, { resolve, reject, timer });
      sendRaw(`${JSON.stringify(payload)}\n`);
    });
  }

  function notify(method, params) {
    const payload = { jsonrpc: '2.0', method };
    if (params !== undefined) payload.params = params;
    sendRaw(`${JSON.stringify(payload)}\n`);
  }

  function waitExit(timeoutMs = 5000) {
    if (exited) return Promise.resolve(exitInfo);
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => reject(new Error(`plugin did not exit within ${timeoutMs}ms; stderr=${stderr}`)), timeoutMs);
      exitWaiters.push((info) => {
        clearTimeout(timer);
        resolve(info);
      });
    });
  }

  function waitFor(predicate, timeoutMs = 3000) {
    const started = Date.now();
    return new Promise((resolve, reject) => {
      const check = () => {
        if (predicate()) return resolve();
        if (Date.now() - started > timeoutMs) return reject(new Error(`condition not met in ${timeoutMs}ms; stderr=${stderr}`));
        setTimeout(check, 10);
      };
      check();
    });
  }

  async function close() {
    if (!exited) {
      try {
        child.stdin.end();
      } catch {
        // ignore
      }
      await Promise.race([
        waitExit(1500).catch(() => null),
        new Promise((resolve) => setTimeout(resolve, 1500)),
      ]);
      if (!exited) {
        try {
          child.kill();
        } catch {
          // ignore
        }
      }
    }
  }

  return {
    child,
    request,
    notify,
    sendRaw,
    waitExit,
    waitFor,
    close,
    stdoutLines,
    rawStdout,
    get stderr() {
      return stderr;
    },
    get exitInfo() {
      return exitInfo;
    },
  };
}

function indexedCount(plugin) {
  return (plugin.stderr.match(/\[games\] indexed /g) || []).length;
}

async function waitForNextIndex(plugin, before, timeoutMs = 8000) {
  await plugin.waitFor(() => indexedCount(plugin) > before, timeoutMs);
}

async function initialize(plugin, options = {}) {
  const result = await plugin.request(1, 'initialize', {
    protocolVersion: '1',
    winshun: '0.99.36',
    pluginDir: PLUGIN_DIR,
    dataDir: options.dataDir || path.join(PLUGIN_DIR, '.test-data'),
    locale: options.locale || 'zh',
    theme: 'dark',
    appearance: {},
    settings: options.settings || { defaultSearch: true },
  });
  if (options.waitForIndex !== false) {
    await plugin.waitFor(() => indexedCount(plugin) > 0, 10000);
  }
  return result;
}

module.exports = { PLUGIN_DIR, EXE, startPlugin, initialize, indexedCount, waitForNextIndex };
