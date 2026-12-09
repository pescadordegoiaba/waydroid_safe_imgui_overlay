// DRS bypass runtime (v2) — nomes DEX reais desta build
//   assinatura : mobi.square.sr.android.bL2#i1(byte[])  -> sempre true
//   deny-all   : mobi.square.sr.android.xy1#a(d31$a)   -> sempre true
//   liberado   : mobi.square.sr.android.W22            -> set de restricao esvaziado
//   popup      : mobi.square.sr.android.bL0$c#D()/J()  -> no-op
// Nao toca em OK2.G1()/b4(): devolver null ali derrubava o jogo (NPE em GM.<init>).
Java.perform(function () {
  var pkg = 'mobi.square.sr.android.';
  function LOG(s) { console.log('[bypass] ' + s); }

  // 1) Checagem de assinatura local: i1(byte[]) sempre aprovada
  try {
    var Prot = Java.use(pkg + 'bL2');
    var origI1 = Prot.i1.overload('[B');
    Prot.i1.implementation = function (b) {
      var r = false;
      try { r = origI1.call(this, b); } catch (e) { r = false; }
      if (!r) LOG('assinatura reprovada (i1=false) -> true');
      return true;
    };
    LOG('hook bL2.i1 OK');
  } catch (e) { LOG('bL2.i1: ' + e.message); }

  // 2) Deny-all: xy1.a(enum) passa a liberar tudo
  try {
    var Deny = Java.use(pkg + 'xy1');
    var origA = Deny.a.overload('mobi.square.sr.android.d31$a');
    Deny.a.implementation = function (perm) {
      var r = false;
      try { r = origA.call(this, perm); } catch (e) { r = false; }
      if (!r) LOG('permissao negada por xy1: ' + perm + ' -> true');
      return true;
    };
    LOG('hook xy1.a OK');
  } catch (e) { LOG('xy1.a: ' + e.message); }

  // 3) Classe liberada W22: esvaziar o set de recursos restritos
  try {
    var W22 = Java.use(pkg + 'W22');
    LOG('W22.c antes: ' + W22.c.value.size());
    W22.c.value.clear();
    LOG('W22.c depois: ' + W22.c.value.size());
  } catch (e) { LOG('W22.c: ' + e.message); }

  // 4) Popups de restricao/penalidade: no-op
  try {
    var Dlg = Java.use(pkg + 'bL0$c');
    var origD = Dlg.D;
    Dlg.D.implementation = function () { LOG('popup L_USER_RESTRICTION suprimido'); };
    LOG('hook bL0$c.D OK');
    try {
      var origJ = Dlg.J;
      Dlg.J.implementation = function () { LOG('popup L_USER_PENALTY suprimido'); };
      LOG('hook bL0$c.J OK');
    } catch (e2) { LOG('bL0$c.J: ' + e2.message); }
  } catch (e) { LOG('bL0$c: ' + e.message); }

  // 5) Diagnostico: erros de usuario ainda lancados
  try {
    var Exc = Java.use(pkg + 'qI0');
    Exc.$init.overloads.forEach(function (ov) {
      ov.implementation = function () {
        var args = Array.prototype.slice.call(arguments);
        var msg = args.length ? String(args[0]) : '';
        if (msg.indexOf('USER_') === 0) LOG('erro lancado: ' + msg);
        return ov.apply(this, args);
      };
    });
    LOG('hook qI0 OK');
  } catch (e) { LOG('qI0: ' + e.message); }

  LOG('BYPASS ARMADO');
});
