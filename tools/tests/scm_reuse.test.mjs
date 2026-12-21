import test from 'node:test';
import assert from 'node:assert/strict';
import { handlers, hostMethods, classify } from '../scm_reuse.mjs';

test('dispatch groups share dependencies and retain individual lines', () => {
    const source = `int Vm::lookup() {
    if (m_host) {
        return m_host->getMoney();
    }
    return 0;
}
int Vm::stepThread(Thread& t,bool& traced) {
    auto read = [&]() {
        return lookup();
    };
    switch (op) {
    case 0x0010: // m_host->fake()
    case 0x0011: case 0x0012: {
        return read();
    }
    case 0x0013: return 0; /* m_host->fake() */
    case 0x0014:
        return m_host->other();
    default: return m_host->fallback();
    }
}`.replaceAll('\n    ', '\n\t');
    const cases = handlers(source);
    assert.equal(cases.size, 5);
    assert.equal(cases.get('0010').line, 12);
    assert.equal(cases.get('0012').line, 13);
    for (const id of ['0010','0011','0012']) assert.deepEqual(cases.get(id).calls, ['getMoney']);
    assert.equal(cases.get('0013').host, false);
    assert.deepEqual(cases.get('0014').calls, ['other']);
});

test('host scan respects class boundaries and multiline overrides', () => {
    const code = `struct Host {
    virtual int cash() const { return 0; }
    virtual void grant(int) {}
};
struct PC final : Host {
    int cash() const override { return 1; }
    // void grant(int) override {}
};
struct DS final : Host {
    void grant(
        int amount) override;
};`;
    assert.deepEqual([...hostMethods(code, 'struct Host {', true)], ['cash','grant']);
    assert.deepEqual([...hostMethods(code, 'struct PC final')], ['cash']);
    assert.deepEqual([...hostMethods(code, 'struct DS final')], ['grant']);
});

test('reviewed limitations take priority over matching method names', () => {
    const overrides = { pc: new Set(['grant']), ds: new Set(['grant','cash']) };
    const entry = { host: true, calls: ['grant'] };
    const review = { pc: 'Unverified', ds: 'Done' };
    assert.equal(classify('dedicated', review, entry, overrides), 'PORTABLE');
    entry.calls.push('cash');
    assert.equal(classify('dedicated', review, entry, overrides), 'ADAPTER');
    review.pc = 'Partial';
    assert.equal(classify('dedicated', review, entry, overrides), 'PARTIAL');
    review.pc = 'Done';
    assert.equal(classify('dedicated', review, entry, overrides), 'SHARED');
    assert.equal(classify('known-partial', review, entry, overrides), 'PARTIAL');
    assert.equal(classify('fallback', review, entry, overrides), 'MISSING');
});
