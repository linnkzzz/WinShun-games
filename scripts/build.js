'use strict';

// Builds winshun-games.exe with an already installed Zig compiler.
// This script never downloads a toolchain.

const { spawnSync } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');

const root = path.resolve(__dirname, '..');
const args = [
  'c++',
  '-target', 'x86_64-windows-gnu',
  '-std=c++17',
  '-O2',
  '-s',
  '-static',
  '-I.',
  '-o', 'winshun-games.exe',
  'src/main.cpp',
];

const candidates = [];
if (process.env.ZIG) candidates.push(process.env.ZIG);
if (process.env.LOCALAPPDATA) {
  const localZig = path.join(process.env.LOCALAPPDATA, 'Programs', 'Zig', 'zig.exe');
  if (fs.existsSync(localZig)) candidates.push(localZig);
}
candidates.push('zig');

for (const zig of candidates) {
  const result = spawnSync(zig, args, { cwd: root, stdio: 'inherit' });
  if (result.error && result.error.code === 'ENOENT') continue;
  if (result.error) throw result.error;
  process.exit(result.status === null ? 1 : result.status);
}

console.error('Zig was not found. Install Zig 0.15.2 or set ZIG to zig.exe. This script does not download it.');
process.exit(1);
