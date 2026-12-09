// Probe: confirma Java/ART e o package do processo alvo
console.log('[probe] script carregado');
console.log('[probe] Java.available = ' + Java.available);
if (Java.available) {
  Java.perform(function () {
    try {
      var ActivityThread = Java.use('android.app.ActivityThread');
      var app = ActivityThread.currentApplication();
      console.log('[probe] currentApplication = ' + (app ? 'OK' : 'null'));
      if (app) console.log('[probe] package = ' + app.getPackageName());
    } catch (e) {
      console.log('[probe] erro: ' + e);
    }
    // Lista classes candidatas do bypass
    var wanted = ['mobi.square.sr.android.OK2',
                  'mobi.square.sr.android.W22',
                  'mobi.square.sr.android.C10629xy1',
                  'mobi.square.sr.android.bL0$c'];
    wanted.forEach(function (n) {
      try {
        var C = Java.use(n);
        console.log('[probe] FOUND ' + n);
      } catch (e) {
        console.log('[probe] missing ' + n + ' (' + e.message + ')');
      }
    });
  });
}
