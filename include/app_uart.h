/**
 * @file app_uart.h
 * @brief UART Library for ESP32 (wrapper).
 *
 * This library provides a simple interface for UART communication using HardwareSerial on ESP32.
 */

#pragma once

#include <Arduino.h>

#define UART_LIB_VERSION "1.2"

// Timeouts para ABNT NBR 14522 @ 9600 baud (norma seção 3.1.1.1)
//   9600 baud → 1 byte = 1.042ms (10 bits: start + 8 dados + stop)
//   Resposta máxima: 258 bytes × 1.042ms = 268ms
//   Tmaxrsp (norma 3.1.1.6.12) = Tminrev + 500ms ≈ 502ms
//
// UART_TIMEOUT_MS: tempo total aguardando resposta após envio do comando.
//   2000ms dá margem confortável (norma exige ≤ 502ms de resposta).
//
// UART_AUTO_CLOSE_TIMEOUT_MS: silêncio inter-caracter para fechar o frame.
//   Tmaxcar (norma 3.1.1.6.10) = Tcar + 5ms = 6.042ms
//   Usamos 15ms (era 10ms) — o CMD 0x14 mostrou truncamento em bytes=257
//   com 10ms, indicando que o medidor pode ter gap ~10ms entre últimos bytes.
//   15ms resolve sem risco de fechar em meio a outro frame.
#define UART_TIMEOUT_MS            2000
#define UART_AUTO_CLOSE_TIMEOUT_MS   15

class UART
{
public:
    /**
     * @brief Constructor for UART
     * Initializes the UART service.
     */
    UART() = default;

    /**
     * @brief Destructor for UART
     * Frees the UART resources.
     */
    ~UART()
    {
        if (_uart)
        {
            _uart->end();
            _uart = NULL;
        }
    }

    /**
     * @brief Initialize UART with specified parameters.
     * @param uart Reference to HardwareSerial object.
     * @param baud Baud rate for UART communication.
     * @param config UART configuration (data bits, parity, stop bits).
     * @param rxPin RX pin number.
     * @param txPin TX pin number (optional).
     * @param rxBufferSize Size of the RX buffer (default 512).
     * @param txBufferSize Size of the TX buffer (default 512).
     */
    void init(HardwareSerial &uart, uint32_t baud, uint32_t config, int8_t rxPin, int8_t txPin = -1, size_t rxBufferSize = 512, size_t txBufferSize = 512)
    {
        _uart = &uart;

        if (rxBufferSize > 0)
            uart.setRxBufferSize(rxBufferSize);

        if (txBufferSize > 0)
            uart.setTxBufferSize(txBufferSize);

        uart.begin(baud, config, rxPin, txPin);
    }

    /**
     * @brief Write a single byte to UART.
     * @param data Byte to write.
     * @return Number of bytes written (1 if successful, 0 if not).
     */
    size_t write(uint8_t data)
    {
        if (!_uart)
            return 0;

        return _uart->write(data);
    }

    /**
     * @brief Write multiple bytes to UART.
     * @param bufferIn Pointer to the data buffer.
     * @param bufferInSize Size of the data buffer.
     * @return Number of bytes written (0 if not successful).
     */
    size_t writeBytes(const uint8_t *bufferIn, size_t bufferInSize)
    {
        if (!_uart || !bufferIn || bufferInSize == 0)
            return 0;

        return _uart->write(bufferIn, bufferInSize);
    }

    /**
     * @brief Flush the UART output buffer.
     * This function waits until all data is sent.
     */
    void flush()
    {
        if (!_uart)
            return;

        while (_uart->available())
            _uart->read();
    }

    /**
     * @brief Read data from UART.
     * @param bufferOut Pointer to the buffer to store the read data.
     * @param bufferOutSize Size of the buffer.
     * @param autoCloseTimeoutMs Timeout for automatic buffer closing (default 100 ms).
     * @return Number of bytes read (0 if not successful).
     */
    size_t read(uint8_t *bufferOut, size_t bufferOutSize, uint32_t autoCloseTimeoutMs = UART_AUTO_CLOSE_TIMEOUT_MS)
    {
        if (!_uart || !bufferOut || bufferOutSize == 0)
            return 0;

        size_t bytesRead = 0;
        uint32_t lastDataMillis = millis();

        while ((millis() - lastDataMillis) < autoCloseTimeoutMs)
        {
            while (_uart->available() > 0 && bytesRead < bufferOutSize)
            {
                bufferOut[bytesRead++] = _uart->read();
                lastDataMillis = millis();
            }
            if (bytesRead >= bufferOutSize)
                break;

            vTaskDelay(pdMS_TO_TICKS(1));
        }

        // ESP_LOGI("UART", "Read bytes: %lu", bytesRead);
        return bytesRead;
    }

    /**
     * @brief Send data and wait for a response.
     * @param bufferIn Pointer to the data buffer to send.
     * @param bufferInSize Size of the data buffer to send.
     * @param bufferOut Pointer to the buffer to store the response.
     * @param bufferOutSize Size of the response buffer.
     * @param timeoutMs Timeout for waiting for a response (default UART_TIMEOUT_MS).
     * @param autoCloseTimeoutMs Timeout for automatic buffer closing (default UART_AUTO_CLOSE_TIMEOUT_MS).
     * @return Number of bytes received in response (0 if not successful).
     *
     * HALF-DUPLEX NOTE (ABNT NBR 14522 @ 9600 baud):
     *   The optical port is physically half-duplex. The TX LED and RX photodetector
     *   share the same optical path, so the ESP32 RX line receives an echo of every
     *   byte it transmits. At 9600 baud each byte takes 1.042ms, so a 66-byte frame
     *   takes ~69ms to transmit. We must wait for TX to complete AND flush the echo
     *   before reading the meter's actual response.
     *
     *   TX guard = ceil(bufferInSize × 10 bits / 9600 baud × 1000) + 5ms margin
     *   For 66 bytes @ 9600 baud: ~69ms + 5ms = ~74ms
     */
    size_t sendWaitForResponse(uint8_t *bufferIn, size_t bufferInSize, uint8_t *bufferOut, size_t bufferOutSize, uint32_t timeoutMs = UART_TIMEOUT_MS, uint32_t autoCloseTimeoutMs = UART_AUTO_CLOSE_TIMEOUT_MS)
    {
        if ((!bufferIn && bufferInSize > 0) || !bufferOut || bufferOutSize == 0)
            return 0;

        // Clear UART RX buffer before sending
        flush();

        // Send data
        writeBytes(bufferIn, bufferInSize);

        // ── Half-duplex TX guard ──────────────────────────────────────────
        // Wait for the entire TX frame to finish transmitting, then flush
        // the RX echo before reading the meter's actual response.
        // Formula: bufferInSize bytes × 10 bits/byte ÷ 9600 baud × 1000ms + 5ms margin
        // For 66 bytes @ 9600 baud: ~69ms + 5ms = ~74ms
        // NOTE: 9600 hardcoded here — must match UART_METER_BAUDRATE in app_defines.h
        const uint32_t kBaud = 9600UL;
        uint32_t txGuardMs = ((uint32_t)bufferInSize * 10UL * 1000UL / kBaud) + 5UL;
        vTaskDelay(pdMS_TO_TICKS(txGuardMs));
        flush(); // discard echo bytes that arrived during TX

        // Wait for response
        uint32_t startTime = millis();
        while ((millis() - startTime) < timeoutMs)
        {
            // Read response with auto-close timeout
            size_t size = read(bufferOut, bufferOutSize, autoCloseTimeoutMs);
            if (size > 0)
                return size;
        }
        return 0;
    }

    /**
     * @brief Close the UART connection.
     * This function stops the UART communication and frees resources.
     */
    void close()
    {
        _uart->end();
        _uart = NULL;
    }

private:
    HardwareSerial *_uart = NULL;
};

inline UART uart;