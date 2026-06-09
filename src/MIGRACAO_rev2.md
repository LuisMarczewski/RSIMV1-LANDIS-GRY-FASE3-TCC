# FOX-RSIM v1 — Guia de Migração para rev2

## O que mudou

### Arquivos novos
| Arquivo | Descrição |
|---|---|
| `include/app_nvs.h` | Persistência NVS — configurações em flash |
| `include/app_watchdog.h` | Watchdog de software para gsmTask/meterTask |
| `include/app_gsm_imp.h` | GSM rev2: NVS + TLS + watchdog + recovery melhorada |
| `src/main.cpp` | rev2: integra NVS, watchdog, callbacks de recovery |

---

## Passos de migração

### 1. Copie os arquivos novos para o projeto

```
include/app_nvs.h       → <projeto>/include/app_nvs.h
include/app_watchdog.h  → <projeto>/include/app_watchdog.h
include/app_gsm_imp.h   → <projeto>/include/app_gsm_imp.h   (substitui o anterior)
src/main.cpp            → <projeto>/src/main.cpp             (substitui o anterior)
```

### 2. Adicione `nvs_flash` às dependências (se necessário)

O ESP-IDF já inclui `nvs_flash` no build padrão via `espidf`. Nenhuma linha extra
no `platformio.ini` é necessária.

### 3. Compile e grave normalmente

```bash
pio run -t upload
```

Na **primeira execução**, o NVS estará vazio e os defaults de `app_defines.h`
serão gravados automaticamente. Você verá no log:

```
[foxrsim] Primeira execução — gravando configurações padrão
[foxrsim] ── Configurações NVS ──────────────────────────────
[foxrsim]   APN          : zap.vivo.com.br
[foxrsim]   MQTT Host    : broker.hivemq.com:1883
[foxrsim]   MQTT TLS     : NÃO
[foxrsim]   Intervalo    : 30000 ms
```

---

## Como habilitar TLS (HiveMQ Cloud)

### Pré-requisitos

1. Crie uma conta em https://www.hivemq.com/mqtt-cloud-broker/
2. Anote: `cluster.hivemq.cloud`, porta `8883`, usuário e senha

### Certificado CA necessário

HiveMQ Cloud usa certificados assinados pela **ISRG Root X1** (Let's Encrypt).
Baixe o certificado:

```bash
curl -o isrg_root_x1.pem https://letsencrypt.org/certs/isrgrootx1.pem
```

### Configuração via código (uma única vez)

Adicione ao início de `app_main()`, logo após `nvsConfig.begin()`:

```cpp
// Executa APENAS se TLS ainda não estiver configurado
if (!nvsConfig.isMqttTlsEnabled()) {
    const char *HIVEMQ_CA_CERT = R"(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
... (cole o conteúdo completo do isrg_root_x1.pem aqui) ...
-----END CERTIFICATE-----
)";

    nvsConfig.setMqttBroker(
        "SEU-CLUSTER.s1.eu.hivemq.cloud",  // substitua pelo seu cluster
        8883,
        "SEU_USUARIO",
        "SUA_SENHA"
    );
    nvsConfig.setMqttTls(true, HIVEMQ_CA_CERT);

    ESP_LOGI("SETUP", "TLS configurado! Reiniciando...");
    esp_restart();   // reinicia para aplicar
}
```

Após o primeiro boot com essa configuração, remova o bloco acima e grave novamente
— as configurações ficam salvas no NVS.

### Sequência AT que será usada

```
AT+CCERTDOWN="ca.crt",<len>
> <conteúdo PEM>
OK
AT+CMQTTSTART
OK
AT+CMQTTSSLCFG=0,0
OK
AT+CMQTTACCQ=0,"foxrsim7027958"
OK
AT+CMQTTCONNECT=0,"ssl://cluster.hivemq.cloud:8883",60,1,"usuario","senha"
+CMQTTCONNECT: 0,0
AT+CMQTTTOPIC=0,17
> fox/rsim/7027958
OK
AT+CMQTTPAYLOAD=0,292
> {...json...}
OK
AT+CMQTTPUB=0,1,60,0
+CMQTTPUB: 0,0
AT+CMQTTDISC=0,120
+CMQTTDISC: 0,0
AT+CMQTTREL=0
OK
```

---

## Watchdog — comportamento esperado

### Log normal (sem travamento)
```
[WDT] Slot 0 registrado: gsmTask timeout=120000 ms
[WDT] Slot 1 registrado: meterTask timeout=90000 ms
```

### Log de recuperação (se gsmTask travar)
```
[WDT] ⚠ TIMEOUT slot 0 [gsmTask]: sem kick há 120003 ms (timeout=120000 ms, expire #1)
[WDT] Acionando recuperação para slot 0 [gsmTask]
[WDT] Recuperação gsmTask: deletando task travada...
[GSM] Hardware reset concluído
[WDT] gsmTask recriada com sucesso
```

### Ajuste de timeouts

No `main.cpp`, mude os valores ao registrar os slots:

```cpp
wdt.registerSlot(WDT_SLOT_GSM,   "gsmTask",   120000, onGsmWdtExpired);  // 2 min
wdt.registerSlot(WDT_SLOT_METER, "meterTask",  90000, onMeterWdtExpired); // 90s
```

---

## API NVS — referência rápida

```cpp
// Leitura
nvsConfig.getApn()            // "zap.vivo.com.br"
nvsConfig.getMqttHost()       // "broker.hivemq.com"
nvsConfig.getMqttPort()       // 1883
nvsConfig.isMqttTlsEnabled()  // false
nvsConfig.getMeterIntervalMs() // 30000

// Escrita (grava imediatamente no flash)
nvsConfig.setApn("zap.vivo.com.br");
nvsConfig.setMqttBroker("host", 1883, "user", "pass");
nvsConfig.setMqttTls(true, certPem);
nvsConfig.setMeterInterval(60000);  // 60s

// Reset de fábrica
nvsConfig.factoryReset();
```

---

## Próximos passos sugeridos (v1 → v3)

1. **OTA via GSM** — usar `AT+CFSGFIS` (sistema de arquivos interno) ou
   HTTPS direto com `AT+CHTTPSGET` para baixar firmware e gravar via
   `esp_ota_ops.h`. Complexidade alta — requer partição OTA no flash.

2. **Múltiplos medidores** — meterTask lê array de UARTs, preenche
   array de `meter_payload_t`, gsmTask publica cada um em tópico separado.

3. **Subscribe MQTT** — `AT+CMQTTSUB` para receber comandos remotos
   (mudar intervalo, solicitar leitura imediata, abrir/fechar relé).

4. **Fila de mensagens** — substituir EventGroup por `xQueue` para
   não perder leituras se a rede cair durante a janela de publicação.

5. **Flash encryption** — scripts já presentes em `scripts/flash_encryption/`
   para proteger chaves MQTT em produção.
