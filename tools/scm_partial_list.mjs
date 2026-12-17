// Run from the repository root after dispatch or coverage edits.
// node tools/scm_partial_list.mjs --write
import { execFileSync } from 'node:child_process';
import { readFileSync, writeFileSync, renameSync } from 'node:fs';

const groups = [
    ['Characters and groups', 'Char Group Gang Attractor DecisionMaker DecisionMakerGroup DecisionMakerChar'],
    ['NPC tasks', 'Task Sequence'],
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
    ['Gameplay and statistics', 'Game Stat Clock Mission Skip KillFrenzy CardDecks'],
    ['Shops and menus', 'Shopping Menu MenuGrid'],
    ['Math', 'Math'],
    ['Weapons', 'Weapon'],
    ['Other commands', ''],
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
// Platform reviews and the original topic notes live in the Markdown file.
// IDs are only unique within a library (e.g. CLEO+ and NewOpcodes overlap).
const file = 'TODO_OPCODES.md';
const previous = readFileSync(file, 'utf8');
const start = previous.indexOf('## Zone queries');
const boundary = previous.indexOf('## Shared VM overview');
if (start < 0 || boundary <= start) throw Error('Missing platform tables or VM overview');
const header = '| Opcode | Command | PC | NDS/DSi |\n|---|---|---|---|';
const extensionHeader = '| Opcode | Command | PC | NDS/DSi | Library |\n|---|---|---|---|---|';
const key = (library, id) => library + '/' + id;
const audit = new Map();
for (const line of tsv.trimEnd().split('\n').slice(1)) {
    const [library, id, name, kind] = line.split('\t');
    const k = key(library, id);
    if (audit.has(k)) throw Error('Duplicate library entry ' + k);
    audit.set(k, { id, name, kind, library });
}
const pattern = /^\| (?:\[)?`([0-9A-F]{4})`(?:\]\([^)]+\))? \| `[^`]+` \| (Done|Partial|Open|Unverified|N\/A) \| (Done|Partial|Open|Unverified|N\/A) \|(?: ([^|\n]+) \|)?$/gm;
const reviews = new Map();
for (const [, id, pc, ds, library = stock.name] of previous.matchAll(pattern)) {
    const k = key(library, id);
    if (reviews.has(k) || !audit.has(k)) throw Error('Invalid or duplicate opcode ' + k);
    reviews.set(k, { pc, ds });
}
if (reviews.size !== previous.split('\n').filter(line => /^\| \[?`/.test(line)).length)
    throw Error('Invalid opcode table row');

const tracked = new Set();
const functional = [];
function row(entry) {
    const { id, name, kind, library } = entry;
    const k = key(library, id);
    if (tracked.has(k)) throw Error('Duplicate opcode ' + k);
    tracked.add(k);
    const inactive = kind === 'nop' || kind === 'unsupported';
    const extra = kind === 'extension';
    const review = inactive ? { pc: 'N/A', ds: 'N/A' } : reviews.get(k) ??
        { pc: 'Unverified', ds: kind === 'known-partial' ? 'Partial' : 'Unverified' };
    if (!inactive && !extra) functional.push(review);
    const code = `\`${id}\``;
    const link = !extra && lines.has(id) ? `[${code}](src/game/scm_vm.cpp#L${lines.get(id)})` : code;
    return `| ${link} | \`${name}\` | ${review.pc} | ${review.ds} |` + (extra ? ` ${library} |` : '');
}

const notes = previous.slice(start, boundary).trim().replace(pattern, (_, id) => row(audit.get(key(stock.name, id))));
const counts = { dedicated: 0, 'known-partial': 0, fallback: 0, nop: 0, unsupported: 0, extension: 0 };
const lists = { dedicated: [], fallback: [], nop: [], unsupported: [] };
const extras = new Map(extensions.filter(e => e !== stock).map(e => [e.name, []]));
for (const [k, entry] of audit) {
    const { id, kind, library } = entry;
    ++counts[kind];
    if (tracked.has(k)) continue;
    if (kind === 'known-partial') {
        const cls = commands.get(id).class ?? '';
        const group = groups.find(g => g.classes.includes(cls)) ?? groups.at(-1);
        group.items.push(row(entry));
    } else if (kind === 'extension') extras.get(library).push(row(entry));
    else lists[kind].push(row(entry));
}
if (tracked.size !== extensions.reduce((sum, e) => sum + e.commands.length, 0))
    throw Error('Incomplete library inventory');

const count = (platform, value) => functional.filter(item => item[platform] === value).length;
const unique = new Set([...audit.values()].map(item => item.id)).size;
const output = [`# SCM opcode status by platform

All **${tracked.size} entries** from Sanny Builder ${meta.version} ([sa.json](sa.json)) are listed below. They use **${unique} distinct hexadecimal IDs**. The same ID can mean different things in different libraries.

| Library scope | Entries |
|---|---:|
| [Functional stock commands](#zone-queries) | ${functional.length} |
| [Stock no-ops](#stock-no-ops) | ${counts.nop} |
| [Unsupported stock commands](#unsupported-stock-commands) | ${counts.unsupported} |
| **Stock total** | **${commands.size}** |
| [Extension commands](#extensions) | ${counts.extension} |
| **All entries** | **${tracked.size}** |

## Platform progress

These counts cover the **${functional.length} functional stock commands**. PC refers to the SDL backend. A dedicated VM handler alone does not establish platform support. [Shared VM overview](#shared-vm-overview) tracks dispatch separately.

| Status | PC | NDS/DSi | Meaning |
|---|---:|---:|---|
| Done | ${count('pc', 'Done')} | ${count('ds', 'Done')} | Implemented for the platform's supported gameplay. Documented shortcuts still apply. |
| Partial | ${count('pc', 'Partial')} | ${count('ds', 'Partial')} | Some behaviour is missing or simplified, including placeholder handlers. |
| Open | ${count('pc', 'Open')} | ${count('ds', 'Open')} | The required platform behaviour is missing. |
| Unverified | ${count('pc', 'Unverified')} | ${count('ds', 'Unverified')} | Platform support has not been reviewed. |

Edit the platform cells as support changes. Run \`node tools/scm_partial_list.mjs --write\` to refresh the inventory and handler links. Use \`--check\` to verify it without writing. Stock no-ops and unsupported commands carry N/A on both platforms.

${notes}`];
const partial = groups.filter(g => g.items.length);
output.push(`## Shared VM overview

The [dispatch audit](tools/scm_coverage.mjs) classifies **${counts.dedicated} dedicated handlers**, **${counts['known-partial']} known partial handlers** and **${counts.fallback} functional fallbacks**. The topic sections above retain the existing reviews. [Additional dedicated handlers](#additional-dedicated-handlers) lists the remaining dedicated commands.

### Known partial handlers

| Category | Opcodes |
|---|---:|
${partial.map(g => `| [${g.title}](#${g.anchor}) | ${g.items.length} |`).join('\n')}
| **Total** | **${counts['known-partial']}** |`);
function table(title, items, columns = header) {
    if (items.length) output.push(title + '\n\n' + columns + '\n' + items.sort().join('\n'));
}
for (const g of partial) table(`<a id="${g.anchor}"></a>\n### ${g.title} (${g.items.length})`, g.items);
table('## Additional dedicated handlers', lists.dedicated);
table('## Functional fallbacks', lists.fallback);
table('## Stock no-ops', lists.nop);
table('## Unsupported stock commands', lists.unsupported);
output.push('## Extensions\n\nExtension commands are catalogued separately from the stock game. Their presence in sa.json does not imply runtime support.\n\n' +
    [...extras].map(([name, items], i) => `- [${name}](#extension-${i+1}) (${items.length})`).join('\n'));
let index = 0;
for (const [name, items] of extras)
    table(`<a id="extension-${++index}"></a>\n### ${name} (${items.length})`, items, extensionHeader);

const result = output.join('\n\n') + '\n';
if (process.argv[2] === '--write') {
    if (previous !== result) {
        const tmp = file + '.' + process.pid + '.tmp';
        writeFileSync(tmp, result, { flag: 'wx' });
        renameSync(tmp, file);
    }
} else if (process.argv[2] === '--check') {
    if (previous !== result) throw Error('Run node tools/scm_partial_list.mjs --write');
} else {
    process.stdout.write(result);
}
