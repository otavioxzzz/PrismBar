# Protocolo IPC em memória — `prismbar.ipc/1`

O App e o Core conversam por envelopes JSON tipados, transportados em memória pela C ABI (`prism_core_ipc_send`). Não há sockets, named pipes, arquivos de troca, timers ou polling. O schema canônico é [`src/PrismBar.Contracts/Schemas/ipc.schema.json`](../src/PrismBar.Contracts/Schemas/ipc.schema.json).

## 1. Envelope

Todo envelope tem:

| Campo | Tipo | Obrigatório | Descrição |
| --- | --- | --- | --- |
| `protocol` | string | sim | Sempre `"prismbar.ipc/1"`. |
| `kind` | string | sim | `"command"`, `"response"` ou `"event"`. |
| `name` | string | sim | Nome do comando ou evento. |
| `requestId` | string | comando/resposta | Correlaciona comando e resposta; gerado pelo App (`Guid("N")`). |
| `ok` | boolean | resposta | `true` para sucesso, `false` para erro. |
| `payload` | objeto | comando (opcional), resposta ok, evento | Dados tipados. |
| `error` | objeto | resposta com `ok:false` | `{ "code": string, "message": string, "hresult": int }`. |

Campos não aplicáveis são omitidos (o `PrismJson` usa `JsonIgnoreCondition.WhenWritingNull`). `additionalProperties` é `false` em todas as variantes do schema.

### Comando

```json
{
  "protocol": "prismbar.ipc/1",
  "kind": "command",
  "name": "applySettings",
  "requestId": "4f0d2c1a9b8e4c7fa1b2c3d4e5f60718",
  "payload": {
    "schemaVersion": 2,
    "activeMode": "acrylic",
    "taskbar": {
      "monitorScope": "all",
      "tintColor": "#202020",
      "tintOpacity": 0.65,
      "blurRadius": 24
    },
    "liquidGlass": {
      "specularIntensity": 1.0,
      "trayCapsule": true
    },
    "behavior": {
      "applyOnStartup": true,
      "restoreOnExit": true,
      "followExplorerRestarts": true
    }
  }
}
```

### Resposta de sucesso

```json
{
  "protocol": "prismbar.ipc/1",
  "kind": "response",
  "name": "applySettings",
  "requestId": "4f0d2c1a9b8e4c7fa1b2c3d4e5f60718",
  "ok": true,
  "payload": {
    "activeMode": "acrylic",
    "applied": true,
    "xamlAvailable": false,
    "lastError": ""
  }
}
```

### Resposta de erro

```json
{
  "protocol": "prismbar.ipc/1",
  "kind": "response",
  "name": "applySettings",
  "requestId": "4f0d2c1a9b8e4c7fa1b2c3d4e5f60718",
  "ok": false,
  "error": {
    "code": "InvalidSettings",
    "message": "behavior.restoreOnExit must always be true.",
    "hresult": 0
  }
}
```

### Evento

Eventos não têm `requestId`, `ok` ou `error`; o payload varia conforme o nome.

```json
{
  "protocol": "prismbar.ipc/1",
  "kind": "event",
  "name": "stateChanged",
  "payload": {
    "activeMode": "acrylic",
    "applied": true,
    "xamlAvailable": false,
    "lastError": ""
  }
}
```

```json
{
  "protocol": "prismbar.ipc/1",
  "kind": "event",
  "name": "error",
  "payload": {
    "code": "ModeNotFound",
    "message": "Unknown taskbar mode: bogus",
    "hresult": 0
  }
}
```

## 2. Comandos

| `name` | `payload` | Resposta (`payload`) | Observações |
| --- | --- | --- | --- |
| `ping` | ausente ou `{}` | `{ "pong": true, "abiVersion": 1 }` | Verificação de transporte/ABI. |
| `getState` | ausente ou `{}` | `EngineStatePayload` | Não altera estado. Funciona após shutdown. |
| `applySettings` | `PrismSettings` completo | `EngineStatePayload` | Valida, restaura o modo anterior, aplica o novo, persiste atomicamente e emite `stateChanged` (e `error` em falha). Rejeitado após shutdown. Também é usado para reaplicar o modo ativo após reinício do Explorer quando `behavior.followExplorerRestarts` está habilitado. |
| `restore` | ausente ou `{}` | `EngineStatePayload` | Restaura a taskbar, volta a `default`/inativo e emite `stateChanged`. Rejeitado após shutdown. |

### `EngineStatePayload`

| Campo | Tipo | Descrição |
| --- | --- | --- |
| `activeMode` | string | Modo ativo; `"default"` quando inativo. |
| `applied` | boolean | `true` se um modo está aplicado; `false` após `restore`/shutdown. |
| `xamlAvailable` | boolean | Resultado de `IXamlDiagnosticsBridge::IsAvailable()` (helper TAP conectado, versão compatível e `tapStarted`; a descoberta dos elementos XAML pode ocorrer depois). |
| `lastError` | string | Última mensagem de erro relevante; string vazia quando não há erro. |

### Ordem de efeitos de `applySettings`

1. Limpa `lastError` e valida o payload (`InvalidSettings` se inválido).
2. Resolve o modo no registro (`ModeNotFound` se desconhecido).
3. Restaura o modo atual e aplica o novo de forma transacional (rollback + reaplica o anterior em falha).
4. Em sucesso, grava `settings.json` atomicamente. Se a gravação falhar (`IoError`), reaplica as configurações persistidas anteriormente (ou restaura o padrão) e retorna erro.
5. Atualiza `persistedSettings` e responde com o estado atual.

Payloads com `schemaVersion: 1` são aceitos e migrados explicitamente para a versão 2 no parser C# e no parser C++ (`transparent` → `clear`, `mica` → `blur`); a resposta e o arquivo persistido passam a usar `schemaVersion: 2`. O bloco `liquidGlass` é opcional em documentos `schemaVersion: 2` (ausente equivale a `specularIntensity = 1.0` e `trayCapsule = true`); `specularIntensity` deve estar entre `0.0` e `1.0` e `trayCapsule` deve ser booleano, sendo sempre serializado pelo Core ao persistir.

## 3. Eventos

| `name` | Quando | `payload` |
| --- | --- | --- |
| `stateChanged` | Após `applySettings` bem-sucedido, rollback, `restore` ou mudança de estado do Engine. | `EngineStatePayload` |
| `error` | Quando o Engine rejeita validação, modo desconhecido ou falha de aplicação. | `{ "code", "message", "hresult" }` |

Eventos são entregues sincronamente na thread que provocou a mudança, antes de `prism_core_ipc_send` retornar. O callback C (`PrismCoreEventCallback`) recebe um ponteiro UTF-8 válido apenas durante a chamada; o `CoreClient` copia/desserializa imediatamente e enfileira o tratamento na UI thread. Callbacks não devem chamar `prism_core_ipc_send` de forma reentrante.

## 4. Códigos de erro

| Código | Significado |
| --- | --- |
| `InvalidArgument` | Argumento nulo/vazio em API interna. |
| `InvalidSettings` | Payload ou arquivo `settings.json` viola o contrato. |
| `IoError` | Falha ao ler/gravar `settings.json`. |
| `IpcProtocolError` | JSON malformado, protocolo/kind inválido, `name`/`requestId` ausente ou payload não-objeto. |
| `UnknownCommand` | `name` não registrado no bus. |
| `ModeNotFound` | `activeMode` não existe no `TaskbarModeRegistry`. |
| `NotSupported` | Recurso indisponível nesta versão do Windows (ex.: system backdrop). |
| `ExplorerUnavailable` | Nenhuma janela de taskbar encontrada. |
| `XamlDiagnosticsUnavailable` | Helper TAP ausente, protocolo/versão incompatível, build não suportada ou falha ao conectar/aplicar via XAML Diagnostics. |
| `Win32Error` | Falha de API Win32; `hresult` contém `HRESULT_FROM_WIN32`. |
| `HResultError` | Falha de API COM/DWM/WinRT; `hresult` contém o HRESULT. |
| `InternalError` | Exceção inesperada contida em uma fronteira. |
| `ShuttingDown` | Core já passou por `prism_core_restore_and_shutdown`. |

Os nomes são estáveis e definidos em `status.cpp` (`error_code_name_utf8`) e `ErrorCode` em `status.h`.

## 5. C ABI

Declarada em `src/PrismBar.Core/include/prism/core/prism_core_api.h`:

```c
#define PRISM_CORE_ABI_VERSION 1u

PrismCoreHandle* prism_core_create(const wchar_t* settingsPath);
void             prism_core_destroy(PrismCoreHandle* core);
int32_t          prism_core_set_event_callback(PrismCoreHandle* core, PrismCoreEventCallback callback, void* userData);
int32_t          prism_core_ipc_send(PrismCoreHandle* core, const char* requestJsonUtf8, char** responseJsonUtf8);
void             prism_core_free_string(char* value);
int32_t          prism_core_restore_and_shutdown(PrismCoreHandle* core);
uint32_t         prism_core_abi_version(void);
```

- `prism_core_ipc_send` retorna `0` quando uma resposta (de sucesso ou erro) foi produzida; retorno diferente de zero indica falha de transporte/alocação. A resposta deve ser liberada com `prism_core_free_string`.
- `prism_core_create` retorna `NULL` em falha de alocação/inicialização; caminho inexistente é aceito (defaults).
- `prism_core_restore_and_shutdown` é idempotente; `prism_core_destroy` também restaura antes de liberar.
- Todas as funções capturam exceções; nenhuma exceção C++ cruza a ABI.

## 6. Fluxo no App

```text
MainViewModel.ApplyAsync
  → valida com PrismSettingsValidator
  → Task.Run(() => CoreClient.ApplySettings(settings))
      → IpcEnvelope { kind=command, name=applySettings, requestId=guid, payload=settings }
      → prism_core_ipc_send
          → CoreRuntime → InMemoryIpcBus → HandleApplySettings
              → Engine.Apply (restore → apply → rollback se falhar)
              → save_settings_file_atomic
              → eventos stateChanged/error via callback
      ← IpcEnvelope { kind=response, ok=true, payload=state }
  ← EngineStatePayload → MainViewModel atualiza InfoBar
```

Não há `FileSystemWatcher`, `Timer`, `Sleep` ou leitura periódica do `settings.json`.
