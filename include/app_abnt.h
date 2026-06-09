/**
 * @file app_abnt.h
 * @brief ABNT Library for ESP32 (wrapper).
 *
 * This library provides an interface for ABNT14522 communication over UART.
 */

#pragma once

#include "app_defines.h"

#if (USE_HARDWARE_REMOTE_V3_DEFAULT || USE_HARDWARE_REMOTE_V3_LIGHT)
#include <Arduino.h>
#include "mbedtls/md.h"
#include "app_uart.h"

#if !defined(UART_LIB_VERSION)
#error "UART library version not defined. Please include app_uart.h."
#endif

#define ABNT_LIB_VERSION "1.5"

#define ABNT_LIB_ENABLE_LOGGING 0  // [PRODUÇÃO] desabilitar para terminal limpo
                                    // Habilitar apenas para debug de protocolo (hex dumps)

// Tamanhos de frame (norma seção 3.1.1.3.1)
#define ABNT_SEND_BUFFER_SIZE 66   // 64 bytes payload + 2 bytes CRC
#define ABNT_RECV_BUFFER_SIZE 258  // 256 bytes payload + 2 bytes CRC

// Sinalizadores do protocolo (norma seção 3.1.1.2)
#define ABNT_ENQ  0x05  // Enquiry   — enviado pelo medidor para sinalizar pronto
#define ABNT_ACK  0x06  // Acknowledge — enviado pelo leitor após resposta correta
#define ABNT_NAK  0x15  // Negative Acknowledge — CRC errado, pede retransmissão
#define ABNT_WAIT 0x10  // Wait — atraso de sequência

// Timeouts (norma seção 3.1.1.6)
#define ABNT_MAX_SEND_RETRIES  3     // Máximo de tentativas por comando
#define ABNT_ENQ_TIMEOUT_MS    5000  // Tempo máximo aguardando ENQ após conexão
                                     // (norma Tmaxcon=2000ms, usamos 5000ms para margem)
#define ABNT_AUTO_CLOSE_MS     50    // Timeout inter-caracter para fechar frame recebido
                                     // (> 33.3ms = 1 byte @ 300 baud)

class ABNT
{
public:
    /**
     * @brief Default constructor.
     */
    ABNT() = default;

    /**
     * @brief Initialize the ABNT library.
     *
     * @param uart Pointer to the UART interface.
     * @return true if initialization was successful, false otherwise.
     */
    bool init(UART *uart)
    {
        _uart = uart;

        if (!_uart)
            return false;

        return true;
    }

    /**
     * @brief Convert a BCD-encoded byte array to a decimal value.
     *
     * @param bcdData Pointer to the input BCD-encoded byte array.
     * @param length  Number of bytes in the array.
     * @return The decimal value (max 10 digits).
     */
    uint32_t convertBCDToDec(const uint8_t *bcdData, uint8_t length)
    {
        uint32_t dec = 0;
        for (uint8_t i = 0; i < length; i++)
        {
            uint8_t high = bcdData[i] >> 4;
            uint8_t low = bcdData[i] & 0x0F;

            // Invalid BCD digit
            if (high > 9 || low > 9)
                return 0;

            dec = dec * 100 + high * 10 + low;
        }
        return dec;
    }

    /**
     * @brief Convert decimal to BCD.
     *
     * @param value Decimal value to convert.
     * @return The converted BCD value.
     */
    uint8_t convertDecToBCD(uint8_t value)
    {
        return value + 6 * (value / 10);
    }

    /**
     * @brief Generate MD5 hash.
     *
     * @param resultOut Pointer to the output buffer for the MD5 hash.
     * @param dataIn Pointer to the input data.
     * @param dataInSize Size of the input data.
     */
    void md5(uint8_t *resultOut, uint8_t *dataIn, uint16_t dataInSize)
    {
        mbedtls_md_context_t ctx;
        mbedtls_md_type_t md_type = MBEDTLS_MD_MD5;
        mbedtls_md_init(&ctx);
        mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(md_type), 0);
        mbedtls_md_starts(&ctx);
        mbedtls_md_update(&ctx, (const unsigned char *)dataIn, dataInSize);
        mbedtls_md_finish(&ctx, resultOut);
        mbedtls_md_free(&ctx);
    }

    /**
     * @brief Generate SHA-256 hash.
     *
     * @param out32 Pointer to the output buffer for the SHA-256 hash (32 bytes).
     * @param data Pointer to the input data.
     * @param len Length of the input data.
     * @return true if successful, false otherwise.
     */
    bool sha256(uint8_t *out32, const uint8_t *data, size_t len)
    {
        int ret;
        mbedtls_md_context_t ctx;
        const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
        if (!info)
            return false;

        mbedtls_md_init(&ctx);

        if ((ret = mbedtls_md_setup(&ctx, info, 0)) != 0)
            goto cleanup;
        if ((ret = mbedtls_md_starts(&ctx)) != 0)
            goto cleanup;
        if ((ret = mbedtls_md_update(&ctx, data, len)) != 0)
            goto cleanup;
        if ((ret = mbedtls_md_finish(&ctx, out32)) != 0)
            goto cleanup;

    cleanup:
        mbedtls_md_free(&ctx);
        return ret == 0; /* 0 success */
    }

    /**
     * @brief Generate HMAC-SHA256 hash.
     *
     * @param out32 Pointer to the output buffer for the HMAC-SHA256 hash (32 bytes).
     * @param key Pointer to the HMAC key.
     * @param key_len Length of the HMAC key.
     * @param data Pointer to the input data.
     * @param len Length of the input data.
     * @return true if successful, false otherwise.
     */
    bool sha256(uint8_t *out32, const uint8_t *key, size_t key_len, const uint8_t *data, size_t len)
    {
        int ret;
        mbedtls_md_context_t ctx;
        const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
        if (!info)
            return false;

        mbedtls_md_init(&ctx);

        /* terceiro parâmetro = 1 habilita HMAC */
        if ((ret = mbedtls_md_setup(&ctx, info, 1)) != 0)
            goto cleanup;
        if ((ret = mbedtls_md_hmac_starts(&ctx, key, key_len)) != 0)
            goto cleanup;
        if ((ret = mbedtls_md_hmac_update(&ctx, data, len)) != 0)
            goto cleanup;
        if ((ret = mbedtls_md_hmac_finish(&ctx, out32)) != 0)
            goto cleanup;

    cleanup:
        mbedtls_md_free(&ctx);
        return ret == 0; /* 0 success */
    }

    /**
     * @brief Reverse byte pairs in a buffer.
     *
     * @param buf Pointer to the buffer.
     * @param len Length of the buffer (must be even).
     * @return true if successful, false if length is not even.
     */
    bool reverseBytesPairs(uint8_t *buf, size_t len)
    {
        if (len % 2)
            return false; // need even length

        for (size_t i = 0; i < (len / 2); i++)
        {
            uint8_t t = buf[i];
            buf[i] = buf[(len - 1) - i];
            buf[(len - 1) - i] = t;
        }
        return true;
    }

    /**
     * @brief Send a command and wait for a response.
     *
     * Implements ABNT NBR 14522 section 3.1.1 connection protocol:
     *
     *   1. CONEXÃO: O TX idle (MARCA = nível lógico 1) já sinaliza presença do leitor.
     *      O medidor aguarda 1s de MARCA estável antes de enviar ENQ.
     *      (A linha TX idle da UART já está em MARCA — sem ação necessária)
     *
     *   2. SINCRONIZAÇÃO: Aguarda ENQ (0x05) do medidor.
     *      Timeout: Tmaxcon = 2000ms (norma seção 3.1.1.6.16)
     *
     *   3. COMANDO: Envia frame de 64 octetos + CRC (66 bytes total).
     *      Aguarda TX completo (half-duplex guard) e descarta echo.
     *
     *   4. RESPOSTA: Lê frame de 256 octetos + CRC (258 bytes).
     *
     *   5. ACK: Envia ACK (0x06) confirmando recebimento correto.
     *
     * @param command    Código do comando (1 byte, BCD 01..99 exceto 05/06/10/15)
     * @param dataIn     Dados opcionais (bytes 4..63 do frame)
     * @param dataInSize Tamanho de dataIn
     * @return true se comando aceito e resposta válida recebida
     */
    bool sendCommandWaitResponse(uint8_t command, uint8_t *dataIn = NULL, size_t dataInSize = 0)
    {
        if (!_uart)
            return false;

        // ── Prepara frame de comando (fixo: 64 bytes payload + 2 CRC = 66) ──
        uint8_t bufferIn[ABNT_SEND_BUFFER_SIZE] = {0x00};
        bufferIn[0] = command;
        bufferIn[1] = 0x00; // serialNumber [0]
        bufferIn[2] = 0x00; // serialNumber [1]
        bufferIn[3] = 0x00; // serialNumber [2]

        if ((dataIn != NULL) && (dataInSize > 0))
            memcpy((bufferIn + 4), dataIn, dataInSize);

        uint16_t crcCalc = crc16(bufferIn, ABNT_SEND_BUFFER_SIZE - 2);
        bufferIn[ABNT_SEND_BUFFER_SIZE - 2] = (crcCalc & 0xFF);
        bufferIn[ABNT_SEND_BUFFER_SIZE - 1] = (crcCalc >> 8) & 0xFF;

        // ── Loop de tentativas ───────────────────────────────────────────────
        for (int attempt = 0; attempt < ABNT_MAX_SEND_RETRIES; ++attempt)
        {
            // ── 1. Aguarda ENQ do medidor (norma: Tmaxcon = 2000ms) ──────────
            // O medidor envia ENQ repetidamente assim que detecta MARCA estável
            // por ≥ 1s na linha RX dele (= TX idle do leitor).
            // A UART idle já mantém MARCA, então só precisamos aguardar o ENQ.
            _uart->flush();
            bool gotENQ = false;
            uint32_t enqStart = millis();
            while ((millis() - enqStart) < ABNT_ENQ_TIMEOUT_MS)
            {
                uint8_t b = 0;
                if (_uart->read(&b, 1, 30) == 1) // 30ms inter-char timeout
                {
                    if (b == ABNT_ENQ)
                    {
                        gotENQ = true;
                        break;
                    }
                    // descarta outros bytes (ruído, ENQs anteriores, etc.)
                }
            }

            if (!gotENQ)
            {
                ESP_LOGE(TAG_DEBUG_ABNT, "ENQ timeout (attempt %d/%d) — medidor nao detectou conexao", attempt + 1, ABNT_MAX_SEND_RETRIES);
                // Aguarda antes de tentar novamente
                if (attempt < ABNT_MAX_SEND_RETRIES - 1)
                    vTaskDelay(pdMS_TO_TICKS(1000));
                continue;
            }

#if ABNT_LIB_ENABLE_LOGGING
            ESP_LOGW(TAG_DEBUG_ABNT, "ENQ recebido — enviando CMD 0x%02X", command);
            ESP_LOGW(TAG_DEBUG_ABNT, "Send 0x%02X: %s", command, utility.convertToHexString(bufferIn, sizeof(bufferIn)).c_str());
#endif

            // ── 2. Envia comando + aguarda TX completo (half-duplex guard) ───
            _uart->flush(); // descarta qualquer ENQ extra que chegou enquanto preparávamos
            _uart->writeBytes(bufferIn, ABNT_SEND_BUFFER_SIZE);

            // TX guard: aguarda transmissão completa e descarta echo
            // 66 bytes × 10 bits ÷ 9600 baud × 1000 + 5ms margem = ~74ms
            const uint32_t kBaud = 9600UL;
            uint32_t txGuardMs = ((uint32_t)ABNT_SEND_BUFFER_SIZE * 10UL * 1000UL / kBaud) + 5UL;
            vTaskDelay(pdMS_TO_TICKS(txGuardMs));
            _uart->flush(); // descarta echo do TX

            // ── 3. Lê resposta (256 bytes + 2 CRC = 258) ────────────────────
            memset(_bufferOut, 0x00, ABNT_RECV_BUFFER_SIZE);
            uint16_t bufferOutSize = _uart->read(_bufferOut, ABNT_RECV_BUFFER_SIZE, ABNT_AUTO_CLOSE_MS);

            if (bufferOutSize > 0)
            {
#if ABNT_LIB_ENABLE_LOGGING
                ESP_LOGW(TAG_DEBUG_ABNT, "Recv 0x%02X: %s... (bytes=%u)", command,
                         utility.convertToHexString(_bufferOut, min((uint16_t)32, bufferOutSize)).c_str(), bufferOutSize);
#endif
                if (verifyCRC(_bufferOut, bufferOutSize))
                {
#if ABNT_LIB_ENABLE_LOGGING
                    ESP_LOGW(TAG_DEBUG_ABNT, "Recv 0x%02X: CRC OK", _bufferOut[0]);
#endif
                    uint16_t cmdSend = 0, cmdRecv = 0;
                    if (command > 0x98) // Comando estendido
                    {
                        uint8_t dataRev = ((dataIn != NULL) && (dataInSize > 0)) ? dataIn[0] : 0x00;
                        cmdSend = ((static_cast<uint16_t>(command) << 8) | dataRev);
                        cmdRecv = ((static_cast<uint16_t>(_bufferOut[0]) << 8) | static_cast<uint16_t>(_bufferOut[5]));
                    }
                    else
                    {
                        cmdSend = command;
                        cmdRecv = _bufferOut[0];
                    }

                    if (cmdSend == cmdRecv)
                    {
                        // ── 4. Envia ACK (norma: confirma recebimento) ───────
                        _uart->write(ABNT_ACK);
                        return true;
                    }
                }
                else
                {
#if ABNT_LIB_ENABLE_LOGGING
                    ESP_LOGE(TAG_DEBUG_ABNT, "Recv 0x%02X: CRC FAIL (bytes=%u)", command, bufferOutSize);
#endif
                    _uart->write(ABNT_NAK);
                }
            }
            else
            {
#if ABNT_LIB_ENABLE_LOGGING
                ESP_LOGE(TAG_DEBUG_ABNT, "Recv 0x%02X: SEM RESPOSTA (0 bytes) apos ENQ", command);
#endif
            }

#if ABNT_LIB_ENABLE_LOGGING
            if (attempt < ABNT_MAX_SEND_RETRIES - 1)
                ESP_LOGW(TAG_DEBUG_ABNT, "CMD 0x%02X: retry %d/%d", command, attempt + 1, ABNT_MAX_SEND_RETRIES);
#endif

            if (attempt < ABNT_MAX_SEND_RETRIES - 1)
            {
                _uart->flush();
                vTaskDelay(pdMS_TO_TICKS(500));
            }
        }

        ESP_LOGE(TAG_DEBUG_ABNT, "CMD 0x%02X: falha apos %d tentativas", command, ABNT_MAX_SEND_RETRIES);
        return false;
    }

    /**
     * @brief Get the data buffer.
     *
     * @return Pointer to the data buffer.
     */
    uint8_t *getDataBuffer()
    {
        return _bufferOut;
    }

    /**
     * @brief Get the size of the received data.
     *
     * @return Size of the received data.
     */
    time_t convertToUnixTime(uint8_t *data)
    {
        // Check NULL pointer
        if (!data)
            return 0;

        struct tm datetime;
        datetime.tm_hour = convertBCDToDec(&data[0], 1);    // Convert BCD to DEC
        datetime.tm_min = convertBCDToDec(&data[1], 1);     // Convert BCD to DEC
        datetime.tm_sec = convertBCDToDec(&data[2], 1);     // Convert BCD to DEC
        datetime.tm_mday = convertBCDToDec(&data[3], 1);    // Convert BCD to DEC
        datetime.tm_mon = convertBCDToDec(&data[4], 1) - 1; // Convert BCD to DEC, month 0-11
        int year = 2000 + convertBCDToDec(&data[5], 1);     // Convert BCD to DEC
        if (year < 2020)
            return 0;                   // Invalid year, return 0 (epoch time)
        datetime.tm_year = year - 1900; // year - 1900
        datetime.tm_isdst = -1;         // system decides about daylight saving time

        return mktime(&datetime); // returns timestamp in seconds
    }

    /**
     * @brief Convert angle from -180 to 180 range to 0 to 360 range.
     *
     * @param a Angle in degrees (-180 to 180).
     * @return Angle in degrees (0 to 360).
     */
    float convertAngle180To360(float a)
    {
        if (a < 0)
            return a + 360.0f;
        return a;
    }

private:
    /**
     * @brief UART interface for communication.
     */
    UART *_uart = NULL;

    /**
     * @brief Buffer for received data.
     */
    uint8_t _bufferOut[ABNT_RECV_BUFFER_SIZE] = {0};

    /**
     * @brief Calculate CRC16 checksum.
     *
     * @param buf Pointer to the data buffer.
     * @param len Length of the data buffer.
     * @return Calculated CRC16 checksum.
     */
    uint16_t crc16(uint8_t *buf, uint16_t len)
    {
        /*
          From: http://www.ccontrolsys.com/w/How_to_Compute_the_Modbus_RTU_Message_CRC

          Using the 8 character ASCII input DEADBEEF (upper case)
          the checksum is 0xDD18
          The code below agrees with the online calculator here:
          http://www.lammertbies.nl/comm/info/crc-calculation.html

          http://www.sanity-free.com/134/standard_crc_16_in_csharp.html
        */

        // Initialize the CRC to 0x0000
        uint16_t crc = 0x0000;

        // Iterate over each byte in the buffer
        for (uint16_t i = 0; i < len; i++)
        {
            // XOR byte into the least significant byte of crc
            crc ^= buf[i];

            // Iterate over each bit in the current byte
            for (uint8_t j = 8; j; j--)
            {
                if ((crc & 0x0001) != 0) // If the least significant bit is set
                {
                    crc >>= 1;     // Shift right
                    crc ^= 0xA001; // XOR with polynomial 0xA001
                }
                else
                {
                    crc >>= 1; // Just shift right if LSB is not set
                }
            }
        }
        // Note, this number has low and high bytes swapped, so use it accordingly (or swap bytes)
        // return (crc << 8 | crc >> 8); // Invert bytes low and high
        return crc;
    }

    /**
     * @brief Verify the CRC16 checksum of a data buffer.
     *
     * @param buffer Pointer to the data buffer.
     * @param length Length of the data buffer.
     * @return true if the CRC is valid, false otherwise.
     */
    bool verifyCRC(uint8_t *buffer, uint16_t length)
    {
        if (!buffer || length < 2)
            return false;

        // Take the CRC bytes
        uint16_t crcRev = ((buffer[length - 1] << 8) | buffer[length - 2]);
        uint16_t crcCalc = crc16(buffer, length - 2); // Ignore CRC16

        if (crcRev == crcCalc)
            return true;
        return false;
    }
};

inline ABNT abnt;
#endif