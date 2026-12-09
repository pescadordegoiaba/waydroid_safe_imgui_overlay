// probe2: acha Il2CppClass via ponteiros para a string do namespace
function log(s) { console.log('[cs] ' + s); }
function asciiAt(p, max) {
  try {
    var b = new Uint8Array(p.readByteArray(max));
    var s = '';
    for (var i = 0; i < b.length; i++) { if (b[i] === 0) break; if (b[i] < 32 || b[i] > 126) return null; s += String.fromCharCode(b[i]); }
    return s.length ? s : null;
  } catch (e) { return null; }
}

var needle = 'Roxforge.Inventory';
var hits = [];

// 1) localizar a string (r-- e rw-)
Process.enumerateRanges('r--').concat(Process.enumerateRanges('rw-')).forEach(function (r) {
  if (r.size > 128 * 1024 * 1024) return;
  var buf;
  try { buf = new Uint8Array(r.base.readByteArray(r.size)); } catch (e) { return; }
  var pat = []; for (var i = 0; i < needle.length; i++) pat.push(needle.charCodeAt(i));
  for (var i = 0; i + pat.length <= buf.length; i++) {
    var ok = true;
    for (var j = 0; j < pat.length; j++) { if (buf[i + j] !== pat[j]) { ok = false; break; } }
    if (ok && (i + pat.length >= buf.length || buf[i + pat.length] === 0)) hits.push(r.base.add(i));
  }
});
log('ocorrencias de "' + needle + '": ' + hits.length);
hits.slice(0, 5).forEach(function (a) { log('  @' + a); });

var nsSet = {};
hits.forEach(function (a) { nsSet[a.toString()] = true; });
var found = [];
var scanned = 0;

Process.enumerateRanges('rw-').forEach(function (r) {
  if (r.size > 256 * 1024 * 1024 || found.length >= 60) return;
  var buf;
  try { buf = new Uint8Array(r.base.readByteArray(r.size)); } catch (e) { return; }
  var dv = new DataView(buf.buffer);
  for (var off = 0; off + 8 <= buf.length && found.length < 60; off += 8) {
    scanned++;
    var lo = dv.getUint32(off, true), hi = dv.getUint32(off + 4, true);
    if (hi !== 0) continue;
    var v = '0x' + lo.toString(16);
    if (!nsSet[v]) continue;
    var p = r.base.add(off);
    [0x18, 0x10, 0x08, 0x20].forEach(function (d) {
      var cls = p.sub(d);
      var name = asciiAt(cls.add(0x10).readPointer(), 48);
      if (name && /^[A-Za-z_][A-Za-z0-9_<>$.`]*$/.test(name)) {
        found.push({ cls: cls.toString(), name: name, delta: d });
        log('candidato cls=' + cls + ' name="' + name + '" (nsPtr em +0x' + d.toString(16) + ')');
      }
    });
  }
});
log('lidos=' + scanned + ' candidatos=' + found.length);