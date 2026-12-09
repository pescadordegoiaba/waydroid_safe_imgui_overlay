// Identifica thunks da API il2cpp com base manual (view traduzida libhoudini)
var BASE = ptr('0x400023200000');  // base mapeada do libil2cpp.so (host maps)
function log(s) { console.log('[id] ' + s); }

var thunks = [];
// NOTA: gerar esta lista a partir de thunks_map.txt (todos os 179)
// aqui testamos os 10 primeiros
[
    ['BIeGfuzJgVp', 0x3835f7c], ['rTCRszAPNjQ', 0x3835f80], ['NQGuvBq_cxJ', 0x3835f84],
    ['xrNowLAWm_R', 0x3835f88], ['zvQ_ARFUfgk', 0x3835fac], ['rzpxrABQbwy', 0x3835fb0],
    ['dR_OwcZNnKB', 0x3835fb4], ['NMoymImoOSr', 0x3835fb8], ['EotosrSRsTC', 0x3835fbc],
    ['NnK_BjJWvnp', 0x3835fc0]
].forEach(function (t) { thunks.push(t); });

log('base=' + BASE);
thunks.forEach(function (t) {
    var name = t[0], rva = t[1];
    var addr = BASE.add(rva);
    try {
        var fn = new NativeFunction(addr, 'pointer', []);
        var ret = fn();
        log(name + ' @' + addr + ' -> ' + ret);
    } catch (e) {
        log(name + ' @' + addr + ' -> ERRO: ' + e.message);
    }
});
log('fim');
