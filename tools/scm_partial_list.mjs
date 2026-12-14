// Run from the repository root after dispatch or coverage edits.
// node tools/scm_partial_list.mjs > TODO_OPCODES.md
import { execFileSync } from 'node:child_process';
import { readFileSync } from 'node:fs';

const groups = [
    ['Figuren und Gruppen', 'Char Group Gang Attractor DecisionMaker DecisionMakerGroup DecisionMakerChar'],
    ['NPC-Aufgaben', 'Task'],
    ['Spieler und Steuerung', 'Player Pad Mouse Restart'],
    ['Fahrzeuge und Garagen', 'Car Rc Garage StuckCarCheck CarGenerator Crane'],
    ['Luftfahrzeuge, Züge, Boote und Anhänger', 'Heli Plane Train Trailer Boat'],
    ['Welt und Wege', 'World Path Zone Weather'],
    ['Objekte und Sammelgegenstände', 'Object Pickup'],
    ['Kamera und Zwischensequenzen', 'Camera Cutscene Debugger'],
    ['Licht und Effekte', 'Searchlight Particle ScriptFire Fx Sphere'],
    ['HUD, Radar und Text', 'Hud Blip Checkpoint Text User3DMarker Credits'],
    ['Audio und Gespräche', 'Audio Conversation Sound'],
    ['Streaming und Skripte', 'Streaming StreamedScript Txd'],
    ['Spielablauf und Statistiken', 'Game Stat Clock Mission Skip KillFrenzy'],
    ['Shops und Menüs', 'Shopping Menu MenuGrid'],
    ['Mathematik', 'Math'],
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

console.log(`# Vereinfachte SCM-Opcodes

Die SCM-VM enthält **${total} bekannte Teilimplementierungen** einschließlich Platzhaltern mit eigenem Handler. Die Liste umfasst alle Standardbefehle mit dem Status \`known-partial\` aus [scm_coverage.mjs](tools/scm_coverage.mjs). Die Namen stammen aus [sa.json](sa.json) von Sanny Builder ${meta.version}.

Die Opcode-ID führt direkt zum Handler in der VM. Ein offenes Kästchen bedeutet, dass die vollständige Umsetzung oder Prüfung noch aussteht. ${fallback ? 'Noch '+fallback+' Befehle benötigen einen eigenen Handler.' : 'Alle funktionalen Standardbefehle haben einen eigenen Handler.'} Die [Abdeckungsübersicht](GAMEPLAY-TODO.md) trennt Teilimplementierungen von den übrigen Handlern.

## Übersicht

| Bereich | Opcodes |
|---|---:|`);
for (const g of groups) console.log(`| [${g.title}](#${g.anchor}) | ${g.items.length} |`);
console.log(`| **Gesamt** | **${total}** |`);
for (const g of groups) {
    console.log(`\n<a id="${g.anchor}"></a>\n## ${g.title} (${g.items.length})\n`);
    console.log(g.items.sort().join('\n'));
}
