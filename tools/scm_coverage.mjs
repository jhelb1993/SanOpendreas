// Compare the VM dispatch and optional startup audit with a local Sanny Builder library.
// node tools/scm_coverage.mjs [sa.json] [audit.log] > coverage.tsv
import { readFileSync } from 'node:fs';

const [library = 'sa.json', audit] = process.argv.slice(2);
const { meta, extensions } = JSON.parse(readFileSync(library, 'utf8'));
const stock = extensions.find(e => e.name === 'default');
const read = file => readFileSync(new URL('../src/game/' + file, import.meta.url), 'utf8');
const source = read('scm_vm.cpp');
const dispatch = source.slice(source.indexOf('int Vm::stepThread('), source.indexOf('// Complete GTA SA stock'));
// Only the outer switch in Vm::stepThread dispatches commands.
const handlers = new Set();
for (const line of dispatch.split('\n')) {
    if (!line.startsWith('\tcase ')) continue;
    for (const [, id] of line.split('//')[0].matchAll(/case\s+0x([\da-f]{4})\s*:/gi))
        handlers.add(id.toUpperCase());
}
const table = read('scm_opcodes_table.inc').split('= {')[1].match(/0x[\da-f]{4}/gi).map(Number);
const hits = new Map();
if (audit) {
    const log = readFileSync(audit, 'utf8');
    if (!/^main=1 missions=.* unavailable=0 faulted=0 /m.test(log)) throw Error('Incomplete or failed --audit');
    for (const [, id, entries, calls] of log.matchAll(/^fallback (\w+) entries=(\d+) calls=(\d+)$/gm))
        hits.set(id, [+entries, +calls]);
}

// A case label proves dispatch only. Some dedicated handlers still skip work or approximate effects.
const partial = new Set(('01EA 0430 05CF 0676 068B 072B 072D 072E 0298 0806 06AC 092E 0297 035D 0321 0332 07A7 087E 08A3 0946 0957 096A 09B5 09C4 09E6 0325 0326 046E 048A 04D5 04D6 04DB 0715 02E2 0501 054A 0635 0668 07DD 07FE 081A 02D3 02DB 0323 06DE 0981 09CF 0A06 0A07 0A45 015D 018C 032A 03FD 051E 052C 0834 0855 08B1 08B2 08FD 099C 09EC 09EF 0A26 0790 075E 0760 0783 08D4 08D6 08D8 08DB 08EE 08EF 0964 09DB 0A22 0A23 0179 023B 04E7 05A1 05A2 05A3 06E2 070B 07C9 0866 0897 0984 09A0 09A1 09A2 070A 0788 078B 0796 0797 0798 079D 079E 07F9 07FA 08A5 0916 01F3 04D0 04D1 04DF 06C0 06CA 0743 0780 07A9 0853 0858 0861 0941 0A02 0683 0684 0939 0893 06B1 06B4 06B5 06B6 06B7 06BF 06C1 00AF 06E1 04BD 04C0 072C 08C6 06E5 06E6 06E7 06E8 06E9 06EA 06EB 096B 096C 03AF 0606 07E4 038A 0923 0506 0771 078A 04A2 0726 08E6 0293 0703 0702 0912 0937 09FD 0989 0A2D 041D 0924 0A2F 09AD 02C0 0994 06D8 06DC 06DD 034F 0337 01C5 060F 06A8 07B3 042B 0840 04E0 06ED 02A7 0350 0961 0466 0714 073B 0A1C 097A 097B 09F1 09F7 02CF 0828 0980 0986 064B 064C 064E 064F 0650 0776 0777 0778 0376 0561 02DD 073F 06AE 06AD 0749 074A 07E6 0707 0491 06C8 06CF 0363 0827 08E8 087B 0784 08F7 0793 0794 070D 0154 0583 0A13 08CA 04F8 0814 061D 061E 0621 0642 0680 074C 0884 0928 0929 07D3 0517 0518 0958 0959 095A 02E1 04A5 04A6 048C 09DA 0168 08FB 0904 0161 0167 075B 09A6 0488 07DE 09B2 0A01 081F 0820 0A17 0397 09D4 02CA 0338 0674 06D7 039C 04D8 03AB 07F0 08FF 0875 031D 031E 051A 051B 051C 051D 0547 072F 02BF 05F1 05F2 05F3 05F4 00A8 048B 0423 095E 021B 0299 02B9 02FA 0360 0361 03B0 03B1 0970 0974 08DD 08DE 09FF 03BF 0741 09C3 0574 0575 0587 0588 04F0 04F1 0494 020D 0495 03EE 04AD 0965 08D0 0464 04F4 06A7 0887 06A5 05BB 0673 0A1A 0818 05BC 04EB 0597 0762 05BE 05BF 05C0 0655 06A9 0677 0729 0688 0A1D 05C9 05D2 05DD 0622 04D7 09A4 09AA 0A18 0A3C 089B 09F5 0489 0A09 094D 094E 094F 08F8 09EE 059C 0890 076F 01E4 036D 02FD 0513 0158 0159 0679 067A 067B 067C 067D 067E 0944 0A25 015F 0160 015A 0920 0936 0922 034D 034E 0681 0682 069A 069B 01C4 0381 038C 0382 0392 04D9 04DA 07F7 09CA 0366 0716 0453 00AD 00AE 06D0 0975 0526 09F6 03ED 01E7 01E8 022A 022B 091D 091E 038D 038E 038F 0390 03E3 05EB 0705 085E 06FD 0706 099B 0519 07C0 0860 08AD 098E 09B4 094C 08F5 08F6 06F0 087F 0956 09DD 0864 0940 0A20 0A31 07CB 062F 0630 0631 07B4 08F4 0746 0747 07E8 077A 077B 077C 0245 041E 07A1 07E0 0852 08AF 09D2 0A0B 01EB 03DE 03C7 02AB 02AC 02A9 02AA 03F4 03F5 053F 0446 0568 039E 0003 033E 033F 0341 0343 0344 0345 0348 0349 03D5 03E0 03F0 045A 045B 060D 07FC 081C 05CB 0560 0129 036A 072A 02C2 05D1 00A7 020A 038B 04E4 03CB 0618 07A0 05F5 05DE 0638 05BA 05B9 0603 05D3 0639 06BA 062E 03CF 03D0 ' +
    '03D2 03D1 040D 0914 01F7 0619 0395 03EF 0879 0997 042C 030D 02ED 0244 030C 0318 ' +
    '018B 06D5 060A 060B 07E5 065C 09F2 0708 0709 0605 0812 0611 0612 0613 0614 061A 0393 070C 08CB 08D1 08F0 093D 0952 0953 0954 075A 0836 07B1 0804 0822 0829 088A 050E 05A7 0723 0815 08D2 0906 0907 0908 0909 0669 066A 066B 066C 066D 066E 0883 095C 09E5 024F 016F 03A1 01EC 06BE 0731 077D 07DA 07DB 088C 099A 02C1 03D3 04D3 06F8 05D6 05D7 05D8 06BB 07E7 0754 0755 0817 05D9 05DA 05DB 05DC 0633 0648 0751 0772 0850 0859 09F4 0A2E 0327 053E 073E 09C0 0763 03C5 0810 07FF 07F5 0803 09FE 0572 09E9 081D 07EE 0216 088B 0A11 0A12 00C2 02CB 02CC 0364 0480 06BD 09ED 04C5 0833 0A1E 03E7 074B 07BF 0888 08A8 08DC 09A3 0A2C 0A40 0A41 06FF 0819 083C 083D 083E 0889 089F 08C7 0966 0972 03A2 03BA 0477 06C7 0704 07D5 07F8 0987 09C9 09CB 05C1 05C2 05C7 06B0 0823 0947 09AB 09D5 09D6 0A1B 074F 080E 07BC 0978 08A0 091C 09C5 0A0A 0977 0A46 03A3 03FE 078F 07CD 07E1 0816 0856 085B 087D 09BC 0217 02FF 0302 0303 0308 0384 09C1 0A08 04FC 058C 07A6 07F1 07F2 0843 08E1 08E2 08F1 04D2 070F 0710 0742 0745 091F 0594 08A4 098D 0988 046D 087A 08AC 08B3 08E5 08EA 090C 090D 0983 0A03 00E2 0454 0463 05A0 0960 0A48 0A4B 07C7 05A5 045C 0595 0424 0418 0434 04F9 04FA 0654 0971 09B8 09D7 0950 09AF 09E0 0A35 075D 08C8 0428 04B9 084D 085A 0878 095D 09BF 0867 0996 04E3 06E4 074E 0770 093B 0982 09A7 09B6 0339 03B6 07DF 080A 088D 0905 09FC 00C3 00C4 015B 0445 0460 0A4A 06DF 06E0 06F1 06F2 06F3 06FA 09C7 09EB 0A28 0114 017B 04B8 0563 0A27 020C 0565 0948 0356 08EB 0876 0985 0A3E 089E 0942 02D6 0433 0564 0727 07BB 0830 08F3 0A21 0A24 0634 0637 0667 0672 06C2 06E3 0713 074D 07A3 07A5 070E 0724 08A2 0841 084E 08F2 07A8 09E4 0A3A 01F9 0237 0503 098A 099F 09A8 0A3D 0A43 0541 058A 06BC 09D9 09F8').split(' '));
const counts = { fallback: 0 };
const rows = [];
for (const ext of extensions) {
    for (const command of ext.commands) {
        const { id, name, attrs = {}, input = [], output = [] } = command;
        const word = table[parseInt(id, 16)];
        const variadic = input.some(p => p.type === 'arguments');
        const isStock = ext === stock;
        const [entries, calls] = isStock && audit ? hits.get(id) ?? [0, 0] : ['', ''];
        const status = !isStock ? 'extension' : attrs.is_unsupported ? 'unsupported' : attrs.is_nop ? 'nop'
            : !handlers.has(id) ? 'fallback' : partial.has(id) ? 'known-partial' : 'dedicated';
        if (isStock) {
            if (word === undefined || (word & 31) !== command.num_params - Number(variadic)
                || (word >> 5 & 15) !== output.length || Boolean(word & 2048) !== variadic
                || Boolean(word & 512) !== Boolean(attrs.is_condition)) {
                console.error('Metadata mismatch', id, name);
                process.exitCode = 1;
            }
            if (calls && handlers.has(id)) throw Error('Stale audit or unexpected fallback for ' + id);
            hits.delete(id);
        }
        counts[status] = (counts[status] ?? 0) + 1;
        rows.push([ext.name, id, name, status, entries, calls]);
    }
}
if (hits.size || !handlers.size) throw Error('Check library and dispatch format');
if (audit && counts.fallback) process.exitCode = 1;
console.error('Sanny Builder', meta.version, 'stock', stock.commands.length, counts);
console.log('extension\tid\tname\tstatus\tfallback_entries\tfallback_calls');
for (const row of rows.sort((a, b) => b[4] - a[4] || b[5] - a[5])) console.log(row.join('\t'));
