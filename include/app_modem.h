/**
 * @file app_modem.h
 * @brief PPPoS modem management library for ESP32 (wrapper).
 *
 * This library provides a simple interface for configuring, connecting and managing PPPoS modems on ESP32 devices.
 */

#pragma once

#if !__has_include("esp_modem_api.h")
#error "This library requires PPPoS modem component. Please download it from the ESP-IDF repository."
#endif

#include <Arduino.h>
#include <PPP.h>
#include <functional>
#include "esp_netif_ppp.h"

#define MODEM_LIB_VERSION "1.2"

/**
 * @brief Modem event types.
 * These events are triggered during the PPP lifecycle.
 */
typedef enum
{
    MODEM_EVENT_PPP_START = ARDUINO_EVENT_PPP_START,
    MODEM_EVENT_PPP_STOP = ARDUINO_EVENT_PPP_STOP,
    MODEM_EVENT_PPP_CONNECTED = ARDUINO_EVENT_PPP_CONNECTED,
    MODEM_EVENT_PPP_DISCONNECTED = ARDUINO_EVENT_PPP_DISCONNECTED,
    MODEM_EVENT_PPP_GOT_IP = ARDUINO_EVENT_PPP_GOT_IP,
    MODEM_EVENT_PPP_LOST_IP = ARDUINO_EVENT_PPP_LOST_IP,
    MODEM_EVENT_PPP_GOT_IP6 = ARDUINO_EVENT_PPP_GOT_IP6
} modem_event_t;

/*
 * @brief Duplicate a string.
 * @param dest Destination string.
 * @param src Source string.
 * @return true on success, false on failure.
 */
#define MODEM_STR_DUP(dest, src) ({ \
    bool __ok = true;               \
    if (src)                        \
    {                               \
        if (dest)                   \
            free((void *)(dest));   \
        dest = strdup(src);         \
        if (!dest)                  \
            __ok = false;           \
    }                               \
    __ok;                           \
})

/*
 * @brief Get the netif handle from the interface key.
 *
 * "WIFI_STA_DEF", "WIFI_AP_DEF", "ETH_DEF", "PPP_DEF" (esp_netif/include/esp_netif_defaults.h)
 * @param ifkey The interface key.
 * @return The netif handle.
 */
#define MODEM_NETIF_FROM_IFKEY(ifkey) ({                \
    esp_netif_t *__n = NULL;                            \
    if ((ifkey) != NULL)                                \
        __n = esp_netif_get_handle_from_ifkey((ifkey)); \
    __n;                                                \
})

class MODEM
{
public:
    /**
     * @brief Callback type for PPP events.
     * Called when a PPP event occurs.
     */
    using onEventModem = void (*)(modem_event_t event);

    /**
     * @brief Default constructor for MODEM class.
     */
    MODEM() = default;

    /**
     * @brief Destructor for MODEM class. Ends PPP connection.
     */
    ~MODEM()
    {
        PPP.end();
    }

    /**
     * @brief Register a callback for PPP events.
     * @param func Function to call on PPP events.
     *
     * This function will be called with the event ID and event information.
     *
     * MODEM_EVENT_PPP_START
     *
     * MODEM_EVENT_PPP_STOP
     *
     * MODEM_EVENT_PPP_CONNECTED
     *
     * MODEM_EVENT_PPP_DISCONNECTED
     *
     * MODEM_EVENT_PPP_GOT_IP
     *
     * MODEM_EVENT_PPP_LOST_IP
     *
     * MODEM_EVENT_PPP_GOT_IP6
     *
     */
    void onEvent(onEventModem func)
    {
        for (modem_event_t event : {MODEM_EVENT_PPP_START,
                                    MODEM_EVENT_PPP_STOP,
                                    MODEM_EVENT_PPP_CONNECTED,
                                    MODEM_EVENT_PPP_DISCONNECTED,
                                    MODEM_EVENT_PPP_GOT_IP,
                                    MODEM_EVENT_PPP_LOST_IP,
                                    MODEM_EVENT_PPP_GOT_IP6})
        {
            Network.onEvent(reinterpret_cast<NetworkEventCb>(func), static_cast<arduino_event_id_t>(event));
        }
    }

    /**
     * @brief Sets modem pins.
     * @param tx TX pin.
     * @param rx RX pin.
     * @param rts RTS pin (optional).
     * @param cts CTS pin (optional).
     * @param fc Flow control (optional).
     */
    void setPins(int8_t tx, int8_t rx, int8_t rts = -1, int8_t cts = -1, esp_modem_flow_ctrl_t fc = ESP_MODEM_FLOW_CONTROL_NONE)
    {
        _modemTx = tx;
        _modemRx = rx;
        _modemRts = rts;
        _modemCts = cts;
        _modemFc = fc;
    }

    /**
     * @brief Sets modem APN.
     * @param apn APN name.
     * @return true if set successfully, false otherwise.
     */
    bool setApn(const char *apn)
    {
        return MODEM_STR_DUP(_modemApn, apn);
    }

    /**
     * @brief Sets modem authentication.
     * @param user Username.
     * @param pass Password.
     * @return true if set successfully, false otherwise.
     */
    bool setAuthentication(const char *user, const char *pass)
    {
        return MODEM_STR_DUP(_modemUser, user) && MODEM_STR_DUP(_modemPass, pass);
    }

    /**
     * @brief Sets modem reset pin.
     * @param rst Reset pin.
     * @param activeLow If reset is active low.
     * @param resetDelay Delay time for reset.
     */
    void setResetPin(int8_t rst, bool activeLow = true, uint32_t resetDelay = 200)
    {
        PPP.setResetPin(rst, activeLow, resetDelay);
    }

    /**
     * @brief Initializes the modem with given parameters.
     * @param model Modem model (default is PPP_MODEM_GENERIC).
     * @param mode Modem mode (default is ESP_MODEM_MODE_CMUX).
     * @param uartNum UART number (default is 1).
     * @param baudRate UART baud rate (default is 115200).
     * @return true if initialization is successful, false otherwise.
     */
    bool init(ppp_modem_model_t model = PPP_MODEM_GENERIC, esp_modem_dce_mode_t mode = ESP_MODEM_MODE_CMUX, uint8_t uartNum = UART_NUM_1, int baudRate = 115200)
    {
        // Initialize modem parameters
        _modemModel = model;
        _modemMode = mode;
        _uartNum = uartNum;
        _baudRate = baudRate;

        // Set APN
        if (!PPP.setApn(_modemApn))
            return false;

        // ESP_LOGW("[MODEM]", "Modem APN set to: '%s'", _modemApn);

        // Set modem pins
        if (!PPP.setPins(_modemTx, _modemRx, _modemRts, _modemCts, _modemFc))
            return false;

        // Start the PPP connection
        if (!PPP.begin(model, uartNum, baudRate))
            return false;

        // Set authentication
        if ((_modemUser != NULL) && (_modemPass != NULL))
        {
            // Check if user and pass are valid
            if (strlen(_modemUser) > 0 && strlen(_modemPass) > 0)
            {
                // Get PPP netif
                esp_netif_t *netif = MODEM_NETIF_FROM_IFKEY("PPP_DEF");
                if (!netif)
                    return false;

                // Set PPP authentication
                if (esp_netif_ppp_set_auth(netif, NETIF_PPP_AUTHTYPE_PAP, _modemUser, _modemPass) != ESP_OK)
                    return false;

                // ESP_LOGW("[MODEM]", "PPP authentication set: user='%s', pass='%s'", _modemUser, _modemPass);
            }
        }

        // Wait for PPP to sync
        int tries = 0;
        while (!PPP.sync() && ((++tries) < 300)) // Wait for up to 30 seconds
            vTaskDelay(pdMS_TO_TICKS(100));

        // Check if PPP is synced
        if (!PPP.sync())
            return false;

        return true;
    }

    /**
     * @brief Connects to the mobile network.
     * @param func Optional user-defined function to call after starting PPP.
     * @return true if connection is successful, false otherwise.
     */
    bool connectNetwork(void (*func)() = NULL)
    {
        // Set modem pins
        if (!PPP.setPins(_modemTx, _modemRx, _modemRts, _modemCts, _modemFc))
            return false;

        // Start the PPP connection
        if (!PPP.begin(_modemModel, _uartNum, _baudRate))
            return false;

        // Call user-defined function if provided
        if (func)
            func();

        // Wait for PPP to attach
        int tries = 0;
        while (!PPP.attached() && ((++tries) < 600)) // Wait for up to 60 seconds
            vTaskDelay(pdMS_TO_TICKS(100));

        // Check if PPP is attached
        if (!PPP.attached())
            return false;

        // Switch to detect mode
        PPP.mode(_modemMode);
        if (!PPP.waitStatusBits(ESP_NETIF_CONNECTED_BIT, 5000))
            return false;

        return true;
    }

    /**
     * @brief Checks if connected to the network.
     * @return true if connected, false otherwise.
     */
    bool isConnectedToNetwork() const
    {
        return PPP.connected();
    }

    /**
     * @brief Checks if modem is attached to the network.
     * @return true if attached, false otherwise.
     */
    bool isAttachedToNetwork() const
    {
        return PPP.attached();
    }

    /**
     * @brief Converts RSSI to dBm.
     * @param rssi RSSI value (0-31).
     * @return dBm value.
     */
    int8_t convertRssiToDbm(int rssi)
    {
        return map((rssi < 0 || rssi > 31) ? 0 : rssi, 0, 31, -113, -51); // Signal in dBm
    }

    /**
     * @brief Converts RSSI to percentage.
     * @param rssi RSSI value (0-31).
     * @return Percentage value.
     */
    uint8_t convertRssiToPercent(int rssi)
    {
        return map((rssi < 0 || rssi > 31) ? 0 : rssi, 0, 31, 0, 100); // Signal in %
    }

private:
    int8_t _modemTx;
    int8_t _modemRx;
    int8_t _modemRts;
    int8_t _modemCts;
    esp_modem_flow_ctrl_t _modemFc;
    const char *_modemApn;
    const char *_modemUser;
    const char *_modemPass;
    ppp_modem_model_t _modemModel;
    esp_modem_dce_mode_t _modemMode;
    uint8_t _uartNum;
    int _baudRate;
};

inline MODEM modem;
