/*
 * SPDX-FileCopyrightText: 2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief ESP LCD touch: ILI2117A
 */

#pragma once

#include "esp_lcd_touch.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ESP_LCD_TOUCH_ILI2117A_VER_MAJOR    (1)
#define ESP_LCD_TOUCH_ILI2117A_VER_MINOR    (0)
#define ESP_LCD_TOUCH_ILI2117A_VER_PATCH    (0)

/**
 * @brief Create a new ILI2117A touch driver
 *
 * @note The I2C communication should be initialized before use this function.
 *
 * @param io LCD/Touch panel IO handle
 * @param config: Touch configuration
 * @param out_touch: Touch instance handle
 * @return
 *      - ESP_OK                    on success
 *      - ESP_ERR_NO_MEM            if there is no memory for allocating main structure
 */
esp_err_t esp_lcd_touch_new_i2c_ili2117a(const esp_lcd_panel_io_handle_t io, const esp_lcd_touch_config_t *config, esp_lcd_touch_handle_t *out_touch);

/**
 * @brief I2C address of the ILI2117A controller
 */
#define ESP_LCD_TOUCH_IO_I2C_ILI2117A_ADDRESS_DBBUS  (0x62)  // 0xC4>>1
#define ESP_LCD_TOUCH_IO_I2C_ILI2117A_ADDRESS_DWI2C  (0x26)  // 0x4C>>1

/**
 * @brief ILI2117A Configuration Type
 */
typedef struct {
    uint8_t dev_addr;  /*!< I2C device address */
} esp_lcd_touch_io_ili2117a_config_t;

/**
 * @brief Touch IO configuration structure
 */
#define ESP_LCD_TOUCH_IO_I2C_ILI2117A_CONFIG()           \
    {                                       \
        .dev_addr = ESP_LCD_TOUCH_IO_I2C_ILI2117A_ADDRESS_DWI2C, \
        .control_phase_bytes = 1,           \
        .dc_bit_offset = 0,                 \
        .lcd_cmd_bits = 8,                  \
        .flags =                            \
        {                                   \
            .disable_control_phase = 1,     \
        }                                   \
    }

/**
 * @brief Touch IO configuration structure with input address
 *
 * @param[in] addr I2C address of the touch panel
 */
#define ESP_LCD_TOUCH_IO_I2C_ILI2117A_CONFIG_WITH_ADDR(addr) \
    {                                       \
        .dev_addr = addr,                   \
        .control_phase_bytes = 1,           \
        .dc_bit_offset = 0,                 \
        .lcd_cmd_bits = 8,                  \
        .flags =                            \
        {                                   \
            .disable_control_phase = 1,     \
        }                                   \
    }

#ifdef __cplusplus
}
#endif