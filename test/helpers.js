'use strict';

const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');

function vdfString(value) {
  return `"${String(value).replace(/\\/g, '\\\\').replace(/"/g, '\\"').replace(/\r?\n/g, '\\n')}"`;
}

function writeText(file, text) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, text, 'utf8');
}

function makeTempBase(prefix = 'winshun-games-test-') {
  return fs.mkdtempSync(path.join(os.tmpdir(), prefix));
}

function createSteamRoot(base, name = 'Steam') {
  const root = path.join(base, name);
  fs.mkdirSync(path.join(root, 'steamapps'), { recursive: true });
  return root;
}

function writeLibraryFolders(steamRoot, entries) {
  const lines = ['"libraryfolders"', '{'];
  entries.forEach((entry, index) => {
    const item = typeof entry === 'string' ? { path: entry } : entry;
    lines.push(`\t"${index}"`, '\t{');
    lines.push(`\t\t"path"\t\t${vdfString(item.path)}`);
    if (item.apps) {
      lines.push('\t\t"apps"', '\t\t{');
      for (const [appId, size] of Object.entries(item.apps)) {
        lines.push(`\t\t\t${vdfString(appId)}\t\t${vdfString(size)}`);
      }
      lines.push('\t\t}');
    }
    lines.push('\t}');
  });
  lines.push('}');
  writeText(path.join(steamRoot, 'steamapps', 'libraryfolders.vdf'), `${lines.join('\n')}\n`);
}

function manifestText(appId, fields = {}) {
  const lines = ['"AppState"', '{'];
  const add = (key, value) => lines.push(`\t${vdfString(key)}\t\t${vdfString(value)}`);
  if (fields.appid !== null) add('appid', fields.appid === undefined ? String(appId) : fields.appid);
  if (fields.name !== null) add('name', fields.name === undefined ? `Game ${appId}` : fields.name);
  add('StateFlags', String(fields.flags === undefined ? 4 : fields.flags));
  add('installdir', fields.installDir || `Game${appId}`);
  if (fields.size !== undefined) add('SizeOnDisk', String(fields.size));
  if (fields.lastPlayed !== undefined) add('LastPlayed', String(fields.lastPlayed));
  lines.push('}');
  return `${lines.join('\n')}\n`;
}

function writeManifest(libraryRoot, appId, fields = {}) {
  const file = path.join(libraryRoot, 'steamapps', fields.filename || `appmanifest_${appId}.acf`);
  writeText(file, manifestText(appId, fields));
  return file;
}

function writeRawManifest(libraryRoot, filename, raw) {
  const file = path.join(libraryRoot, 'steamapps', filename);
  writeText(file, raw);
  return file;
}

// Realistic fixture: one root library, one second library, a listed but
// unavailable drive, a duplicate AppID, a corrupt manifest and a manifest
// without an "appid" field.
function buildServiceFixture() {
  const base = makeTempBase();
  const steamRoot = createSteamRoot(base, 'Steam');
  const libraryB = createSteamRoot(base, 'Library B');
  const libraryC = createSteamRoot(base, 'Library C');
  const missingLibrary = 'Z:\\NoSuchSteamLibrary';

  writeLibraryFolders(steamRoot, [
    { path: steamRoot, apps: { 228980: '353454588' } },
    { path: missingLibrary },
    { path: libraryB, apps: { 730: '71821851173', 1426210: '48306095150' } },
    { path: libraryC },
  ]);

  writeManifest(steamRoot, 228980, { name: 'Steamworks Common Redistributables', size: 353454588, flags: 4 });
  writeManifest(libraryB, 730, { name: 'Counter-Strike 2', size: 71821851173, flags: 4 });
  writeManifest(libraryB, 1174180, { name: 'Red Dead Redemption 2', size: 128263145607, flags: 4 });
  writeManifest(libraryB, 1426210, { name: 'It Takes Two', size: 48306095150, flags: 4 });
  writeManifest(libraryB, 220, { name: 'Half-Life 2', size: 6548233070, flags: 4 });
  writeManifest(libraryB, 632470, { name: 'Disco Elysium', size: 10275675362, flags: 4 });
  writeManifest(libraryB, 1468810, { name: '鬼谷八荒 Tale of Immortal', size: 25447789504, flags: 4 });
  writeManifest(libraryB, 777, { appid: null, name: 'Filename Only Game', size: 2048, flags: 4 });
  writeManifest(libraryB, 999, { name: 'Partial Update Game', size: 4096, flags: 2 });
  writeRawManifest(libraryB, 'appmanifest_888.acf', '"AppState"\n{\n\t"appid" "888"\n\t"name" "Broken Game"\n');
  // A duplicate of an existing AppID in a later library must not add another row.
  writeManifest(libraryC, 220, { name: 'Half-Life 2 Duplicate', size: 123, flags: 4 });

  return {
    base,
    steamRoot,
    libraryB,
    libraryC,
    missingLibrary,
    cleanup: () => fs.rmSync(base, { recursive: true, force: true }),
  };
}

function appInfoShardIndex(appId) {
  let h = appId >>> 0;
  h ^= h >>> 16;
  h = Math.imul(h, 0x85EBCA6B) >>> 0;
  h ^= h >>> 13;
  h = Math.imul(h, 0xC2B2AE35) >>> 0;
  h ^= h >>> 16;
  return h & 0xff;
}

// Writes synthetic Steam appinfo v42 shards (appcache/appinfo/appinfo_XX.vdf)
// so tests can exercise localized names without depending on this PC's Steam.
function writeAppInfo(steamRoot, entries) {
  const groups = new Map();
  for (const entry of entries) {
    const shard = appInfoShardIndex(entry.appId);
    if (!groups.has(shard)) groups.set(shard, []);
    groups.get(shard).push(entry);
  }
  for (const [shard, group] of groups) {
    const strings = [];
    const stringIndex = new Map();
    const intern = (value) => {
      if (stringIndex.has(value)) return stringIndex.get(value);
      const index = strings.length;
      strings.push(value);
      stringIndex.set(value, index);
      return index;
    };
    const u32 = (value) => {
      const buffer = Buffer.alloc(4);
      buffer.writeUInt32LE(value >>> 0);
      return buffer;
    };
    const cstr = (value) => Buffer.concat([Buffer.from(value, 'utf8'), Buffer.from([0])]);
    const field = (type, key, payload) => Buffer.concat([Buffer.from([type]), u32(intern(key)), payload]);
    const objectPayload = (fields) => Buffer.concat([...fields, Buffer.from([8])]);

    const dataEntries = [];
    let dataOffset = 0;
    for (const entry of group) {
      const localizedFields = Object.entries(entry.localized || {}).map(([language, name]) => field(1, language, cstr(name)));
      const commonFields = [
        field(1, 'name', cstr(entry.name)),
        field(0, 'name_localized', objectPayload(localizedFields)),
      ];
      const root = field(0, 'appinfo', objectPayload([
        field(2, 'appid', u32(entry.appId)),
        field(0, 'common', objectPayload(commonFields)),
      ]));
      const data = Buffer.concat([Buffer.alloc(20), root]);
      dataEntries.push({ appId: entry.appId, data, dataOffset, size: data.length });
      dataOffset += data.length;
    }

    const stringTable = Buffer.concat(strings.map(cstr));
    const indexSize = group.length * 80;
    const data = Buffer.concat(dataEntries.map((entry) => entry.data));
    const header = Buffer.concat([
      u32(0x0756442a), u32(1), u32(shard), u32(256), u32(group.length),
      u32(indexSize), u32(strings.length), u32(stringTable.length), u32(data.length), u32(0), u32(0),
    ]);
    const indexParts = [];
    for (const entry of dataEntries) {
      indexParts.push(Buffer.concat([
        u32(entry.appId), u32(entry.dataOffset), u32(entry.size), u32(64), Buffer.alloc(64),
      ]));
    }
    const file = path.join(steamRoot, 'appcache', 'appinfo', `appinfo_${shard.toString(16).padStart(2, '0')}.vdf`);
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, Buffer.concat([header, ...indexParts, stringTable, data]));
  }
}

// Writes a standard binary shortcuts.vdf under userdata/<userId>/config.
// The entry appid is the 32-bit value Steam stores; the 64-bit launch ID is
// derived by the plugin as (appid << 32) | 0x02000000.
function writeShortcuts(steamRoot, userId, entries) {
  const cstr = (value) => Buffer.concat([Buffer.from(String(value), 'utf8'), Buffer.from([0])]);
  const u32 = (value) => {
    const buffer = Buffer.alloc(4);
    buffer.writeUInt32LE(value >>> 0);
    return buffer;
  };
  const stringField = (key, value) => Buffer.concat([Buffer.from([1]), cstr(key), cstr(value)]);
  const intField = (key, value) => Buffer.concat([Buffer.from([2]), cstr(key), u32(value)]);
  const parts = [Buffer.from([0]), cstr('shortcuts')];
  entries.forEach((entry, index) => {
    parts.push(Buffer.from([0]), cstr(String(index)));
    parts.push(intField('appid', entry.appId));
    parts.push(stringField('AppName', entry.name));
    parts.push(stringField('Exe', entry.exe));
    parts.push(stringField('StartDir', entry.startDir || ''));
    parts.push(stringField('icon', entry.icon || ''));
    parts.push(stringField('ShortcutPath', ''));
    parts.push(stringField('LaunchOptions', entry.launchOptions || ''));
    parts.push(intField('IsHidden', entry.hidden ? 1 : 0));
    parts.push(Buffer.from([0]), cstr('tags'), Buffer.from([8]));
    parts.push(Buffer.from([8]));
  });
  parts.push(Buffer.from([8]), Buffer.from([8]));
  const file = path.join(steamRoot, 'userdata', String(userId), 'config', 'shortcuts.vdf');
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, Buffer.concat(parts));
  return file;
}

module.exports = {
  vdfString,
  writeText,
  makeTempBase,
  createSteamRoot,
  writeLibraryFolders,
  manifestText,
  writeManifest,
  writeRawManifest,
  buildServiceFixture,
  appInfoShardIndex,
  writeAppInfo,
  writeShortcuts,
};
