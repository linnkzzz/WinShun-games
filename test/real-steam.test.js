'use strict';

// Optional integration check against the real Steam installation on this PC.
// Skips itself cleanly when Steam is not installed or has no manifests.

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const { startPlugin, initialize } = require('./plugin-process');

test('real Steam library through the compiled plugin', async (t) => {
  const plugin = startPlugin({ STEAM_GAMES_ROOT: undefined, STEAM_GAMES_LANGUAGE: 'schinese' });
  t.after(() => plugin.close());
  const init = await initialize(plugin, { settings: { defaultSearch: true } });
  assert.deepEqual(init.result, { protocolVersion: '1', name: 'Steam 游戏启动器' });

  let next = 100;
  const query = (params) => {
    const id = next++;
    return plugin.request(id, 'query', { queryId: id, command: 'games', limit: 200, ...params });
  };

  const all = (await query({ trigger: 'keyword', keyword: 'steam', text: '', limit: 200 })).result.items;
  if (all.length === 0 || (all[0].id === 'status:steam-not-found' || all[0].id === 'status:steamapps-missing'
    || all[0].id === 'status:no-games' || all[0].id === 'status:libraries-unavailable'
    || all[0].id === 'status:libraryfolders-unreadable')) {
    t.skip(`real Steam is not usable here: ${all[0] && all[0].id}`);
    await plugin.request(next++, 'shutdown');
    return;
  }
  assert.ok(all.length > 0);
  assert.equal(new Set(all.map((item) => item.id)).size, all.length);
  let withFileIcons = 0;
  for (const row of all) {
    assert.match(row.id, /^steam-\d+$/);
    assert.equal(row.title.length > 0, true);
    assert.match(row.subtitle, /^AppID \d+(?: · (?:安装未完成|installation incomplete))?$/);
    assert.ok(row.icon === 'ph:steam-logo' || row.icon.startsWith('file:'), `unexpected icon ${row.icon}`);
    if (row.icon.startsWith('file:')) {
      assert.equal(fs.existsSync(row.icon.slice(5)), true, `icon file must exist: ${row.icon}`);
      withFileIcons += 1;
    }
  }
  assert.ok(withFileIcons > 0, 'installed games should resolve their own local icons');

  const byId = new Map(all.map((item) => [item.id, item]));
  for (const appId of ['1174180', '1468810', '730']) {
    const row = (await query({ trigger: 'keyword', keyword: 'steam', text: appId, limit: 20 })).result.items[0];
    assert.equal(row.id, `steam-${appId}`);
    assert.equal(byId.get(`steam-${appId}`).icon, row.icon);
    assert.equal(row.icon.startsWith('file:'), true, `AppID ${appId} should use its own game icon`);
    assert.equal(fs.existsSync(row.icon.slice(5)), true);
  }
  if (byId.has('steam-1174180')) {
    const rdr = (await query({ trigger: 'push', text: 'rdr2', limit: 3 })).result.items[0];
    assert.equal(rdr.id, 'steam-1174180');
    assert.equal(rdr.score, 94);
    assert.equal(rdr.icon, byId.get('steam-1174180').icon);
    assert.ok(rdr.icon.toLowerCase().endsWith('rdr2.exe'));
    const launch = await plugin.request(next++, 'action', {
      command: 'games', action: 'launch', item: rdr, text: '',
    });
    assert.equal(launch.result.effects[0].url, 'steam://rungameid/1174180');
  }
  if (byId.has('steam-4815320')) {
    const row = byId.get('steam-4815320');
    assert.equal(row.title, '黄金矿工:派对狂欢', 'appinfo schinese name is used');
    const chineseSearch = (await query({ trigger: 'keyword', keyword: 'steam', text: '黄金矿工', limit: 20 })).result.items[0];
    assert.equal(chineseSearch.id, 'steam-4815320');
    assert.equal(chineseSearch.title, '黄金矿工:派对狂欢');
    const chinesePush = (await query({ trigger: 'push', text: '黄金矿工', limit: 3 })).result.items[0];
    assert.equal(chinesePush.id, 'steam-4815320');
    assert.equal(chinesePush.title, '黄金矿工:派对狂欢');
    const englishSearch = (await query({ trigger: 'keyword', keyword: 'steam', text: 'gold miner', limit: 20 })).result.items[0];
    assert.equal(englishSearch.id, 'steam-4815320', 'the English manifest name stays searchable');
    assert.equal(englishSearch.title, '黄金矿工:派对狂欢');
  }
  if (byId.has('steam-1468810')) {
    assert.equal(byId.get('steam-1468810').title, '鬼谷八荒');
  }
  await plugin.request(next++, 'shutdown');
});
