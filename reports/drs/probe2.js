// probe2: estado vivo do gate de restricao + implementadores do controle de acesso
Java.perform(function () {
  var pkg = 'mobi.square.sr.android.';
  function log(s) { console.log('[p2] ' + s); }

  // 1) Interface de controle de acesso: assinatura de a()
  var ifaceName = pkg + 'InterfaceC4938d31';
  var ifaceCls;
  try { ifaceCls = Java.use(ifaceName); } catch (e) { log('interface nao encontrada: ' + e.message); }
  if (ifaceCls) {
    try {
      var ms = ifaceCls.class.getDeclaredMethods();
      log('InterfaceC4938d31 metodos:');
      for (var i = 0; i < ms.length; i++) {
        var m = ms[i];
        var pt = m.getParameterTypes();
        var parts = [];
        for (var j = 0; j < pt.length; j++) parts.push(pt[j].getName());
        log('  ' + m.getName() + '(' + parts.join(',') + ') -> ' + m.getReturnType().getName());
      }
    } catch (e) { log('reflect interface: ' + e); }
  }

  // 2) Instancias de OK2: ler campo de acesso + h7 (penalty)
  Java.choose(pkg + 'OK2', {
    onMatch: function (inst) {
      try {
        var Cls = inst.getClass();
        ['b', 'k'].forEach(function (fn) {
          try {
            var f = Cls.getDeclaredField(fn); f.setAccessible(true);
            var v = f.get(inst);
            log('OK2@' + inst.hashCode() + ' campo "' + fn + '" = ' + (v == null ? 'null' : v.getClass().getName()));
          } catch (e) { log('OK2 campo ' + fn + ': ' + e.message); }
        });
      } catch (e) { log('choose OK2: ' + e); }
    },
    onComplete: function () { log('choose OK2 completo'); }
  });

  // 3) Implementadores carregados de InterfaceC4938d31
  try {
    var all = Java.enumerateLoadedClassesSync();
    var hits = [];
    for (var k = 0; k < all.length; k++) {
      var cn = all[k];
      if (cn.indexOf('mobi.square.sr.android.') !== 0) continue;
      try {
        var c = Java.use(cn);
        var ifs = c.class.getInterfaces();
        for (var q = 0; q < ifs.length; q++) {
          if (ifs[q].getName() === ifaceName) { hits.push(cn); break; }
        }
      } catch (e) { }
    }
    log('Implementadores carregados: ' + JSON.stringify(hits));
  } catch (e) { log('enumeracao: ' + e); }

  // 4) Hooks de observacao
  try {
    var OK2 = Java.use(pkg + 'OK2');
    OK2.G1.overloads.forEach(function (ov) {
      ov.implementation = function () {
        var r = ov.call(this);
        log('OK2.G1() -> ' + (r == null ? 'null' : r.getClass().getName()));
        return r;
      };
    });
    ['b3', 'b4'].forEach(function (setter) {
      if (!OK2[setter]) return;
      OK2[setter].overloads.forEach(function (ov) {
        ov.implementation = function (v) {
          log('OK2.' + setter + '(' + (v == null ? 'null' : v.getClass().getName()) + ') APLICADO');
          return ov.call(this, v);
        };
      });
    });
  } catch (e) { log('hook OK2: ' + e.message); }

  try {
    var bL0c = Java.use(pkg + 'bL0$c');
    bL0c.D.overloads.forEach(function (ov) {
      ov.implementation = function () {
        log('*** bL0$c.D() CHAMADO — popup de restricao ***');
        try {
          var Log = Java.use('android.util.Log');
          log(Log.getStackTraceString(Java.use('java.lang.Exception').$new()));
        } catch (e) { }
        return ov.call(this);
      };
    });
  } catch (e) { log('hook bL0$c: ' + e.message); }

  log('probe2 armado');
});