// dump3: forma real de OK2 nesta build (campos, metodos, tipo do campo de acesso)
Java.perform(function () {
  var pkg = 'mobi.square.sr.android.';
  function log(s) { console.log('[d3] ' + s); }

  var OK2 = Java.use(pkg + 'OK2');
  var cls = OK2.class;

  log('=== FIELDS de OK2 ===');
  var fs = cls.getDeclaredFields();
  for (var i = 0; i < fs.length; i++) {
    var f = fs[i];
    log('  field ' + f.getName() + ' : ' + f.getType().getName());
  }

  log('=== METHODS de OK2 (declared) ===');
  var ms = cls.getDeclaredMethods();
  for (var j = 0; j < ms.length; j++) {
    var m = ms[j];
    var pt = m.getParameterTypes(); var ps = [];
    for (var k = 0; k < pt.length; k++) ps.push(pt[k].getName());
    log('  ' + m.getName() + '(' + ps.join(',') + ') -> ' + m.getReturnType().getName());
  }

  // campo b: pegar o tipo da interface e implementadores carregados desse tipo
  try {
    var fB = cls.getDeclaredField('b'); fB.setAccessible(true);
    var typeB = fB.getType();
    var typeName = typeB.getName();
    log('tipo do campo b = ' + typeName);

    var all = Java.enumerateLoadedClassesSync();
    var impls = [];
    for (var a = 0; a < all.length; a++) {
      var cn = all[a];
      if (cn.indexOf(pkg) !== 0) continue;
      try {
        var c = Java.use(cn);
        var ifs = c.class.getInterfaces();
        for (var q = 0; q < ifs.length; q++) {
          if (ifs[q].getName() === typeName) { impls.push(cn); break; }
        }
        if (c.class.getSuperclass() && c.class.getSuperclass().getName() === typeName) impls.push(cn + ' (super)');
      } catch (e) { }
    }
    log('implementadores/super do tipo b: ' + JSON.stringify(impls));

    // valor atual em todas as instancias
    Java.choose(pkg + 'OK2', {
      onMatch: function (inst) {
        try {
          var v = fB.get(inst);
          log('OK2@' + inst.hashCode() + ' b=' + (v == null ? 'null' : v.getClass().getName()));
          if (v) {
            // tentar invocar a(enum) se houver metodo 'a' — so para ver dump
            var vc = v.getClass();
            log('  b-class ' + vc.getName() + ' metodos: ' + vc.getDeclaredMethods().map(function(m){return m.getName();}).join(','));
          }
        } catch (e) { log('choose: ' + e); }
      },
      onComplete: function () { log('choose ok'); }
    });
  } catch (e) { log('field b: ' + e.message); }
});