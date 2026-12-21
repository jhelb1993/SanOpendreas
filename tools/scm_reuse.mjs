// Static inventory for the project's C++ dispatch layout. Keep newlines for source links.
function clean(source) {
    return source.replace(/\/\/[^\n]*|\/\*[\s\S]*?\*\/|"(?:\\.|[^"\\])*"/g,
        text => text.replace(/[^\n]/g, ' '));
}

export function hostMethods(source, declaration, base = false) {
    const code = clean(source);
    const start = code.indexOf(declaration);
    const end = code.indexOf('\n};', start);
    if (start < 0 || end < 0) throw Error('Cannot locate ' + declaration);
    const pattern = base ? /\bvirtual\s+[^{};()]*?\b(\w+)\s*\(/g :
        /\b(\w+)\s*\([^{};()]*\)\s*(?:const\s*)?override\b/g;
    const methods = new Set([...code.slice(start, end).matchAll(pattern)].map(m => m[1]));
    if (!methods.size) throw Error('No methods in ' + declaration);
    return methods;
}

export function handlers(source) {
    const code = clean(source);
    const start = code.indexOf('int Vm::stepThread(');
    const dispatch = code.indexOf('\n\tswitch (op)', start);
    const end = code.indexOf('\n\tdefault:', dispatch);
    if (start < 0 || dispatch < 0 || end < 0) throw Error('Cannot locate VM dispatch');

    // Follow named Vm methods and local lambdas. Overloads contribute a union.
    const helpers = new Map();
    function remember(name, body) {
        helpers.set(name, (helpers.get(name) ?? '') + '\n' + body);
    }
    for (const m of code.matchAll(/^\w[^;{}\n]*?\bVm::(\w+)\([^;{}]*\)[^{;]*\{([^{}\n]*\}|.*?^\})/gms)) {
        if (m[1] !== 'stepThread') remember(m[1], m[2]);
    }
    for (const m of code.slice(start, dispatch).matchAll(/^\tauto (\w+)\s*=\s*\[.*?^\t\};/gms))
        remember(m[1], m[0]);

    const result = new Map();
    let pending = [], body = '';
    function flush() {
        if (!pending.length || !body.replace(/[\s{]/g, '')) return;
        const visited = new Set(), calls = new Set();
        let host = false;
        function scan(text) {
            if (/\bm_host\b/.test(text)) host = true;
            for (const m of text.matchAll(/\bm_host\s*->\s*(\w+)\s*\(/g)) calls.add(m[1]);
            for (const [, name] of text.matchAll(/(?<![.>\w])([a-zA-Z_]\w*)\s*\(/g)) {
                if (helpers.has(name) && !visited.has(name)) {
                    visited.add(name);
                    scan(helpers.get(name));
                }
            }
        }
        scan(body);
        for (const [id, line] of pending) {
            if (result.has(id)) throw Error('Duplicate dispatch case ' + id);
            result.set(id, { line, host, calls: [...calls].sort() });
        }
        pending = [];
        body = '';
    }
    let n = code.slice(0, dispatch).split('\n').length;
    for (let line of code.slice(dispatch, end).split('\n')) {
        if (line.startsWith('\tcase ')) {
            flush();
            line = line.replace(/case\s+0x([\da-f]{4})\s*:/gi, (_, id) => {
                pending.push([id.toUpperCase(), n]);
                return '';
            });
        }
        if (pending.length) body += line + '\n';
        ++n;
    }
    flush();
    return result;
}

export function classify(kind, { pc, ds }, handler, overrides) {
    if (kind === 'fallback' || pc === 'Open' || ds === 'Open' || !handler) return 'MISSING';
    if (kind === 'known-partial' || pc === 'Partial' || ds === 'Partial') return 'PARTIAL';
    if (pc === 'Done' && ds === 'Done') return 'SHARED';
    if (handler.host && (!handler.calls.length ||
        handler.calls.some(name => !overrides.pc.has(name) || !overrides.ds.has(name)))) return 'ADAPTER';
    return 'PORTABLE';
}
