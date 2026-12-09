# Validação — ESP + Hitbox x86_64

Data: 2026-08-16

Comando reproduzível:

```bash
./tools/run_v25_x86_validation.sh
```

Resultado desta revisão:

```text
profile-static-re-ok
hitbox-math-ok
runtime-bridge-ok
x86-sysv-ray-abi-ok
V25_X86_64_VALIDATION=PASS
```

## O que a suíte confirma

1. SHA-256 dos três artefatos e ELF x86-64.
2. Fingerprints de disassembly para roster/current actor/posição/health/team/hitbox/W2S/LateUpdate.
3. `Ray` de 24 bytes na pilha e registradores dos outros argumentos do hook.
4. Interseção esfera/ray e clamp de escala até 19x.
5. Ponte real entre dois processos Linux via `/proc/<pid>/maps` + `/proc/<pid>/mem`, usando um fixture com o mesmo `RuntimeSharedBlock` do payload.
6. Compilação isolada do payload inteiro em `WAYDROID_RUNTIME_HOST_SIM` com C++17.
7. Sintaxe dos scripts de build e injeção.

## Limite do sandbox

O APK/processo Waydroid real não está disponível neste ambiente, portanto a suíte não pode executar uma partida real. O build desktop completo do overlay também depende de GLFW/OpenGL/Capstone/Lua, ausentes neste container. A validação feita aqui cobre offsets/fingerprints, ABI, matemática, protocolo IPC e compilação isolada do runtime; a confirmação dinâmica final no jogo é exposta pela página `Status`, onde os sete hooks devem aparecer como `0x7F`.
