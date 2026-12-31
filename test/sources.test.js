'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { DatabaseSync } = require('node:sqlite');
const { startPlugin, initialize, indexedCount, waitForNextIndex } = require('./plugin-process');
const { makeTempBase, writeText } = require('./helpers');

function writeJson(file, value) {
  writeText(file, JSON.stringify(value, null, 2));
}

function addFile(file, bytes = 1024) {
  writeText(file, '');
  fs.truncateSync(file, bytes);
  return file;
}

function createSourceFixture() {
  const base = makeTempBase('games-sources-test-');
  const dirs = {
    base,
    ProgramData: path.join(base, 'ProgramData'),
    PF: path.join(base, 'PF'),
    PF86: path.join(base, 'PF86'),
    AppData: path.join(base, 'AppData'),
    Local: path.join(base, 'Local'),
    Xbox: path.join(base, 'XboxGames'),
  };

  // Epic: two metadata-only rows must be ignored, and the localized DisplayName
  // still finds the English executable alias.
  const epicDir = path.join(dirs.ProgramData, 'Epic', 'EpicGamesLauncher', 'Data', 'Manifests');
  const epicInstall = path.join(base, 'Epic Games', 'Hades');
  const epicExe = addFile(path.join(epicInstall, 'Hades.exe'));
  writeJson(path.join(epicDir, 'Hades.item'), {
    bIsIncompleteInstall: false,
    DisplayName: '哈迪斯',
    AppName: 'Hades',
    CatalogNamespace: 'ns',
    CatalogItemId: 'cid',
    InstallLocation: epicInstall,
    AppCategories: ['games'],
    LaunchExecutable: 'Hades.exe',
  });
  writeJson(path.join(epicDir, 'Incomplete.item'), {
    bIsIncompleteInstall: true, DisplayName: 'Incomplete', AppName: 'Incomplete',
    CatalogNamespace: 'ns', CatalogItemId: 'cid2', InstallLocation: epicInstall,
    AppCategories: ['games'], LaunchExecutable: 'Hades.exe',
  });
  writeJson(path.join(epicDir, 'Tool.item'), {
    bIsIncompleteInstall: false, DisplayName: 'Tool', AppName: 'Tool',
    CatalogNamespace: 'ns', CatalogItemId: 'cid3', InstallLocation: epicInstall,
    AppCategories: ['applications'], LaunchExecutable: 'Hades.exe',
  });

  // GOG from the two registry views; the fixture has a per-user registry
  // snapshot so no real machine keys influence the result.
  const gogInstall = path.join(base, 'GOG Games', 'The Witcher 3');
  const gogExe = addFile(path.join(gogInstall, 'bin', 'witcher3.exe'));

  // Ubisoft icon comes from the launcher cache, not from the game folder.
  const ubisoftInstall = path.join(base, 'Ubisoft Games', 'Anno 1800');
  addFile(path.join(ubisoftInstall, 'Anno1800.exe'));
  const ubisoftLauncher = path.join(base, 'Ubisoft Launcher');
  const ubisoftIcon = addFile(path.join(ubisoftLauncher, 'data', 'anno.png'), 2048);
  writeText(path.join(dirs.Local, 'Ubisoft Game Launcher', 'cache', 'configuration', 'configurations'),
    ['version: 2.0', 'Installs\\635\\InstallDir: ' + ubisoftInstall, 'icon_image: "anno.png"', ''].join('\n'));

  // EA manifest inside the install tree, with multiple offer IDs.
  const eaInstall = path.join(dirs.PF, 'EA Games', 'Fixture EA');
  const eaExe = addFile(path.join(eaInstall, 'Fixture.exe'));
  writeText(path.join(eaInstall, '__Installer', 'installerdata.xml'), [
    '<?xml version="1.0"?>',
    '<DiPManifest>',
    '  <gameTitle>EA Fixture Game</gameTitle>',
    '  <contentID>OFRA:123</contentID>',
    '  <contentID>OFRA:456</contentID>',
    '  <runtime><filePath>[INSTALLDIR]Fixture.exe</filePath></runtime>',
    '</DiPManifest>',
  ].join('\n'));

  // Battle.net aggregate manifest plus the real client path used by launch.
  const bnetClient = addFile(path.join(dirs.PF86, 'Battle.net', 'Battle.net.exe'), 2048);
  const bnetIcon = addFile(path.join(base, 'Battle.net', 'Hearthstone', 'Hearthstone.exe'), 2048);
  writeJson(path.join(dirs.ProgramData, 'Battle.net', 'Agent', 'aggregate.json'), {
    installed: [{
      name: '炉石传说',
      product_id: 'hsb',
      launch_uri: 'battlenet://game/hsb',
      icon_path: bnetIcon,
    }],
  });

  // itch.io's butler.db is the only supported installed-cave source.
  const itchDbDir = path.join(dirs.AppData, 'itch', 'db');
  fs.mkdirSync(itchDbDir, { recursive: true });
  const itchInstall = path.join(base, 'itch', 'Celeste');
  const itchExe = addFile(path.join(itchInstall, 'Celeste.exe'), 2048);
  writeText(path.join(itchInstall, '.itch.toml'),
    ['[[actions]]', 'name = "play"', 'path = "Celeste.exe"', ''].join('\n'));
  const db = new DatabaseSync(path.join(itchDbDir, 'butler.db'));
  db.exec('create table games (id integer primary key, title text)');
  db.exec('create table caves (id text primary key, game_id integer, install_folder_path text)');
  db.prepare('insert into games (id, title) values (?, ?)').run(1, 'Celeste');
  db.prepare('insert into caves (id, game_id, install_folder_path) values (?, ?, ?)').run('cave-1', 1, itchInstall);
  db.close();

  // Xbox standard directory layout with a MicrosoftGame.config; the
  // unregistered fallback launches its executable directly.
  const xboxInstall = path.join(dirs.Xbox, 'FixtureGame', 'Content');
  const xboxExe = addFile(path.join(xboxInstall, 'Fixture.exe'));
  const xboxLogo = addFile(path.join(xboxInstall, 'Assets', 'Logo.png'), 2048);
  writeText(path.join(xboxInstall, 'MicrosoftGame.config'), [
    '<?xml version="1.0"?>',
    '<Game>',
    '  <Identity Name="FixtureGame" />',
    '  <Executable Name="Fixture.exe" Id="App" />',
    '  <ShellVisuals DefaultDisplayName="Xbox Fixture Game" Square44x44Logo="Assets\\Logo.png" />',
    '</Game>',
  ].join('\n'));
  const xboxFallbackInstall = path.join(dirs.Xbox, 'FixtureFallback', 'Content');
  const xboxFallbackExe = addFile(path.join(xboxFallbackInstall, 'Fallback.exe'));
  const xboxFallbackLogo = addFile(path.join(xboxFallbackInstall, 'Assets', 'Fallback.png'), 2048);
  writeText(path.join(xboxFallbackInstall, 'MicrosoftGame.config'), [
    '<?xml version="1.0"?>',
    '<Game>',
    '  <Identity Name="FixtureFallback" />',
    '  <Executable Name="Fallback.exe" Id="Main" />',
    '  <ShellVisuals DefaultDisplayName="Xbox Fallback Game" Square44x44Logo="Assets\\Fallback.png" />',
    '</Game>',
  ].join('\n'));

  const registry = {
    'HKLM\\SOFTWARE\\WOW6432Node\\GOG.com\\Games\\1207658924': {
      gameName: 'The Witcher 3: Wild Hunt',
      path: gogInstall,
      exe: 'bin\\witcher3.exe',
    },
    'HKLM\\SOFTWARE\\WOW6432Node\\Ubisoft\\Launcher\\Installs\\635': {
      InstallDir: ubisoftInstall,
    },
    'HKLM\\SOFTWARE\\WOW6432Node\\Ubisoft\\Launcher': {
      InstallDir: ubisoftLauncher,
    },
    'HKCU\\Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages\\FixtureGame_1.0.0.0_x64__fixturepub': {
      PackageRootFolder: xboxInstall,
    },
  };
  const registryFile = path.join(base, 'registry.json');
  writeJson(registryFile, registry);

  return {
    ...dirs,
    registryFile,
    epicExe,
    gogExe,
    ubisoftIcon,
    eaExe,
    bnetClient,
    bnetIcon,
    itchExe,
    xboxExe,
    xboxLogo,
    xboxFallbackExe,
    xboxFallbackLogo,
    cleanup: () => fs.rmSync(base, { recursive: true, force: true }),
  };
}

function envFor(fx) {
  return {
    GAMES_SOURCES: 'epic,gog,ubisoft,ea,battlenet,xbox,itch',
    GAMES_PROGRAM_DATA: fx.ProgramData,
    GAMES_PROGRAM_FILES: fx.PF,
    GAMES_PROGRAM_FILES_X86: fx.PF86,
    GAMES_APPDATA: fx.AppData,
    GAMES_LOCAL_APPDATA: fx.Local,
    XBOX_GAMES_ROOT: fx.Xbox,
    GAMES_REGISTRY_FIXTURE: fx.registryFile,
    GAMES_DISABLE_FIXED_DRIVES: '1',
  };
}

test('all seven non-Steam sources index, search by aliases, and launch through their native targets', async (t) => {
  const fx = createSourceFixture();
  t.after(fx.cleanup);
  const plugin = startPlugin(envFor(fx));
  t.after(() => plugin.close());
  await initialize(plugin, { settings: { defaultSearch: true } });
  assert.match(plugin.stderr, /\[games\] epic: 1 rows/);
  assert.match(plugin.stderr, /\[games\] gog: 1 rows/);
  assert.match(plugin.stderr, /\[games\] ubisoft: 1 rows/);
  assert.match(plugin.stderr, /\[games\] ea: 1 rows/);
  assert.match(plugin.stderr, /\[games\] battlenet: 1 rows/);
  assert.match(plugin.stderr, /\[games\] xbox: 2 rows/);
  assert.match(plugin.stderr, /\[games\] itch: 1 rows/);

  let nextId = 100;
  const query = (params) => {
    const id = nextId++;
    return plugin.request(id, 'query', { queryId: id, command: 'games', limit: 50, ...params });
  };
  const action = (item) => plugin.request(nextId++, 'action', { command: 'games', action: 'launch', item, text: '' });
  const key = (params) => query({ trigger: 'keyword', keyword: 'game', text: '', ...params });

  const rows = (await key({ limit: 200 })).result.items;
  assert.equal(rows.length, 8);
  assert.equal(new Set(rows.map((row) => row.id)).size, 8);
  const byId = new Map(rows.map((row) => [row.id, row]));
  for (const id of ['epic-Hades', 'gog-1207658924', 'ubisoft-635', 'ea-OFRA:123',
    'battlenet-hsb', 'xbox-FixtureGame', 'xbox-FixtureFallback', 'itch-cave-1']) {
    assert.ok(byId.has(id), `missing ${id}; got ${rows.map((row) => row.id).join(', ')}`);
  }
  assert.equal(byId.get('epic-Hades').icon, `file:${fx.epicExe}`);
  assert.equal(byId.get('epic-Hades').subtitle, 'Epic · AppID Hades');
  assert.equal(byId.get('gog-1207658924').icon, `file:${fx.gogExe}`);
  assert.equal(byId.get('ubisoft-635').icon, `file:${fx.ubisoftIcon}`);
  assert.equal(byId.get('ea-OFRA:123').icon, `file:${fx.eaExe}`);
  assert.equal(byId.get('battlenet-hsb').icon, `file:${fx.bnetIcon}`);
  assert.equal(byId.get('itch-cave-1').icon, `file:${fx.itchExe}`);
  assert.equal(byId.get('xbox-FixtureGame').icon, `file:${fx.xboxLogo}`);
  assert.equal(byId.get('xbox-FixtureFallback').icon, `file:${fx.xboxFallbackLogo}`);
  assert.equal(byId.get('battlenet-hsb').subtitle, 'Battle.net · AppID hsb');
  assert.equal(byId.get('xbox-FixtureGame').subtitle, 'Xbox · AppID FixtureGame');

  async function suggested(text) {
    return (await query({ trigger: 'push', text, raw: text, limit: 3 })).result.items;
  }
  assert.equal((await suggested('hades'))[0].id, 'epic-Hades', 'English exe alias finds a Chinese Epic title');
  assert.equal((await suggested('哈迪斯'))[0].id, 'epic-Hades');
  assert.equal((await suggested('witcher'))[0].id, 'gog-1207658924');
  assert.equal((await suggested('anno'))[0].id, 'ubisoft-635');
  assert.equal((await suggested('OFRA'))[0].id, 'ea-OFRA:123');
  assert.equal((await suggested('炉石传说'))[0].id, 'battlenet-hsb');
  assert.equal((await suggested('hearthstone'))[0].id, 'battlenet-hsb', 'Battle.net mappings expose the canonical name');
  assert.equal((await suggested('celeste'))[0].id, 'itch-cave-1');
  assert.equal((await suggested('xbox fixture'))[0].id, 'xbox-FixtureGame');
  assert.equal((await suggested('xbox fallback'))[0].id, 'xbox-FixtureFallback');

  const epicLaunch = await action(byId.get('epic-Hades'));
  assert.equal(epicLaunch.result.effects[0].url, 'com.epicgames.launcher://apps/ns%3Acid%3AHades?action=launch&silent=true');
  assert.equal(epicLaunch.result.effects[1].type, 'hide');
  const gogLaunch = await action(byId.get('gog-1207658924'));
  assert.deepEqual(gogLaunch.result.effects[0], { type: 'open', path: fx.gogExe });
  const ubisoftLaunch = await action(byId.get('ubisoft-635'));
  assert.equal(ubisoftLaunch.result.effects[0].url, 'uplay://launch/635');
  const eaLaunch = await action(byId.get('ea-OFRA:123'));
  assert.equal(eaLaunch.result.effects[0].url, 'origin2://game/launch?offerIds=OFRA%3A123,OFRA%3A456');
  const bnetLaunch = await action(byId.get('battlenet-hsb'));
  assert.deepEqual(bnetLaunch.result.effects[0], {
    type: 'open', path: fx.bnetClient, args: '--exec=launch WTCG',
  });
  const itchLaunch = await action(byId.get('itch-cave-1'));
  assert.equal(itchLaunch.result.effects[0].url, 'itch://caves/cave-1/launch');
  const xboxLaunch = await action(byId.get('xbox-FixtureGame'));
  assert.equal(xboxLaunch.result.effects[0].url, 'shell:AppsFolder\\FixtureGame_fixturepub!App');
  const xboxFallbackLaunch = await action(byId.get('xbox-FixtureFallback'));
  assert.deepEqual(xboxFallbackLaunch.result.effects[0], { type: 'open', path: fx.xboxFallbackExe });

  const refresh = (await key({ text: '刷新' })).result.items[0];
  assert.equal(refresh.id, 'status:refreshing');
  assert.equal(refresh.valid, false);
  await plugin.request(nextId++, 'shutdown');
});

test('queries use the indexed snapshot until an explicit refresh completes', async (t) => {
  const fx = createSourceFixture();
  t.after(fx.cleanup);
  const plugin = startPlugin(envFor(fx));
  t.after(() => plugin.close());
  await initialize(plugin, { settings: { defaultSearch: true } });
  let nextId = 100;
  const query = (params) => {
    const id = nextId++;
    return plugin.request(id, 'query', { queryId: id, command: 'games', limit: 50, ...params });
  };
  const push = (text) => query({ trigger: 'push', text, raw: text, limit: 3 });
  assert.equal((await push('hades')).result.items[0].id, 'epic-Hades');
  assert.equal(indexedCount(plugin), 1);

  // Remove the manifest and rename the executable alias. A query must keep
  // serving the old snapshot and must not touch the manifest.
  fs.rmSync(path.join(fx.ProgramData, 'Epic', 'EpicGamesLauncher', 'Data', 'Manifests', 'Hades.item'));
  assert.equal((await push('hades')).result.items[0].id, 'epic-Hades');
  assert.equal(indexedCount(plugin), 1, 'a query must not trigger a filesystem scan');

  const before = indexedCount(plugin);
  const refreshing = await query({ trigger: 'keyword', keyword: 'game', text: '刷新', limit: 20 });
  assert.equal(refreshing.result.items[0].id, 'status:refreshing');
  await waitForNextIndex(plugin, before);
  assert.deepEqual((await push('hades')).result.items, []);
  assert.equal((await push('witcher')).result.items[0].id, 'gog-1207658924');
  await plugin.request(nextId++, 'shutdown');
});
