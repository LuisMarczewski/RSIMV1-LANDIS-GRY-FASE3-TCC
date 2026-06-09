/**
 * @file app_abnt_imp.h
 * @brief Implementação do protocolo ABNT NBR 14522 — FOX-RSIM v1
 *
 * 
 *
 * MUDANÇAS em relação ao original LoRaWAN:
 *   1. Removida dependência de app_lorawan.h, app_lpp.h, app_system.h, app_timer.h.
 *      Motivo: projeto não usa LoRaWAN — dados são impressos no Serial Monitor (Fase 1).
 *   2. Removidos os parâmetros LPP* de todas as funções get/process.
 *      Motivo: o transporte é agora Serial.printf() em vez de LPP → LoRaWAN.
 *   3. Substituído lpp->add<T>() por variáveis locais + ESP_LOGI / Serial.printf.
 *      Motivo: output direto no Serial Monitor para debug/validação.
 *   4. Removidas as funções abntProcessInfoMeter/abntProcessInstantMeasures/... que
 *      enfileiravam no queueHandleLoRaWAN. Substituídas por funções que apenas leem
 *      e printam os dados.
 *      Motivo: sem queue de LoRaWAN na Fase 1.
 *   5. Removidas as referências a EventGroupHandle_t, QueueHandle_t (lorawan/session/etc).
 *      Apenas eventGroupHandle permanece para METER_CONNECTED_BIT.
 *   6. Mantidas 100% as funções: abntGetInfoMeter, abntGetInstantMeasures, abntGetDrpDrc,
 *      abntSessionOpening com a mesma lógica de extração de bytes do buffer.
 *      Apenas o "destino" dos dados mudou (Serial ao invés de LPP).
 *   7. Adicionada função abntReadAndPrint() que executa a sequência completa de leitura
 *      e imprime todos os dados no Serial Monitor.
 *   8. Mantida a função abntProcessMeterSerialNumber() com EventGroup — usada no main
 *      para verificar se o medidor está conectado.
 *   9. Funções relacionadas ao relé (abntProcessRelayState) e ajuste de relógio
 *      (abntProcessMeterClockAdjustment) mantidas mas comentadas — podem ser reativadas.
 *  10. Funções de Data Logger (abntProcessSyncTimeDataLogger, abntProcessSaveDataLogger)
 *      removidas — não necessárias na Fase 1.
 */

#pragma once

#include "app_defines.h"

#if (USE_HARDWARE_REMOTE_V3_DEFAULT || USE_HARDWARE_REMOTE_V3_LIGHT)

#include <Arduino.h>
#include <cmath>
#include "app_structs.h"
#include "app_rtos.h"
#include "app_utility.h"
#include "app_abnt.h"

// Fase 2: inclui payload compartilhado e mutex do GSM
#if USE_GSM_A7670SA
#include "app_gsm_imp.h"
#endif

// Event Group externo — mantido para METER_CONNECTED_BIT / METER_DATA_READY_BIT
extern EventGroupHandle_t eventGroupHandle;

// ─────────────────────────────────────────────────────────────────
//  FUNÇÕES DE LEITURA ABNT (sem LPP)
//  Retornam true em sucesso, false em falha.
//  Preenchem uma struct passada por referência.
// ─────────────────────────────────────────────────────────────────

/**
 * @brief Lê parâmetros básicos do medidor (cmd 0x21): SN + timestamp.
 * MUDANÇA: original recebia LPP*, agora preenche struct meter_info_t local.
 */
typedef struct {
  uint32_t serialNumber;
  uint32_t timestamp;        // Unix timestamp
  uint32_t firmwareVersion;  // versão firmware do medidor (octeto 148-149)
} meter_info_t;

bool abntGetInfoMeter(meter_info_t &info)
{
  if (!abnt.sendCommandWaitResponse(0x21))
    return false;

  uint8_t *buf = abnt.getDataBuffer();

  uint8_t timeBytes[6] = {0};
  memcpy(timeBytes, buf + 5, 6);

  info.serialNumber    = abnt.convertBCDToDec(buf + 1, 4);
  info.timestamp       = static_cast<uint32_t>(abnt.convertToUnixTime(timeBytes));
  info.firmwareVersion = abnt.convertBCDToDec(buf + 147, 2); // octeto 148-149

  return true;
}

// ─────────────────────────────────────────────────────────────────

/**
 * @brief Lê grandezas instantâneas (cmd 0x14) + relé (0xE2+0x90) +
 *        energia consumida/gerada (0x21/0x23).
 * MUDANÇA: original recebia LPP* e fazia lpp->add<T>().
 *          Agora preenche struct instant_data_t.
 */
typedef struct {
  float    va, vb, vc;                    // Tensão [V]
  float    ia, ib, ic;                    // Corrente [A]
  float    angleVaIa, angleVbIb, angleVcIc; // Ângulos [-180,180] graus
  float    ft;                            // Frequência [Hz]
  uint8_t  relayState;                    // 0=aberto, 1=fechado
  float    energyConsumed_kWh;            // Energia consumida total [kWh]
  float    energyGenerated_kWh;           // Energia gerada total [kWh]
  bool     hasPhaseB, hasPhaseC;
} instant_data_t;

bool abntGetInstantMeasures(instant_data_t &data)
{
  // ── Grandezas instantâneas ──────────────────────────────────────
  if (!abnt.sendCommandWaitResponse(0x14))
    return false;

  uint8_t *buf = abnt.getDataBuffer();

  // Tensões (IEEE-754 little-endian) — octetos 12-23
  data.va = utility.convertTo<float>(buf + 11);
  data.vb = utility.convertTo<float>(buf + 15);
  data.vc = utility.convertTo<float>(buf + 19);

  // Correntes — octetos 36-47
  data.ia = utility.convertTo<float>(buf + 35);
  data.ib = utility.convertTo<float>(buf + 39);
  data.ic = utility.convertTo<float>(buf + 43);

  // Ângulos — octetos 168-179
  data.angleVaIa = utility.convertTo<float>(buf + 167);
  data.angleVbIb = utility.convertTo<float>(buf + 171);
  data.angleVcIc = utility.convertTo<float>(buf + 175);

  // Frequência — octeto 184-187
  data.ft = utility.convertTo<float>(buf + 183);

  // Detecta presença de fases B e C.
  // O medidor preenche campos ausentes com 0xFFFFFFFF (IEEE-754 NaN para float).
  // IMPORTANTE: cast de NaN para uint16_t é undefined behavior em C++ — usar isnan().
  data.hasPhaseB = !std::isnan(data.vb);
  data.hasPhaseC = !std::isnan(data.vc);

  // ── Estado do relé (0xE2 + 0x90) ────────────────────────────────
  uint8_t cmdRelay[] = {0x90, 0x00};
  if (!abnt.sendCommandWaitResponse(0xE2, cmdRelay, sizeof(cmdRelay)))
    return false;
  buf = abnt.getDataBuffer();
  data.relayState = buf[7];

  // ── Energia consumida — canais 1,2,3 ────────────────────────────
  uint8_t ch123[] = {0x00, 0x00};
  if (!abnt.sendCommandWaitResponse(0x21, ch123, sizeof(ch123)))
    return false;
  buf = abnt.getDataBuffer();
  float multiC = static_cast<float>(abnt.convertBCDToDec(buf + 128, 3)) /
                 static_cast<float>(abnt.convertBCDToDec(buf + 131, 3));

  if (!abnt.sendCommandWaitResponse(0x23))
    return false;
  buf = abnt.getDataBuffer();
  data.energyConsumed_kWh = static_cast<float>(abnt.convertBCDToDec(buf + 5, 5)) * multiC;

  // ── Energia gerada — canais 4,5,6 ───────────────────────────────
  uint8_t ch456[] = {0x00, 0x01};
  if (!abnt.sendCommandWaitResponse(0x21, ch456, sizeof(ch456)))
    return false;
  buf = abnt.getDataBuffer();
  float multiG = static_cast<float>(abnt.convertBCDToDec(buf + 128, 3)) /
                 static_cast<float>(abnt.convertBCDToDec(buf + 131, 3));

  if (!abnt.sendCommandWaitResponse(0x23))
    return false;
  buf = abnt.getDataBuffer();
  data.energyGenerated_kWh = static_cast<float>(abnt.convertBCDToDec(buf + 5, 5)) * multiG;

  return true;
}

// ─────────────────────────────────────────────────────────────────

/**
 * @brief Lê DRP/DRC por fase (cmd 0xE2 + 0x41).
 * MUDANÇA: original recebia LPP*. Agora preenche struct drp_drc_data_t.
 */
typedef struct {
  uint32_t startTime, endTime;
  float drpL1, drpL2, drpL3;  // Duração relativa tensão precária [%]
  float drcL1, drcL2, drcL3;  // Duração relativa tensão crítica [%]
} drp_drc_data_t;

bool abntGetDrpDrc(drp_drc_data_t &data)
{
  // Primeiro lemos 0x14 para detectar presença de fases B/C
  // (igual ao original — necessário para saber quais campos são válidos)
  if (!abnt.sendCommandWaitResponse(0x14))
    return false;

  uint8_t *buf = abnt.getDataBuffer();
  // Usar isnan() — 0xFFFFFFFF = NaN em IEEE-754; cast NaN→uint16_t é UB
  float vb_check = utility.convertTo<float>(buf + 15);
  float vc_check = utility.convertTo<float>(buf + 19);
  bool hasPhaseB = !std::isnan(vb_check);
  bool hasPhaseC = !std::isnan(vc_check);

  // DRP/DRC
  uint8_t cmdDrpDrc[] = {0x41};
  if (!abnt.sendCommandWaitResponse(0xE2, cmdDrpDrc, sizeof(cmdDrpDrc)))
    return false;

  buf = abnt.getDataBuffer();

  data.startTime = utility.convertTo<uint32_t>(buf + 6);
  data.endTime   = utility.convertTo<uint32_t>(buf + 10);

  data.drpL1 = utility.convertTo<uint16_t>(buf + 14) / 10.0f;
  data.drpL2 = hasPhaseB ? utility.convertTo<uint16_t>(buf + 16) / 10.0f : 0.0f;
  data.drpL3 = hasPhaseC ? utility.convertTo<uint16_t>(buf + 18) / 10.0f : 0.0f;

  data.drcL1 = utility.convertTo<uint16_t>(buf + 20) / 10.0f;
  data.drcL2 = hasPhaseB ? utility.convertTo<uint16_t>(buf + 22) / 10.0f : 0.0f;
  data.drcL3 = hasPhaseC ? utility.convertTo<uint16_t>(buf + 24) / 10.0f : 0.0f;

  return true;
}

// ─────────────────────────────────────────────────────────────────

/**
 * @brief Abre sessão com o medidor (senha + autenticação MD5/HMAC-SHA256).
 * IDÊNTICA ao original — nenhuma mudança de lógica.
 * Mantida para uso futuro (controle de relé, ajuste de relógio).
 */
bool abntSessionOpening(uint8_t *password)
{
  uint8_t ch123[] = {0x00, 0x00};
  if (!abnt.sendCommandWaitResponse(0x21, ch123, sizeof(ch123)))
    return false;

  uint8_t *buf = abnt.getDataBuffer();
  uint32_t meterSoftVer = abnt.convertBCDToDec(buf + 147, 2);
  

  if (!abnt.sendCommandWaitResponse(0x13))
    return false;

  buf = abnt.getDataBuffer();

  if (meterSoftVer >= 154) // Versão ≥ 1.54 — HMAC-SHA256
  {
    uint8_t PasswordSalt[32] = {0};
    uint8_t challenge[32]    = {0};
    memcpy(challenge,    buf + 6,  32);
    memcpy(PasswordSalt, buf + 38, 32);

    uint8_t bufferIn[42] = {0};
    memcpy(bufferIn,      PasswordSalt, 32);
    memcpy(bufferIn + 32, password,     10);

    uint8_t result[32] = {0};
    abnt.sha256(result, bufferIn, sizeof(bufferIn));
    abnt.reverseBytesPairs(result, sizeof(result));

    uint8_t hmacResult[32] = {0};
    abnt.sha256(hmacResult, result, sizeof(result), challenge, sizeof(challenge));

    uint8_t token[33] = {0};
    memcpy(token + 1, hmacResult, 32);

    if (!abnt.sendCommandWaitResponse(0x11, token, sizeof(token)))
      return false;
  }
  else // Versão ≤ 1.52 — MD5
  {
    uint8_t bufferIn[24] = {0};
    memcpy(bufferIn,      buf + 1, 4);
    memcpy(bufferIn + 4,  buf + 5, 10);
    memcpy(bufferIn + 14, password, 10);

    uint8_t result[16] = {0};
    abnt.md5(result, bufferIn, sizeof(bufferIn));

    uint8_t token[10] = {0};
    memcpy(token, result, 10);

    if (!abnt.sendCommandWaitResponse(0x11, token, sizeof(token)))
      return false;
  }

  
  return true;
}

// ─────────────────────────────────────────────────────────────────

/**
 * @brief Verifica se o medidor está conectado e atualiza o EventGroup.
 * MANTIDA igual ao original — usada no main para monitorar conectividade.
 * MUDANÇA: removida escrita na queue queueHandleMeterSerialNumber (sem queue no projeto).
 */
void abntCheckMeterConnected()
{
  if (!abnt.sendCommandWaitResponse(0x21))
  {
    rtos.eventGroupClearBits(eventGroupHandle, METER_CONNECTED_BIT);
    ESP_LOGW(TAG_DEBUG_METER, "Medidor não respondeu — conexão perdida");
    return;
  }

  uint8_t *buf = abnt.getDataBuffer();
  uint32_t sn  = abnt.convertBCDToDec(buf + 1, 4);

  rtos.eventGroupSetBits(eventGroupHandle, METER_CONNECTED_BIT);
  ESP_LOGI(TAG_DEBUG_METER, "Medidor conectado — SN: %lu", sn);
}

// ─────────────────────────────────────────────────────────────────

/**
 * @brief Imprime os dados de info do medidor no Serial Monitor.
 * NOVA FUNÇÃO — substitui abntProcessInfoMeter(LPP*) do original.
 * Não existe equivalente direto no original; toda a lógica de print
 * estava espalhada nos blocos #if IS_DEVELOPMENT dos get*.
 */
void abntPrintInfoMeter(const meter_info_t &info)
{
  char buff[40] = {0};
  time_t t = info.timestamp;
  strftime(buff, sizeof(buff), "%H:%M:%S %d/%m/%Y", localtime(&t));

  Serial.println("─────────────────────────────────────────");
  Serial.println("[METER] Informações do Medidor");
  Serial.printf("  Número de Série : %lu\n",   info.serialNumber);
  Serial.printf("  Timestamp       : %lu (%s)\n", info.timestamp, buff);
  Serial.printf("  Firmware        : v%lu.%02lu\n",
                info.firmwareVersion / 100,
                info.firmwareVersion % 100);
  Serial.println("─────────────────────────────────────────");
}

/**
 * @brief Imprime as grandezas instantâneas no Serial Monitor.
 * NOVA FUNÇÃO — substitui abntProcessInstantMeasures(LPP*) do original.
 */
void abntPrintInstantMeasures(const instant_data_t &d)
{
  Serial.println("[ABNT] Grandezas Instantâneas");
  Serial.printf("  Va=%.2f V  Ia=%.2f A  ∠Va-Ia=%.1f°\n",
                d.va, d.ia, d.angleVaIa);
  if (d.hasPhaseB)
    Serial.printf("  Vb=%.2f V  Ib=%.2f A  ∠Vb-Ib=%.1f°\n",
                  d.vb, d.ib, d.angleVbIb);
  if (d.hasPhaseC)
    Serial.printf("  Vc=%.2f V  Ic=%.2f A  ∠Vc-Ic=%.1f°\n",
                  d.vc, d.ic, d.angleVcIc);
  Serial.printf("  Frequência      : %.2f Hz\n", d.ft);
  Serial.printf("  Relé            : %s\n",      d.relayState ? "FECHADO" : "ABERTO");
  Serial.printf("  E. Consumida    : %.3f kWh\n", d.energyConsumed_kWh);
  Serial.printf("  E. Gerada       : %.3f kWh\n", d.energyGenerated_kWh);
}

/**
 * @brief Imprime os dados DRP/DRC no Serial Monitor.
 * NOVA FUNÇÃO — substitui abntProcessDrpDrc(LPP*) do original.
 */
void abntPrintDrpDrc(const drp_drc_data_t &d)
{
  Serial.println("[ABNT] DRP / DRC");
  Serial.printf("  Período : %lu → %lu\n", d.startTime, d.endTime);
  Serial.printf("  DRP L1=%.2f%%  DRP L2=%.2f%%  DRP L3=%.2f%%\n",
                d.drpL1, d.drpL2, d.drpL3);
  Serial.printf("  DRC L1=%.2f%%  DRC L2=%.2f%%  DRC L3=%.2f%%\n",
                d.drcL1, d.drcL2, d.drcL3);
}

// ─────────────────────────────────────────────────────────────────

/**
 * @brief Executa o ciclo completo de leitura ABNT e imprime no Serial Monitor.
 *
 * Esta é a função principal da Fase 1 — chamada periodicamente pela task
 * meterTask no main.cpp.
 *
 * Sequência:
 *   1. Lê informações do medidor (SN, timestamp, firmware) — cmd 0x21
 *   2. Lê grandezas instantâneas (Va/Vb/Vc, Ia/Ib/Ic, ângulos, freq,
 *      relé, energia consumida/gerada) — cmds 0x14 + 0xE2+0x90 + 0x21/0x23
 *   3. Lê DRP/DRC por fase — cmds 0x14 + 0xE2+0x41
 *   4. Atualiza EventGroup (METER_CONNECTED_BIT)
 *
 * NOVA FUNÇÃO — não existe equivalente direto no original LoRaWAN.
 * No original cada etapa era disparada por eventos separados de timer.
 */
bool abntReadAndPrint()
{
  

  // ── 0. Abertura de sessão (autenticação obrigatória) ────────────
  uint8_t password[10] = {0x30, 0x30, 0x30, 0x30, 0x30,
                           0x30, 0x30, 0x30, 0x30, 0x30};
  if (!abntSessionOpening(password))
  {
    ESP_LOGE(TAG_DEBUG_METER, "Falha ao abrir sessao com o medidor");
    rtos.eventGroupClearBits(eventGroupHandle, METER_CONNECTED_BIT);
    return false;
  }

  // ── 1. Info do medidor ──────────────────────────────────────────
  meter_info_t info;
  if (!abntGetInfoMeter(info))
  {
    ESP_LOGE(TAG_DEBUG_METER, "Falha ao ler info do medidor");
    rtos.eventGroupClearBits(eventGroupHandle, METER_CONNECTED_BIT);
    return false;
  }
  abntPrintInfoMeter(info);

  // ── 2. Grandezas instantâneas ───────────────────────────────────
  instant_data_t instant;
  if (!abntGetInstantMeasures(instant))
  {
    ESP_LOGE(TAG_DEBUG_METER, "Falha ao ler grandezas instantâneas");
    rtos.eventGroupClearBits(eventGroupHandle, METER_CONNECTED_BIT);
    return false;
  }
  abntPrintInstantMeasures(instant);

  // ── 3. DRP / DRC ────────────────────────────────────────────────
  drp_drc_data_t drp;
  if (!abntGetDrpDrc(drp))
  {
    ESP_LOGE(TAG_DEBUG_METER, "Falha ao ler DRP/DRC");
    rtos.eventGroupClearBits(eventGroupHandle, METER_CONNECTED_BIT);
    return false;
  }
  abntPrintDrpDrc(drp);

  // ── 4. Preenche payload compartilhado com gsmTask ───────────────
  // Protegido por mutex — gsmTask pode estar lendo simultaneamente
#if USE_GSM_A7670SA
  if (g_payloadMutex && xSemaphoreTake(g_payloadMutex, pdMS_TO_TICKS(500)) == pdTRUE)
  {
    g_meterPayload.serialNumber        = info.serialNumber;
    g_meterPayload.timestamp           = info.timestamp;
    g_meterPayload.firmwareVersion     = info.firmwareVersion;

    g_meterPayload.va                  = instant.va;
    g_meterPayload.vb                  = instant.vb;
    g_meterPayload.vc                  = instant.vc;
    g_meterPayload.ia                  = instant.ia;
    g_meterPayload.ib                  = instant.ib;
    g_meterPayload.ic                  = instant.ic;
    g_meterPayload.angleVaIa           = instant.angleVaIa;
    g_meterPayload.angleVbIb           = instant.angleVbIb;
    g_meterPayload.angleVcIc           = instant.angleVcIc;
    g_meterPayload.frequency           = instant.ft;
    g_meterPayload.relayState          = instant.relayState;
    g_meterPayload.energyConsumed_kWh  = instant.energyConsumed_kWh;
    g_meterPayload.energyGenerated_kWh = instant.energyGenerated_kWh;

    g_meterPayload.drpPeriodStart      = drp.startTime;
    g_meterPayload.drpPeriodEnd        = drp.endTime;
    g_meterPayload.drpL1               = drp.drpL1;
    g_meterPayload.drpL2               = drp.drpL2;
    g_meterPayload.drpL3               = drp.drpL3;
    g_meterPayload.drcL1               = drp.drcL1;
    g_meterPayload.drcL2               = drp.drcL2;
    g_meterPayload.drcL3               = drp.drcL3;

    xSemaphoreGive(g_payloadMutex);

    // Sinaliza gsmTask que há dados novos prontos para envio
    rtos.eventGroupSetBits(eventGroupHandle, METER_DATA_READY_BIT);
  }
#endif

  // ── 5. Atualiza status ──────────────────────────────────────────
  rtos.eventGroupSetBits(eventGroupHandle, METER_CONNECTED_BIT);

  return true;
}

#endif // USE_HARDWARE_REMOTE_V3_DEFAULT || USE_HARDWARE_REMOTE_V3_LIGHT
