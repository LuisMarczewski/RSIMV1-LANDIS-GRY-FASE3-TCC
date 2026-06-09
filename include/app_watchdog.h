/**
 * @file app_watchdog.h
 * @brief Watchdog de software para gsmTask e meterTask — FOX-RSIM v1
 *
 * PROBLEMA:
 *   A gsmTask pode travar em qualquer ponto que aguarde resposta AT
 *   (ex: atSend() esperando "+CMQTTCONNECT: 0,0" com timeout de 20s,
 *   mas o modem silencia e nunca responde).
 *   O hardware watchdog do ESP-IDF por padrão cobre apenas o loop() do
 *   Arduino (task "loopTask"), não tasks customizadas.
 *
 * SOLUÇÃO: Watchdog de SOFTWARE por task
 *   - Cada task "registra" um slot com um timeout máximo.
 *   - A task chama wdt.kick(<id>) a cada iteração do loop principal.
 *   - Uma "watchdogTask" dedicada verifica periodicamente se alguma
 *     task expirou e executa a ação de recuperação:
 *       • gsmTask  → reset do modem (GPIO RESET) + delete/recreate da task
 *       • meterTask → fecha sessão ABNT + reinicia UART do medidor
 *
 * INTEGRAÇÃO (em main.cpp):
 *   1. Inclua este header.
 *   2. Antes de criar as tasks: wdt.begin()
 *   3. Registre cada task: wdt.registerSlot(WDT_SLOT_GSM, "gsmTask", 120000)
 *   4. Dentro do loop de cada task: wdt.kick(WDT_SLOT_GSM)
 *   5. Forneça callbacks de recuperação: wdt.setRecoveryCallback(WDT_SLOT_GSM, cb)
 *
 * NOTA SOBRE ESP-IDF TASK WDT:
 *   O ESP-IDF possui esp_task_wdt_add() (hardware watchdog por task).
 *   Optamos por WDT de software aqui por dois motivos:
 *   a) Permite ação de recuperação personalizada (reset do modem) em vez
 *      de reboot completo do ESP32.
 *   b) Funciona em framework arduino+espidf sem modificar sdkconfig.
 */

#pragma once

#include <Arduino.h>
#include "app_defines.h"

// ─── Slots disponíveis ────────────────────────────────────────────────────────
#define WDT_SLOT_GSM    0
#define WDT_SLOT_METER  1
#define WDT_MAX_SLOTS   2

// ─── Intervalo de verificação do watchdog monitor ────────────────────────────
#define WDT_CHECK_INTERVAL_MS   5000UL

// ─── Callback de recuperação ─────────────────────────────────────────────────
typedef void (*wdt_recovery_cb_t)(uint8_t slotId);

// ─── Estrutura de um slot ─────────────────────────────────────────────────────
typedef struct {
    bool             active;
    const char      *name;
    uint32_t         timeoutMs;
    TickType_t       lastKick;
    wdt_recovery_cb_t recoveryCb;
    bool             expired;          // evita recuperação duplicada
    uint32_t         expireCount;      // contagem de expirações (diagnóstico)
} wdt_slot_t;

// ─── Classe SoftWDT ───────────────────────────────────────────────────────────
class SoftWDT {
public:

    /**
     * @brief Inicializa estruturas e inicia a watchdogTask.
     * Chamar UMA VEZ em app_main().
     */
    void begin(UBaseType_t taskPriority = 3, BaseType_t taskCore = 0)
    {
        memset(_slots, 0, sizeof(_slots));
        xTaskCreatePinnedToCore(
            _monitorTask,
            "wdtTask",
            2048,
            this,
            taskPriority,
            &_taskHandle,
            taskCore
        );
        ESP_LOGI("WDT", "Watchdog de software iniciado");
    }

    /**
     * @brief Registra um slot de watchdog para uma task.
     * @param slotId       WDT_SLOT_GSM ou WDT_SLOT_METER
     * @param name         Nome amigável (para logs)
     * @param timeoutMs    Tempo máximo sem kick antes de acionar recuperação
     * @param recoveryCb   Função de recuperação (pode ser NULL — loga apenas)
     */
    void registerSlot(uint8_t slotId, const char *name,
                      uint32_t timeoutMs, wdt_recovery_cb_t recoveryCb = nullptr)
    {
        if (slotId >= WDT_MAX_SLOTS) return;
        _slots[slotId].active     = true;
        _slots[slotId].name       = name;
        _slots[slotId].timeoutMs  = timeoutMs;
        _slots[slotId].lastKick   = xTaskGetTickCount();
        _slots[slotId].recoveryCb = recoveryCb;
        _slots[slotId].expired    = false;
        _slots[slotId].expireCount = 0;
        ESP_LOGI("WDT", "Slot %u registrado: %s timeout=%lu ms",
                 slotId, name, (unsigned long)timeoutMs);
    }

    /**
     * @brief Atualiza o timer do slot (chame no início de cada iteração da task).
     */
    inline void kick(uint8_t slotId)
    {
        if (slotId >= WDT_MAX_SLOTS || !_slots[slotId].active) return;
        _slots[slotId].lastKick = xTaskGetTickCount();
        _slots[slotId].expired  = false;   // permite nova recuperação após recovery
    }

    /**
     * @brief Retorna há quantos ms o slot está sem kick (diagnóstico).
     */
    uint32_t getMsSinceKick(uint8_t slotId) const
    {
        if (slotId >= WDT_MAX_SLOTS || !_slots[slotId].active) return 0;
        return (uint32_t)pdTICKS_TO_MS(
            xTaskGetTickCount() - _slots[slotId].lastKick);
    }

    /**
     * @brief Retorna contagem de expirações (útil para logs de saúde).
     */
    uint32_t getExpireCount(uint8_t slotId) const
    {
        if (slotId >= WDT_MAX_SLOTS) return 0;
        return _slots[slotId].expireCount;
    }

    /**
     * @brief Desativa um slot (task encerrou normalmente).
     */
    void unregisterSlot(uint8_t slotId)
    {
        if (slotId >= WDT_MAX_SLOTS) return;
        _slots[slotId].active = false;
        ESP_LOGI("WDT", "Slot %u desregistrado", slotId);
    }

private:
    wdt_slot_t  _slots[WDT_MAX_SLOTS];
    TaskHandle_t _taskHandle = nullptr;

    static void _monitorTask(void *param)
    {
        SoftWDT *self = static_cast<SoftWDT *>(param);
        for (;;) {
            vTaskDelay(pdMS_TO_TICKS(WDT_CHECK_INTERVAL_MS));
            TickType_t now = xTaskGetTickCount();

            for (uint8_t i = 0; i < WDT_MAX_SLOTS; i++) {
                wdt_slot_t &s = self->_slots[i];
                if (!s.active || s.expired) continue;

                uint32_t elapsed = (uint32_t)pdTICKS_TO_MS(now - s.lastKick);
                if (elapsed >= s.timeoutMs) {
                    s.expired = true;
                    s.expireCount++;
                    ESP_LOGE("WDT",
                             "⚠ TIMEOUT slot %u [%s]: sem kick há %lu ms "
                             "(timeout=%lu ms, expire #%lu)",
                             i, s.name, (unsigned long)elapsed,
                             (unsigned long)s.timeoutMs,
                             (unsigned long)s.expireCount);

                    if (s.recoveryCb) {
                        ESP_LOGW("WDT", "Acionando recuperação para slot %u [%s]", i, s.name);
                        s.recoveryCb(i);
                    } else {
                        ESP_LOGW("WDT", "Sem callback de recuperação para slot %u — aguardando kick", i);
                    }
                }
            }
        }
    }
};

// ─── Instância global ─────────────────────────────────────────────────────────
inline SoftWDT wdt;

// ─────────────────────────────────────────────────────────────────────────────
// EXEMPLO DE USO EM main.cpp
// ─────────────────────────────────────────────────────────────────────────────
//
//  #include "app_watchdog.h"
//
//  // Callback de recuperação GSM — chamado quando gsmTask trava
//  static TaskHandle_t s_gsmTaskHandle = nullptr;
//
//  static void onGsmWdtExpired(uint8_t slotId) {
//      // 1. Sinaliza a task que está travada (opcional — pode já estar bloqueada)
//      // 2. Reset do modem via GPIO
//      gpio_set_level((gpio_num_t)GSM_MODEM_RESET_PIN, 0);
//      vTaskDelay(pdMS_TO_TICKS(500));
//      gpio_set_level((gpio_num_t)GSM_MODEM_RESET_PIN, 1);
//      // 3. Deleta e recria gsmTask (não pode ser feito da própria task)
//      if (s_gsmTaskHandle) {
//          vTaskDelete(s_gsmTaskHandle);
//          s_gsmTaskHandle = nullptr;
//      }
//      // Recria com rtos.taskCreate(...)
//      s_gsmTaskHandle = rtos.taskCreate("gsmTask", 8192, gsmTask,
//                                         &eventGroupHandle, 4, 0);
//  }
//
//  // Em app_main():
//  wdt.begin();
//  wdt.registerSlot(WDT_SLOT_GSM,   "gsmTask",   120000, onGsmWdtExpired);
//  wdt.registerSlot(WDT_SLOT_METER, "meterTask",  60000, nullptr);
//
//  // No início do loop de gsmTask():
//  wdt.kick(WDT_SLOT_GSM);
//
//  // No início do loop de meterTask():
//  wdt.kick(WDT_SLOT_METER);
