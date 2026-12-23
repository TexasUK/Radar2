// Pins and timings for the Guition ESP32-4848S040:
// ST7701S 480x480 RGB panel, GT911 touch, backlight on GPIO 38.
#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>

class Board : public lgfx::LGFX_Device {
  lgfx::Bus_RGB bus;
  lgfx::Panel_ST7701_guition_esp32_4848S040 panel;
  lgfx::Light_PWM light;
  lgfx::Touch_GT911 touch;

 public:
  Board() {
    {
      auto c = panel.config();
      c.memory_width = c.panel_width = 480;
      c.memory_height = c.panel_height = 480;
      panel.config(c);
      auto d = panel.config_detail();        // 3-wire SPI, used only to start the panel
      d.pin_cs = 39;
      d.pin_sclk = 48;
      d.pin_mosi = 47;
      panel.config_detail(d);
    }
    {
      auto c = bus.config();
      c.panel = &panel;
      const int8_t data[16] = { 4, 5, 6, 7, 15,            // blue 0-4
                                8, 20, 3, 46, 9, 10,       // green 0-5
                                11, 12, 13, 14, 0 };       // red 0-4
      for (int i = 0; i < 16; i++) c.pin_data[i] = data[i];
      c.pin_henable = 18;
      c.pin_vsync = 17;
      c.pin_hsync = 16;
      c.pin_pclk = 21;
      c.freq_write = 12000000;
      c.hsync_front_porch = 10;
      c.hsync_pulse_width = 8;
      c.hsync_back_porch = 50;
      c.vsync_front_porch = 10;
      c.vsync_pulse_width = 8;
      c.vsync_back_porch = 20;
      c.pclk_active_neg = 0;
      bus.config(c);
      panel.setBus(&bus);
    }
    {
      auto c = light.config();
      c.pin_bl = 38;
      c.freq = 5000;
      light.config(c);
      panel.light(&light);
    }
    {
      auto c = touch.config();
      c.x_min = c.y_min = 0;
      c.x_max = c.y_max = 479;
      c.i2c_port = 0;
      c.pin_sda = 19;
      c.pin_scl = 45;
      c.i2c_addr = 0x5D;
      c.freq = 400000;
      c.bus_shared = false;
      touch.config(c);
      panel.setTouch(&touch);
    }
    setPanel(&panel);
  }
};
