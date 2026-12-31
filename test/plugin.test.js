'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { PLUGIN_DIR, EXE, startPlugin, initialize } = require('./plugin-process');
const {
  makeTempBase,
  createSteamRoot,
  writeLibraryFolders,
  writeManifest,
  writeRawManifest,
  writeText,
  buildServiceFixture,
  writeAppInfo,
  writeShortcuts,
} = require('./helpers');

function addExe(libraryRoot, installDir, exeName, bytes) {
  const full = path.join(libraryRoot, 'steamapps', 'common', installDir, exeName);
  writeText(full, '');
  fs.truncateSync(full, bytes);
  return full;
}

function queryClient(plugin, startId = 2) {
  let next = startId;
  const query = (params) => {
    const id = next++;
    return plugin.request(id, 'query', {
      queryId: id,
      command: 'games',
      limit: 50,
      ...params,
    });
  };
  const action = (params) => {
    const id = next++;
    return plugin.request(id, 'action', { command: 'games', ...params });
  };
  return { query, action };
}

test('manifest declares the C++ resident plugin, defaultSearch switch and minimal permissions', () => {
  const manifest = JSON.parse(fs.readFileSync(path.join(PLUGIN_DIR, 'plugin.json'), 'utf8'));
  assert.equal(manifest.$schema, 'https://raw.githubusercontent.com/LingCore/WinShun-plugins/main/schema/plugin.schema.json');
  assert.equal(manifest.manifest, 1);
  assert.equal(manifest.id, 'linnkzzz.steam');
  assert.match(manifest.version, /^\d+\.\d+\.\d+$/);
  assert.ok(manifest.name.zh && manifest.name.en);
  assert.ok(manifest.description.zh && manifest.description.en);
  assert.equal(manifest.icon, 'icon.png');
  assert.ok(fs.statSync(path.join(PLUGIN_DIR, 'icon.png')).size > 1000);
  assert.ok(fs.statSync(path.join(PLUGIN_DIR, 'icon.dark.png')).size > 1000);
  assert.equal(manifest.license, 'MIT');
  assert.equal(manifest.minWinShun, '0.25.0');
  assert.deepEqual(manifest.ai, { expose: true });

  assert.equal(manifest.runtime.mode, 'resident');
  assert.equal(manifest.runtime.program, 'steam-games.exe');
  assert.equal(manifest.runtime.start, 'eager');
  assert.equal(manifest.runtime.idleExitSec, 0);
  assert.ok(manifest.runtime.memoryMB <= 64);
  assert.ok(manifest.runtime.timeoutMs >= 1000 && manifest.runtime.timeoutMs <= 10000);
  assert.ok(manifest.runtime.debounceMs >= 0 && manifest.runtime.debounceMs <= 2000);
  assert.ok(fs.statSync(EXE).size > 10000, 'compiled exe is part of the plugin');

  assert.deepEqual(manifest.permissions, ['processes', 'files:read']);
  const forbidden = ['elevated', 'network', 'network:listen', 'ui', 'clipboard:read', 'clipboard:write', 'files:write',
    'winshun:open', 'winshun:search', 'notifications', 'system:settings', 'system:power'];
  for (const item of manifest.permissions) {
    const name = typeof item === 'string' ? item : Object.keys(item)[0];
    assert.ok(!forbidden.includes(name), `unexpected permission ${name}`);
  }

  assert.equal(manifest.settings.length, 1);
  const setting = manifest.settings[0];
  assert.equal(setting.key, 'defaultSearch');
  assert.equal(setting.type, 'bool');
  assert.equal(setting.default, true);
  assert.ok(setting.title.zh && setting.title.en);
  assert.ok(setting.hint.zh && setting.hint.en);

  assert.equal(manifest.commands.length, 1);
  const command = manifest.commands[0];
  assert.equal(command.id, 'games');
  assert.deepEqual(command.keyword, ['steam', '游戏']);
  assert.deepEqual(command.triggers, [{ push: { minLength: 2, maxItems: 3 } }]);
  assert.equal(command.icon, 'icon.png');
  assert.deepEqual(command.actions.map((a) => a.id), ['launch']);
  assert.equal(command.actions[0].key, 'Enter');
  assert.equal(typeof command.ai.description, 'string');

  const pkg = JSON.parse(fs.readFileSync(path.join(PLUGIN_DIR, 'package.json'), 'utf8'));
  assert.equal(pkg.name, 'winshun-steam');
  assert.equal(pkg.version, manifest.version);
  assert.deepEqual(pkg.dependencies || {}, {});
});

test('C++ protocol matches keyword, push, icons, defaultSearch toggle and launch validation', async (t) => {
  const fx = buildServiceFixture();
  t.after(fx.cleanup);
  const exe730 = addExe(fx.libraryB, 'Game730', 'Game730.exe', 5000);
  addExe(fx.libraryB, 'Game730', 'vconsole2.exe', 9000);
  addExe(fx.libraryB, 'Game730', 'UnityCrashHandler64.exe', 90000);
  const exe1468810 = addExe(fx.libraryB, 'Game1468810', 'Game1468810.exe', 6000);
  const exe1174180 = addExe(fx.libraryB, 'Game1174180', 'Game1174180.exe', 7000);
  writeAppInfo(fx.steamRoot, [
    { appId: 730, name: 'Counter-Strike 2', localized: { schinese: '反恐精英：测试版', tchinese: '反恐精英：測試版' } },
    { appId: 1468810, name: '鬼谷八荒 Tale of Immortal', localized: { schinese: '鬼谷八荒：测试' } },
  ]);

  const plugin = startPlugin({ STEAM_GAMES_ROOT: fx.steamRoot, STEAM_GAMES_LANGUAGE: 'schinese' });
  t.after(() => plugin.close());
  const init = await initialize(plugin, { settings: { defaultSearch: true } });
  assert.deepEqual(init.result, { protocolVersion: '1', name: 'Steam 游戏启动器' });

  const { query, action } = queryClient(plugin);
  const kw = (text, limit = 50) => query({ trigger: 'keyword', keyword: 'steam', text, raw: `steam ${text}`, limit });
  const push = (text, limit = 3) => query({ trigger: 'push', text, raw: text, limit });

  const cs2 = (await kw('cs2', 10)).result.items[0];
  assert.equal(cs2.id, 'steam-730');
  assert.equal(cs2.title, '反恐精英：测试版', 'Steam schinese name is shown');
  assert.equal(cs2.copy, '反恐精英：测试版');
  assert.equal(cs2.subtitle, 'AppID 730', 'launcher rows only show the AppID by default');
  assert.equal(cs2.icon, `file:${exe730}`);
  assert.equal(cs2.favorite, true);
  assert.equal(cs2.open, undefined);
  assert.equal(cs2.data.appId, '730');
  assert.equal(cs2.data.steamUrl, 'steam://rungameid/730');

  assert.equal((await kw('730', 10)).result.items[0].id, 'steam-730');
  assert.equal((await kw('反恐精英', 10)).result.items[0].id, 'steam-730', 'localized name is searchable');
  assert.equal((await kw('counter strike 2', 10)).result.items[0].title, '反恐精英：测试版', 'English name remains a matching alias');
  assert.equal((await kw('rdr2', 10)).result.items[0].id, 'steam-1174180');
  assert.equal((await kw('red dead', 10)).result.items[0].id, 'steam-1174180');
  const guigu = (await kw('鬼谷', 10)).result.items[0];
  assert.equal(guigu.id, 'steam-1468810');
  assert.equal(guigu.title, '鬼谷八荒：测试');
  assert.equal(guigu.icon, `file:${exe1468810}`);
  const rdr = (await kw('1174180', 10)).result.items[0];
  assert.equal(rdr.icon, `file:${exe1174180}`);
  const partial = (await kw('999', 10)).result.items[0];
  assert.equal(partial.id, 'steam-999');
  assert.equal(partial.subtitle, 'AppID 999 · 安装未完成');

  const all = (await kw('', 200)).result.items;
  assert.equal(all.length, 9);
  assert.equal(new Set(all.map((item) => item.id)).size, 9);
  assert.ok(all.every((item) => item.id.startsWith('steam-')));
  assert.ok(all.every((item) => /^AppID \d+(?: · 安装未完成)?$/.test(item.subtitle)), 'complete rows hide size and library path');
  assert.equal((await kw('', 3)).result.items.length, 3);
  assert.equal((await kw('filename only', 10)).result.items[0].id, 'steam-777');

  const noMatch = (await kw('zzzz-no-game', 10)).result.items[0];
  assert.equal(noMatch.id, 'status:no-match');
  assert.equal(noMatch.valid, false);
  assert.ok(noMatch.title.includes('zzzz-no-game'));
  assert.ok(noMatch.subtitle.includes('9'));

  const control = (await kw('bad\nquery\twith\x01control', 10)).result.items[0];
  assert.equal(control.id, 'status:no-match');
  assert.ok(!/[\n\t\x01]/.test(control.title));
  assert.ok(control.title.includes('bad query with control'));

  const wrongCommand = await query({ command: 'other', trigger: 'keyword', keyword: 'steam', text: 'cs2', limit: 50 });
  assert.equal(wrongCommand.result.items[0].id, 'status:invalid-query');

  // Push rows carry the host score and the same local game icon.
  const suggested = (await push('cs2')).result.items;
  assert.equal(suggested.length, 1);
  assert.equal(suggested[0].id, 'steam-730');
  assert.equal(suggested[0].score, 94);
  assert.equal(suggested[0].title, '反恐精英：测试版');
  assert.equal(suggested[0].icon, `file:${exe730}`);
  assert.equal(suggested[0].open, undefined);
  assert.equal(suggested[0].valid, undefined);
  assert.deepEqual((await push('730')).result.items.map((item) => [item.id, item.score]), [['steam-730', 100]]);
  assert.deepEqual((await push('反恐精英')).result.items.map((item) => [item.id, item.title, item.score]), [['steam-730', '反恐精英：测试版', 88]]);
  assert.deepEqual((await push('counter strike 2')).result.items.map((item) => [item.id, item.title]), [['steam-730', '反恐精英：测试版']]);
  assert.deepEqual((await push('鬼谷')).result.items.map((item) => [item.id, item.score]), [['steam-1468810', 88]]);
  assert.deepEqual((await push('rdr2')).result.items.map((item) => [item.id, item.score]), [['steam-1174180', 94]]);
  assert.deepEqual((await push('red dead')).result.items.map((item) => item.id), ['steam-1174180']);
  assert.deepEqual((await push('st')).result.items.map((item) => [item.id, item.score]), [['steam-228980', 88]]);
  assert.deepEqual((await push('portal')).result.items.map((item) => item.id), [], 'Portal is not installed in this fixture');
  for (const quiet of ['', '   ', 'a', 'zzzz-no-game', '!!!', 'tri', 'counter two']) {
    assert.deepEqual((await push(quiet)).result.items, [], `push query ${JSON.stringify(quiet)} must be quiet`);
  }
  assert.equal((await push('counter', 99)).result.items.length <= 3, true);

  // Default-search switch: off silences push but keeps keyword and actions.
  plugin.notify('settingsChanged', { settings: { defaultSearch: false } });
  assert.deepEqual((await push('cs2')).result.items, []);
  assert.deepEqual((await push('730')).result.items, []);
  assert.equal((await kw('cs2', 10)).result.items[0].id, 'steam-730');
  plugin.notify('settingsChanged', { settings: { defaultSearch: true } });
  assert.equal((await push('cs2')).result.items[0].id, 'steam-730');

  const launch = await action({ action: 'launch', item: cs2, text: '' });
  assert.deepEqual(launch.result, {
    effects: [
      { type: 'open', url: 'steam://rungameid/730' },
      { type: 'hide' },
    ],
  });
  const launchDefault = await action({ action: 'default', item: rdr, text: '' });
  assert.equal(launchDefault.result.effects[0].url, 'steam://rungameid/1174180');

  const unknown = await action({ action: 'delete', item: cs2, text: '' });
  assert.equal(unknown.result.effects[0].type, 'keep');
  assert.ok(unknown.result.effects[1].text.includes('不支持的操作'));
  for (const badItem of [{}, { id: 'status:no-match' }, { id: 'steam-abc', data: { appId: 'x' } }]) {
    const bad = await action({ action: 'launch', item: badItem, text: '' });
    assert.equal(bad.result.effects[0].type, 'keep');
    assert.ok(bad.result.effects[1].text.includes('缺少有效的 Steam 游戏或快捷方式标识'));
  }
  const stale = await action({ action: 'launch', item: { id: 'steam-424242' }, text: '' });
  assert.equal(stale.result.effects.some((effect) => effect.type === 'open'), false);
  assert.ok(stale.result.effects[1].text.includes('424242'));

  const injected = await action({ action: 'launch', item: { data: { appId: '730', steamUrl: 'steam://rungameid/999999' } }, text: '' });
  assert.deepEqual(injected.result.effects[0], { type: 'open', url: 'steam://rungameid/730' });

  const unknownMethod = await plugin.request(900, 'nope', {});
  assert.equal(unknownMethod.error.code, -32601);
  plugin.sendRaw('{not valid json\n');
  await new Promise((resolve) => setTimeout(resolve, 100));
  const afterMalformed = await kw('cs2', 10);
  assert.equal(afterMalformed.result.items[0].id, 'steam-730');
  assert.match(plugin.stderr, /not JSON/);

  const shutdown = await plugin.request(901, 'shutdown');
  assert.deepEqual(shutdown.result, {});
  const exit = await plugin.waitExit(3000);
  assert.equal(exit.code, 0);
  const stdoutText = Buffer.concat(plugin.rawStdout).toString('utf8');
  for (const line of stdoutText.split('\n').filter(Boolean)) assert.doesNotThrow(() => JSON.parse(line));
  assert.equal(stdoutText.includes('[steam-games]'), false);
  assert.match(plugin.stderr, /\[steam-games\] initialized/);
  assert.match(plugin.stderr, /Steam root:/);
});

test('C++ plugin reports missing Steam, incomplete installs, corrupt libraries and empty libraries', async (t) => {
  const base = makeTempBase();
  t.after(() => fs.rmSync(base, { recursive: true, force: true }));

  const missing = startPlugin({ STEAM_GAMES_ROOT: path.join(base, 'no-steam') });
  t.after(() => missing.close());
  const init = await initialize(missing, { locale: 'en', settings: { defaultSearch: true } });
  assert.deepEqual(init.result, { protocolVersion: '1', name: 'Steam Game Launcher' });
  const mq = queryClient(missing);
  const missingRow = (await mq.query({ trigger: 'keyword', keyword: 'steam', text: '', limit: 10 })).result.items[0];
  assert.equal(missingRow.id, 'status:steam-not-found');
  assert.equal(missingRow.title, 'Steam not found');
  assert.equal(missingRow.valid, false);
  assert.ok(missingRow.subtitle.includes('STEAM_GAMES_ROOT'));
  assert.deepEqual((await mq.query({ trigger: 'push', text: 'cs2', limit: 3 })).result.items, []);
  const missingAction = await mq.action({ action: 'launch', item: { id: 'steam-730' }, text: '' });
  assert.equal(missingAction.result.effects.some((effect) => effect.type === 'open'), false);
  assert.ok(missingAction.result.effects[1].text.includes('Steam installation not found'));
  await missing.request(950, 'shutdown');

  const exeOnly = path.join(base, 'ExeOnly');
  fs.mkdirSync(exeOnly, { recursive: true });
  writeText(path.join(exeOnly, 'steam.exe'), '');
  const incomplete = startPlugin({ STEAM_GAMES_ROOT: exeOnly });
  t.after(() => incomplete.close());
  await initialize(incomplete, { settings: { defaultSearch: true } });
  const iq = queryClient(incomplete);
  const incompleteRow = (await iq.query({ trigger: 'keyword', keyword: 'steam', text: '', limit: 10 })).result.items[0];
  assert.equal(incompleteRow.id, 'status:steamapps-missing');
  assert.ok(incompleteRow.subtitle.includes('steamapps'));
  await incomplete.request(951, 'shutdown');

  const corruptRoot = createSteamRoot(base, 'CorruptVdf');
  writeRawManifest(corruptRoot, 'libraryfolders.vdf', '"libraryfolders" { "0" { "path" "C:\\\\Steam"');
  writeManifest(corruptRoot, 10, { name: 'Root Game' });
  const corrupt = startPlugin({ STEAM_GAMES_ROOT: corruptRoot });
  t.after(() => corrupt.close());
  await initialize(corrupt, { settings: { defaultSearch: true } });
  const cq = queryClient(corrupt);
  const corruptRow = (await cq.query({ trigger: 'keyword', keyword: 'steam', text: '', limit: 10 })).result.items[0];
  assert.equal(corruptRow.id, 'status:libraryfolders-unreadable');
  assert.ok(corruptRow.subtitle.includes('unterminated object'));
  await corrupt.request(952, 'shutdown');

  const emptyRoot = createSteamRoot(base, 'Empty');
  const empty = startPlugin({ STEAM_GAMES_ROOT: emptyRoot });
  t.after(() => empty.close());
  await initialize(empty, { settings: { defaultSearch: true } });
  const eq = queryClient(empty);
  const emptyRow = (await eq.query({ trigger: 'keyword', keyword: 'steam', text: '', limit: 10 })).result.items[0];
  assert.equal(emptyRow.id, 'status:no-games');
  assert.equal(emptyRow.valid, false);
  assert.ok(emptyRow.subtitle.includes('已扫描 1 个 Steam 库'));
  assert.deepEqual((await eq.query({ trigger: 'push', text: 'anything', limit: 3 })).result.items, []);
  await empty.request(953, 'shutdown');
});

test('C++ plugin follows manifest changes and localizes status rows', async (t) => {
  const fx = buildServiceFixture();
  t.after(fx.cleanup);
  const plugin = startPlugin({ STEAM_GAMES_ROOT: fx.steamRoot });
  t.after(() => plugin.close());
  await initialize(plugin, { locale: 'en', settings: { defaultSearch: true } });
  const { query, action } = queryClient(plugin);
  const kw = (text) => query({ trigger: 'keyword', keyword: 'steam', text, limit: 50 });

  const noMatchEn = (await kw('no-such-game')).result.items[0];
  assert.equal(noMatchEn.id, 'status:no-match');
  assert.match(noMatchEn.title, /^No Steam game or shortcut matches/);
  assert.match(noMatchEn.subtitle, /Searched 9 installed games and shortcuts/);
  const invalid = await query({ command: 'other', trigger: 'keyword', keyword: 'steam', text: 'cs2', limit: 20 });
  assert.equal(invalid.result.items[0].title, 'Invalid query');
  const unknownEn = await action({ action: 'delete', item: { id: 'steam-730', data: { appId: '730' } }, text: '' });
  assert.ok(unknownEn.result.effects[1].text.includes('Unsupported action'));

  writeManifest(fx.libraryB, 730, { name: 'Counter-Strike 2 — New Title', size: 71821851173, flags: 4 });
  assert.equal((await kw('730')).result.items[0].title, 'Counter-Strike 2 — New Title');
  fs.unlinkSync(path.join(fx.libraryB, 'steamapps', 'appmanifest_730.acf'));
  assert.equal((await kw('730')).result.items[0].id, 'status:no-match');

  const libraryD = createSteamRoot(fx.base, 'Library D');
  writeManifest(libraryD, 400, { name: 'Portal Test', size: 123456789, flags: 4 });
  writeLibraryFolders(fx.steamRoot, [
    { path: fx.steamRoot }, { path: fx.missingLibrary }, { path: fx.libraryB },
    { path: fx.libraryC }, { path: libraryD },
  ]);
  const portal = (await kw('portal')).result.items[0];
  assert.equal(portal.id, 'steam-400');
  assert.equal(portal.title, 'Portal Test');
  assert.equal(portal.data.library, libraryD);
  await plugin.request(960, 'shutdown');
});

test('C++ plugin survives malformed requests and silent notifications', async (t) => {
  const fx = buildServiceFixture();
  t.after(fx.cleanup);
  const plugin = startPlugin({ STEAM_GAMES_ROOT: fx.steamRoot });
  t.after(() => plugin.close());
  await initialize(plugin, { settings: { defaultSearch: true } });
  const before = plugin.stdoutLines.length;
  plugin.notify('cancel', { queryId: 999 });
  plugin.notify('settingsChanged', { settings: { defaultSearch: true } });
  const { query } = queryClient(plugin, 100);
  const result = await query({ trigger: 'push', text: 'cs2', limit: 3 });
  assert.equal(result.result.items[0].id, 'steam-730');
  const replies = plugin.stdoutLines.slice(before).filter((m) => m && m.id !== result.id && Object.prototype.hasOwnProperty.call(m, 'id'));
  assert.deepEqual(replies, []);
  await plugin.request(970, 'shutdown');
});

test('C++ plugin uses the exact Steam language and falls back to appinfo common or manifest names', async (t) => {
  const fx = buildServiceFixture();
  t.after(fx.cleanup);
  writeAppInfo(fx.steamRoot, [
    {
      appId: 730,
      name: 'Counter-Strike 2',
      localized: {
        schinese: '反恐精英：测试版',
        tchinese: '反恐精英：測試版',
        sc_schinese: '不应采用的简体别名',
      },
    },
    {
      appId: 1468810,
      name: 'Tale of Immortal AppInfo',
      localized: { sc_schinese: '鬼谷八荒：不应采用' },
    },
  ]);

  async function titlesFor(language) {
    const plugin = startPlugin({ STEAM_GAMES_ROOT: fx.steamRoot, STEAM_GAMES_LANGUAGE: language });
    try {
      await initialize(plugin, { settings: { defaultSearch: true } });
      const { query } = queryClient(plugin, 100);
      const rows = (await query({ trigger: 'keyword', keyword: 'steam', text: '', limit: 200 })).result.items;
      assert.ok(rows.every((row) => row.id.startsWith('steam-')));
      return new Map(rows.map((row) => [row.id, row.title]));
    } finally {
      await plugin.close();
    }
  }

  const traditional = await titlesFor('tchinese');
  assert.equal(traditional.get('steam-730'), '反恐精英：測試版', 'tchinese uses the exact tchinese key');
  assert.equal(traditional.get('steam-1468810'), 'Tale of Immortal AppInfo', 'missing tchinese falls back to appinfo common');

  const simplified = await titlesFor('schinese');
  assert.equal(simplified.get('steam-730'), '反恐精英：测试版');
  assert.equal(simplified.get('steam-1468810'), 'Tale of Immortal AppInfo', 'sc_schinese is not substituted for schinese');
  assert.equal(simplified.get('steam-1174180'), 'Red Dead Redemption 2', 'an app missing from appinfo keeps the manifest name');

  const german = await titlesFor('german');
  assert.equal(german.get('steam-730'), 'Counter-Strike 2', 'an unsupported language falls back to appinfo common');
  assert.equal(german.get('steam-1468810'), 'Tale of Immortal AppInfo');
});

test('C++ plugin lists, searches, icons and launches Steam non-Steam shortcuts', async (t) => {
  const fx = buildServiceFixture();
  t.after(fx.cleanup);
  const hollowExe = addExe(fx.libraryB, 'Shortcut Hollow Knight', 'hollow_knight.exe', 15000);
  const celesteExe = addExe(fx.libraryB, 'Shortcut Celeste', 'Celeste.exe', 16000);
  const hiddenExe = addExe(fx.libraryB, 'Shortcut Hidden', 'hidden.exe', 17000);
  const customIcon = path.join(fx.base, 'custom-icon.ico');
  writeText(customIcon, 'icon');

  const launchId = (appId) => ((BigInt(appId) << 32n) | 0x02000000n).toString();
  const hollowAppId = 3501819989;
  const customAppId = 123456789;
  const celesteAppId = 222222222;
  const shortcutsOne = writeShortcuts(fx.steamRoot, '1136464821', [
    { appId: hollowAppId, name: '空洞骑士', exe: `"${hollowExe}"`, startDir: path.dirname(hollowExe) },
    { appId: customAppId, name: 'Custom Icon Game', exe: '"Z:\\Missing Game\\missing.exe"', startDir: 'Z:\\Missing Game', icon: customIcon },
    { appId: 987654321, name: 'Hidden Shortcut', exe: `"${hiddenExe}"`, startDir: path.dirname(hiddenExe), hidden: true },
  ]);
  const shortcutsTwo = writeShortcuts(fx.steamRoot, '222222222', [
    { appId: hollowAppId, name: '空洞骑士', exe: `"${hollowExe}"`, startDir: path.dirname(hollowExe) },
    { appId: celesteAppId, name: 'Celeste', exe: `"${celesteExe}"`, startDir: path.dirname(celesteExe) },
  ]);

  const plugin = startPlugin({ STEAM_GAMES_ROOT: fx.steamRoot, STEAM_GAMES_LANGUAGE: 'schinese' });
  t.after(() => plugin.close());
  await initialize(plugin, { settings: { defaultSearch: true } });
  const { query, action } = queryClient(plugin, 100);
  const kw = (text, limit = 50) => query({ trigger: 'keyword', keyword: 'steam', text, limit });
  const push = (text, limit = 3) => query({ trigger: 'push', text, raw: text, limit });

  const hollow = (await kw('空洞', 10)).result.items[0];
  assert.equal(hollow.id, `steam-${launchId(hollowAppId)}`);
  assert.equal(hollow.title, '空洞骑士');
  assert.equal(hollow.subtitle, '非 Steam 快捷方式');
  assert.equal(hollow.copy, '空洞骑士');
  assert.equal(hollow.favorite, true);
  assert.equal(hollow.icon, `file:${hollowExe}`);
  assert.equal(hollow.data.appId, launchId(hollowAppId));
  assert.equal(hollow.data.steamUrl, `steam://rungameid/${launchId(hollowAppId)}`);
  assert.equal(hollow.data.shortcut, true);
  assert.equal(hollow.data.library, undefined);

  const hidden = (await kw('Hidden Shortcut', 10)).result.items[0];
  assert.equal(hidden.id, 'status:no-match', 'hidden shortcuts are not listed');

  const custom = (await kw('Custom Icon', 10)).result.items[0];
  assert.equal(custom.id, `steam-${launchId(customAppId)}`);
  assert.equal(custom.icon, `file:${customIcon}`, 'a missing exe falls back to the shortcut icon');

  const celeste = (await kw('Celeste', 10)).result.items[0];
  assert.equal(celeste.id, `steam-${launchId(celesteAppId)}`);
  assert.equal(celeste.icon, `file:${celesteExe}`);

  const all = (await kw('', 200)).result.items;
  assert.equal(all.length, 12, '9 Steam games plus 3 visible unique shortcuts');
  assert.equal(all.filter((item) => item.id === hollow.id).length, 1, 'a shortcut from another Steam profile is deduplicated');

  const suggested = (await push('空洞骑士')).result.items[0];
  assert.equal(suggested.id, hollow.id);
  assert.equal(suggested.score, 99);

  const launch = await action({ action: 'launch', item: hollow, text: '' });
  assert.deepEqual(launch.result, {
    effects: [
      { type: 'open', url: `steam://rungameid/${launchId(hollowAppId)}` },
      { type: 'hide' },
    ],
  });

  fs.unlinkSync(shortcutsOne);
  fs.unlinkSync(shortcutsTwo);
  const gone = await action({ action: 'launch', item: hollow, text: '' });
  assert.equal(gone.result.effects[0].type, 'keep');
  assert.equal(gone.result.effects[1].type, 'notify');
  assert.ok(gone.result.effects[1].text.includes('快捷方式'));
  await plugin.request(9000, 'shutdown');
});
