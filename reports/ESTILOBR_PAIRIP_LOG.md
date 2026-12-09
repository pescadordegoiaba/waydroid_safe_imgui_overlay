# Estilo BR — remoção do PairIP (com.rfentertainment.estilobr)

## Alvo
- Package: `com.rfentertainment.estilobr` (Estilo BR, Unity 6000.4.10f1, IL2CPP, **arm64-v8a**; roda no Waydroid x86_64 via tradução ARM).
- Splits: `base.apk`, `split_config.arm64_v8a.apk` (libil2cpp/libunity), `split_UnityDataAssetPack.apk`.
- Proteção: **PairIP LicenseCheck** — só DEX, **sem `libpairipcore.so`** e sem checagem da própria assinatura.

## Sintoma
O jogo abria (Unity inicializava), mas o `com.pairip.licensecheck.LicenseClient` consultava o
Finsky, recebia falha (app não "comprado" no Play), abria `LicenseActivity` e chamava
`java.lang.System.exit(0)` → processo morria.

Log de referência:
```
D/LicenseClient: Connecting to the main licensing service...
D/LicenseClient: Sending request to licensing service...
I/ActivityTaskManager: START .../com.pairip.licensecheck.LicenseActivity
I/inment.estilobr: System.exit called, status: 0
I/ActivityManager: Process com.rfentertainment.estilobr (pid ...) has died
```

## Componentes PairIP presentes
- `com.pairip.application.Application` (android:name do manifest) → `attachBaseContext` chama `LicenseClient.checkLicense(context)`.
- `com.pairip.licensecheck.LicenseContentProvider` → `onCreate` chama `LicenseClient.checkLicense(context)`.
- `LicenseClient`, `LicenseActivity`, `LicenseResponseHelper` (verifica resposta RSA do Finsky), `LicenseCheckException`.
- Nada fora do pacote `com.pairip` referencia `LicenseClient` → neutralizar o ponto único é seguro.

## Patch aplicado
`smali/com/pairip/licensecheck/LicenseClient.smali` → método `checkLicense(Landroid/content/Context;)V`
substituído por **`return-void`**. Assim os dois pontos de entrada (Application e ContentProvider)
não disparam a checagem: sem consulta ao Finsky, sem `LicenseActivity`, sem `System.exit`.

Pipeline:
```bash
java -jar apktool.jar d base.apk -o dec -f
# editar dec/smali/com/pairip/licensecheck/LicenseClient.smali (checkLicense -> return-void)
java -jar apktool.jar b dec -o patched_unsigned.apk
java -jar uber-apk-signer.jar --apks patched_unsigned.apk \
     split_config.arm64_v8a.apk split_UnityDataAssetPack.apk -o out_signed --allowResign
# instalar (os 3 splits com a MESMA assinatura):
pm uninstall com.rfentertainment.estilobr
S=$(cmd package install-create -S 26040450 -S 47800975 -S 3400788 | grep -o '[0-9]*')
cmd package install-write -S 26040450 $S base  /data/local/tmp/eb_base.apk
cmd package install-write -S 47800975 $S arm64 /data/local/tmp/eb_arm64.apk
cmd package install-write -S 3400788  $S asset /data/local/tmp/eb_asset.apk
cmd package install-commit $S
```

Artefatos assinados: `reports/estilobr/out_signed/*-aligned-debugSigned.apk` (keystore debug do uber-apk-signer;
todos os splits com a mesma chave — obrigatório para instalar em conjunto).

## Verificação
Após instalar e abrir (`am start -n com.rfentertainment.estilobr/com.unity3d.player.UnityPlayerActivity`):
- **Nenhum** log de `LicenseClient` / `LicenseActivity` / `System.exit`.
- Unity inicializa completo (Odin Serializer, Addressables, catálogo, TMPro).
- `Roxforge.EstiloBR.Authentication` executa (TagsTask, InventoryTask, ExecutePostLoginTasks,
  `Updating login token` / Heartbeat) — o jogo chega ao estado autenticado.
- Processo estável, 0 `FATAL`/`AndroidRuntime`.

## Observações
- Sem lib nativa de proteção, re-assinar não quebra nada do PairIP; nenhum erro de assinatura apareceu no runtime.
- Se o app for atualizado pelo Play, a assinatura debug conflita — reinstalar o APK modded por cima exige desinstalar antes.
- Modo LAN: não depende de licença; funciona com o APK modded.
