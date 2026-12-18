import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {chmod, mkdir, mkdtemp, readFile, writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join, resolve} from 'node:path';
import test from 'node:test';
import {packageOriginal} from '../../web/package_original.mjs';
import {checkGameVersion, requiredFiles} from '../../web/folder.mjs';
import {ZipWriter} from '../../web/zip.mjs';

const root = resolve(import.meta.dirname, '../..');
const scripts = [['data/script/main.scm', 3079599], ['data/script/script.img', 581632]];
async function addScripts(game) {
    await mkdir(join(game, 'data/script'), {recursive: true});
    for (const [path, size] of scripts) await writeFile(join(game, path), Buffer.alloc(size));
}

test('native target profiles match the browser selector', async t => {
    const build = spawnSync('make', ['-j4', '-f', 'tools/portable/Makefile', 'build/harness'],
        {cwd: root, encoding: 'utf8'});
    if (build.error?.code === 'ENOENT') return t.skip('C compiler unavailable');
    assert.equal(build.status, 0, build.stderr);
    const list = spawnSync(join(root, 'build/harness'), ['list'],
        {cwd: root, encoding: 'utf8'});
    assert.equal(list.status, 0, list.stderr);
    assert.match(list.stdout, /linux: platform=pc variant=linux artifact=sanopendreas assets=original/);
    const generated = join(await mkdtemp(join(tmpdir(), 'profiles-')), 'profiles.json');
    const run = spawnSync(join(root, 'build/harness'), ['export-web', generated],
        {cwd: root, encoding: 'utf8'});
    assert.equal(run.status, 0, run.stderr);
    assert.equal(await readFile(generated, 'utf8'),
        await readFile(join(root, 'web/profiles.json'), 'utf8'));
    const unknown = spawnSync(join(root, 'build/harness'), ['assets', '../evil'],
        {cwd: root, encoding: 'utf8'});
    assert.notEqual(unknown.status, 0);
    const noZip = spawnSync(join(root, 'build/harness'), ['package', 'nds'],
        {cwd: root, encoding: 'utf8'});
    assert.notEqual(noZip.status, 0);
    const missing = spawnSync(join(root, 'build/harness'),
        ['assets', 'linux', '--source', join(root, 'does-not-exist')],
        {cwd: root, encoding: 'utf8'});
    assert.notEqual(missing.status, 0);
    const pcBuild = spawnSync(join(root, 'build/harness'),
        ['build', 'linux', '--source', join(root, 'does-not-exist')],
        {cwd: root, encoding: 'utf8'});
    assert.notEqual(pcBuild.status, 0);
    assert.match(pcBuild.stderr, /Missing original game file/);
    const shorthand = spawnSync(join(root, 'build/harness'),
        ['windows', '--source', join(root, 'does-not-exist')],
        {cwd: root, encoding: 'utf8'});
    assert.notEqual(shorthand.status, 0);
    assert.match(shorthand.stderr, /Missing original game file/);
});

test('future console profile is recognized but not exposed before its backend exists', async t => {
    const build = spawnSync('make', ['-j4', '-f', 'tools/portable/Makefile', 'build/harness'],
        {cwd: root, encoding: 'utf8'});
    if (build.error?.code === 'ENOENT') return t.skip('C compiler unavailable');
    assert.equal(build.status, 0, build.stderr);
    const temp = await mkdtemp(join(tmpdir(), 'future-target-'));
    await mkdir(join(temp, 'profiles'));
    await writeFile(join(temp, 'profiles/targets.txt'), 'psp\n');
    await writeFile(join(temp, 'profiles/psp.conf'),
        'platform=psp\nvariant=psp\nartifact=sanopendreas.pbp\nassets=convert\n' +
        'asset_rules=profiles/psp_assets.toml\npackage=none\n');
    const list = spawnSync(join(root, 'build/harness'), ['list'],
        {cwd: temp, encoding: 'utf8'});
    assert.equal(list.status, 0, list.stderr);
    assert.match(list.stdout, /psp: platform=psp variant=psp artifact=sanopendreas.pbp/);
    const artifact = spawnSync(join(root, 'build/harness'), ['build', 'psp'],
        {cwd: temp, encoding: 'utf8'});
    assert.notEqual(artifact.status, 0);
    assert.match(artifact.stderr, /psp backend is not implemented/);
    const web = join(temp, 'browser.json');
    const exportResult = spawnSync(join(root, 'build/harness'), ['export-web', web],
        {cwd: temp, encoding: 'utf8'});
    assert.equal(exportResult.status, 0, exportResult.stderr);
    assert.equal(await readFile(web, 'utf8'), '{\n}\n');
});

test('DS build passes isolated asset and ROM paths to Make', async t => {
    if (process.platform === 'win32') return t.skip('POSIX Make shim');
    const temp = await mkdtemp(join(tmpdir(), 'harness-layout-'));
    const game = join(temp, 'original game');
    await mkdir(join(game, 'models'), {recursive: true});
    await writeFile(join(game, 'models/gta3.img'), 'test');
    await addScripts(game);
    const bin = join(temp, 'bin');
    await mkdir(bin);
    const mock = join(bin, 'make');
    await writeFile(mock, '#!/bin/sh\nprintf "%s\\n" "$*" >> "$BUILD_LOG"\n');
    await chmod(mock, 0o755);
    const log = join(temp, 'commands.txt');
    for (const target of ['nds', 'dsi']) {
        const result = spawnSync(join(root, 'build/harness'),
            ['build', target, '--source', game], {cwd: root, encoding: 'utf8',
                env: {...process.env, BUILD_LOG: log, PATH: `${bin}:${process.env.PATH}`}});
        assert.equal(result.status, 0, result.stderr);
    }
    const calls = (await readFile(log, 'utf8')).trim().split('\n');
    assert.deepEqual(calls, [
        `SOURCE=${game} ASSET_OUT=build/nds/sanopendreas assets`,
        'ASSETS=0 ROM_OUT=build/nds/sanopendreas.nds build-sd-ds',
        `SOURCE=${game} ASSET_OUT=build/dsi/sanopendreas assets`,
        'ASSETS=0 ROM_OUT=build/dsi/sanopendreas.dsi build-sd-dsi'
    ]);
});

test('PC builds invoke the native backends without copying game assets', async t => {
    if (process.platform === 'win32') return t.skip('POSIX Make shim');
    const temp = await mkdtemp(join(tmpdir(), 'pc-build-layout-'));
    const game = join(temp, 'original game');
    await addScripts(game);
    for (const path of ['models/gta3.img', 'models/gta_int.img',
        'anim/anim.img', 'data/gta.dat', 'text/american.gxt']) {
        const full = join(game, path);
        await mkdir(join(full, '..'), {recursive: true});
        await writeFile(full, 'fixture');
    }
    const bin = join(temp, 'bin');
    await mkdir(bin);
    await writeFile(join(bin, process.platform === 'openbsd' ? 'gmake' : 'make'),
        '#!/bin/sh\nprintf "%s\\n" "$*" >> "$BUILD_LOG"\n');
    await chmod(join(bin, process.platform === 'openbsd' ? 'gmake' : 'make'), 0o755);
    const log = join(temp, 'commands.txt');
    const targets = ['linux', 'linux-x86-lowend', 'linux-aarch64-rpi', 'openbsd', 'windows'];
    for (const target of targets) {
        const result = spawnSync(join(root, 'build/harness'),
            ['build', target, '--source', game], {cwd: root, encoding: 'utf8',
                env: {...process.env, BUILD_LOG: log, PATH: `${bin}:${process.env.PATH}`}});
        assert.equal(result.status, 0, result.stderr);
    }
    const convert = `-j4 -f platform/pc/Makefile PC_SOURCE=${game} pc-assets\n`;
    const assets = spawnSync(join(root, 'build/harness'), ['assets', 'linux', '--source', game],
        {cwd: root, encoding: 'utf8', env: {...process.env, BUILD_LOG: log, PATH: `${bin}:${process.env.PATH}`}});
    assert.equal(assets.status, 0, assets.stderr);
    assert.equal(await readFile(log, 'utf8'), targets.map(target =>
        (target.startsWith('linux-') ? convert : '') +
        `-j4 -f platform/pc/Makefile ${target}\n`).join('') + convert);
});

test('only the PC 1.0 script layout passes browser and native preflight', async () => {
    const game = await mkdtemp(join(tmpdir(), 'sa-layout-'));
    const files = new Map(scripts.map(([name, size]) => [name, {size}]));
    checkGameVersion(files);
    await mkdir(join(game, 'models'));
    await writeFile(join(game, 'models/gta3.img'), 'fixture');
    for (const [name, size] of scripts) {
        await addScripts(game);
        files.set(name, {size: size + 1});
        assert.throws(() => checkGameVersion(files), /PC 1\.0/);
        files.set(name, {size});
        await writeFile(join(game, name), 'wrong layout');
        const run = spawnSync(join(root, 'build/harness'), ['assets', 'nds', '--source', game],
            {cwd: root, encoding: 'utf8'});
        assert.equal(run.status, 1);
        assert.match(run.stderr, /PC 1\.0/);
    }
});

test('PC packaging keeps original bytes and produces a readable ZIP64 archive', async t => {
    const files = [];
    for (const path of requiredFiles) {
        files.push({path, file: new Blob([path])});
    }
    for (const [path, size] of scripts) files.push({path, file: new Blob([Buffer.alloc(size)])});
    const sink = [];
    await packageOriginal({target: 'linux', files, destination: {
        write: async bytes => sink.push(Buffer.from(bytes)), close: async () => {}
    }});
    const zip = join(await mkdtemp(join(tmpdir(), 'sa-zip-')), 'assets.zip');
    await writeFile(zip, Buffer.concat(sink));
    const unzip = spawnSync('unzip', ['-t', zip], {encoding: 'utf8'});
    if (unzip.error?.code === 'ENOENT') return t.skip('unzip unavailable');
    assert.equal(unzip.status, 0, unzip.stdout + unzip.stderr);
    assert.match(unzip.stdout, /game\/models\/gta3.img/);
    assert.match(unzip.stdout, /README.txt/);
});

test('ZIP64 central directory stores offsets above 4 GiB', async () => {
    const chunks = [];
    const writer = new ZipWriter({
        write: async bytes => chunks.push(Buffer.from(bytes)),
        close: async () => {}
    }, {zip64: true});
    writer.offset = 0x100000000;
    await writer.add('large/offset.dat', Uint8Array.of(1));
    await writer.close();
    const data = Buffer.concat(chunks);
    const central = data.indexOf(Buffer.from([0x50, 0x4b, 0x01, 0x02]));
    const extra = central + 46 + 'large/offset.dat'.length;
    assert.equal(data.readBigUInt64LE(extra + 20), 0x100000000n);
    assert.ok(data.includes(Buffer.from([0x50, 0x4b, 0x06, 0x06])));
});
