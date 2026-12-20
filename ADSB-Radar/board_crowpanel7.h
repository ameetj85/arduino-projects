// Display driver setup for the 7.0" 800x480 CrowPanel Basic (DIS08070H),
// also sold as IDEAQUX. Pins come from Elecrow's own example code and are
// the same in its V1.x and V3.0 examples.
#pragma once

#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>

constexpr int PIN_BACKLIGHT = 2;

// Elecrow uses 15 MHz on V3.0 boards and 12 MHz on earlier ones. If the picture
// jitters or drifts sideways, lower this to 12000000.
constexpr uint32_t PIXEL_CLOCK_HZ = 15000000;

class CrowPanel7 : public lgfx::LGFX_Device {
  lgfx::Bus_RGB bus;
  lgfx::Panel_RGB panel;

 public:
  CrowPanel7() {
    auto p = panel.config();
    p.memory_width = p.panel_width = 800;
    p.memory_height = p.panel_height = 480;
    p.offset_x = p.offset_y = 0;
    panel.config(p);

    auto b = bus.config();
    b.panel = &panel;

    b.pin_d0 = GPIO_NUM_15;   // B0
    b.pin_d1 = GPIO_NUM_7;    // B1
    b.pin_d2 = GPIO_NUM_6;    // B2
    b.pin_d3 = GPIO_NUM_5;    // B3
    b.pin_d4 = GPIO_NUM_4;    // B4
    b.pin_d5 = GPIO_NUM_9;    // G0
    b.pin_d6 = GPIO_NUM_46;   // G1
    b.pin_d7 = GPIO_NUM_3;    // G2
    b.pin_d8 = GPIO_NUM_8;    // G3
    b.pin_d9 = GPIO_NUM_16;   // G4
    b.pin_d10 = GPIO_NUM_1;   // G5
    b.pin_d11 = GPIO_NUM_14;  // R0
    b.pin_d12 = GPIO_NUM_21;  // R1
    b.pin_d13 = GPIO_NUM_47;  // R2
    b.pin_d14 = GPIO_NUM_48;  // R3
    b.pin_d15 = GPIO_NUM_45;  // R4

    b.pin_henable = GPIO_NUM_41;
    b.pin_vsync = GPIO_NUM_40;
    b.pin_hsync = GPIO_NUM_39;
    b.pin_pclk = GPIO_NUM_0;
    b.freq_write = PIXEL_CLOCK_HZ;

    b.hsync_polarity = 0;
    b.hsync_front_porch = 40;
    b.hsync_pulse_width = 48;
    b.hsync_back_porch = 40;
    b.vsync_polarity = 0;
    b.vsync_front_porch = 1;
    b.vsync_pulse_width = 31;
    b.vsync_back_porch = 13;
    b.pclk_active_neg = 1;
    b.de_idle_high = 0;
    b.pclk_idle_high = 0;
    bus.config(b);

    panel.setBus(&bus);
    setPanel(&panel);
  }
};
