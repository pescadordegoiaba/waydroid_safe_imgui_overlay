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

// ===== Trace do popup de restricao =====
Java.perform(function () {
  var pkg = 'mobi.square.sr.android.';
  function L(s) { console.log('[tr] ' + s); }
  function stack() { try { return Java.use('android.util.Log').getStackTraceString(Java.use('java.lang.Exception').$new()); } catch (e) { return '(no stack)'; } }
  try {
    var K62 = Java.use(pkg + 'K62');
    var origF0 = K62.F0.overload('java.lang.String', '[Ljava.lang.Object;');
    K62.F0.implementation = function (k, args) {
      var r = origF0.call(this, k, args);
      if (k && k.indexOf('RESTRICTION') >= 0) { L('F0("' + k + '") -> "' + r + '"'); L(stack()); }
      return r;
    };
    L('hook K62.F0 OK');
  } catch (e) { L('K62.F0: ' + e.message); }
  try {
    var D61 = Java.use(pkg + 'D61');
    var origQ5 = D61.Q5.overload('java.lang.String', 'java.lang.String', 'boolean');
    D61.Q5.implementation = function (t, m, z) { L('D61.Q5 title="' + t + '" msg="' + m + '"'); return origQ5.call(this, t, m, z); };
    L('hook D61.Q5 OK');
  } catch (e) { L('D61.Q5: ' + e.message); }
  try {
    var Exc = Java.use(pkg + 'qI0');
    Exc.$init.overloads.forEach(function (ov) {
      ov.implementation = function () {
        var a = Array.prototype.slice.call(arguments);
        var msg = a.length ? String(a[0]) : '';
        if (msg.indexOf('USER') >= 0 || msg.indexOf('SIG') >= 0) { L('qI0("' + msg + '")'); L(stack()); }
        return ov.apply(this, a);
      };
    });
    L('hook qI0 OK');
  } catch (e) { L('qI0: ' + e.message); }
  L('TRACE ARMADO');
});
