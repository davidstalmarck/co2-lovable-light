// Pin map for the Atech 10-Port Board (10port_board in board.yaml):
// SCD40 CO2 sensor on port 1, 3x3 NeoPixel grid on port 2.
// The Tiny board version (LEDs on port 1, CO2 on port 2) is pins_tiny_board.h.
#pragma once

// scd40_air_quality @ port_1  (i2c)
#define PIN_SCD40_AIR_QUALITY_A 41
#define PIN_SCD40_AIR_QUALITY_B 40
#define PIN_SCD40_AIR_QUALITY_SDA 41
#define PIN_SCD40_AIR_QUALITY_SCL 40

// neopixel_grid @ port_2  (digital)
#define PIN_NEOPIXEL_GRID_A 17
#define PIN_NEOPIXEL_GRID_B 18
