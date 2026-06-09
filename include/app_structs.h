/**
 * @file app_structs.h
 * @brief Application Structures — FOX-RSIM v1
 *
 * Adaptado de Remote_Nic_LoRaWAN-main/include/app_structs.h
 *
 * MUDANÇAS em relação ao original LoRaWAN:
 *   1. Removidas structs DLMS/NIC Wasion (USE_HARDWARE_NIC_WASION) — hardware não utilizado.
 *   2. Removidas structs de LoRaWAN (lorawan_packet_t, lorawanConfig_t) — sem LoRaWAN na Fase 1.
 *   3. Removidas structs de storage NVS (storage_t, adminConfig_t, wifiConfig_t) — não usadas.
 *   4. Mantidas: meter_protocol_index_t, instant_measures_t, logger_t e demais structs
 *      necessárias para compatibilidade com app_abnt_imp.h.
 *   5. Mantido o bloco #if (USE_HARDWARE_REMOTE_V3_DEFAULT || USE_HARDWARE_REMOTE_V3_LIGHT)
 *      idêntico ao original para não quebrar o guard de app_abnt_imp.h.
 *   6. Removido o enum de eventos timered (EVENT_*) — substituído por loop simples no main.
 *      Mantida a struct clock_adjustment_t pois é referenciada em app_abnt_imp.h.
 */

#pragma once

#include <Arduino.h>
#include "app_defines.h"

/*********************************
  CLOCK ADJUSTMENT — mantido idêntico ao original
*********************************/
typedef struct
{
  uint8_t minutes;  // Minutos para ajuste do relógio
  bool increment;   // true = incrementar, false = decrementar
} clock_adjustment_t;

#if (USE_HARDWARE_REMOTE_V3_DEFAULT || USE_HARDWARE_REMOTE_V3_LIGHT)

/*********************************
  PROTOCOL INDEX — mantido idêntico ao original
*********************************/
typedef enum
{
  PROTOCOL_INDEX_ABNT_14522 = 0,
  PROTOCOL_INDEX_PIMA,
  PROTOCOL_INDEX_ABNT_14522_23,
  PROTOCOL_INDEX_ELO_OWNER,
} meter_protocol_index_t;

/*********************************
  MACRO PROTOCOL — mantido idêntico ao original
*********************************/
#define PROTOCOL_INDEX_IS_ABNT(protocol) ((protocol) == PROTOCOL_INDEX_ABNT_14522)
#define PROTOCOL_INDEX_IS_PIMA_LIKE(protocol) \
  ((protocol) == PROTOCOL_INDEX_PIMA || \
   (protocol) == PROTOCOL_INDEX_ABNT_14522_23 || \
   (protocol) == PROTOCOL_INDEX_ELO_OWNER)

/*********************************
  INSTANT MEASURES — mantida idêntica ao original
  Usada em app_abnt_imp.h (abntProcessSaveDataLogger)
*********************************/
typedef struct
{
  uint32_t id          = UINT32_MAX;
  uint16_t va          = UINT16_MAX;
  uint16_t ia          = UINT16_MAX;
  uint16_t phi_va_ia   = UINT16_MAX;
  uint16_t vb          = UINT16_MAX;
  uint16_t ib          = UINT16_MAX;
  uint16_t phi_vb_ib   = UINT16_MAX;
  uint16_t vc          = UINT16_MAX;
  uint16_t ic          = UINT16_MAX;
  uint16_t phi_vc_ic   = UINT16_MAX;
  uint16_t ft          = UINT16_MAX;
  uint32_t etc         = UINT32_MAX;
  uint32_t etg         = UINT32_MAX;
  uint32_t etri        = UINT32_MAX;
  uint32_t etrc        = UINT32_MAX;
} instant_measures_t;

/*********************************
  LOGGER — mantidas idênticas ao original
  Usadas em abntProcessSaveDataLogger()
*********************************/
typedef struct
{
  uint32_t serialNumber;
  uint32_t timestamp;
  float va, vb, vc;
  float ia, ib, ic;
  float angleVaIa, angleVbIb, angleVcIc;
  float ft;
  float etc, etg;
} logger_instant_measures_t;

typedef struct
{
  uint32_t serialNumber;
  uint32_t startTimestamp, endTimestamp;
  float drpL1, drpL2, drpL3;
  float drcL1, drcL2, drcL3;
} logger_quality_measures_t;

typedef struct
{
  logger_instant_measures_t instant;
  logger_quality_measures_t quality;
} logger_t;

#endif // USE_HARDWARE_REMOTE_V3_DEFAULT || USE_HARDWARE_REMOTE_V3_LIGHT