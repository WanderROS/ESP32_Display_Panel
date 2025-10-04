/*
 * SPDX-FileCopyrightText: 2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "../esp_panel_touch_conf_internal.h"
#if ESP_PANEL_DRIVERS_TOUCH_ENABLE_ILI2117A

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_check.h"
#include "driver/gpio.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch.h"
#include "esp_lcd_touch_ili2117a.h"

#include "utils/esp_panel_utils_log.h"
#include "esp_utils_helpers.h"

static const char *TAG = "ILI2117A";

/* ILI2117A I2C addresses */
#define SLAVE_I2C_ID_DBBUS  0x62  // 0xC4>>1
#define SLAVE_I2C_ID_DWI2C  0x26  // 0x4C>>1

/* Chip types */
#define CHIP_TYPE_ILI2117A  0x2117

/* Touch screen parameters */
#define TOUCH_PACKET_LENGTH     9
#define MAX_TOUCH_NUM          2

/*******************************************************************************
* Function definitions
*******************************************************************************/
static esp_err_t esp_lcd_touch_ili2117a_read_data(esp_lcd_touch_handle_t tp);
static bool esp_lcd_touch_ili2117a_get_xy(esp_lcd_touch_handle_t tp, uint16_t *x, uint16_t *y, uint16_t *strength, uint8_t *point_num, uint8_t max_point_num);
static esp_err_t esp_lcd_touch_ili2117a_del(esp_lcd_touch_handle_t tp);

/* I2C read/write */
static esp_err_t touch_ili2117a_i2c_read(esp_lcd_touch_handle_t tp, uint8_t *data, uint8_t len);
static esp_err_t touch_ili2117a_i2c_write(esp_lcd_touch_handle_t tp, uint8_t slaveId, uint8_t *data, uint16_t size);

/* ILI2117A reset and initialization */
static esp_err_t touch_ili2117a_reset(esp_lcd_touch_handle_t tp);
static uint16_t get_chip_type(esp_lcd_touch_handle_t tp);
static bool parse_packet(uint8_t* packet, esp_lcd_touch_handle_t tp);

/* Debug bus functions */
static bool db_bus_enter_serial_debug_mode(esp_lcd_touch_handle_t tp);
static void db_bus_exit_serial_debug_mode(esp_lcd_touch_handle_t tp);
static void db_bus_stop_mcu(esp_lcd_touch_handle_t tp);
static void db_bus_not_stop_mcu(esp_lcd_touch_handle_t tp);
static void db_bus_iic_use_bus(esp_lcd_touch_handle_t tp);
static void db_bus_iic_not_use_bus(esp_lcd_touch_handle_t tp);
static uint16_t reg_get_16bit_value(esp_lcd_touch_handle_t tp, uint16_t addr);
static void reg_set_lbyte_value(esp_lcd_touch_handle_t tp, uint16_t addr, uint8_t data);

/*******************************************************************************
* Public API functions
*******************************************************************************/

esp_err_t esp_lcd_touch_new_i2c_ili2117a(const esp_lcd_panel_io_handle_t io, const esp_lcd_touch_config_t *config, esp_lcd_touch_handle_t *out_touch)
{
    ESP_LOGI(TAG, "version: %d.%d.%d", ESP_LCD_TOUCH_ILI2117A_VER_MAJOR, ESP_LCD_TOUCH_ILI2117A_VER_MINOR,
             ESP_LCD_TOUCH_ILI2117A_VER_PATCH);
    esp_err_t ret = ESP_OK;

    assert(io != NULL);
    assert(config != NULL);
    assert(out_touch != NULL);

    /* Prepare main structure */
    esp_lcd_touch_handle_t esp_lcd_touch_ili2117a = calloc(1, sizeof(esp_lcd_touch_t));
    ESP_GOTO_ON_FALSE(esp_lcd_touch_ili2117a, ESP_ERR_NO_MEM, err, TAG, "no mem for ILI2117A controller");

    /* Communication interface */
    esp_lcd_touch_ili2117a->io = io;

    /* Only supported callbacks are set */
    esp_lcd_touch_ili2117a->read_data = esp_lcd_touch_ili2117a_read_data;
    esp_lcd_touch_ili2117a->get_xy = esp_lcd_touch_ili2117a_get_xy;
    esp_lcd_touch_ili2117a->del = esp_lcd_touch_ili2117a_del;

    /* Mutex */
    esp_lcd_touch_ili2117a->data.lock.owner = portMUX_FREE_VAL;

    /* Save config */
    memcpy(&esp_lcd_touch_ili2117a->config, config, sizeof(esp_lcd_touch_config_t));

    /* Prepare pin for touch controller reset */
    if (esp_lcd_touch_ili2117a->config.rst_gpio_num != GPIO_NUM_NC) {
        const gpio_config_t rst_gpio_config = {
            .mode = GPIO_MODE_OUTPUT,
            .pin_bit_mask = BIT64(esp_lcd_touch_ili2117a->config.rst_gpio_num)
        };
        ret = gpio_config(&rst_gpio_config);
        ESP_GOTO_ON_ERROR(ret, err, TAG, "GPIO config failed");
    }

    /* Prepare pin for touch interrupt */
    if (esp_lcd_touch_ili2117a->config.int_gpio_num != GPIO_NUM_NC) {
        const gpio_config_t int_gpio_config = {
            .mode = GPIO_MODE_INPUT,
            .intr_type = (esp_lcd_touch_ili2117a->config.levels.interrupt ? GPIO_INTR_POSEDGE : GPIO_INTR_NEGEDGE),
            .pin_bit_mask = BIT64(esp_lcd_touch_ili2117a->config.int_gpio_num)
        };
        ret = gpio_config(&int_gpio_config);
        ESP_GOTO_ON_ERROR(ret, err, TAG, "GPIO config failed");

        /* Register interrupt callback */
        if (esp_lcd_touch_ili2117a->config.interrupt_callback) {
            esp_lcd_touch_register_interrupt_callback(esp_lcd_touch_ili2117a, esp_lcd_touch_ili2117a->config.interrupt_callback);
        }
    }

    /* Hardware reset */
    ret = touch_ili2117a_reset(esp_lcd_touch_ili2117a);
    ESP_GOTO_ON_ERROR(ret, err, TAG, "ILI2117A reset failed");

    /* Get chip type */
    uint16_t chip_type = get_chip_type(esp_lcd_touch_ili2117a);
    if (chip_type == CHIP_TYPE_ILI2117A) {
        ESP_LOGI(TAG, "ILI2117A detected successfully! Chip Type: 0x%04X", chip_type);
    } else {
        ESP_LOGW(TAG, "Warning: Unexpected chip type: 0x%04X", chip_type);
    }

    *out_touch = esp_lcd_touch_ili2117a;

err:
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error (0x%x)! Touch controller ILI2117A initialization failed!", ret);
        if (esp_lcd_touch_ili2117a) {
            esp_lcd_touch_ili2117a_del(esp_lcd_touch_ili2117a);
        }
    }

    return ret;
}

static esp_err_t esp_lcd_touch_ili2117a_read_data(esp_lcd_touch_handle_t tp)
{
    uint8_t packet[TOUCH_PACKET_LENGTH];
    
    assert(tp != NULL);

    esp_err_t err = touch_ili2117a_i2c_read(tp, packet, TOUCH_PACKET_LENGTH);
    if (err != ESP_OK) {
        // Clear any previous touch data on read error
        portENTER_CRITICAL(&tp->data.lock);
        tp->data.points = 0;
        portEXIT_CRITICAL(&tp->data.lock);
        return err;
    }

    parse_packet(packet, tp);

    return ESP_OK;
}

static bool esp_lcd_touch_ili2117a_get_xy(esp_lcd_touch_handle_t tp, uint16_t *x, uint16_t *y, uint16_t *strength, uint8_t *point_num, uint8_t max_point_num)
{
    assert(tp != NULL);
    assert(x != NULL);
    assert(y != NULL);
    assert(point_num != NULL);
    assert(max_point_num > 0);

    portENTER_CRITICAL(&tp->data.lock);

    /* Count of points */
    *point_num = (tp->data.points > max_point_num ? max_point_num : tp->data.points);

    for (size_t i = 0; i < *point_num; i++) {
        x[i] = tp->data.coords[i].x;
        y[i] = tp->data.coords[i].y;

        if (strength) {
            strength[i] = tp->data.coords[i].strength;
        }
    }

    /* Invalidate */
    tp->data.points = 0;

    portEXIT_CRITICAL(&tp->data.lock);

    return (*point_num > 0);
}

static esp_err_t esp_lcd_touch_ili2117a_del(esp_lcd_touch_handle_t tp)
{
    assert(tp != NULL);

    /* Reset GPIO pin settings */
    if (tp->config.int_gpio_num != GPIO_NUM_NC) {
        gpio_reset_pin(tp->config.int_gpio_num);
        if (tp->config.interrupt_callback) {
            gpio_isr_handler_remove(tp->config.int_gpio_num);
        }
    }

    /* Reset GPIO pin settings */
    if (tp->config.rst_gpio_num != GPIO_NUM_NC) {
        gpio_reset_pin(tp->config.rst_gpio_num);
    }

    free(tp);

    return ESP_OK;
}

/*******************************************************************************
* Private API function
*******************************************************************************/

static esp_err_t touch_ili2117a_reset(esp_lcd_touch_handle_t tp)
{
    assert(tp != NULL);

    if (tp->config.rst_gpio_num != GPIO_NUM_NC) {
        ESP_RETURN_ON_ERROR(gpio_set_level(tp->config.rst_gpio_num, 1), TAG, "GPIO set level error!");
        vTaskDelay(pdMS_TO_TICKS(10));
        ESP_RETURN_ON_ERROR(gpio_set_level(tp->config.rst_gpio_num, 0), TAG, "GPIO set level error!");
        vTaskDelay(pdMS_TO_TICKS(10));
        ESP_RETURN_ON_ERROR(gpio_set_level(tp->config.rst_gpio_num, 1), TAG, "GPIO set level error!");
        vTaskDelay(pdMS_TO_TICKS(25));
    }

    return ESP_OK;
}

static esp_err_t touch_ili2117a_i2c_read(esp_lcd_touch_handle_t tp, uint8_t *data, uint8_t len)
{
    assert(tp != NULL);
    assert(data != NULL);

    return esp_lcd_panel_io_rx_param(tp->io, 0, data, len);
}

static esp_err_t touch_ili2117a_i2c_write(esp_lcd_touch_handle_t tp, uint8_t slaveId, uint8_t *data, uint16_t size)
{
    assert(tp != NULL);
    assert(data != NULL);

    return esp_lcd_panel_io_tx_param(tp->io, 0, data, size);
}

static uint16_t get_chip_type(esp_lcd_touch_handle_t tp)
{
    uint16_t chip_type = 0;
    
    if (!db_bus_enter_serial_debug_mode(tp)) {
        return 0;
    }
    
    db_bus_stop_mcu(tp);
    db_bus_iic_use_bus(tp);
    
    // Set password
    reg_set_lbyte_value(tp, 0x1616, 0xAA);
    reg_set_lbyte_value(tp, 0x1617, 0x55);
    reg_set_lbyte_value(tp, 0x1618, 0xA5);
    reg_set_lbyte_value(tp, 0x1619, 0x5A);
    
    // Disable CPU read
    reg_set_lbyte_value(tp, 0x1608, 0x20);
    reg_set_lbyte_value(tp, 0x1606, 0x20);
    reg_set_lbyte_value(tp, 0x1607, 0x00);
    
    // Set info block
    reg_set_lbyte_value(tp, 0x1607, 0x08);
    reg_set_lbyte_value(tp, 0x1604, 0x01);
    
    // Set eflash mode to read mode
    reg_set_lbyte_value(tp, 0x1606, 0x01);
    reg_set_lbyte_value(tp, 0x1610, 0x01);
    reg_set_lbyte_value(tp, 0x1611, 0x00);
    
    // Set read address
    reg_set_lbyte_value(tp, 0x1600, 0x05);
    reg_set_lbyte_value(tp, 0x1601, 0x00);
    
    chip_type = reg_get_16bit_value(tp, 0x160A);
    
    // Start MCU
    reg_set_lbyte_value(tp, 0x0FE6, 0x00);
    
    db_bus_iic_not_use_bus(tp);
    db_bus_not_stop_mcu(tp);
    db_bus_exit_serial_debug_mode(tp);
    
    return chip_type;
}

static bool parse_packet(uint8_t* packet, esp_lcd_touch_handle_t tp)
{
    if (packet[0] != 0x5A) {
        return false;
    }
    
    portENTER_CRITICAL(&tp->data.lock);
    
    tp->data.points = 0;
    
    // Parse up to 2 touch points (chip limitation)
    for (int i = 0; i < 2; i++) {
        int offset = 1 + i * 4;
        
        // Check for valid touch point
        if ((packet[offset] == 0xFF) && (packet[offset+1] == 0xFF) && (packet[offset+2] == 0xFF)) {
            continue;
        }
        
        // Extract coordinates
        uint16_t nX = (((packet[offset] & 0xF0) << 4) | packet[offset+1]);
        uint16_t nY = (((packet[offset] & 0x0F) << 8) | packet[offset+2]);
        
        if (nX > 0 && nY > 0 && nX <= 360 && nY <= 360) {
            tp->data.coords[tp->data.points].x = nX;
            tp->data.coords[tp->data.points].y = nY;
            tp->data.coords[tp->data.points].strength = packet[offset+3];
            tp->data.points++;
        }
    }
    
    portEXIT_CRITICAL(&tp->data.lock);
    
    return true;
}

static bool db_bus_enter_serial_debug_mode(esp_lcd_touch_handle_t tp)
{
    uint8_t data[5] = {0x53, 0x45, 0x52, 0x44, 0x42};
    return (touch_ili2117a_i2c_write(tp, SLAVE_I2C_ID_DBBUS, data, 5) == ESP_OK);
}

static void db_bus_exit_serial_debug_mode(esp_lcd_touch_handle_t tp)
{
    uint8_t data[1] = {0x45};
    touch_ili2117a_i2c_write(tp, SLAVE_I2C_ID_DBBUS, data, 1);
}

static void db_bus_stop_mcu(esp_lcd_touch_handle_t tp)
{
    uint8_t data[1] = {0x37};
    touch_ili2117a_i2c_write(tp, SLAVE_I2C_ID_DBBUS, data, 1);
}

static void db_bus_not_stop_mcu(esp_lcd_touch_handle_t tp)
{
    uint8_t data[1] = {0x36};
    touch_ili2117a_i2c_write(tp, SLAVE_I2C_ID_DBBUS, data, 1);
}

static void db_bus_iic_use_bus(esp_lcd_touch_handle_t tp)
{
    uint8_t data[1] = {0x35};
    touch_ili2117a_i2c_write(tp, SLAVE_I2C_ID_DBBUS, data, 1);
}

static void db_bus_iic_not_use_bus(esp_lcd_touch_handle_t tp)
{
    uint8_t data[1] = {0x34};
    touch_ili2117a_i2c_write(tp, SLAVE_I2C_ID_DBBUS, data, 1);
}

static uint16_t reg_get_16bit_value(esp_lcd_touch_handle_t tp, uint16_t addr)
{
    uint8_t txData[3] = {0x10, (addr >> 8) & 0xFF, addr & 0xFF};
    uint8_t rxData[2] = {0};
    
    touch_ili2117a_i2c_write(tp, SLAVE_I2C_ID_DBBUS, txData, 3);
    esp_lcd_panel_io_rx_param(tp->io, 0, rxData, 2);
    
    return (rxData[1] << 8) | rxData[0];
}

static void reg_set_lbyte_value(esp_lcd_touch_handle_t tp, uint16_t addr, uint8_t data)
{
    uint8_t txData[4] = {0x10, (addr >> 8) & 0xFF, addr & 0xFF, data};
    touch_ili2117a_i2c_write(tp, SLAVE_I2C_ID_DBBUS, txData, 4);
}

#endif // ESP_PANEL_DRIVERS_TOUCH_ENABLE_ILI2117A