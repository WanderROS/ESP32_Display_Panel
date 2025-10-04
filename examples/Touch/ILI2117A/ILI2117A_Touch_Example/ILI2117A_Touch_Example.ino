/*
 * SPDX-FileCopyrightText: 2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief ESP32_Display_Panel library example for ILITEK 2117A touch controller
 * 
 * This example demonstrates how to use the ILITEK 2117A touch controller with ESP32_Display_Panel library.
 * 
 * Hardware connections:
 * - SDA: Pin 8 (I2C Data)
 * - SCL: Pin 18 (I2C Clock) 
 * - INT: Pin 3 (Interrupt)
 * - RST: Pin 17 (Reset)
 * - VCC: 3.3V
 * - GND: GND
 */

#include <ESP_Panel_Library.h>
#include <vector>

// Pin definitions
#define TOUCH_SDA_PIN    8
#define TOUCH_SCL_PIN    18
#define TOUCH_INT_PIN    3
#define TOUCH_RST_PIN    17

// Touch screen resolution
#define TOUCH_SCREEN_X_MAX  360
#define TOUCH_SCREEN_Y_MAX  360

// I2C address for ILI2117A (DWI2C interface)
#define ILI2117A_I2C_ADDRESS  0x26  // 0x4C>>1

using namespace esp_panel;

// Create touch device
std::shared_ptr<drivers::Touch> touch = nullptr;

void setup() {
    Serial.begin(115200);
    Serial.println("ESP32_Display_Panel ILI2117A Touch Example");

    // Configure I2C bus
    drivers::BusI2C::Config bus_config = {
        .host = drivers::BusI2C::HostPartialConfig{
            .sda_io_num = TOUCH_SDA_PIN,
            .scl_io_num = TOUCH_SCL_PIN,
            .clk_speed = 400000,
        },
        .control_panel = ESP_PANEL_TOUCH_I2C_CONTROL_PANEL_CONFIG_WITH_ADDR(ILI2117A, ILI2117A_I2C_ADDRESS),
    };

    // Configure touch controller
    drivers::Touch::Config touch_config = {
        .device = drivers::Touch::DevicePartialConfig{
            .x_max = TOUCH_SCREEN_X_MAX,
            .y_max = TOUCH_SCREEN_Y_MAX,
            .rst_gpio_num = TOUCH_RST_PIN,
            .int_gpio_num = TOUCH_INT_PIN,
            .levels_reset = 0,
        },
    };

    // Create touch device using factory
    touch = drivers::TouchFactory::create("ILI2117A", bus_config, touch_config);
    if (!touch) {
        Serial.println("Failed to create touch device!");
        return;
    }

    // Initialize and start touch device
    if (!touch->init()) {
        Serial.println("Failed to initialize touch device!");
        return;
    }

    if (!touch->begin()) {
        Serial.println("Failed to start touch device!");
        return;
    }

    Serial.println("ILI2117A touch controller initialized successfully!");
    Serial.print("Max touch points: ");
    Serial.println(touch->getBasicAttributes().max_points_num);
    Serial.print("Resolution: ");
    Serial.print(TOUCH_SCREEN_X_MAX);
    Serial.print(" x ");
    Serial.println(TOUCH_SCREEN_Y_MAX);
    Serial.println("Touch the screen to see coordinates...");
}

void loop() {
    // Read touch data with timeout, ignore errors
    touch->readRawData(-1, -1, 50);
    
    std::vector<drivers::TouchPoint> points;
    touch->getPoints(points);
    
    if (!points.empty()) {
        Serial.print("Touch detected - Points: ");
        Serial.println(points.size());
        
        for (size_t i = 0; i < points.size(); i++) {
            Serial.print("  Point ");
            Serial.print(i);
            Serial.print(": X=");
            Serial.print(points[i].x);
            Serial.print(", Y=");
            Serial.print(points[i].y);
            Serial.print(", Strength=");
            Serial.println(points[i].strength);
        }
    }
    
    delay(100);  // 10Hz polling rate
}