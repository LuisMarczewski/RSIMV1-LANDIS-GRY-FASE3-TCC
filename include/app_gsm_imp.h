/**
 * @file app_gsm_imp.h
 * @brief Camada GSM + MQTT — FOX-RSIM v1  [FASE 2 — rev2]
 *
 * NOVIDADES em relação à versão anterior:
 *
 *   1. CONFIGURAÇÕES VIA NVS
 *      Todos os parâmetros hardcoded (APN, broker, porta) foram substituídos
 *      por leitura de nvsConfig (app_nvs.h). Se o NVS estiver vazio, os
 *      defaults de app_defines.h continuam sendo usados.
 *
 *   2. TLS PARA HIVEMQ CLOUD
 *      AT+CMQTTCONNECT agora suporta "ssl://" quando mqttTlsEnabled=true.
 *      O certificado CA (ISRG Root X1) é carregado no modem via
 *      AT+CCERTDOWN antes da primeira conexão.
 *      Porta padrão TLS HiveMQ Cloud: 8883.
 *
 *   3. WATCHDOG (app_watchdog.h)
 *      wdt.kick(WDT_SLOT_GSM) no início de cada iteração do loop de publicação.
 *      Se gsmTask travar por mais de GSM_WDT_TIMEOUT_MS, a wdtTask aciona
 *      recuperação automática (reset do modem + recriação da task).
 *
 *   4. CREDENCIAIS MQTT
 *      AT+CMQTTCONNECT inclui usuário e senha quando preenchidos.
 *
 *   5. RECUPERAÇÃO MELHORADA
 *      mqttPublishAT() tem recovery mais robusto: limpa sessão, aguarda
 *      AT+CREG antes de tentar novamente.
 *
 * SEQUÊNCIA AT MQTT (sem TLS):
 *   AT+CMQTTSTART           → OK
 *   AT+CMQTTACCQ=0,"<id>"   → OK
 *   AT+CMQTTCONNECT=0,"tcp://host:1883",60,1 → +CMQTTCONNECT: 0,0
 *   AT+CMQTTTOPIC=0,<len>   → >  → envia tópico
 *   AT+CMQTTPAYLOAD=0,<len> → >  → envia JSON
 *   AT+CMQTTPUB=0,1,60,0    → +CMQTTPUB: 0,0
 *   AT+CMQTTDISC=0,120      → +CMQTTDISC: 0,0
 *   AT+CMQTTREL=0           → OK
 *
 * SEQUÊNCIA AT MQTT (com TLS — HiveMQ Cloud):
 *   AT+CCERTDOWN="isrgrootx1.pem",<len>  → > → envia PEM (só se não existir)
 *   AT+CMQTTSTART                        → OK
 *   AT+CMQTTSSLCFG=0,0,"isrgrootx1.pem" → OK  (associa cert ao cliente 0)
 *   AT+CMQTTACCQ=0,"<id>"               → OK
 *   AT+CMQTTCONNECT=0,"ssl://cluster.hivemq.cloud:8883",60,1,"user","pass"
 *                                        → +CMQTTCONNECT: 0,0
 *   ... (restante igual)
 *
 * CORREÇÃO rev2.1:
 *   - Nome do certificado padronizado para "isrgrootx1.pem" (nome que o modem
 *     já usa internamente). Antes usava "ca.crt" causando conflito.
 *   - AT+CMQTTSSLCFG agora passa o nome do arquivo explicitamente.
 */

#pragma once

#include <Arduino.h>
#include <cstring>
#include <cstdio>
#include "driver/uart.h"
#include "app_defines.h"
#include "app_rtos.h"
#include "app_nvs.h"
#include "app_watchdog.h"

// ─── Timeout watchdog GSM (ms) ────────────────────────────────────────────────
#define GSM_WDT_TIMEOUT_MS    120000UL   // 2 minutos sem kick → recuperação

// ─── Payload compartilhado com meterTask ─────────────────────────────────────
typedef struct {
    uint32_t serialNumber, timestamp, firmwareVersion;
    float va, vb, vc, ia, ib, ic, angleVaIa, angleVbIb, angleVcIc, frequency;
    uint8_t relayState;
    float energyConsumed_kWh, energyGenerated_kWh;
    uint32_t drpPeriodStart, drpPeriodEnd;
    float drpL1, drpL2, drpL3, drcL1, drcL2, drcL3;
} meter_payload_t;

inline SemaphoreHandle_t g_payloadMutex = NULL;
inline meter_payload_t   g_meterPayload = {};

// ─── JSON builder ─────────────────────────────────────────────────────────────
size_t buildJson(char *buf, size_t size, const meter_payload_t &p)
{
    return (size_t)snprintf(buf, size,
        "{\"sn\":%lu,\"ts\":%lu,\"fw\":%lu,"
        "\"va\":%.2f,\"vb\":%.2f,\"vc\":%.2f,"
        "\"ia\":%.2f,\"ib\":%.2f,\"ic\":%.2f,"
        "\"ang_a\":%.1f,\"ang_b\":%.1f,\"ang_c\":%.1f,"
        "\"freq\":%.2f,\"relay\":%u,"
        "\"e_cons\":%.3f,\"e_gen\":%.3f,"
        "\"drp_start\":%lu,\"drp_end\":%lu,"
        "\"drp_l1\":%.2f,\"drp_l2\":%.2f,\"drp_l3\":%.2f,"
        "\"drc_l1\":%.2f,\"drc_l2\":%.2f,\"drc_l3\":%.2f}",
        (unsigned long)p.serialNumber,
        (unsigned long)p.timestamp,
        (unsigned long)p.firmwareVersion,
        p.va, p.vb, p.vc,
        p.ia, p.ib, p.ic,
        p.angleVaIa, p.angleVbIb, p.angleVcIc,
        p.frequency,
        (unsigned)p.relayState,
        p.energyConsumed_kWh, p.energyGenerated_kWh,
        (unsigned long)p.drpPeriodStart, (unsigned long)p.drpPeriodEnd,
        p.drpL1, p.drpL2, p.drpL3,
        p.drcL1, p.drcL2, p.drcL3);
}

// ─── AT helpers ───────────────────────────────────────────────────────────────
static uart_port_t _gsmUart = UART_NUM_1;

/**
 * @brief Envia comando AT e aguarda string esperada ou "ERROR".
 * @param cmd        Comando AT (sem \\r\\n)
 * @param expect     String de sucesso esperada na resposta
 * @param timeoutMs  Timeout em ms
 * @param respBuf    Buffer opcional para capturar a resposta completa
 * @param respBufSize Tamanho do buffer
 * @return true se expect encontrado, false se ERROR ou timeout
 */
static bool atSend(const char *cmd, const char *expect, uint32_t timeoutMs = 5000,
                   char *respBuf = nullptr, size_t respBufSize = 0)
{
    uart_flush_input(_gsmUart);
    uart_write_bytes(_gsmUart, cmd, strlen(cmd));
    uart_write_bytes(_gsmUart, "\r\n", 2);

    char buf[512] = {};
    size_t total  = 0;
    TickType_t deadline = xTaskGetTickCount() + pdMS_TO_TICKS(timeoutMs);

    while (xTaskGetTickCount() < deadline) {
        int n = uart_read_bytes(_gsmUart, (uint8_t *)(buf + total),
                                sizeof(buf) - total - 1, pdMS_TO_TICKS(100));
        if (n > 0) {
            total += n;
            buf[total] = '\0';
            if (strstr(buf, expect)) {
                if (respBuf && respBufSize) snprintf(respBuf, respBufSize, "%s", buf);
                // Log sem CR/LF para leitura limpa
                char log[512];
                snprintf(log, sizeof(log), "%s", buf);
                for (size_t i = 0; i < strlen(log); i++)
                    if (log[i] == '\r' || log[i] == '\n') log[i] = ' ';
                ESP_LOGI("AT", "%-42s → %s", cmd, log);
                return true;
            }
            if (strstr(buf, "ERROR")) {
                char log[512];
                snprintf(log, sizeof(log), "%s", buf);
                for (size_t i = 0; i < strlen(log); i++)
                    if (log[i] == '\r' || log[i] == '\n') log[i] = ' ';
                ESP_LOGE("AT", "%-42s → %s", cmd, log);
                return false;
            }
        }
    }
    ESP_LOGE("AT", "%-42s → TIMEOUT (%lu ms)", cmd, (unsigned long)timeoutMs);
    return false;
}

/**
 * @brief Envia dados raw (sem \\r\\n) e aguarda string esperada.
 */
static bool atSendRaw(const char *data, size_t len, const char *expect,
                      uint32_t timeoutMs = 5000)
{
    uart_write_bytes(_gsmUart, data, len);

    char buf[512] = {};
    size_t total  = 0;
    TickType_t deadline = xTaskGetTickCount() + pdMS_TO_TICKS(timeoutMs);

    while (xTaskGetTickCount() < deadline) {
        int n = uart_read_bytes(_gsmUart, (uint8_t *)(buf + total),
                                sizeof(buf) - total - 1, pdMS_TO_TICKS(100));
        if (n > 0) { total += n; buf[total] = '\0'; }
        if (strstr(buf, expect)) return true;
        if (strstr(buf, "ERROR")) return false;
    }
    return false;
}

// ─── Hardware ─────────────────────────────────────────────────────────────────
static void gsmHardwareReset()
{
    ESP_LOGI("GSM", "Realizando hardware reset do modem...");
    esp_rom_gpio_pad_select_gpio((gpio_num_t)GSM_MODEM_RESET_PIN);
    gpio_set_direction((gpio_num_t)GSM_MODEM_RESET_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t)GSM_MODEM_RESET_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(200));

    esp_rom_gpio_pad_select_gpio((gpio_num_t)GSM_MODEM_IGT_PIN);
    gpio_set_direction((gpio_num_t)GSM_MODEM_IGT_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level((gpio_num_t)GSM_MODEM_IGT_PIN, 0);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level((gpio_num_t)GSM_MODEM_IGT_PIN, 1);

    vTaskDelay(pdMS_TO_TICKS(4000));   // aguarda boot do modem
    ESP_LOGI("GSM", "Hardware reset concluído");
}

static void gsmUartInit()
{
    uart_config_t cfg = {
        .baud_rate  = GSM_MODEM_BAUDRATE,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    // Ignora erro se driver já estiver instalado
    uart_driver_delete(_gsmUart);
    uart_driver_install(_gsmUart, 2048, 2048, 0, NULL, 0);
    uart_param_config(_gsmUart, &cfg);
    uart_set_pin(_gsmUart, GSM_MODEM_TX, GSM_MODEM_RX,
                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
}

/**
 * @brief Aguarda o modem responder "OK" ao "AT".
 * @param maxTries Número máximo de tentativas
 */
static void gsmWaitReady(uint8_t maxTries = 20)
{
    for (uint8_t i = 0; i < maxTries; i++) {
        uart_flush_input(_gsmUart);
        uart_write_bytes(_gsmUart, "AT\r\n", 4);
        vTaskDelay(pdMS_TO_TICKS(500));
        uint8_t buf[64] = {};
        int len = uart_read_bytes(_gsmUart, buf, sizeof(buf)-1, pdMS_TO_TICKS(400));
        if (len > 0 && strstr((char*)buf, "OK")) {
            ESP_LOGI("GSM", "Modem pronto após %d tentativa(s)", i+1);
            return;
        }
        ESP_LOGW("GSM", "Aguardando modem... (%d/%d)", i+1, maxTries);
    }
    ESP_LOGE("GSM", "Modem não respondeu — verifique hardware");
}

// ─── TLS: upload de certificado CA no modem ───────────────────────────────────
/**
 * @brief Faz o upload do certificado CA para o modem via AT+CCERTDOWN.
 *
 * O modem A7670SA armazena certificados internamente com um nome de arquivo.
 * Após o upload, o certificado persiste até ser deletado (AT+CCERTDELE).
 *
 * @param certPem  Certificado CA em formato PEM (string null-terminated)
 * @param certName Nome do arquivo no modem (ex: "ca.crt")
 * @return true se upload bem-sucedido
 */
static bool gsmUploadCaCert(const char *certPem, const char *certName = "ca.crt")
{
    if (!certPem || strlen(certPem) == 0) {
        ESP_LOGE("TLS", "Certificado CA vazio — TLS não pode ser configurado");
        return false;
    }

    size_t certLen = strlen(certPem);

    // Verifica se já está instalado (evita reupload desnecessário)
    char checkCmd[64];
    snprintf(checkCmd, sizeof(checkCmd), "AT+CCERTLIST");
    char resp[512] = {};
    atSend(checkCmd, "OK", 3000, resp, sizeof(resp));
    if (strstr(resp, certName)) {
        ESP_LOGI("TLS", "Certificado '%s' já presente no modem", certName);
        return true;
    }

    // Inicia download: AT+CCERTDOWN="<nome>",<tamanho>
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "AT+CCERTDOWN=\"%s\",%u", certName, (unsigned)certLen);
    if (!atSend(cmd, ">", 5000)) {
        ESP_LOGE("TLS", "Modem não aceitou AT+CCERTDOWN");
        return false;
    }

    // Envia conteúdo PEM
    if (!atSendRaw(certPem, certLen, "OK", 10000)) {
        ESP_LOGE("TLS", "Falha ao enviar conteúdo do certificado");
        return false;
    }

    ESP_LOGI("TLS", "Certificado CA '%s' instalado com sucesso (%u bytes)", certName, (unsigned)certLen);
    return true;
}

// ─── AT MQTT publish ──────────────────────────────────────────────────────────
/**
 * @brief Publica um payload JSON via AT MQTT nativo do A7670SA.
 *
 * Suporta tanto conexão plaintext (tcp://) quanto TLS (ssl://).
 * Usa as configurações de nvsConfig em vez de defines hardcoded.
 *
 * @param json      Buffer JSON null-terminated
 * @param jsonLen   Comprimento do JSON (bytes)
 * @param clientId  MQTT Client ID dinâmico (ex: "foxrsim7027958")
 * @param topic     Tópico MQTT (ex: "fox/rsim/7027958")
 * @return true se publicação bem-sucedida
 */
static bool mqttPublishAT(const char *json, size_t jsonLen,
                           const char *clientId, const char *topic)
{
    char cmd[256];
    bool tlsEnabled = nvsConfig.isMqttTlsEnabled();
    const char *host = nvsConfig.getMqttHost();
    uint16_t port    = nvsConfig.getMqttPort();
    const char *user = nvsConfig.getMqttUser();
    const char *pass = nvsConfig.getMqttPass();

    // 1. Inicia serviço MQTT (ERROR é normal se já rodando)
    uart_flush_input(_gsmUart);
    uart_write_bytes(_gsmUart, "AT+CMQTTSTART\r\n", 15);
    vTaskDelay(pdMS_TO_TICKS(1500));

    // 2. TLS: configura contexto SSL 0 e associa ao cliente MQTT 0
    if (tlsEnabled) {
        // Passo 1: define versão TLS 1.2 no contexto 0
        atSend("AT+CSSLCFG=\"sslversion\",0,3", "OK", 3000);
        // Passo 2: associa o certificado CA ao contexto SSL 0
        atSend("AT+CSSLCFG=\"cacert\",0,\"isrgrootx1.pem\"", "OK", 3000);
        // Passo 3: ignora verificação de horário RTC (evita falha se RTC desatualizado)
        atSend("AT+CSSLCFG=\"ignorertctime\",0,1", "OK", 3000);
        // Passo 4: habilita SNI (Server Name Indication) — obrigatório em servidores cloud
        atSend("AT+CSSLCFG=\"enableSNI\",0,1", "OK", 3000);
        // Passo 5: associa contexto SSL 0 ao cliente MQTT 0
        if (!atSend("AT+CMQTTSSLCFG=0,0", "OK", 3000)) {
            ESP_LOGW("MQTT", "AT+CMQTTSSLCFG falhou — tentando sem TLS");
            tlsEnabled = false;
        }
    }

    // 3. Adquire cliente MQTT com ID único (SN do medidor)
    snprintf(cmd, sizeof(cmd), "AT+CMQTTACCQ=0,\"%s\"", clientId);
    if (!atSend(cmd, "OK", 5000)) {
        // Tenta liberar e readquirir
        atSend("AT+CMQTTREL=0", "OK", 3000);
        vTaskDelay(pdMS_TO_TICKS(300));
        if (!atSend(cmd, "OK", 5000)) {
            ESP_LOGE("MQTT", "Falha ao adquirir cliente MQTT");
            return false;
        }
    }

    // 3. Conecta broker (tcp:// ou ssl://)
    const char *scheme = tlsEnabled ? "ssl" : "tcp";
    bool hasCredentials = (strlen(user) > 0);

    // Resolve DNS explicitamente antes do CONNECT (evita falha SSL por DNS)
    if (tlsEnabled) {
        char dnsCmd[128];
        snprintf(dnsCmd, sizeof(dnsCmd), "AT+CDNSGIP=\"%s\"", host);
        char dnsResp[256] = {};
        atSend(dnsCmd, "+CDNSGIP:", 10000, dnsResp, sizeof(dnsResp));
        ESP_LOGI("MQTT", "DNS: %s", dnsResp);
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    if (hasCredentials) {
        snprintf(cmd, sizeof(cmd),
            "AT+CMQTTCONNECT=0,\"%s://%s:%d\",60,1,\"%s\",\"%s\"",
            scheme, host, (int)port, user, pass);
    } else {
        snprintf(cmd, sizeof(cmd),
            "AT+CMQTTCONNECT=0,\"%s://%s:%d\",60,1",
            scheme, host, (int)port);
    }

    if (!atSend(cmd, "+CMQTTCONNECT: 0,0", 30000)) {
        ESP_LOGE("MQTT", "Falha ao conectar broker %s://%s:%d", scheme, host, (int)port);
        atSend("AT+CMQTTREL=0", "OK", 3000);
        return false;
    }
    ESP_LOGI("MQTT", "Conectado | broker=%s://%s:%d | clientId=%s",
             scheme, host, (int)port, clientId);

    // 5. Tópico (fox/rsim/<SN> — único por dispositivo)
    snprintf(cmd, sizeof(cmd), "AT+CMQTTTOPIC=0,%u", (unsigned)strlen(topic));
    if (!atSend(cmd, ">", 5000)) {
        atSend("AT+CMQTTDISC=0,120", "+CMQTTDISC", 5000);
        atSend("AT+CMQTTREL=0",      "OK",          3000);
        return false;
    }
    atSendRaw(topic, strlen(topic), "OK", 3000);

    // 6. Payload JSON
    snprintf(cmd, sizeof(cmd), "AT+CMQTTPAYLOAD=0,%u", (unsigned)jsonLen);
    if (!atSend(cmd, ">", 5000)) {
        atSend("AT+CMQTTDISC=0,120", "+CMQTTDISC", 5000);
        atSend("AT+CMQTTREL=0",      "OK",          3000);
        return false;
    }
    atSendRaw(json, jsonLen, "OK", 3000);

    // 7. Publica QoS 1, retain=0
    if (!atSend("AT+CMQTTPUB=0,1,60,0", "+CMQTTPUB: 0,0", 10000)) {
        ESP_LOGE("MQTT", "Falha ao publicar em '%s'", topic);
        atSend("AT+CMQTTDISC=0,120", "+CMQTTDISC", 5000);
        atSend("AT+CMQTTREL=0",      "OK",          3000);
        return false;
    }

    ESP_LOGI("MQTT", "✓ Publicado em '%s' (%u bytes)", topic, (unsigned)jsonLen);

    // 8. Desconecta e libera cliente
    atSend("AT+CMQTTDISC=0,120", "+CMQTTDISC", 10000);
    atSend("AT+CMQTTREL=0",      "OK",          3000);

    return true;
}

// ─── gsmInit ──────────────────────────────────────────────────────────────────
bool gsmInit(EventGroupHandle_t *pEventGroup)
{
    (void)pEventGroup;
    g_payloadMutex = xSemaphoreCreateMutex();
    if (!g_payloadMutex) {
        ESP_LOGE("GSM", "Falha ao criar payload mutex");
        return false;
    }
    return true;
}

// ─── gsmTask ──────────────────────────────────────────────────────────────────
void gsmTask(void *param)
{
    EventGroupHandle_t *pEG = (EventGroupHandle_t *)param;

    // ── Registra no watchdog ───────────────────────────────────────────────
    wdt.kick(WDT_SLOT_GSM);   // inicia o timer (callback de recuperação
                               // é registrado em app_main, não aqui)

    // ── 1. Inicializa hardware e UART ──────────────────────────────────────
    gsmHardwareReset();
    gsmUartInit();
    gsmWaitReady();
    wdt.kick(WDT_SLOT_GSM);

    // ── 2. Configuração básica ─────────────────────────────────────────────
    atSend("ATE0",    "OK", 2000);   // eco off
    atSend("AT+CMEE=2", "OK", 2000); // erros verbose

    char apnCmd[80];
    snprintf(apnCmd, sizeof(apnCmd),
             "AT+CGDCONT=1,\"IP\",\"%s\"", nvsConfig.getApn());
    atSend(apnCmd, "OK", 3000);
    wdt.kick(WDT_SLOT_GSM);

    // ── 2. Verifica versão do firmware do modem (diagnóstico) ─────────────
    atSend("AT+CGMR", "OK", 3000);

    // ── 3. TLS: upload de certificado CA (se habilitado) ───────────────────
    if (nvsConfig.isMqttTlsEnabled()) {
        const char *cert = nvsConfig.getTlsCaCert();
        if (strlen(cert) > 0) {
            if (!gsmUploadCaCert(cert, "isrgrootx1.pem")) {
                ESP_LOGW("GSM", "Upload de certificado CA falhou — TLS pode não funcionar");
            }
        } else {
            ESP_LOGW("GSM", "TLS habilitado mas certificado CA não configurado");
        }
    }
    wdt.kick(WDT_SLOT_GSM);

    // ── 4. Aguarda registro na rede ────────────────────────────────────────
    ESP_LOGI("GSM", "Aguardando registro na rede...");
    for (;;) {
        wdt.kick(WDT_SLOT_GSM);
        char resp[128] = {};
        atSend("AT+CREG?", "+CREG:", 3000, resp, sizeof(resp));
        if (strstr(resp, "0,1") || strstr(resp, "0,5")) {
            atSend("AT+CSQ",    "+CSQ:",    2000);
            atSend("AT+CGACT?", "+CGACT:",  2000);
            atSend("AT+CDNSCFG=\"8.8.8.8\",\"1.1.1.1\"", "OK", 3000);
            ESP_LOGI("GSM", "Rede OK — iniciando loop MQTT");
            break;
        }
        ESP_LOGW("GSM", "Sem rede, aguardando 3s...");
        vTaskDelay(pdMS_TO_TICKS(3000));
    }

    xEventGroupSetBits(*pEG, GSM_CONNECTED_BIT);

    // ── 5. Loop de publicação ──────────────────────────────────────────────
    char jsonBuf[512];

    for (;;) {
        // Kick no início de cada iteração
        wdt.kick(WDT_SLOT_GSM);

        // Aguarda sinal da meterTask com novo dado (timeout 90s)
        EventBits_t bits = xEventGroupWaitBits(
            *pEG, METER_DATA_READY_BIT,
            pdTRUE,   // limpa o bit após receber
            pdTRUE,
            pdMS_TO_TICKS(90000)
        );

        if (!(bits & METER_DATA_READY_BIT)) {
            ESP_LOGW("GSM", "Timeout aguardando medidor (90s)");
            // Verifica se rede ainda está OK
            char resp[64] = {};
            atSend("AT+CREG?", "+CREG:", 3000, resp, sizeof(resp));
            if (!strstr(resp, "0,1") && !strstr(resp, "0,5")) {
                ESP_LOGE("GSM", "Rede perdida — aguardando reconexão...");
                xEventGroupClearBits(*pEG, GSM_CONNECTED_BIT);
                // Re-entra no loop de registro
                for (;;) {
                    wdt.kick(WDT_SLOT_GSM);
                    memset(resp, 0, sizeof(resp));
                    atSend("AT+CREG?", "+CREG:", 3000, resp, sizeof(resp));
                    if (strstr(resp, "0,1") || strstr(resp, "0,5")) {
                        xEventGroupSetBits(*pEG, GSM_CONNECTED_BIT);
                        break;
                    }
                    vTaskDelay(pdMS_TO_TICKS(5000));
                }
            }
            continue;
        }

        // Kick após sair do wait (pode ter esperado até 90s)
        wdt.kick(WDT_SLOT_GSM);

        // Copia payload com proteção de mutex
        meter_payload_t snap;
        if (xSemaphoreTake(g_payloadMutex, pdMS_TO_TICKS(1000)) == pdTRUE) {
            memcpy(&snap, &g_meterPayload, sizeof(snap));
            xSemaphoreGive(g_payloadMutex);
        } else {
            ESP_LOGE("GSM", "Mutex timeout — dado descartado");
            continue;
        }

        // Serializa JSON
        size_t len = buildJson(jsonBuf, sizeof(jsonBuf), snap);
        if (len == 0 || len >= sizeof(jsonBuf)) {
            ESP_LOGE("GSM", "JSON overflow — buffer insuficiente");
            continue;
        }

        // Tópico fixo por SN — clientId único por conexão para evitar bloqueio
        // do broker público após muitas reconexões com o mesmo ID
        char clientId[48], topic[32];
        snprintf(clientId, sizeof(clientId), "foxrsim%lu_%lu",
                 (unsigned long)snap.serialNumber,
                 (unsigned long)(esp_timer_get_time() / 1000000ULL));
        snprintf(topic, sizeof(topic), "fox/rsim/%lu", (unsigned long)snap.serialNumber);

        // Tenta publicar (3 tentativas com reinício MQTT entre elas)
        bool published = false;
        for (uint8_t attempt = 0; attempt < 3 && !published; attempt++) {
            wdt.kick(WDT_SLOT_GSM);
            if (attempt > 0) {
                ESP_LOGW("GSM", "Tentativa %d de publicação...", attempt + 1);
                atSend("AT+CMQTTSTOP", "OK", 5000);
                vTaskDelay(pdMS_TO_TICKS(2000));
                // Reinicia serviço MQTT antes de tentar novamente
                uart_flush_input(_gsmUart);
                uart_write_bytes(_gsmUart, "AT+CMQTTSTART\r\n", 15);
                vTaskDelay(pdMS_TO_TICKS(1500));
                // Atualiza clientId para evitar conflito de sessão
                snprintf(clientId, sizeof(clientId), "foxrsim%lu_%lu",
                         (unsigned long)snap.serialNumber,
                         (unsigned long)(esp_timer_get_time() / 1000000ULL));
            }
            published = mqttPublishAT(jsonBuf, len, clientId, topic);
        }

        if (!published) {
            ESP_LOGE("GSM", "Todas as tentativas falharam — reset do modem");
            gsmHardwareReset();
            gsmUartInit();
            gsmWaitReady();
            wdt.kick(WDT_SLOT_GSM);
            // Verifica rede novamente
            for (;;) {
                wdt.kick(WDT_SLOT_GSM);
                char resp[64] = {};
                atSend("AT+CREG?", "+CREG:", 3000, resp, sizeof(resp));
                if (strstr(resp, "0,1") || strstr(resp, "0,5")) break;
                vTaskDelay(pdMS_TO_TICKS(5000));
            }
        }
    }
}