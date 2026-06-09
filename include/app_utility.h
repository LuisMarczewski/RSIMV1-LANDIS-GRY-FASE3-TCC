/**
 * @file app_utility.h
 * @brief Utility functions library for ESP32 (wrapper).
 *
 * This library provides helper functions and macros for time conversion, data formatting,
 * random delays, MD5 hash generation, and type conversion, simplifying common operations in ESP32 applications.
 */

#pragma once

#include <Arduino.h>
#include <bit>
#include "app_defines.h"

// Endianness guard
static_assert(std::endian::native == std::endian::little, "This code assumes a little-endian host.");

#define UTILITY_LIB_VERSION "1.5"

// Defines time base (milliseconds to seconds, minutes, hours, days)
#if IS_PRODUCTION
#define CONVERT_SEC_TO_MS(sec) (sec * 1000UL)       // Convert seconds to milliseconds
#define CONVERT_MIN_TO_MS(min) (min * 60000UL)      // Convert minutes to milliseconds
#define CONVERT_HOUR_TO_MS(hour) (hour * 3600000UL) // Convert hours to milliseconds
#define CONVERT_DAY_TO_MS(day) (day * 86400000UL)   // Convert days to milliseconds
#endif
#if IS_DEVELOPMENT
#define CONVERT_SEC_TO_MS(sec) (sec * 1000UL)     // Convert seconds to milliseconds
#define CONVERT_MIN_TO_MS(min) (min * 60000UL)    // Convert minutes to milliseconds
#define CONVERT_HOUR_TO_MS(hour) (hour * 60000UL) // Convert hours to milliseconds (for development, use 1 minute for testing)
#define CONVERT_DAY_TO_MS(day) (day * 60000UL)    // Convert days to milliseconds (for development, use 1 minute for testing)
#endif

class Utility
{
public:
    Utility() = default;

    /**
     * @brief Convert a time value in seconds to a formatted string (days hour:minute:second).
     *
     * @param t The time value in seconds.
     * @return A formatted string representing the time.
     */
    String convertTimeToString(uint32_t t)
    {
        char timeStr[16] = {0};
        uint8_t second, minute, hour;
        uint16_t days;
        days = (t / 86400);                                                // now it is days
        hour = (t / 3600 % 24);                                            // now it is hours
        minute = (t % 3600 / 60);                                          // now it is minutes
        second = (t % 3600 % 60);                                          // now it is second
        sprintf(timeStr, "%d:%02d:%02d:%02d", days, hour, minute, second); // https://cplusplus.com/reference/cstdio/printf
        return String(timeStr);
    }

    /**
     * @brief Convert a byte array to a hexadecimal string.
     *
     * @param data The input byte array.
     * @param length The length of the byte array.
     * @return A hexadecimal string representation of the byte array.
     */
    String convertToHexString(const uint8_t *data, uint16_t length)
    {
        String hexStr;
        hexStr.reserve(length * 2); // avoid memory fragmentation

        const char hexChars[] = "0123456789ABCDEF";

        for (uint16_t i = 0; i < length; i++)
        {
            hexStr += hexChars[data[i] >> 4];
            hexStr += hexChars[data[i] & 0x0F];
        }
        return hexStr;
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
     * @brief Convert a byte buffer to a specific type.
     *
     * @tparam T The target type to convert to.
     * @param buffer The input byte buffer.
     * @param bufferIsBigEndian Whether the buffer is in big-endian format.
     * @return The converted value.
     */
    template <typename T>
    T convertTo(const uint8_t *buffer, bool bufferIsBigEndian = false)
    {
        if (!buffer || sizeof(T) > 8)
            return T();

        T value{};
        uint8_t *valueBytes = reinterpret_cast<uint8_t *>(&value);

        if (bufferIsBigEndian)
        {
            // Big-endian: MSB → LSB
            // Value: 0x12345678
            // Bytes order: 0x12 0x34 0x56 0x78
            for (size_t i = 0; i < sizeof(T); ++i)
                valueBytes[i] = buffer[sizeof(T) - 1 - i];
        }
        else
        {
            // Little-endian: LSB → MSB
            // Value: 0x12345678
            // Bytes order: 0x78 0x56 0x34 0x12
            // ESP32, PC x86, etc.
            memcpy(valueBytes, buffer, sizeof(T));
        }

        return value;
    }

    /**
     * @brief Convert a value of type T to a byte buffer.
     *
     * @tparam T The type of the value to convert.
     * @param value The value to convert.
     * @param buffer The output byte buffer.
     * @param bufferIsBigEndian Whether the output buffer should be in big-endian format.
     */
    template <typename T>
    void convertFrom(T value, uint8_t *buffer, bool bufferIsBigEndian = false)
    {
        if (!buffer || sizeof(T) > 8)
            return;

        const uint8_t *srcBytes = reinterpret_cast<const uint8_t *>(&value);

        if (bufferIsBigEndian)
        {
            // Big-endian: MSB → LSB
            // Value: 0x12345678
            // Bytes order: 0x12 0x34 0x56 0x78
            for (size_t i = 0; i < sizeof(T); ++i)
                buffer[i] = srcBytes[sizeof(T) - 1 - i];
        }
        else
        {
            // Little-endian: LSB → MSB
            // Value: 0x12345678
            // Bytes order: 0x78 0x56 0x34 0x12
            // ESP32, PC x86, etc.
            memcpy(buffer, srcBytes, sizeof(T));
        }
    }

    /**
     * @brief Convert a byte buffer to a signed float value.
     *
     * @tparam T The target type to convert to.
     * @param buffer The input byte buffer.
     * @param multiplier The multiplier to apply to the result.
     * @param isSigned Whether the value is signed.
     * @return The converted float value.
     */
    template <typename T>
    float convertToFloatSigned(const uint8_t *buffer, float divisor = 1.0, bool isSigned = false)
    {
        uint8_t size = sizeof(T);
        if (size == 1)
        {
            int8_t value = isSigned ? (int8_t)buffer[0] : (uint8_t)buffer[0];
            return (float)value / divisor;
        }
        else if (size == 2)
        {
            uint16_t temp = ((uint16_t)buffer[0] << 8) | buffer[1];
            T value = isSigned ? (T)temp : (T)temp;
            return (float)value / divisor;
        }
        else if (size == 4)
        {
            uint32_t temp = ((uint32_t)buffer[0] << 24) | ((uint32_t)buffer[1] << 16) | ((uint32_t)buffer[2] << 8) | ((uint32_t)buffer[3]);
            T value = isSigned ? (T)temp : (T)temp;
            return (float)value / divisor;
        }

        return 0.0;
    }

    /**
     * @brief Convert a byte buffer to a float value.
     *
     * @param buffer The input byte buffer.
     * @param size The size of the buffer.
     * @param multiplier The multiplier to apply to the result.
     * @return The converted float value.
     */
    float convertToFloat(const uint8_t *buffer, size_t size, float divisor = 1.0)
    {
        if (buffer == NULL || size == 0 || size > 4 || divisor == 0.0)
            return 0.0;

        uint32_t raw = 0;
        for (size_t i = 0; i < size; i++)
            raw = (raw << 8) | buffer[i];
        float value = raw / divisor;

        return value;
    }
};

inline Utility utility;