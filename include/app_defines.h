/**
 * @file app_defines.h
 * @brief Application Defines — FOX-RSIM v1
 *
 * Adaptado de:
 *   - Remote_Nic_LoRaWAN-main/include/app_defines.h (base de tags, guards, UART, pinos)
 *   - ESP32_SIM7600_EXS82W_PPPOS/include/app_defines.h (base para GSM/modem A7670SA — Fase 2)
 *
 * MUDANÇAS em relação ao original LoRaWAN:
 *   1. Removido tudo relativo a LoRaWAN (SX1276, portas LoRaWAN, configs OTAA/ABP).
 *   2. Removido tudo relativo a WiFi AP, mDNS, webserver.
 *   3. Mantido o guard USE_HARDWARE_REMOTE_V3_LIGHT = 1 (requisito do projeto).
 *   4. UART2 mantida com os mesmos pinos (RX=16, TX=17) e baudrate agora 300 bps (ABNT NBR 14522).
 *   5. Adicionadas tags [METER] e [ABNT] conforme requisito de logging.
 *   6. Adicionadas definições de pinos do módulo GSM A7670SA (TX=26, RX=27) — preparado para Fase 2.
 *   7. IS_PRODUCTION / IS_DEVELOPMENT mantidos idênticos ao original.
 *   8. UART_METER_BAUDRATE definida como 300 baud (ABNT).
 *   9. Removidos NVS keys, HTTP paths, LoRaWAN keys — desnecessários na Fase 1.
 */

#pragma once

#include <Arduino.h>

/**************************************************************************
  AMBIENTE: PRODUÇÃO OU DESENVOLVIMENTO
  - IS_PRODUCTION: sem logs de debug
  - IS_DEVELOPMENT: com logs de debug
  - Idêntico ao original LoRaWAN
**************************************************************************/
#if defined(CONFIG_LOG_DEFAULT_LEVEL_NONE)
#define IS_PRODUCTION  1
#define IS_DEVELOPMENT 0
#else
#define IS_PRODUCTION  0
#define IS_DEVELOPMENT 1
#endif

/**************************************************************************
  HARDWARE GUARD — Requisito: USE_HARDWARE_REMOTE_V3_LIGHT 1
  Mantido exatamente como no projeto LoRaWAN original para habilitar app_abnt.h
**************************************************************************/
#define USE_HARDWARE_NIC_WASION       0
#define USE_HARDWARE_REMOTE_V3_DEFAULT 0
#define USE_HARDWARE_REMOTE_V3_LIGHT   1   // ← guard obrigatório para app_abnt.h

#if (USE_HARDWARE_NIC_WASION + USE_HARDWARE_REMOTE_V3_DEFAULT + USE_HARDWARE_REMOTE_V3_LIGHT) != 1
#error "Apenas um hardware pode estar ativo. Verifique app_defines.h."
#endif

/**************************************************************************
  DEVICE
**************************************************************************/
#define DEVICE_PREFIX_NAME  "fox-rsim"
#define FIRMWARE_VERSION    "1.0-dev"

/**************************************************************************
  DEBUG TRACE TASKS
**************************************************************************/
#define USE_DEBUG_TRACE_TASKS 0

/**************************************************************************
  TAGS DE LOG — conforme requisito "[METER]" e "[ABNT]"
  Mantidas as demais tags do original para compatibilidade com os headers.
**************************************************************************/
#define TAG_DEBUG_DEVICE      "[DEVICE]"
#define TAG_DEBUG_METER       "[METER]"    // ← novo — requisito do projeto
#define TAG_DEBUG_ABNT        "[ABNT]"     // ← mantido do original
#define TAG_DEBUG_UART        "[UART]"
#define TAG_DEBUG_DATA_LOGGER "[DATA_LOGGER]"
#define TAG_DEBUG_DLMS        "[DLMS]"     // mantido para compatibilidade com app_abnt_imp.h

/**************************************************************************
  UART2 — PORTA ÓPTICA ABNT NBR 14522
  Norma ABNT NBR 14522 seção 3.1.1.1: "Velocidade: 9 600 Baud ± 2%"
  Pinos idênticos ao original LoRaWAN: RX=16, TX=17
  NOTA: o projeto original (Remote_Nic_LoRaWAN) tinha UART_METER_BAUDRATE
        comentado (9600) — o valor 300 baud foi incorretamente introduzido
        nesta adaptação. Corrigido para 9600 conforme a norma.
**************************************************************************/
HardwareSerial UART_METER(2);              // UART2 — mantido igual ao original LoRaWAN
#define UART_METER_BAUDRATE  9600          // ABNT NBR 14522 seção 3.1.1.1: 9600 baud
#define UART_METER_CONFIG    SERIAL_8N1    // 8 bits, sem paridade, 1 stop bit
#define PIN_METER_UART_TX    GPIO_NUM_17   // idêntico ao original
#define PIN_METER_UART_RX    GPIO_NUM_16   // idêntico ao original

/**************************************************************************
  GSM A7670SA — UART1 — FASE 2
  Pinos TX/RX confirmados pelo esquemático (Remota_Modem_Celular.SchDoc).
  ATENÇÃO: GSM_MODEM_RESET_PIN e GSM_MODEM_IGT_PIN precisam ser verificados
  no esquemático — estão marcados como TODO abaixo.
**************************************************************************/
#define USE_GSM_A7670SA          1             // Fase 2 habilitada

#define GSM_MODEM_TX             GPIO_NUM_26
#define GSM_MODEM_RX             GPIO_NUM_27
#define GSM_MODEM_BAUDRATE       115200
#define GSM_MODEM_NUM_UART       1             // UART_NUM_1

// TODO: verificar no esquemático Remota_Modem_Celular.SchDoc
#define GSM_MODEM_RESET_PIN      GPIO_NUM_33   // ← VERIFICAR NO ESQUEMÁTICO
#define GSM_MODEM_IGT_PIN        GPIO_NUM_32   // ← VERIFICAR NO ESQUEMÁTICO (PWRKEY)

/**************************************************************************
  MQTT — broker público HiveMQ para validação do protótipo (sem TLS,
  sem autenticação). Trabalho futuro: broker privado com TLS na porta 8883
  e autenticação por dispositivo.
**************************************************************************/
#define MQTT_BROKER_HOST         "broker.hivemq.com"
#define MQTT_BROKER_PORT         1883          // sem TLS
#define MQTT_USER                ""
#define MQTT_PASS                ""
// MQTT_CLIENT_ID e MQTT_TOPIC_METER são gerados em runtime com o SN do medidor:
//   clientId → "foxrsim<SN>"     ex: foxrsim7027958
//   topic    → "fox/rsim/<SN>"   ex: fox/rsim/7027958
// Isso garante unicidade quando múltiplos dispositivos usam o mesmo broker.

/**************************************************************************
  APN — Vivo
**************************************************************************/
#define GSM_APN                  "zap.vivo.com.br"
#define GSM_APN_USER             ""   // Vivo não exige usuário
#define GSM_APN_PASS             ""   // Vivo não exige senha

/**************************************************************************
  PINO LED STATUS
**************************************************************************/
#define PIN_LED_STATUS       GPIO_NUM_2

/**************************************************************************
  RxPullSelector — GPIO5
  ATENÇÃO: No esquemático da PCB (Remota_Modem_Celular), IO5 NÃO é VCC
  da cabeça óptica. Ele controla o seletor de pull do RX2 via transistores Q1/Q2:
    - OUTPUT LOW  = pull-down ativo → modo óptico ABNT (fotodetector da cabeça)
    - OUTPUT HIGH = pull-up ativo  → modo PIMA (sinal invertido RS-232)
  Para ABNT NBR 14522 com cabeça óptica: manter LOW.
  O VCC 5V da cabeça óptica vem da alimentação da PCB (não controlado por GPIO).

  NOME ANTIGO: PIN_OUTPUT_CABLE_OPTICAL — renomeado para refletir função real no HW.
**************************************************************************/
#if (USE_HARDWARE_REMOTE_V3_DEFAULT || USE_HARDWARE_REMOTE_V3_LIGHT)
#define PIN_RX_PULL_SELECTOR     GPIO_NUM_5   // LOW = ABNT óptico | HIGH = PIMA
#define PIN_OUTPUT_CABLE_OPTICAL GPIO_NUM_5   // alias mantido para compatibilidade
#endif

/**************************************************************************
  EVENT GROUP BITS
  Centralizados aqui — não redefinir em outros arquivos.
**************************************************************************/
#define NETWORK_CONNECTED_BIT   BIT0   // reservado (compatibilidade LoRaWAN)
#define METER_CONNECTED_BIT     BIT1   // medidor: sessão ABNT aberta com sucesso
#define METER_DATA_READY_BIT    BIT2   // medidor: novo pacote pronto para envio GSM
#define GSM_CONNECTED_BIT       BIT3   // GSM: PPPoS conectado e IP obtido
#define MQTT_CONNECTED_BIT      BIT4   // MQTT: broker conectado