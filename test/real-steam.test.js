'use strict';

// Optional integration check against the real Steam installation on this PC.
// Skips itself cleanly when Steam is not installed or has no usable manifests.
// The extra checks sample the three most recently played installed games.

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { startPlugin, initialize } = require('./plugin-process');

function manifestInfo(libraryRoot, appId) {
  if (!libraryRoot) return null;
  let text;
  try {
    text = fs.readFileSync(path.join(libraryRoot, 'steamapps', `appmanifest_${appId}.acf`), 'utf8');
  } catch {
    return null;
  }
  const read = (key) => {
    const match = text.match(new RegExp(`"${key}"\\s+"([^"]*)"`, 'i'));
    return match ? match[1] : '';
  };
  const lastPlayed = Number(read('LastPlayed'));
  return { name: read('name'), lastPlayed: Number.isFinite(lastPlayed) ? lastPlayed : 0 };
}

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
    if (row.data && row.data.shortcut === true) {
      assert.match(row.subtitle, /^(?:非 Steam 快捷方式|Non-Steam shortcut)$/);
    } else {
      assert.match(row.subtitle, /^AppID \d+(?: · (?:安装未完成|installation incomplete))?$/);
    }
    assert.ok(row.icon === 'ph:steam-logo' || row.icon.startsWith('file:'), `unexpected icon ${row.icon}`);
    if (row.icon.startsWith('file:')) {
      assert.equal(fs.existsSync(row.icon.slice(5)), true, `icon file must exist: ${row.icon}`);
      withFileIcons += 1;
    }
  }
  if (withFileIcons === 0) {
    t.diagnostic('No installed row resolved to an exe icon; the fallback icon path was used.');
  }

  const byId = new Map(all.map((item) => [item.id, item]));
  const recent = [];
  for (const [id, row] of byId) {
    if (!row.data || row.data.shortcut || !row.data.library || !/^steam-\d+$/.test(id)) continue;
    const appId = row.data.appId || id.slice(6);
    const info = manifestInfo(row.data.library, appId);
    if (!info || info.lastPlayed <= 0) continue;
    recent.push({ appId, row, manifestName: info.name, lastPlayed: info.lastPlayed });
  }
  recent.sort((a, b) => b.lastPlayed - a.lastPlayed || Number(b.appId) - Number(a.appId));
  const sampled = recent.slice(0, 3);
  if (sampled.length < 3) {
    t.diagnostic(`Only ${sampled.length} recently played Steam game(s) available for sampling.`);
  }

  for (const game of sampled) {
    const byAppId = (await query({ trigger: 'keyword', keyword: 'steam', text: game.appId, limit: 50 }))
      .result.items.find((item) => item.id === game.row.id);
    assert.ok(byAppId, `recent game ${game.appId} should be found by AppID`);
    assert.equal(byAppId.title, game.row.title);
    assert.equal(byAppId.icon, game.row.icon);

    if (game.manifestName) {
      const byName = (await query({ trigger: 'keyword', keyword: 'steam', text: game.manifestName, limit: 50 }))
        .result.items.find((item) => item.id === game.row.id);
      assert.ok(byName, `recent game ${game.appId} should be found by its manifest name`);
    }

    const launch = await plugin.request(next++, 'action', {
      command: 'games', action: 'launch', item: game.row, text: '',
    });
    assert.equal(launch.result.effects[0].url, `steam://rungameid/${game.appId}`);
    assert.equal(launch.result.effects[1].type, 'hide');
  }
  await plugin.request(next++, 'shutdown');
});
