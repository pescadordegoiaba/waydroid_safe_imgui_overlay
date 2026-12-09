// probe: valida a API IL2CPP exportada no libil2cpp.so (Estilo BR)
function log(s) { console.log('[p] ' + s); }

var mod = Process.findModuleByName('libil2cpp.so');
if (!mod) {
  log('libil2cpp.so NAO encontrado');
  log('modulos: ' + Process.enumerateModules().map(function (m) { return m.name; }).join(', '));
} else {
  log('libil2cpp.so base=' + mod.base + ' size=' + mod.size);

  function sym(n) { return Module.findExportByName('libil2cpp.so', n); }
  var need = ['il2cpp_domain_get', 'il2cpp_domain_get_assemblies', 'il2cpp_assembly_get_image',
              'il2cpp_image_get_class_count', 'il2cpp_image_get_class', 'il2cpp_class_get_name',
              'il2cpp_class_get_namespace', 'il2cpp_class_get_fields', 'il2cpp_field_get_name',
              'il2cpp_field_get_offset', 'il2cpp_class_get_methods', 'il2cpp_method_get_name'];
  var missing = [];
  need.forEach(function (n) { if (!sym(n)) missing.push(n); });
  log('faltando: ' + (missing.length ? missing.join(',') : 'nenhum'));

  var domain_get = new NativeFunction(sym('il2cpp_domain_get'), 'pointer', []);
  var get_assemblies = new NativeFunction(sym('il2cpp_domain_get_assemblies'), 'pointer', ['pointer', 'pointer']);
  var asm_get_image = new NativeFunction(sym('il2cpp_assembly_get_image'), 'pointer', ['pointer']);
  var img_class_count = new NativeFunction(sym('il2cpp_image_get_class_count'), 'uint32', ['pointer']);
  var img_get_class = new NativeFunction(sym('il2cpp_image_get_class'), 'pointer', ['pointer', 'uint32']);
  var cls_get_name = new NativeFunction(sym('il2cpp_class_get_name'), 'pointer', ['pointer']);
  var cls_get_ns = new NativeFunction(sym('il2cpp_class_get_namespace'), 'pointer', ['pointer']);

  var dom = domain_get();
  log('domain=' + dom);
  var countPtr = Memory.alloc(4);
  var asms = get_assemblies(dom, countPtr);
  var n = countPtr.readU32();
  log('assemblies=' + n);

  var total = 0;
  var nsCount = {};
  for (var i = 0; i < n; i++) {
    var asm = asms.add(i * Process.pointerSize).readPointer();
    var img = asm_get_image(asm);
    if (img.isNull()) continue;
    var cc = img_class_count(img);
    total += cc;
    for (var c = 0; c < cc; c++) {
      var cls = img_get_class(img, c);
      if (cls.isNull()) continue;
      var ns = cls_get_ns(cls).readUtf8String() || '';
      nsCount[ns] = (nsCount[ns] || 0) + 1;
    }
  }
  log('total classes=' + total);
  var keys = Object.keys(nsCount).filter(function (k) { return k.indexOf('Roxforge') === 0 || k.indexOf('Estilo') === 0; });
  keys.slice(0, 40).forEach(function (k) { log('  ns ' + k + ': ' + nsCount[k]); });
}
