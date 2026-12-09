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

// ===== Suprime o erro de restricao vindo do servidor (USER_RESTRICTION) =====
Java.perform(function () {
  var pkg = 'mobi.square.sr.android.';
  function L(s) { console.log('[v3] ' + s); }
  function isRestr(exc) {
    try { var m = exc.e(); return m != null && (String(m).indexOf('RESTRICTION') >= 0 || String(m).indexOf('USER_SIG_FAIL') >= 0); }
    catch (e) { return false; }
  }
  // tela: M0(C8543qI0, boolean) monta o dialogo e chama handler critico (disconnect)
  try {
    var N72 = Java.use(pkg + 'n72');
    var origM0 = N72.M0.overload('mobi.square.sr.android.qI0', 'boolean');
    N72.M0.implementation = function (exc, z) {
      if (isRestr(exc)) { L('erro de restricao suprimido em n72.M0 (sem dialogo/logout)'); return false; }
      return origM0.call(this, exc, z);
    };
    L('hook n72.M0 OK');
  } catch (e) { L('n72.M0: ' + e.message); }
  // fallback: fabrica de dialogo de erro
  try {
    var OX2 = Java.use(pkg + 'oX2');
    var origA = OX2.a.overload('mobi.square.sr.android.qI0', 'com.badlogic.gdx.scenes.scene2d.Stage', 'mobi.square.sr.android.rI0', 'mobi.square.sr.android.rI0');
    OX2.a.implementation = function (exc, st, c1, c2) {
      if (isRestr(exc)) { L('erro de restricao suprimido em oX2.a'); return; }
      return origA.call(this, exc, st, c1, c2);
    };
    L('hook oX2.a OK');
  } catch (e) { L('oX2.a: ' + e.message); }
  // diagnostico do F0 de restricao (nao deve mais aparecer se M0 supriu)
  try {
    var K62 = Java.use(pkg + 'K62');
    var origF0 = K62.F0.overload('java.lang.String', '[Ljava.lang.Object;');
    K62.F0.implementation = function (k, args) {
      var r = origF0.call(this, k, args);
      if (k && k.indexOf('RESTRICTION') >= 0) L('F0("' + k + '") -> "' + r + '" (ainda chamado)');
      return r;
    };
  } catch (e) { L('K62.F0: ' + e.message); }
  L('SUPRESSOR ARMADO');
});

// ===== Reconexao automatica em vez de "Disconnected" =====
Java.perform(function () {
  var pkg = 'mobi.square.sr.android.';
  function L(s) { console.log('[v4] ' + s); }
  try {
    var TI0 = Java.use(pkg + 'TI0');
    var origOD = TI0.onDisconnected.overload();
    var count = 0;
    TI0.onDisconnected.implementation = function () {
      count++;
      L('onDisconnected #' + count + ' -> reconectando (T=true, sem dialogo)');
      try { this.T.value = true; } catch (e) { L('set T: ' + e.message); }
      return origOD.call(this);
    };
    L('hook TI0.onDisconnected OK');
  } catch (e) { L('TI0.onDisconnected: ' + e.message); }
  // diagnostico: quem dispara o evento de disconexao
  try {
    var Cl = Java.use(pkg + 'C1612Cl1');
    L('classe de reconexao C1612Cl1 resolvida');
  } catch (e) { L('C1612Cl1: ' + e.message); }
  L('RECONECTOR ARMADO');
});
