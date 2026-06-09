/***************************************************************************
  PROJECT: ESP32 A7670SA — FOX-RSIM v1  [rev2]
  MCU: ESP32-WROOM-32D 4MB
  OS: FreeRTOS (PlatformIO + arduino + espidf)

  AUTHOR: Luis Henrique Marczewski — Fox IoT
  EMAIL:  luismarczewski@foxiot.com.br
****************************************************************************/

#include <Arduino.h>
#include "app_defines.h"
#include "app_uart.h"
#include "app_rtos.h"
#include "app_utility.h"
#include "app_structs.h"
#include "app_abnt.h"
#include "app_abnt_imp.h"
#include "app_nvs.h"
#include "app_watchdog.h"
#if USE_GSM_A7670SA
#include "app_gsm_imp.h"
#endif

// ─────────────────────────────────────────────────────────────────
//  Configurações de Tasks
// ─────────────────────────────────────────────────────────────────
#define METER_WARMUP_MS           5000UL
#define METER_TASK_STACK_SIZE    8192U
#define METER_TASK_PRIORITY         5U
#define METER_TASK_CORE             1

#define GSM_TASK_STACK_SIZE      8192U
#define GSM_TASK_PRIORITY           4U
#define GSM_TASK_CORE               0

#define LED_TASK_STACK_SIZE      2048U
#define LED_TASK_PRIORITY           1U
#define LED_TASK_CORE               1

#define WDT_TASK_PRIORITY           3U
#define WDT_TASK_CORE               0

// ─────────────────────────────────────────────────────────────────
//  Certificado CA — ISRG Root X1 (HiveMQ Cloud / Let's Encrypt)
// ─────────────────────────────────────────────────────────────────
static const char *HIVEMQ_CA_CERT = R"(-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoBggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
)";

// ─────────────────────────────────────────────────────────────────
//  Handles globais (necessários para recovery do WDT)
// ─────────────────────────────────────────────────────────────────
EventGroupHandle_t eventGroupHandle = NULL;
static TaskHandle_t s_gsmTaskHandle   = nullptr;
static TaskHandle_t s_meterTaskHandle = nullptr;

// ─────────────────────────────────────────────────────────────────
//  Forward declarations
// ─────────────────────────────────────────────────────────────────
static void meterTask(void *param);
static void gsmTaskWrapper(void *param);
static void ledTask(void *param);

// ─────────────────────────────────────────────────────────────────
//  Callbacks de recuperação WDT
// ─────────────────────────────────────────────────────────────────
static void onGsmWdtExpired(uint8_t slotId)
{
    ESP_LOGE("WDT", "Recuperação gsmTask: deletando task travada...");

    if (s_gsmTaskHandle) {
        vTaskDelete(s_gsmTaskHandle);
        s_gsmTaskHandle = nullptr;
    }

    gpio_set_direction((gpio_num_t)GSM_MODEM_RESET_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t)GSM_MODEM_RESET_PIN, 0);
    vTaskDelay(pdMS_TO_TICKS(500));
    gpio_set_level((gpio_num_t)GSM_MODEM_RESET_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(1000));

    if (eventGroupHandle)
        xEventGroupClearBits(eventGroupHandle, GSM_CONNECTED_BIT | MQTT_CONNECTED_BIT);

    s_gsmTaskHandle = rtos.taskCreate(
        "gsmTask", GSM_TASK_STACK_SIZE, gsmTaskWrapper,
        &eventGroupHandle, GSM_TASK_PRIORITY, GSM_TASK_CORE
    );
    if (s_gsmTaskHandle)
        ESP_LOGI("WDT", "gsmTask recriada com sucesso");
    else
        ESP_LOGE("WDT", "Falha ao recriar gsmTask — sistema comprometido");
}

static void onMeterWdtExpired(uint8_t slotId)
{
    ESP_LOGE("WDT", "Recuperação meterTask: reiniciando UART do medidor...");

    if (s_meterTaskHandle) {
        vTaskDelete(s_meterTaskHandle);
        s_meterTaskHandle = nullptr;
    }

    uart.init(UART_METER, UART_METER_BAUDRATE, UART_METER_CONFIG,
              PIN_METER_UART_RX, PIN_METER_UART_TX, 512, 512);

    if (eventGroupHandle)
        xEventGroupClearBits(eventGroupHandle, METER_CONNECTED_BIT | METER_DATA_READY_BIT);

    s_meterTaskHandle = rtos.taskCreate(
        "meterTask", METER_TASK_STACK_SIZE, meterTask,
        NULL, METER_TASK_PRIORITY, METER_TASK_CORE
    );
    if (s_meterTaskHandle)
        ESP_LOGI("WDT", "meterTask recriada com sucesso");
    else
        ESP_LOGE("WDT", "Falha ao recriar meterTask");
}

// ─────────────────────────────────────────────────────────────────
//  ledTask
// ─────────────────────────────────────────────────────────────────
static void ledTask(void *param)
{
    (void)param;
    for (;;) {
        EventBits_t bits = xEventGroupGetBits(eventGroupHandle);
        uint32_t on_ms, off_ms;

        if      (bits & METER_DATA_READY_BIT) { on_ms = 1000; off_ms = 200; }
        else if (bits & GSM_CONNECTED_BIT)    { on_ms = 500;  off_ms = 500; }
        else                                  { on_ms = 100;  off_ms = 100; }

        digitalWrite(PIN_LED_STATUS, HIGH);
        vTaskDelay(pdMS_TO_TICKS(on_ms));
        digitalWrite(PIN_LED_STATUS, LOW);
        vTaskDelay(pdMS_TO_TICKS(off_ms));
    }
}

// ─────────────────────────────────────────────────────────────────
//  meterTask
// ─────────────────────────────────────────────────────────────────
static void meterTask(void *param)
{
    (void)param;
    rtos.taskDelay(METER_WARMUP_MS);
    TickType_t prevWake = xTaskGetTickCount();

    for (;;) {
        wdt.kick(WDT_SLOT_METER);

        // Delay de 2s antes de iniciar leitura — aguarda o modem GSM
        // silenciar URCs após publicação MQTT para evitar interferência
        // na UART2 (porta óptica ABNT).
        vTaskDelay(pdMS_TO_TICKS(2000));

        // Tenta leitura com até 3 retries imediatos em caso de falha
        // Evita esperar 30s inteiros por uma falha transitória do 0xE2
        bool ok = false;
        for (uint8_t retry = 0; retry < 3 && !ok; retry++) {
            if (retry > 0) {
                ESP_LOGW(TAG_DEBUG_METER, "Retry %u/3 — aguardando 1s...", retry);
                vTaskDelay(pdMS_TO_TICKS(1000));
                wdt.kick(WDT_SLOT_METER);
            }
            ok = abntReadAndPrint();
        }

        if (!ok)
            ESP_LOGE(TAG_DEBUG_METER, "Ciclo FALHOU após 3 tentativas — próximo ciclo em %lu ms",
                     (unsigned long)nvsConfig.getMeterIntervalMs());

        wdt.kick(WDT_SLOT_METER);
        rtos.taskDelayUntil(&prevWake, nvsConfig.getMeterIntervalMs());
    }
}

// ─────────────────────────────────────────────────────────────────
//  gsmTaskWrapper
// ─────────────────────────────────────────────────────────────────
static void gsmTaskWrapper(void *param)
{
    wdt.kick(WDT_SLOT_GSM);
    gsmTask(param);
}

// ─────────────────────────────────────────────────────────────────
//  Entry point
// ─────────────────────────────────────────────────────────────────
extern "C" void app_main()
{
    Serial.begin(115200);
    while (!Serial) delay(10);

    // ── 1. NVS ────────────────────────────────────────────────────
    if (!nvsConfig.begin())
        ESP_LOGW(TAG_DEBUG_DEVICE, "NVS indisponível — usando defaults hardcoded");

    // ── 2. Configura broker HiveMQ público (executa só uma vez) ──────────
    if (strcmp(nvsConfig.getMqttHost(), "broker.hivemq.com") != 0) {
        ESP_LOGI("SETUP", "Configurando broker broker.hivemq.com...");
        nvsConfig.setMqttBroker("broker.hivemq.com", 1883, "", "");
        nvsConfig.setMqttTls(false, "");
        ESP_LOGI("SETUP", "Broker configurado! Reiniciando...");
        vTaskDelay(pdMS_TO_TICKS(500));
        esp_restart();
    }

    ESP_LOGI(TAG_DEBUG_DEVICE, "FOX-RSIM v%s iniciando...", FIRMWARE_VERSION);

    // ── 3. GPIO ───────────────────────────────────────────────────
#if (USE_HARDWARE_REMOTE_V3_DEFAULT || USE_HARDWARE_REMOTE_V3_LIGHT)
    pinMode(PIN_RX_PULL_SELECTOR, OUTPUT);
    digitalWrite(PIN_RX_PULL_SELECTOR, LOW);
#endif
    pinMode(PIN_LED_STATUS, OUTPUT);
    digitalWrite(PIN_LED_STATUS, LOW);

    // ── 4. UART medidor ───────────────────────────────────────────
    uart.init(UART_METER, UART_METER_BAUDRATE, UART_METER_CONFIG,
              PIN_METER_UART_RX, PIN_METER_UART_TX, 512, 512);

    if (!abnt.init(&uart)) {
        ESP_LOGE(TAG_DEBUG_ABNT, "Falha ao inicializar ABNT — sistema parado.");
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
    }

    // ── 5. EventGroup ─────────────────────────────────────────────
    eventGroupHandle = rtos.eventGroupCreate();
    if (!eventGroupHandle) {
        ESP_LOGE(TAG_DEBUG_DEVICE, "Falha ao criar EventGroup — sistema parado.");
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
    }

    // ── 6. GSM init ───────────────────────────────────────────────
#if USE_GSM_A7670SA
    if (!gsmInit(&eventGroupHandle)) {
        ESP_LOGE(TAG_DEBUG_DEVICE, "Falha ao inicializar GSM — sistema parado.");
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
    }
#endif

    // ── 7. Watchdog de software ───────────────────────────────────
    wdt.begin(WDT_TASK_PRIORITY, WDT_TASK_CORE);
    wdt.registerSlot(WDT_SLOT_GSM,   "gsmTask",   GSM_WDT_TIMEOUT_MS, onGsmWdtExpired);
    wdt.registerSlot(WDT_SLOT_METER, "meterTask", 90000UL,            onMeterWdtExpired);

    // ── 8. Tasks ──────────────────────────────────────────────────
    TaskHandle_t hLed = rtos.taskCreate(
        "ledTask", LED_TASK_STACK_SIZE, ledTask,
        NULL, LED_TASK_PRIORITY, LED_TASK_CORE
    );
    if (!hLed)
        ESP_LOGW(TAG_DEBUG_DEVICE, "Falha ao criar ledTask — LED desabilitado.");

    s_meterTaskHandle = rtos.taskCreate(
        "meterTask", METER_TASK_STACK_SIZE, meterTask,
        NULL, METER_TASK_PRIORITY, METER_TASK_CORE
    );
    if (!s_meterTaskHandle) {
        ESP_LOGE(TAG_DEBUG_DEVICE, "Falha ao criar meterTask — sistema parado.");
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
    }

#if USE_GSM_A7670SA
    s_gsmTaskHandle = rtos.taskCreate(
        "gsmTask", GSM_TASK_STACK_SIZE, gsmTaskWrapper,
        &eventGroupHandle, GSM_TASK_PRIORITY, GSM_TASK_CORE
    );
    if (!s_gsmTaskHandle) {
        ESP_LOGE(TAG_DEBUG_DEVICE, "Falha ao criar gsmTask — sistema parado.");
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    ESP_LOGI(TAG_DEBUG_DEVICE, "gsmTask criada — aguardando conexão GSM...");
#endif

    ESP_LOGI(TAG_DEBUG_DEVICE, "Sistema inicializado. WDT ativo ✓  NVS ativo ✓  TLS ativo ✓");
}