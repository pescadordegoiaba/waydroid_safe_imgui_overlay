# Shot-Ray Assist v15 — engenharia reversa do pipeline x86_64

## Metodo de entrada

`OD6199F0BC.OAA6B0AB8F::OEC0DB1B93`

- token: `0x06001607`
- RVA: `0x1A4FA75`
- parametros gerenciados: 3
- ABI x86_64 SysV observada: `this` em RDI, os dois primeiros argumentos em RSI/RDX e o `Ray` de 24 bytes por valor na pilha.

O prologo salva RDI/RSI/RDX e, depois do frame local, recupera o Ray em `0x170(%rsp)`/`0x180(%rsp)`.

## Reuso do mesmo Ray

O disassembly confirma que o metodo utiliza esse Ray em tres consumidores relevantes:

1. `0x1A50126` — caminho que produz os hit records e chega a `0x1A53F3D -> Geometry::Ray @ 0x1A285DB`;
2. `0x1A501EC` — filtro/consulta auxiliar;
3. `0x1A502DC` — despacho posterior do bloco/evento de disparo que contem a mesma origem/direcao.

Portanto, corrigir o Ray antes de chamar o original mantem esses consumidores localmente coerentes, ao contrario de alterar apenas o retorno de um Geometry test ou alterar fisicamente a Geometry.

## Invariante v15

Para cada Geometry elegivel:

1. transforma o Ray mundial para o espaco local atual da Geometry;
2. calcula a menor correcao angular que entra na abertura virtual definida pelo multiplicador;
3. converte a direcao corrigida de volta ao mundo;
4. chama `orig_hit_ray(geometry, correctedRay, ...)`;
5. rejeita o candidato se o `Geometry::Ray` canonico nao retornar `true`;
6. escolhe a menor correcao angular entre os candidatos;
7. chama `OEC0DB1B93` original com o Ray verificado.

Nenhuma Geometry e escrita e os hooks de Ray/Threshold sao passthrough estrito.

## Hook mask

A v15 adiciona `HB_FIRE_PIPELINE = 1<<8`; handshake esperado: `hooks=0x1FF`.
