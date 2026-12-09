// Identifica thunks da API il2cpp: chama cada um com argumentos seguros e classifica o retorno.
function log(s) { console.log('[id] ' + s); }

var il2cpp = Process.findModuleByName('libil2cpp.so');
if (!il2cpp) {
  log('libil2cpp.so nao encontrado');
} else {
  log('base=' + il2cpp.base + ' size=' + il2cpp.size);
  // carrega mapa de thunks (name, rva)
  var thunks = [];
  // rvas relativas ao arquivo; em memoria: base + rva (o ELF foi mapeado com bias)
  // NOTA: o module.base do Frida e o endereco onde o ELF comecou (bias incluido).
  // As RVAs dos thunks (0x3835f7c...) sao file-vaddrs; em memoria ficam base+rva.
  [
    ['BIeGfuzJgVp', 0x3835f7c], ['rTCRszAPNjQ', 0x3835f80], ['NQGuvBq_cxJ', 0x3835f84],
    ['xrNowLAWm_R', 0x3835f88], ['zvQ_ARFUfgk', 0x3835fac], ['rzpxrABQbwy', 0x3835fb0],
    ['dR_OwcZNnKB', 0x3835fb4], ['NMoymImoOSr', 0x3835fb8], ['EotosrSRsTC', 0x3835fbc],
    ['NnK_BjJWvnp', 0x3835fc0]
  ].forEach(function (t) { thunks.push(t); });

  thunks.forEach(function (t) {
    var name = t[0], rva = t[1];
    var addr = il2cpp.base.add(rva);
    try {
      // chama sem argumentos; protege com try
      var fn = new NativeFunction(addr, 'pointer', []);
      var ret = fn();
      log(name + ' @' + addr + ' -> ' + ret);
    } catch (e) {
      log(name + ' @' + addr + ' -> ERRO: ' + e.message);
    }
  });
}
