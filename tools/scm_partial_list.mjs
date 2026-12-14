// Run from the repository root after dispatch or coverage edits.
// node tools/scm_partial_list.mjs > TODO_OPCODES.md
import { execFileSync } from 'node:child_process';
import { readFileSync } from 'node:fs';

const groups = [
    ['Characters and groups', 'Char Group Gang Attractor DecisionMaker DecisionMakerGroup DecisionMakerChar'],
    ['NPC tasks', 'Task'],
    ['Player and controls', 'Player Pad Mouse Restart'],
    ['Vehicles and garages', 'Car Rc Garage StuckCarCheck CarGenerator Crane'],
    ['Aircraft, trains, boats and trailers', 'Heli Plane Train Trailer Boat'],
    ['World and paths', 'World Path Zone Weather'],
    ['Objects and pickups', 'Object Pickup'],
    ['Camera and cutscenes', 'Camera Cutscene Debugger'],
    ['Lighting and effects', 'Searchlight Particle ScriptFire Fx Sphere'],
    ['HUD, radar and text', 'Hud Blip Checkpoint Text User3DMarker Credits'],
    ['Audio and conversations', 'Audio Conversation Sound'],
    ['Streaming and scripts', 'Streaming StreamedScript Txd'],
    ['Gameplay and statistics', 'Game Stat Clock Mission Skip KillFrenzy'],
    ['Shops and menus', 'Shopping Menu MenuGrid'],
    ['Math', 'Math'],
].map(([title, classes], i) => ({ title, classes: classes.split(' '), anchor: 'bereich-' + (i+1), items: [] }));

const { meta, extensions } = JSON.parse(readFileSync('sa.json', 'utf8'));
const stock = extensions.find(e => e.name === 'default');
const commands = new Map(stock.commands.map(c => [c.id, c]));
const source = readFileSync('src/game/scm_vm.cpp', 'utf8');
const dispatch = source.indexOf('int Vm::stepThread(');
const lines = new Map();
let n = source.slice(0, dispatch).split('\n').length;
for (const line of source.slice(dispatch, source.indexOf('// Complete GTA SA stock')).split('\n')) {
    if (line.startsWith('\tcase ')) for (const [, id] of line.split('//')[0].matchAll(/case\s+0x([\da-f]{4})\s*:/gi)) {
        if (!lines.has(id.toUpperCase())) lines.set(id.toUpperCase(), n);
    }
    ++n;
}

const tsv = execFileSync(process.execPath, ['tools/scm_coverage.mjs'], { encoding: 'utf8' });
let total = 0, fallback = 0;
for (const row of tsv.trimEnd().split('\n').slice(1)) {
    const [, id, name, status] = row.split('\t');
    if (status === 'fallback') ++fallback;
    if (status !== 'known-partial') continue;
    const cls = commands.get(id).class ?? 'Cutscene';
    const group = groups.find(g => g.classes.includes(cls));
    if (!group || !lines.has(id)) throw Error('Missing group or handler for ' + id);
    group.items.push(`- [ ] [\`${id}\`](src/game/scm_vm.cpp#L${lines.get(id)}) \`${name}\``);
    ++total;
}

console.log(`# Partially implemented SCM opcodes

The SCM VM has **${total} known partial implementations**, including placeholder handlers. This checklist covers every stock opcode that [scm_coverage.mjs](tools/scm_coverage.mjs) marks as \`known-partial\`. Opcode names come from Sanny Builder ${meta.version} ([sa.json](sa.json)).

Each opcode ID links to its handler in the VM. An unchecked box means the implementation still needs work or verification. ${fallback ? fallback + (fallback === 1 ? ' opcode still needs a dedicated handler.' : ' opcodes still need dedicated handlers.') : 'Every functional stock opcode has a dedicated handler.'} The [coverage overview](GAMEPLAY-TODO.md) lists partial implementations separately from the other handlers.

## Overview

| Category | Opcodes |
|---|---:|`);
for (const g of groups) console.log(`| [${g.title}](#${g.anchor}) | ${g.items.length} |`);
console.log(`| **Total** | **${total}** |`);
for (const g of groups) {
    console.log(`\n<a id="${g.anchor}"></a>\n## ${g.title} (${g.items.length})\n`);
    console.log(g.items.sort().join('\n'));
}
