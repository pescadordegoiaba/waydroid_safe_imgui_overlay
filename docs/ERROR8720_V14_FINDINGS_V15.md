# Error 8720 — conclusoes do log real v14 e mudanca v15

## Evidencia dinamica v14

A sessao real v14 eliminou completamente os resultados forjados nos dois hooks de Geometry:

- `Ray forged=0`;
- `Threshold forged=0`;
- mesmo assim o usuario reproduziu `1.80.0.f3358 Exception: Error 8720 O2E0509941.Update()`.

Durante a mesma sessao, a v14 modificava fisicamente `Geometry.Transform.localScale`. O log mostra escalas de cabeca chegando a `8.930x` e depois sendo reduzidas, alem de periodos com `head=1.590` e `chest` entre ~`3.0` e `2.05`. O scan aplicou escala em ate 18 regioes/99 geometries, enquanto Ray e Threshold originais continuavam executando sobre essa geometria modificada. No fim, o processo/runtime desaparece do host.

Isso elimina a hipotese de que o `Error 8720` depende de um booleano `MISS -> HIT` forjado. O denominador comum restante e a alteracao do resultado fisico/semantico de hit em relacao a geometria canonica da build.

## Consequencia de engenharia

A v15 nao altera mais:

- `Geometry.Transform.localScale`;
- `Geometry::Ray @ 0x1A285DB`;
- `Geometry::Threshold @ 0x1A289C0`;
- `hitPoint`, `hitDistance` ou `closest` apos o metodo original.

Em vez disso, a intervencao sobe para o metodo pai de disparo `OD6199F0BC.OAA6B0AB8F::OEC0DB1B93 @ 0x1A4FA75`.

O Ray corrigido so e aceito se `Geometry::Ray` ORIGINAL, contra a Geometry ORIGINAL, confirmar nativamente o acerto antes de chamar o pipeline completo.

## Limite da conclusao

A analise estatica e a simulacao confirmam consistencia local, mas nao podem provar como um backend remoto valida orientacao/camera/input. Se a v15 ainda provocar Error 8720, a evidencia indicara que o sistema rejeita qualquer correcao de trajetoria que nao venha do estado de input/aim canonico; nesse caso, o unico modo totalmente conservador e `Native-only`.
