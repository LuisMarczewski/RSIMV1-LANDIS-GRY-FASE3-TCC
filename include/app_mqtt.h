/**
 * @file app_mqtt.h
 * @brief Thread-safe MQTT client library for ESP32 (wrapper).
 *
 * This library provides a simple, thread-safe interface for MQTT communication on ESP32 devices,
 * supporting secure connections, event callbacks, and easy integration with FreeRTOS and Arduino.
 *
 * Inspired by: https://github.com/cyijun/ESP32MQTTClient | https://github.com/plapointe6/EspMQTTClient
 */

#pragma once

#if ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5, 0, 0)
#error "File app_mqtt.h requires ESP-IDF version 5.0.0 or higher."
#endif

#include <mqtt_client.h>
#include <functional>

#define MQTT_LIB_VERSION "1.3"

#define MQTT_LIB_NETWORK_RECONNECT_TIMEOUT_MS 15000
#define MQTT_LIB_NETWORK_AUTO_RECONNECT true

#define MQTT_QOS0 0
#define MQTT_QOS1 1
#define MQTT_QOS2 2

/*
 * @brief Duplicate a string.
 * @param dest Destination string.
 * @param src Source string.
 * @return true on success, false on failure.
 */
#define MQTT_STR_DUP(dest, src) ({ \
    bool __ok = true;              \
    if (src)                       \
    {                              \
        if (dest)                  \
            free((void *)(dest));  \
        dest = strdup(src);        \
        if (!dest)                 \
            __ok = false;          \
    }                              \
    __ok;                          \
})

class MQTT
{
public:
    /**
     * @brief Callback type for MQTT connection event.
     * Called when the client successfully connects to the broker.
     */
    using mqttConnected = std::function<void(MQTT *mqtt)>;

    /**
     * @brief Callback type for MQTT disconnection event.
     * Called when the client disconnects from the broker.
     */
    using mqttDisconnected = std::function<void(MQTT *mqtt)>;

    /**
     * @brief Callback type for MQTT message event with raw data.
     * Called when a message is received on a subscribed topic.
     * @param topic Topic string.
     * @param topicLen Length of the topic string.
     * @param payload Message payload string.
     * @param payloadLen Length of the payload string.
     */
    using mqttMessage = std::function<void(MQTT *mqtt, const char *topic, int topicLen, const char *payload, int payloadLen)>;

    /**
     * @brief Callback type for MQTT error event.
     * Called when an error occurs in the MQTT client.
     * @param error Pointer to error codes structure.
     */
    using mqttError = std::function<void(MQTT *mqtt, esp_mqtt_error_codes_t *error)>;

    /**
     * @brief Default constructor for MQTT class.
     */
    MQTT()
    {
        // Initialize MQTT event group
        xEventGroupHandleMqtt = xEventGroupCreate();
    }

    /**
     * @brief Destructor for MQTT class. Ends MQTT connection.
     */
    ~MQTT()
    {
        // Delete MQTT client
        esp_mqtt_client_destroy(_mqttClient);

        // Delete MQTT event group
        vEventGroupDelete(xEventGroupHandleMqtt);
        xEventGroupHandleMqtt = NULL;
    }

    /**
     * @brief Register callback for MQTT connection event.
     * @param callback Function to call when connected.
     */
    void onConnected(mqttConnected callback)
    {
        _onConnected = callback;
    }

    /**
     * @brief Register callback for MQTT disconnection event.
     * @param callback Function to call when disconnected.
     */
    void onDisconnected(mqttDisconnected callback)
    {
        _onDisconnected = callback;
    }

    /**
     * @brief Register callback for MQTT message event.
     * @param callback Function to call when message received.
     */
    void onMessage(mqttMessage callback)
    {
        _onMessage = callback;
    }

    /**
     * @brief Register callback for MQTT error event.
     * @param callback Function to call when error occurs.
     */
    void onError(mqttError callback)
    {
        _onError = callback;
    }

    /**
     * @brief Set CA certificate for secure connection.
     * @param caCert CA certificate string.
     * @return true if set successfully, false otherwise.
     */
    bool setCaCert(const char *caCert)
    {
        return MQTT_STR_DUP(_mqttConfig.broker.verification.certificate, caCert);
    }

    /**
     * @brief Set client certificate for authentication.
     * @param clientCert Client certificate string.
     * @return true if set successfully, false otherwise.
     */
    bool setClientCert(const char *clientCert)
    {
        return MQTT_STR_DUP(_mqttConfig.credentials.authentication.certificate, clientCert);
    }

    /**
     * @brief Set client key for authentication.
     * @param clientKey Client key string.
     * @return true if set successfully, false otherwise.
     */
    bool setKey(const char *clientKey)
    {
        return MQTT_STR_DUP(_mqttConfig.credentials.authentication.key, clientKey);
    }

    /**
     * @brief Set MQTT broker URI and port.
     * @param url Broker URL.
     * @param port Broker port.
     * @param useSecure Use secure connection (default false).
     * @return true if set successfully, false otherwise.
     */
    bool setBroker(const char *url, int port = 1883, bool useSecure = false)
    {
        if (!url)
            return false;

        char uri[256];
        snprintf(uri, sizeof(uri), "%s://%s:%d", useSecure ? "mqtts" : "mqtt", url, port);
        // ESP_LOGI(TAG_DEBUG_MQTT, "MQTT Broker URI set to: %s", uri);
        return MQTT_STR_DUP(_mqttConfig.broker.address.uri, uri);
    }

    /**
     * @brief Set MQTT authentication credentials.
     * @param username Username string.
     * @param password Password string.
     * @return true if set successfully, false otherwise.
     */
    bool setAuthentication(const char *username, const char *password)
    {
        return MQTT_STR_DUP(_mqttConfig.credentials.username, username) && MQTT_STR_DUP(_mqttConfig.credentials.authentication.password, password);
    }

    /**
     * @brief Set MQTT client ID.
     * @param clientId Client ID string.
     * @return true if set successfully, false otherwise.
     */
    bool setClientId(const char *clientId)
    {
        return MQTT_STR_DUP(_mqttConfig.credentials.client_id, clientId);
    }

    /**
     * @brief Set MQTT keep-alive interval.
     * @param keepAliveSeconds Interval in seconds.
     */
    void setKeepAlive(int keepAliveSeconds)
    {
        _mqttConfig.session.keepalive = keepAliveSeconds;
    }

    /**
     * @brief Set maximum MQTT packet size.
     * @param size Maximum packet size in bytes.
     */
    void setMaxPacketSize(int size)
    {
        _mqttConfig.buffer.size = size;
    }

    /**
     * @brief Start MQTT client and connect to broker.
     * @return true if started successfully, false otherwise.
     */
    bool start()
    {
        // Check if MQTT client is already started
        if (_mqttClient)
            return true;

        // Reconnect and timeout settings
        _mqttConfig.network.disable_auto_reconnect = !MQTT_LIB_NETWORK_AUTO_RECONNECT;

        // Reconnect settings
        _mqttConfig.network.reconnect_timeout_ms = MQTT_LIB_NETWORK_RECONNECT_TIMEOUT_MS;
        _mqttConfig.network.timeout_ms = MQTT_LIB_NETWORK_RECONNECT_TIMEOUT_MS;

        // Create MQTT client
        _mqttClient = esp_mqtt_client_init(&_mqttConfig);
        if (esp_mqtt_client_register_event(_mqttClient, MQTT_EVENT_ANY, _onMqttEvents, this) != ESP_OK)
            return false;

        // Start MQTT client
        if (esp_mqtt_client_start(_mqttClient) != ESP_OK)
            return false;

        return true;
    }

    /**
     * @brief Stop MQTT client and disconnect from broker.
     * @return true if stopped successfully, false otherwise.
     */
    bool stop()
    {
        // Check if MQTT client is already stopped
        if (!_mqttClient)
            return true;

        // Stop MQTT client
        if (esp_mqtt_client_stop(_mqttClient) != ESP_OK)
            return false;

        // Clear MQTT client
        if (esp_mqtt_client_destroy(_mqttClient) != ESP_OK)
            return false;

        // Unregister MQTT event
        if (esp_mqtt_client_unregister_event(_mqttClient, MQTT_EVENT_ANY, _onMqttEvents) != ESP_OK)
            return false;

        // Clear MQTT event group
        xEventGroupClearBits(xEventGroupHandleMqtt, BIT0);

        // Clear MQTT client
        _mqttClient = NULL;

        return true;
    }

    /**
     * @brief Check if MQTT client is connected to broker.
     * @return true if connected, false otherwise.
     */
    bool isConnected()
    {
        return xEventGroupGetBits(xEventGroupHandleMqtt) & BIT0;
    }

    /**
     * @brief Publish message to MQTT topic.
     * @param topic Topic string.
     * @param payload Message payload string.
     * @param qos Quality of Service level (default 0).
     * @param retain Retain flag (default false).
     * @return true if published successfully, false otherwise.
     */
    bool publish(const char *topic, const char *payload, int qos = MQTT_QOS0, bool retain = false)
    {
        // Check if MQTT client is initialized
        if (!_mqttClient)
            return false;

        int error = esp_mqtt_client_publish(_mqttClient, topic, payload, 0, qos, retain);
        // if diferent -1 or -2, it means the publish was successful
        // -1 indicates that the publish was on failure
        // -2 indicates that the publish was full outbox
        return (error != -1) && (error != -2);
    }

    /**
     * @brief Subscribe to MQTT topic.
     * @param topic Topic string.
     * @param qos Quality of Service level (default 0).
     * @return true if subscribed successfully, false otherwise.
     */
    bool subscribe(const char *topic, int qos = MQTT_QOS0)
    {
        // Check if MQTT client is initialized
        if (!_mqttClient)
            return false;

        int error = esp_mqtt_client_subscribe(_mqttClient, topic, qos);
        // if diferent -1 or -2, it means the publish was successful
        // -1 indicates that the publish was on failure
        // -2 indicates that the publish was full outbox
        return (error != -1) && (error != -2);
    }

    /**
     * @brief Unsubscribe from MQTT topic.
     * @param topic Topic string.
     * @return true if unsubscribed successfully, false otherwise.
     */
    bool unsubscribe(const char *topic)
    {
        // Check if MQTT client is initialized
        if (!_mqttClient)
            return false;

        return esp_mqtt_client_unsubscribe(_mqttClient, topic) != -1;
    }

private:
    // MQTT configuration
    esp_mqtt_client_config_t _mqttConfig;
    esp_mqtt_client_handle_t _mqttClient = NULL;

    // MQTT Callbacks
    mqttConnected _onConnected = NULL;
    mqttDisconnected _onDisconnected = NULL;
    mqttMessage _onMessage = NULL;
    mqttError _onError = NULL;

    // MQTT event group bits
    EventGroupHandle_t xEventGroupHandleMqtt = NULL;

    /**
     * @brief Static function to handle MQTT events.
     * @param handler_args Pointer to the MQTT instance.
     * @param base Event base.
     * @param event_id Event ID.
     * @param event_data Event data.
     */
    static void _onMqttEvents(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
    {
        MQTT *mqtt = static_cast<MQTT *>(handler_args);
        esp_mqtt_event_t *event = static_cast<esp_mqtt_event_t *>(event_data);

        if (event->client == mqtt->_mqttClient) // Ensure the event is for this MQTT client
        {
            switch (event->event_id)
            {
            case MQTT_EVENT_CONNECTED:
                // ESP_LOGI("_MQTT", "Connected to broker");
                if (mqtt->xEventGroupHandleMqtt)
                    xEventGroupSetBits(mqtt->xEventGroupHandleMqtt, BIT0);
                if (mqtt->_onConnected)
                    mqtt->_onConnected(mqtt);
                break;
            case MQTT_EVENT_DISCONNECTED:
                // ESP_LOGI("_MQTT", "Disconnected from broker");
                if (mqtt->xEventGroupHandleMqtt)
                    xEventGroupClearBits(mqtt->xEventGroupHandleMqtt, BIT0);
                if (mqtt->_onDisconnected)
                    mqtt->_onDisconnected(mqtt);
                break;
            case MQTT_EVENT_DATA:
                // ESP_LOGI("_MQTT", "Received data on topic: %s, Data: %.*s", event->topic, event->data_len, event->data);
                if (mqtt->_onMessage)
                {
                    // Ensure data length does not exceed max packet size
                    int data_len = (event->data_len > mqtt->_mqttConfig.buffer.size) ? mqtt->_mqttConfig.buffer.size : event->data_len;
                    mqtt->_onMessage(mqtt, event->topic, event->topic_len, event->data, data_len);
                }
                break;
            case MQTT_EVENT_ERROR:
                // ESP_LOGE("_MQTT", "MQTT Error");
                if (mqtt->_onError)
                    mqtt->_onError(mqtt, event->error_handle);
                break;
            default:
                break;
            }
        }
    }
};

inline MQTT mqtt;