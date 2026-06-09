# FOX-RSIM v1 — Módulo de Telemetria para Medidores de Energia

<p align="center">
  <img src="docs/board_front.png" width="420" alt="FOX-RSIM v1 — Vista frontal"/>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/platform-ESP32-blue?style=flat-square&logo=espressif" />
  <img src="https://img.shields.io/badge/protocolo-ABNT%20NBR%2014522-green?style=flat-square" />
  <img src="https://img.shields.io/badge/conectividade-GSM%204G%20LTE-orange?style=flat-square" />
  <img src="https://img.shields.io/badge/status-funcionando-brightgreen?style=flat-square" />
  <img src="https://img.shields.io/badge/framework-ESP--IDF%20%2B%20Arduino-red?style=flat-square" />
</p>

Módulo embarcado de telemetria IoT desenvolvido pela **Fox IoT** para leitura remota de medidores de energia elétrica via porta óptica (ABNT NBR 14522), com envio dos dados via **GSM 4G** para broker MQTT acessível de qualquer lugar.

---

## 📷 Hardware

<p align="center">
  <img src="docs/board_front.png" width="400" alt="FOX-RSIM v1 — Vista frontal" />
  &nbsp;&nbsp;
  <img src="docs/board_angle.png" width="400" alt="FOX-RSIM v1 — Vista em perspectiva" />
</p>
<p align="center">
  <em>FOX-RSIM v1 — Render 3D da PCB (frente e perspectiva)</em>
</p>

### Componentes principais visíveis na placa
- **ESP32-WROOM-32** — Microcontrolador principal
- **A7670SA-LASC** — Módulo GSM 4G LTE (shield cinza)
- **Slot SIM** — Nano SIM (canto superior direito)
- **USB-C** — Alimentação e programação
- **Capacitor tântalo AVX D-CASE** — Filtragem de alimentação GSM
- **Conector óptico** — Interface com a cabeça óptica do medidor

---

## 🏗️ Arquitetura do Sistema

```
┌─────────────────────────────────────────────────────────┐
│                      FOX-RSIM v1                        │
│                                                         │
│  ┌──────────────┐   ABNT NBR 14522   ┌───────────────┐  │
│  │   ESP32      │◄───────────────────│ Landis+Gyr    │  │
│  │  WROOM-32    │   UART2 9600 baud  │    E450       │  │
│  │              │   Porta óptica     └───────────────┘  │
│  │              │                                       │
│  │              │   AT Commands MQTT                    │
│  │              │◄───────────────────┌───────────────┐  │
│  │              │   UART1 115200     │  A7670SA      │  │
│  └──────────────┘                   │  GSM 4G LTE   │  │
│                                     └───────┬───────┘  │
└─────────────────────────────────────────────┼───────────┘
                                              │ LTE / 4G
                                              ▼
                                   ┌──────────────────┐
                                   │   Broker MQTT    │
                                   │ broker.hivemq.com│
                                   └────────┬─────────┘
                                            │ Internet
                                   ┌────────▼─────────┐
                                   │    Dashboard     │
                                   │  Concessionária  │
                                   │  (qualquer lugar)│
                                   └──────────────────┘
```

---

## ⚙️ Especificações de Hardware

| Componente | Especificação |
|---|---|
| MCU | ESP32-WROOM-32 (Xtensa LX6 dual-core 240MHz) |
| Módulo GSM | SIMCOM A7670SA-LASC (4G LTE Cat-1) |
| Medidor compatível | Landis+Gyr E450 B1C3 |
| Alimentação | USB-C 5V ou VIN |
| Reguladores | AP62300 (3.8V para GSM) + AZ1117CH2 (3.3V para ESP32) |
| SIM Card | Nano SIM |
| Antena GSM | Antena planar integrada na PCB |
| Dimensões PCB | FOX-RSIM v2 2026 |

### Pinagem ESP32

| Sinal | GPIO | Função |
|---|---|---|
| MODEM_TX | GPIO 26 | UART1 → A7670SA RX |
| MODEM_RX | GPIO 27 | UART1 ← A7670SA TX |
| MODEM_PWR | GPIO 8 | Controle de energia do modem |
| MODEM_RESET | GPIO 9 | Reset do modem (via Q6 MMBT3904) |
| Medidor TX | GPIO 17 | UART2 → Porta óptica |
| Medidor RX | GPIO 16 | UART2 ← Porta óptica |
| RxPullSelector | GPIO 5 | Seletor pull óptico/PIMA |
| LED Status | GPIO 2 (IO34) | Indicador de status |
| GPIO0 | GPIO 0 | MCU Communication Circuit |

### Modos da Porta Óptica (CN3 — BR7MN2-04)

| Modo | Jumper CN2 | Descrição |
|---|---|---|
| PIMA | pinos 1–2 | Pull-up ativo (RS-232 invertido) |
| ABNT | pinos 1–2–3 | Pull-down ativo (fotodetector óptico) |
| Saída Usuário | pinos 1–4 | Saída de sinal para usuário |

---

## 📡 Protocolo de Comunicação

### Leitura do Medidor
- **Protocolo**: ABNT NBR 14522
- **Interface**: Porta óptica com cabeça magnética
- **UART**: 9600 baud, 8N1
- **Intervalo**: a cada **30 segundos**
- **GPIO5 LOW** = modo ABNT óptico (padrão)

### Envio via GSM
- **Módulo**: A7670SA com **AT MQTT nativo** (sem PPPoS)
- **Protocolo**: MQTT 3.1.1, QoS 1
- **Broker**: `broker.hivemq.com:1883`
- **Tópico**: `fox/rsim/<SN_medidor>`
- **Client ID**: `foxrsim<SN_medidor>`

> **Multi-dispositivo**: Client ID e tópico são gerados em runtime com o número de série do medidor lido via ABNT. O mesmo firmware pode ser instalado em qualquer quantidade de módulos sem alteração de código.

> **Decisão arquitetural**: A Vivo (LTE) mantém contexto PDP *always-on*, impedindo PPPoS via `ATD*99#`. Por isso utilizamos os comandos AT MQTT nativos do A7670SA que aproveitam o bearer já ativo diretamente.

---

## 📦 Payload MQTT

Publicado a cada 30s no tópico `fox/rsim/<SN>`:

```json
{
  "sn": 7027958,
  "ts": 1773250790,
  "fw": 152,
  "va": 227.90,
  "vb": 228.08,
  "ia": 0.00,
  "ib": 0.00,
  "ang_a": 0.0,
  "ang_b": 0.0,
  "freq": 59.90,
  "relay": 1,
  "e_cons": 2579.532,
  "e_gen": 1.580,
  "drp_start": 1772068800,
  "drp_end": 1772673600,
  "drp_l1": 12.90,
  "drp_l2": 15.00,
  "drp_l3": 0.00,
  "drc_l1": 0.00,
  "drc_l2": 0.00,
  "drc_l3": 0.00
}
```

| Campo | Descrição | Unidade |
|---|---|---|
| `sn` | Número de série do medidor | — |
| `ts` | Timestamp Unix | s |
| `fw` | Versão do firmware do medidor | — |
| `va` / `vb` | Tensão fase A / B | V |
| `ia` / `ib` | Corrente fase A / B | A |
| `ang_a` / `ang_b` | Ângulo Va-Ia / Vb-Ib | ° |
| `freq` | Frequência da rede elétrica | Hz |
| `relay` | Estado do relé (1=fechado / 0=aberto) | — |
| `e_cons` | Energia consumida acumulada | kWh |
| `e_gen` | Energia gerada acumulada (GD) | kWh |
| `drp_start` / `drp_end` | Período de apuração DRP/DRC | Unix |
| `drp_l1/l2/l3` | DRP por fase (PRODIST Módulo 8) | % |
| `drc_l1/l2/l3` | DRC por fase (PRODIST Módulo 8) | % |

---

## 💡 LED de Status

| Padrão | Significado |
|---|---|
| Pisca rápido (100ms on/off) | Sem rede GSM — iniciando ou sem sinal |
| Pisca médio (500ms on/off) | GSM conectado, aguardando leitura do medidor |
| Pulso lento (1s on / 200ms off) | Publicando dados via MQTT ✅ |

---

## 🧱 Software

### Stack
- **Framework**: ESP-IDF + Arduino (PlatformIO)
- **RTOS**: FreeRTOS
- **Plataforma**: pioarduino 55.03.37

### Tasks FreeRTOS

| Task | Core | Prioridade | Função |
|---|---|---|---|
| `meterTask` | 1 | 5 | Lê medidor via ABNT a cada 30s |
| `gsmTask` | 0 | 4 | Gerencia GSM e publica MQTT |
| `ledTask` | 1 | 1 | Controla LED de status |

### Fluxo gsmTask

```
1. gsmHardwareReset()  → pulso RESET + IGT, aguarda 3s
2. gsmUartInit()       → configura UART1 115200
3. gsmWaitReady()      → envia AT, aguarda OK (até 15x)
4. ATE0 + AT+CMEE=2 + AT+CGDCONT (APN)
5. Loop AT+CREG?       → aguarda registro 0,1 ou 0,5
6. AT+CSQ + AT+CGACT? + AT+CDNSCFG (DNS 8.8.8.8)
7. Loop:
   → xEventGroupWaitBits(METER_DATA_READY_BIT, 90s)
   → copia g_meterPayload (mutex)
   → buildJson() → ~292 bytes
   → mqttPublishAT(json, clientId, topic)
```

### Sequência AT MQTT

```
AT+CMQTTSTART              → OK (ou ERROR se já rodando — normal)
AT+CMQTTACCQ=0,"foxrsim7027958"  → OK
AT+CMQTTCONNECT=0,"tcp://broker.hivemq.com:1883",60,1 → +CMQTTCONNECT: 0,0
AT+CMQTTTOPIC=0,<len>      → >  → [envia tópico]  → OK
AT+CMQTTPAYLOAD=0,<len>    → >  → [envia JSON]    → OK
AT+CMQTTPUB=0,1,60,0       → +CMQTTPUB: 0,0
AT+CMQTTDISC=0,120         → +CMQTTDISC: 0,0
AT+CMQTTREL=0              → OK
```

---

## 📁 Estrutura do Projeto

```
FOX-RSIM-v1/
├── include/
│   ├── app_defines.h       # Configurações de hardware e rede
│   ├── app_gsm_imp.h       # GSM + AT MQTT nativo (A7670SA)
│   ├── app_abnt.h          # Interface protocolo ABNT NBR 14522
│   ├── app_abnt_imp.h      # Implementação ABNT
│   ├── app_structs.h       # Estruturas de dados compartilhadas
│   ├── app_rtos.h          # Wrappers FreeRTOS
│   ├── app_uart.h          # Abstração UART
│   └── app_utility.h       # Utilitários gerais
├── src/
│   └── main.cpp            # Entry point — criação das tasks
├── docs/
│   ├── board_front.png     # Render 3D frente
│   ├── board_angle.png     # Render 3D perspectiva
│   ├── schematic_main.png  # Esquemático principal (ESP32 + óptica)
│   ├── schematic_power.png # Esquemático alimentação + SIM
│   └── schematic_gsm.png   # Esquemático módulo A7670SA
├── partitions/
│   └── partitions.csv      # Tabela de partições ESP32
├── platformio.ini          # Configuração PlatformIO
└── sdkconfig.defaults      # Configuração ESP-IDF
```

---

## 📐 Esquemáticos

<details>
<summary><strong>ESP32 + Porta Óptica (clique para expandir)</strong></summary>
<br>
<img src="docs/schematic_main.png" width="100%" alt="Esquemático principal"/>
</details>

<details>
<summary><strong>Alimentação + Conector SIM (clique para expandir)</strong></summary>
<br>
<img src="docs/schematic_power.png" width="100%" alt="Esquemático de alimentação"/>
</details>

<details>
<summary><strong>Módulo GSM A7670SA (clique para expandir)</strong></summary>
<br>
<img src="docs/schematic_gsm.png" width="100%" alt="Esquemático GSM"/>
</details>

---

## 🚀 Como compilar e gravar

### Pré-requisitos
- [VSCode](https://code.visualstudio.com/) + [PlatformIO](https://platformio.org/)
- Python 3.x

### Passos

```bash
# 1. Clone o repositório
git clone https://github.com/SEU_USUARIO/FOX-RSIM-v1.git
cd FOX-RSIM-v1

# 2. Abra no VSCode com PlatformIO instalado

# 3. Ajuste em include/app_defines.h se necessário:
#    MQTT_BROKER_HOST, MQTT_BROKER_PORT, GSM_APN

# 4. Compile e grave
pio run --target upload

# 5. Monitor serial (115200 baud)
pio device monitor --baud 115200
```

### Log esperado ao funcionar

```
GSM: Modem pronto após 7 tentativas
AT: ATE0                    → OK
AT: AT+CREG?                → +CREG: 0,1   OK
AT: AT+CSQ                  → +CSQ: 21,99  OK
GSM: Rede OK — iniciando loop MQTT
...
[METER] Número de Série : 7027958
[ABNT] Va=227.90 V  Ia=0.00 A
MQTT: ✓ Publicado em 'fox/rsim/7027958' (292 bytes)
```

---

## 📋 Normas e Referências

| Norma | Descrição |
|---|---|
| ABNT NBR 14522 | Sistema de medição de energia elétrica — protocolo óptico |
| PRODIST Módulo 8 (ANEEL) | Qualidade da energia elétrica — DRP e DRC |
| SIMCOM A7670SA AT Manual | Referência de comandos AT do módulo GSM |

---

## 🔮 Roadmap

- [ ] Migração para HiveMQ Cloud com TLS (certificado ISRG Root X1 via `AT+CCERTDOWN`)
- [ ] Dashboard web para concessionária (Grafana Cloud)
- [ ] Configuração remota via MQTT (APN, broker, intervalo)
- [ ] OTA (Over-The-Air firmware update) via GSM
- [ ] Watchdog para reinício automático em travamentos
- [ ] Suporte a medidores trifásicos
- [ ] Armazenamento local com reenvio após reconexão

---

## 📄 Licença

Proprietário — © Fox IoT 2026. Todos os direitos reservados.

