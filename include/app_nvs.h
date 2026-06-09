/**
 * @file app_nvs.h
 * @brief Persistência de configurações em NVS (Non-Volatile Storage) — FOX-RSIM v1
 *
 * Armazena no flash as configurações que antes eram hardcoded em app_defines.h:
 *   - APN (GSM)
 *   - MQTT broker host, porta, usuário, senha
 *   - Intervalo de leitura do medidor
 *   - Flag de TLS habilitado
 *
 * COMO USAR:
 *   1. Chame nvs.begin() antes de qualquer uso.
 *   2. Na primeira execução, os valores são gravados com os defaults de app_defines.h.
 *   3. Para mudar uma config em runtime (ex: via Serial command), use os setters.
 *   4. nvs.factoryReset() restaura todos os defaults.
 *
 * NAMESPACE NVS: "foxrsim"
 *
 * DEPENDÊNCIAS:
 *   - nvs_flash.h (ESP-IDF)
 *   - nvs.h (ESP-IDF)
 *   - app_defines.h
 */

#pragma once

#include <Arduino.h>
#include "nvs_flash.h"
#include "nvs.h"
#include "app_defines.h"

// ─── Limites de string ────────────────────────────────────────────────────────
#define NVS_STR_APN_MAX        32
#define NVS_STR_HOST_MAX       64
#define NVS_STR_USER_MAX       32
#define NVS_STR_PASS_MAX       64
#define NVS_STR_CERT_MAX     4096   // certificado PEM completo

// ─── Namespace NVS ───────────────────────────────────────────────────────────
#define NVS_NAMESPACE  "foxrsim"

// ─── Estrutura de configuração em RAM ────────────────────────────────────────
typedef struct {
    // APN
    char apn[NVS_STR_APN_MAX];
    char apnUser[NVS_STR_USER_MAX];
    char apnPass[NVS_STR_PASS_MAX];

    // MQTT
    char  mqttHost[NVS_STR_HOST_MAX];
    uint16_t mqttPort;
    char  mqttUser[NVS_STR_USER_MAX];
    char  mqttPass[NVS_STR_PASS_MAX];
    bool  mqttTlsEnabled;

    // Intervalo de leitura do medidor (ms)
    uint32_t meterReadIntervalMs;

    // TLS — certificado CA (ISRG Root X1 para HiveMQ Cloud)
    char tlsCaCert[NVS_STR_CERT_MAX];
} app_config_t;

// ─── Defaults (originados de app_defines.h) ──────────────────────────────────
static const app_config_t APP_CONFIG_DEFAULTS = {
    .apn              = GSM_APN,
    .apnUser          = GSM_APN_USER,
    .apnPass          = GSM_APN_PASS,
    .mqttHost         = MQTT_BROKER_HOST,
    .mqttPort         = MQTT_BROKER_PORT,
    .mqttUser         = MQTT_USER,
    .mqttPass         = MQTT_PASS,
    .mqttTlsEnabled   = false,       // false = broker.hivemq.com:1883 sem TLS
    .meterReadIntervalMs = 30000UL,
    .tlsCaCert        = "",          // vazio = TLS desabilitado
};

// ─── Classe NVSConfig ─────────────────────────────────────────────────────────
class NVSConfig {
public:
    app_config_t cfg;
    bool _initialized = false;

    /**
     * @brief Inicializa o NVS e carrega configurações salvas (ou grava defaults).
     * Deve ser chamado UMA VEZ em app_main(), antes das tasks.
     * @return true se OK, false se falha crítica de NVS
     */
    bool begin()
    {
        esp_err_t err = nvs_flash_init();
        if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
            ESP_LOGW(NVS_NAMESPACE, "NVS corrompido — apagando e reiniciando");
            nvs_flash_erase();
            err = nvs_flash_init();
        }
        if (err != ESP_OK) {
            ESP_LOGE(NVS_NAMESPACE, "nvs_flash_init falhou: %s", esp_err_to_name(err));
            memcpy(&cfg, &APP_CONFIG_DEFAULTS, sizeof(cfg));
            return false;
        }

        // Tenta carregar; se não existir, grava defaults
        if (!_load()) {
            ESP_LOGI(NVS_NAMESPACE, "Primeira execução — gravando configurações padrão");
            memcpy(&cfg, &APP_CONFIG_DEFAULTS, sizeof(cfg));
            _save();
        }

        _initialized = true;
        _print();
        return true;
    }

    // ── Getters ──────────────────────────────────────────────────────────────

    const char* getApn()              const { return cfg.apn; }
    const char* getMqttHost()         const { return cfg.mqttHost; }
    uint16_t    getMqttPort()         const { return cfg.mqttPort; }
    const char* getMqttUser()         const { return cfg.mqttUser; }
    const char* getMqttPass()         const { return cfg.mqttPass; }
    bool        isMqttTlsEnabled()    const { return cfg.mqttTlsEnabled; }
    uint32_t    getMeterIntervalMs()  const { return cfg.meterReadIntervalMs; }
    const char* getTlsCaCert()        const { return cfg.tlsCaCert; }

    // ── Setters (gravam imediatamente no flash) ───────────────────────────────

    bool setApn(const char *apn, const char *user = "", const char *pass = "")
    {
        strlcpy(cfg.apn,     apn,  sizeof(cfg.apn));
        strlcpy(cfg.apnUser, user, sizeof(cfg.apnUser));
        strlcpy(cfg.apnPass, pass, sizeof(cfg.apnPass));
        return _save();
    }

    bool setMqttBroker(const char *host, uint16_t port,
                       const char *user = "", const char *pass = "")
    {
        strlcpy(cfg.mqttHost, host, sizeof(cfg.mqttHost));
        cfg.mqttPort = port;
        strlcpy(cfg.mqttUser, user, sizeof(cfg.mqttUser));
        strlcpy(cfg.mqttPass, pass, sizeof(cfg.mqttPass));
        return _save();
    }

    bool setMqttTls(bool enabled, const char *caCert = "")
    {
        cfg.mqttTlsEnabled = enabled;
        strlcpy(cfg.tlsCaCert, caCert, sizeof(cfg.tlsCaCert));
        return _save();
    }

    bool setMeterInterval(uint32_t ms)
    {
        if (ms < 5000UL) ms = 5000UL;   // mínimo 5s para não saturar o medidor
        cfg.meterReadIntervalMs = ms;
        return _save();
    }

    /**
     * @brief Restaura todos os defaults e regrava no NVS.
     */
    bool factoryReset()
    {
        memcpy(&cfg, &APP_CONFIG_DEFAULTS, sizeof(cfg));
        ESP_LOGW(NVS_NAMESPACE, "Factory reset — configurações padrão restauradas");
        return _save();
    }

    /**
     * @brief Imprime configurações atuais no log (sem expor senhas em produção).
     */
    void _print() const
    {
        ESP_LOGI(NVS_NAMESPACE, "── Configurações NVS ──────────────────────────────");
        ESP_LOGI(NVS_NAMESPACE, "  APN          : %s", cfg.apn);
        ESP_LOGI(NVS_NAMESPACE, "  MQTT Host    : %s:%u", cfg.mqttHost, cfg.mqttPort);
        ESP_LOGI(NVS_NAMESPACE, "  MQTT TLS     : %s", cfg.mqttTlsEnabled ? "SIM" : "NÃO");
        ESP_LOGI(NVS_NAMESPACE, "  Cert CA      : %s", strlen(cfg.tlsCaCert) > 0 ? "[presente]" : "[vazio]");
        ESP_LOGI(NVS_NAMESPACE, "  Intervalo    : %lu ms", (unsigned long)cfg.meterReadIntervalMs);
        ESP_LOGI(NVS_NAMESPACE, "───────────────────────────────────────────────────");
    }

private:

    bool _load()
    {
        nvs_handle_t h;
        esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &h);
        if (err != ESP_OK) return false;   // namespace não existe ainda

        bool ok = true;
        size_t sz;

        // APN
        sz = sizeof(cfg.apn);
        if (nvs_get_str(h, "apn", cfg.apn, &sz) != ESP_OK) ok = false;
        sz = sizeof(cfg.apnUser);
        nvs_get_str(h, "apn_user", cfg.apnUser, &sz);
        sz = sizeof(cfg.apnPass);
        nvs_get_str(h, "apn_pass", cfg.apnPass, &sz);

        // MQTT
        sz = sizeof(cfg.mqttHost);
        if (nvs_get_str(h, "mqtt_host", cfg.mqttHost, &sz) != ESP_OK) ok = false;
        uint16_t port = 0;
        if (nvs_get_u16(h, "mqtt_port", &port) == ESP_OK) cfg.mqttPort = port;
        sz = sizeof(cfg.mqttUser);
        nvs_get_str(h, "mqtt_user", cfg.mqttUser, &sz);
        sz = sizeof(cfg.mqttPass);
        nvs_get_str(h, "mqtt_pass", cfg.mqttPass, &sz);
        uint8_t tls = 0;
        if (nvs_get_u8(h, "mqtt_tls", &tls) == ESP_OK) cfg.mqttTlsEnabled = (bool)tls;

        // Intervalo
        uint32_t interval = 0;
        if (nvs_get_u32(h, "meter_ms", &interval) == ESP_OK) cfg.meterReadIntervalMs = interval;

        // Certificado CA (pode ser grande — usa blob)
        sz = sizeof(cfg.tlsCaCert);
        nvs_get_str(h, "tls_ca", cfg.tlsCaCert, &sz);

        nvs_close(h);
        return ok;
    }

    bool _save()
    {
        nvs_handle_t h;
        esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
        if (err != ESP_OK) {
            ESP_LOGE(NVS_NAMESPACE, "nvs_open(RW) falhou: %s", esp_err_to_name(err));
            return false;
        }

        bool ok = true;
        ok &= (nvs_set_str(h, "apn",       cfg.apn)      == ESP_OK);
        ok &= (nvs_set_str(h, "apn_user",  cfg.apnUser)  == ESP_OK);
        ok &= (nvs_set_str(h, "apn_pass",  cfg.apnPass)  == ESP_OK);
        ok &= (nvs_set_str(h, "mqtt_host", cfg.mqttHost) == ESP_OK);
        ok &= (nvs_set_u16(h, "mqtt_port", cfg.mqttPort) == ESP_OK);
        ok &= (nvs_set_str(h, "mqtt_user", cfg.mqttUser) == ESP_OK);
        ok &= (nvs_set_str(h, "mqtt_pass", cfg.mqttPass) == ESP_OK);
        ok &= (nvs_set_u8 (h, "mqtt_tls",  (uint8_t)cfg.mqttTlsEnabled) == ESP_OK);
        ok &= (nvs_set_u32(h, "meter_ms",  cfg.meterReadIntervalMs) == ESP_OK);
        ok &= (nvs_set_str(h, "tls_ca",    cfg.tlsCaCert) == ESP_OK);

        if (ok) nvs_commit(h);
        else    ESP_LOGE(NVS_NAMESPACE, "Falha ao gravar uma ou mais chaves NVS");

        nvs_close(h);
        return ok;
    }
};

// ─── Instância global (extern linkage via inline) ─────────────────────────────
inline NVSConfig nvsConfig;
