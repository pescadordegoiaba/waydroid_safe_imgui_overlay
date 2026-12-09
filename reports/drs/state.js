// estado atual: tela, gate, dialogos
Java.perform(function () {
  var pkg = 'mobi.square.sr.android.';
  function LOG(s) { console.log('[st] ' + s); }
  try {
    var n = 0;
    Java.choose(pkg + 'bL0', { onMatch: function (i) { n++; }, onComplete: function () { LOG('instancias bL0 (garagem/lobby): ' + n); } });
  } catch (e) { LOG('bL0: ' + e.message); }
  try {
    var nBob = 0, n161 = 0;
    Java.choose(pkg + 'D61', { onMatch: function (i) { nBob++; }, onComplete: function () { LOG('instancias D61 (dialogos): ' + nBob); } });
  } catch (e) { LOG('D61: ' + e.message); }
  try {
    Java.choose(pkg + 'OK2', {
      onMatch: function (i) {
        try {
          var f = i.getClass().getDeclaredField('b'); f.setAccessible(true);
          var v = f.get(i);
          LOG('OK2@' + i.hashCode() + ' b=' + (v == null ? 'null' : v.getClass().getName()));
          if (v) {
            var m = v.getClass().getDeclaredMethod('a', Java.use(pkg + 'd31$a').class);
            var RACE = Java.use(pkg + 'd31$a').valueOf('RACE');
            var ONLINE = Java.use(pkg + 'd31$a').valueOf('ONLINE');
            var MARKET = Java.use(pkg + 'd31$a').valueOf('MARKET');
            LOG('  a(RACE)=' + m.invoke(v, RACE) + ' a(ONLINE)=' + m.invoke(v, ONLINE) + ' a(MARKET)=' + m.invoke(v, MARKET));
          }
        } catch (e) { LOG('OK2 detail: ' + e.message); }
      },
      onComplete: function () { LOG('choose OK2 done'); }
    });
  } catch (e) { LOG('OK2: ' + e.message); }
});