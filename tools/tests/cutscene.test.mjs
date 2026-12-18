import assert from 'node:assert/strict';
import {existsSync} from 'node:fs';
import {mkdir, mkdtemp, readFile, writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join, resolve} from 'node:path';
import test from 'node:test';
import {sync} from '../assets.mjs';
import {convertLooseAssets} from '../../web/loose_assets.mjs';
import {Parameters} from '../../web/params.mjs';

const root = resolve(import.meta.dirname, '../..');
const wasm = existsSync(resolve(root, 'web/assets.mjs'));

function archive(entries) {
    const header = Buffer.alloc(2048);
    header.write('VER2');
    header.writeUInt32LE(entries.length, 4);
    const parts = [header];
    let sector = 1;
    for (const [i, [name, bytes]] of entries.entries()) {
        const count = Math.ceil(bytes.length / 2048);
        header.writeUInt32LE(sector, 8 + i * 32);
        header.writeUInt16LE(count, 12 + i * 32);
        header.writeUInt16LE(count, 14 + i * 32);
        header.write(name, 16 + i * 32);
        parts.push(Buffer.concat([bytes, Buffer.alloc(count * 2048 - bytes.length)]));
        sector += count;
    }
    return Buffer.concat(parts);
}

test('sync extracts selected entries from case-insensitive cutscene IMGs', {
    skip: !wasm
}, async () => {
    const work = await mkdtemp(join(tmpdir(), 'sanopendreas-cutscene-sync-test-'));
    const source = join(work, 'source'), output = join(work, 'game');
    await mkdir(join(source, 'ANIM'), {recursive: true});
    await mkdir(join(source, 'MODELS'), {recursive: true});
    await writeFile(join(source, 'ANIM/CUTS.IMG'), archive([
        ['PROLOG3.DAT', Buffer.from('camera')],
        ['OTHER.DAT', Buffer.from('other')]
    ]));
    await writeFile(join(source, 'MODELS/CUTSCENE.IMG'), archive([
        ['CSSTEW.DFF', Buffer.from('actor')]
    ]));
    await sync({source, output, sections: ['cutscene_files', 'cutscene_models']});
    assert.equal((await readFile(join(output, 'anim/cuts/prolog3.dat')))
        .subarray(0, 6).toString(), 'camera');
    assert.equal(existsSync(join(output, 'anim/cuts/other.dat')), false);
    assert.equal((await readFile(join(output, 'models/cutscene/csstew.dff')))
        .subarray(0, 5).toString(), 'actor');
});

test('selected cutscene data is packed without duplicate loose output', {
    skip: !wasm
}, async () => {
    const {default: createModule} = await import('../../web/assets.mjs');
    const module = await createModule();
    const manifest = {global: {texture_scale: 1, model_ratio: 1,
        audio_rate_scale: 1}, defaults: {texture: {}}, sections: {
        cutscene_models: {kind: 'files',
            src: ['models/cutscene/*.dat'], keep_paths: false,
            pack: 'models/cutscene.dspk'}
    }};
    const original = new Map([['models/cutscene/scene.dat',
        new Blob(['original'])]]);
    const outputs = await convertLooseAssets(module,
        new Parameters(manifest, original), original, []);
    const packed = outputs.find(entry => entry.path === 'models/cutscene.dspk');
    assert.ok(packed);
    const bytes = Buffer.from(await packed.file.arrayBuffer());
    assert.equal(bytes.subarray(0, 4).toString(), 'DSPK');
    assert.ok(bytes.includes(Buffer.from('original')));
    assert.equal(outputs.some(entry => entry.path === 'models/cutscene/scene.dat'), false);
});

test('Big Smoke packs every scene model and binds the flower animation', {
    skip: !existsSync(join(root, 'nitrofs/models/cutscene.dspk'))
}, async () => {
    const pack = await readFile(join(root, 'nitrofs/models/cutscene.dspk'));
    assert.equal(pack.toString('ascii', 0, 4), 'DSPK');
    const names = new Set();
    for (let i = 0; i < pack.readUInt32LE(8); ++i) {
        const start = pack.readUInt32LE(12) + pack.readUInt32LE(16 + i * 16 + 4);
        names.add(pack.toString('ascii', start, pack.indexOf(0, start)));
    }
    for (const scene of ['intro1a', 'intro1b']) {
        const path = join(root, 'nitrofs/anim/cuts', scene);
        const cut = await readFile(path + '.cut', 'ascii');
        const cast = cut.split(/^model\s*$/m)[1].split(/^end\s*$/m)[0].trim().split(/\r?\n/);
        const clips = await readFile(path + '.ifp');
        assert.equal(clips.toString('ascii', 0, 4), 'DANM');
        const offsets = new Map();
        for (let i = 0; i < clips.readUInt16LE(6); ++i) {
            const start = 32 + 32 * i;
            offsets.set(clips.toString('ascii', start, clips.indexOf(0, start)),
                clips.readUInt32LE(start + 24));
        }
        for (const row of cast) {
            const [, model, clip] = row.split(',').map(s => s.trim());
            assert.ok(offsets.has(clip), scene + ' missing clip ' + clip);
            if (model === 'csplay') continue;
            for (const ext of ['.dff', '.txd'])
                assert.ok(names.has(model + ext), scene + ' missing ' + model + ext);
        }
        if (scene === 'intro1b') {
            const flower = offsets.get('csflower');
            assert.ok(flower);
            assert.equal(clips.readUInt16LE(flower + 24), 2);
            // Untagged ANPK tracks must bind to the two flower nodes in order.
            let seq = flower + 28;
            for (const tag of [0, 1]) {
                assert.equal(clips.readInt16LE(seq + 24), tag);
                const stride = clips[seq + 26] ? 16 : 10;
                seq = (seq + 32 + stride * clips.readUInt16LE(seq + 28) + 3) & ~3;
            }
        }
    }
});
