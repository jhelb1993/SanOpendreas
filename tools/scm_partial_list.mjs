// Run from the repository root after dispatch or coverage edits.
// node tools/scm_partial_list.mjs --write
import { hostReview } from './scm_host_review.mjs';
import { gameplay } from './scm_gameplay.mjs';
import { handlers, hostMethods, classify } from './scm_reuse.mjs';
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
const cases = handlers(source);
const contract = hostMethods(readFileSync('src/game/scm_vm.h', 'utf8'), 'struct Host {', true);
const overrides = {
    pc: hostMethods(readFileSync('platform/pc/scm_vehicle.cpp', 'utf8'), 'struct VehicleHost final'),
    ds: hostMethods(readFileSync('src/game/scm_host.cpp', 'utf8'), 'class DsHost final'),
};
const reuse = { SHARED: 0, PORTABLE: 0, ADAPTER: 0, PARTIAL: 0, MISSING: 0 };
const details = [];
const adapters = new Map(groups.map(g => [g.title, []]));

const tsv = execFileSync(process.execPath, ['tools/scm_coverage.mjs'], { encoding: 'utf8' });
// Platform reviews and the original topic notes live in the Markdown file.
// IDs are only unique within a library (e.g. CLEO+ and NewOpcodes overlap).
const file = 'TODO_OPCODES.md';
const previous = readFileSync(file, 'utf8');
const start = previous.indexOf('## Zone queries');
const boundary = previous.indexOf('## Shared VM overview');
if (start < 0 || boundary <= start) throw Error('Missing platform tables or VM overview');
const inactiveHeader = '| Opcode | Command | PC | NDS/DSi |\n|---|---|---|---|';
const header = '| Opcode | Command | PC | NDS/DSi | Reuse | PSP needs |\n|---|---|---|---|---|---|';
const extensionHeader = '| Opcode | Command | PC | NDS/DSi | Library |\n|---|---|---|---|---|';
const key = (library, id) => library + '/' + id;
const audit = new Map();
for (const line of tsv.trimEnd().split('\n').slice(1)) {
    const [library, id, name, kind] = line.split('\t');
    const k = key(library, id);
    if (audit.has(k)) throw Error('Duplicate library entry ' + k);
    audit.set(k, { id, name, kind, library });
}
const pattern = /^\| (?:\[)?`([0-9A-F]{4})`(?:\]\([^)]+\))? \| `[^`]+` \| (Done|Partial|Open|Unverified|N\/A) \| (Done|Partial|Open|Unverified|N\/A) \|(?: (?:SHARED|PORTABLE|ADAPTER|PARTIAL|MISSING) \| VM(?: \+ host)? \|| ([^|\n]+) \|)?$/gm;
const reviews = new Map();
for (const [, id, pc, ds, library = stock.name] of previous.matchAll(pattern)) {
    const k = key(library, id);
    if (reviews.has(k) || !audit.has(k)) throw Error('Invalid or duplicate opcode ' + k);
    reviews.set(k, { pc, ds });
}
if (reviews.size !== previous.split('\n').filter(line => /^\| \[?`/.test(line)).length)
    throw Error('Invalid opcode table row');

// Keep the reviewed set independent of the binary. A missing fixture or
// accidental extra opcode must fail verification before any file is written.
const coreRanges = `0000-0002 0004-003C 0042-0046 004D-004E 0050-0051 0058-0099 00D6
01BD 01FB 0208-0209 02F6-02F7 03A4 0425 042D 04A3-04A4 04AE-04B7 0509-050A
059D-059E 05A4 05A9-05AA 05AD-05AE 0604 0656 06D1-06D2 0844-0847 0871-0872
08B4-08C5 08F9-08FA 098B-098C 09A9 09BD-09BE 0A4E`;
const mode = process.argv[2];
if (mode === '--check-core' || mode === '--write-core') {
    const expected = [];
    for (const range of coreRanges.split(/\s+/)) {
        const [first, last = first] = range.split('-').map(x => parseInt(x, 16));
        for (let n = first; n <= last; ++n) expected.push(n.toString(16).toUpperCase().padStart(4, '0'));
    }
    const actual = execFileSync('build/scm-core-test', [], {
        encoding: 'utf8', stdio: ['ignore', 'pipe', 'inherit']
    }).trim().split(/\s+/);
    if (actual.join(' ') !== expected.join(' ')) {
        const missing = expected.filter(id => !actual.includes(id));
        const extra = actual.filter(id => !expected.includes(id));
        throw Error(`SCM core coverage changed. Missing [${missing}], extra [${extra}]. Check ID order and duplicates.`);
    }
    for (const id of actual) {
        const k = key(stock.name, id);
        const review = reviews.get(k);
        const handler = cases.get(id);
        if (!handler || handler.host || audit.get(k)?.kind !== 'dedicated' ||
            !review || !['Unverified', 'Done'].includes(review.pc))
            throw Error('Manual platform review required for ' + id);
        if (mode === '--check-core' && review.pc !== 'Done')
            throw Error('Missing PC evidence for ' + id + '. Run make scm-review-core after review.');
        review.pc = 'Done';
    }
}

// Keep the behavioural review separate from the execution trace. A
// dispatched command can still lack a renderer, frontend or gameplay hook.
function checkReview(name, groups, binary, args, prefix, env = {}) {
    const reviewed = new Set();
    const write = mode === '--write-' + name;
    const check = write || mode === '--check-' + name;
    const executed = check ? new Set(execFileSync(binary, args, {
        encoding: 'utf8', env: { ...process.env, ...env }
    }).split('\n').filter(line => line.startsWith(prefix)).map(line => line.slice(prefix.length))) : null;
    for (const [status, ids, , expectedKind = 'dedicated'] of groups) {
        if (expectedKind !== 'dedicated' && !(name === 'host' && expectedKind === 'known-partial'))
            throw Error('Invalid review kind ' + expectedKind);
        for (const id of ids.split(' ')) {
            const k = key(stock.name, id);
            const entry = reviews.get(k);
            if (reviewed.has(id) || !entry || audit.get(k)?.kind !== expectedKind ||
                !['Done', 'Partial'].includes(status)) throw Error('Invalid ' + name + ' review ' + id);
            reviewed.add(id);
            if (executed && !executed.has(id)) throw Error('No fixture executed ' + id);
            if (write && entry.pc === 'Unverified') entry.pc = status;
            if (entry.pc !== status) throw Error('Conflicting PC ' + name + ' review ' + id);
        }
    }
    if (check) console.error('Executed all ' + reviewed.size + ' reviewed ' + name + ' commands');
    return reviewed;
}
const reviewed = checkReview('gameplay', gameplay, 'build/scm-gameplay-test', ['--review'], 'EXEC ');
const hostIds = checkReview('host', hostReview, 'build/linux/pc_walk_test', ['game'], 'HOST ', {
    SDL_AUDIODRIVER: 'dummy', PC_TEST_DRIVE: '1', PC_TEST_RULES: '1', PC_TEST_HOST_PORT: '1'
});
// These VM-only commands depend on live movement, tag progress, damage events or fire
// propagation exercised by the PC host fixture.
const hostState = new Set(['0297', '0298', '0330', '03FD', '052C', '055D', '0702', '0703', '07A6', '0806', '0828', '08E1', '0986', '098A']);
for (const id of hostIds) {
    const handler = cases.get(id);
    if (reviewed.has(id) || !handler || (!handler.host && !hostState.has(id)))
        throw Error('Invalid host review ' + id);
}

const tracked = new Set();
const functional = [];
const remaining = { vm: 0, host: 0, adapter: 0, partial: 0, missing: 0 };
// Prioritize observable gameplay dependencies, independently of dispatch
// coverage. Narrow command families take precedence over the class default.
const priorities = [
    ['P1', 'Combat, damage and deaths', 'KillFrenzy Weapon ScriptFire'],
    ['P1', 'Player input and recovery', 'Player Pad Mouse Restart'],
    ['P1', 'Pedestrians and AI tasks', 'Char Task Group Attractor DecisionMaker DecisionMakerChar DecisionMakerGroup Gang'],
    ['P1', 'Vehicles and traffic', 'Car CarGenerator Garage'],
    ['P1', 'Mission flow and streaming', 'Mission Script StreamedScript Streaming Skip'],
    ['P2', 'World, paths and objects', 'World Path Zone Object Clock Weather'],
    ['P2', 'Pickups, shops and progression', 'Pickup Shopping Stat Game'],
    ['P2', 'Special vehicles', 'Plane Heli Rc Crane Train Boat Trailer'],
    ['P2', 'Camera, prompts and navigation', 'Camera Text Hud User3DMarker Blip Sphere Checkpoint'],
    ['P3', 'Audio and cutscenes', 'Audio Conversation Cutscene'],
    ['P3', 'Visual effects and textures', 'Fx Particle Searchlight Txd'],
    ['P3', 'Utilities and credits', 'Debugger Credits Math'],
].map(([rank, title, types]) => ({rank, title, types: types.split(' '), rows: []}));
function prioritize(id, name, needs) {
    // Sanny Builder puts several unrelated gameplay services under Game.
    let cls = commands.get(id).class;
    if (name.includes('FX_SYSTEM')) cls = 'Fx';
    else if (name.includes('CUTSCENE') && !cls) cls = 'Skip';
    else if (cls === 'Game') {
        if (/RESURRECTION|ARREST|JOYPAD|PLAYER_PLAYER/.test(name)) cls = 'Player';
        else if (/POPULATION|INTERIOR_PEDS|RIOTS/.test(name)) cls = 'Char';
        else if (/RANDOM_CAR|TAXIS/.test(name)) cls = 'Car';
        else if (/TRAIN|PLANE|SAM_SITE/.test(name)) cls = 'Plane';
        else if (/MARKERS|BLIPS|VISION|WIDESCREEN/.test(name)) cls = 'Hud';
        else if (/OBJECT_BRAINS|INTERIOR_ACTIVE/.test(name)) cls = 'World';
        else if (/FIRE_GENERATIONS/.test(name)) cls = 'ScriptFire';
    }
    const combat = /(?:^|_)(?:DAMAGED|DAMAGE|DEAD|DIE|DEATH|KILLED|SHOT|SHOOTING|GUNSHOT|BULLETPROOF|PROOFS|WEAPON|WEAPONS|KILL|EXPLODE)(?:_|$)/;
    const match = !['Fx','Blip','Cutscene','Restart'].includes(cls) && !name.includes('CUTSCENE') && combat.test(name)
        ? priorities[0] : priorities.find(g => g.types.includes(cls));
    if (!match) throw Error('Missing gameplay priority for ' + id);
    match.rows.push({id, name, needs});
}
function row(entry) {
    const { id, name, kind, library } = entry;
    const k = key(library, id);
    if (tracked.has(k)) throw Error('Duplicate opcode ' + k);
    tracked.add(k);
    const inactive = kind === 'nop' || kind === 'unsupported';
    const extra = kind === 'extension';
    const review = inactive ? { pc: 'N/A', ds: 'N/A' } : reviews.get(k) ??
        { pc: 'Unverified', ds: kind === 'known-partial' ? 'Partial' : 'Unverified' };
    const handler = cases.get(id);
    let suffix = extra ? ` ${library} |` : '';
    if (!inactive && !extra) {
        functional.push(review);
        const category = classify(kind, review, handler, overrides);
        ++reuse[category];
        if (review.pc === 'Unverified') {
            if (category === 'PORTABLE') ++remaining[handler.host ? 'host' : 'vm'];
            else ++remaining[category.toLowerCase()];
        }
        const needs = handler?.host ? 'VM + host' : 'VM';
        suffix = ` ${category} | ${needs} |`;
        if (review.pc === 'Unverified' && category === 'PARTIAL') prioritize(id, name, needs);
        const calls = handler?.calls ?? [];
        const missing = side => calls.filter(name => contract.has(name) && !overrides[side].has(name)).join(',');
        if (review.pc === 'Unverified' && category === 'ADAPTER') {
            const cls = commands.get(id).class ?? '';
            const group = groups.find(g => g.classes.includes(cls)) ?? groups.at(-1);
            adapters.get(group.title).push({ id, name, inherited: missing('pc'), calls });
        }
        details.push([id, name, category, review.pc, review.ds, needs, calls.join(','), missing('pc'), missing('ds')].join('\t'));
    }
    const code = `\`${id}\``;
    const link = !extra && handler ? `[${code}](src/game/scm_vm.cpp#L${handler.line})` : code;
    return `| ${link} | \`${name}\` | ${review.pc} | ${review.ds} |` + suffix;
}

const notes = previous.slice(start, boundary).trim().replaceAll(inactiveHeader, header).replace(pattern, (_, id) => row(audit.get(key(stock.name, id))));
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

for (const group of priorities) group.rows.sort((a,b) => a.id.localeCompare(b.id));
if (priorities.reduce((sum, g) => sum + g.rows.length, 0) !== remaining.partial)
    throw Error('Incomplete PC gameplay priorities');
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

### Automated PC verification

Run \`make -j4 scm-verify\` to execute [the core bytecode tests](tools/tests/scm_core.cpp) without game assets. These tests check the shared VM on Linux. They leave DS hardware and host-dependent behaviours for separate review. After reviewing new cases, \`make -j4 scm-review-core\` can promote matching unverified PC entries. The expected stock IDs are listed below.

\`\`\`text
${coreRanges}
\`\`\`

### Gameplay verification

Run \`make -j4 scm-verify-gameplay\` with the original game files in \`game/\`. This checks that the VM fixtures execute all ${reviewed.size} reviewed commands. The PC ratings also account for the gameplay code that uses their results. Run the Linux walk test with \`PC_TEST_DRIVE=1 PC_TEST_RULES=1 PC_TEST_SCM_MENU=1\` for the HUD pixel checks.

| PC | Stock IDs | Behaviour and limitations |
|---|---|---|
${gameplay.map(([status, ids, note]) => `| ${status} | ${ids} | ${note} |`).join('\n')}

### Host verification

Run \`make -j4 scm-verify-host\` on Linux with a graphics context and game files in \`game/\`. The walk test executes ${hostIds.size} stock commands against the PC gameplay host. These ratings do not change NDS/DSi coverage.

| PC | Stock IDs | Behaviour and limitations |
|---|---|---|
${hostReview.map(([status, ids, note]) => `| ${status} | ${ids} | ${note} |`).join('\n')}

### Remaining PC reviews

| Review path | Unverified commands |
|---|---:|
| VM with no detected host dependency | ${remaining.vm} |
| VM with matching host methods | ${remaining.host} |
| Host adapter review | ${remaining.adapter} |
| Known partial behaviour on at least one platform | ${remaining.partial} |
| Missing implementation | ${remaining.missing} |

These categories follow the [reuse rules](#reusing-stock-commands). Run \`node tools/scm_partial_list.mjs --audit\` for individual IDs and host calls.

### PC gameplay priorities

These ${remaining.partial} unverified commands have a known limitation on at least one platform. P1 covers direct player interaction and mission flow, P2 covers world systems and progression, and P3 covers presentation and utilities. This is a suggested review order based on behaviour, not measured usage. Run \`node tools/scm_partial_list.mjs --priorities\` for the command names and dependencies.

| Priority | Gameplay area | Remaining | Stock IDs |
|---|---|---:|---|
${priorities.filter(g => g.rows.length).map(g => `| ${g.rank} | ${g.title} | ${g.rows.length} | ${g.rows.map(r => r.id).join(' ')} |`).join('\n')}

### PC adapter review by service

Run \`node tools/scm_partial_list.mjs --adapters\` for a TSV grouped by Sanny Builder class. The inherited column counts commands that may reach a virtual method without a PC override. Other cases include shared helpers, direct field access and DS-only differences. A shared dispatch branch can mention methods that only some commands use.

| Service | Inherited PC methods | Other cases | Total |
|---|---:|---:|---:|
${[...adapters].filter(([, rows]) => rows.length).map(([title, rows]) => {
    const inherited = rows.filter(row => row.inherited).length;
    return `| ${title} | ${inherited} | ${rows.length - inherited} | ${rows.length} |`;
}).join('\n') || '| No remaining candidates | 0 | 0 | 0 |'}

## Reusing stock commands

The first matching rule wins. These estimates guide review and never change the platform ratings.

| Reuse | Commands | Evidence |
|---|---:|---|
| MISSING | ${reuse.MISSING} | Fallback, missing dispatch case or an Open platform review. |
| PARTIAL | ${reuse.PARTIAL} | Known shortcut in the VM or a Partial platform review. |
| SHARED | ${reuse.SHARED} | Both hosts reviewed as Done for the shared handler. |
| ADAPTER | ${reuse.ADAPTER} | Host access without a named call or a call without matching overrides on both hosts. |
| PORTABLE | ${reuse.PORTABLE} | Remaining candidates for reuse, pending platform review. |

PSP has no SCM runtime yet. Every row needs the VM. A + host flag indicates detected host access.
Run \`node tools/scm_partial_list.mjs --audit\` for a TSV of calls and virtual methods without explicit overrides.
The scan follows named VM helpers and local dispatch lambdas. It can miss indirect calls, include inactive build branches
or group multiple paths together. Inherited defaults can be valid. Verify behaviour with scripts before changing reviews.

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
table('## Stock no-ops', lists.nop, inactiveHeader);
table('## Unsupported stock commands', lists.unsupported, inactiveHeader);
output.push('## Extensions\n\nExtension commands are catalogued separately from the stock game. Their presence in sa.json does not imply runtime support.\n\n' +
    [...extras].map(([name, items], i) => `- [${name}](#extension-${i+1}) (${items.length})`).join('\n'));
let index = 0;
for (const [name, items] of extras)
    table(`<a id="extension-${++index}"></a>\n### ${name} (${items.length})`, items, extensionHeader);

const result = output.join('\n\n') + '\n';
if (mode === '--priorities') {
    console.log('Priority\tGameplay area\tOpcode\tCommand\tPSP needs');
    for (const {rank, title, rows} of priorities)
        for (const {id, name, needs} of rows) console.log([rank, title, id, name, needs].join('\t'));
} else if (mode === '--adapters') {
    console.log('Service\tOpcode\tCommand\tPC inherited\tHost calls');
    for (const [service, rows] of adapters) {
        for (const { id, name, inherited, calls } of rows)
            console.log([service, id, name, inherited, calls.join(',')].join('\t'));
    }
} else if (mode === '--audit') {
    console.log(['Opcode', 'Command', 'Reuse', 'PC', 'NDS/DSi', 'PSP needs', 'Host calls', 'PC inherited', 'DS inherited'].join('\t'));
    console.log(details.sort().join('\n'));
} else if (mode === '--write' || mode === '--write-core' || mode === '--write-gameplay' || mode === '--write-host') {
    if (previous !== result) {
        const tmp = file + '.' + process.pid + '.tmp';
        writeFileSync(tmp, result, { flag: 'wx' });
        renameSync(tmp, file);
    }
} else if (mode === '--check' || mode === '--check-core' || mode === '--check-gameplay' || mode === '--check-host') {
    if (previous !== result) throw Error('Run node tools/scm_partial_list.mjs --write');
} else {
    process.stdout.write(result);
}
