// Configuração do display e do touch da placa ESP32-2432S028 ("Cheap Yellow Display")
// Display: ST7789 ou ILI9341 320x240 (SPI HSPI) | Touch: XPT2046 resistivo (SPI VSPI)
#pragma once

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

// Existem versões dessa placa com chips de tela diferentes, mesmo quando o
// anúncio diz ILI9341. A placa testada usa ST7789 (com o ILI9341 a imagem sai
// embaralhada). Se a sua placa mostrar a imagem embaralhada ou sem nada,
// troque para 0 para usar o ILI9341.
#ifndef DISPLAY_ST7789
#define DISPLAY_ST7789 1
#endif

// Algumas versões da placa (principalmente as com 2 portas USB / USB-C)
// mostram as cores invertidas. Se o fundo aparecer branco em vez de preto,
// troque para true.
#ifndef DISPLAY_INVERTER_CORES
#define DISPLAY_INVERTER_CORES false
#endif

// Se o vermelho e o azul estiverem trocados, troque para true.
#ifndef DISPLAY_ORDEM_BGR
#define DISPLAY_ORDEM_BGR false
#endif

class LGFX : public lgfx::LGFX_Device {
#if DISPLAY_ST7789
  lgfx::Panel_ST7789 _panel;
#else
  lgfx::Panel_ILI9341 _panel;
#endif
  lgfx::Bus_SPI _bus;
  lgfx::Light_PWM _light;
  lgfx::Touch_XPT2046 _touch;

 public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = HSPI_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = 14;
      cfg.pin_mosi = 13;
      cfg.pin_miso = 12;
      cfg.pin_dc = 2;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = 15;
      cfg.pin_rst = -1;
      cfg.pin_busy = -1;
      cfg.panel_width = 240;
      cfg.panel_height = 320;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits = 1;
      cfg.readable = false;
      cfg.invert = DISPLAY_INVERTER_CORES;
      cfg.rgb_order = DISPLAY_ORDEM_BGR;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      _panel.config(cfg);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl = 21;
      cfg.invert = false;
      cfg.freq = 44100;
      cfg.pwm_channel = 7;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    {
      auto cfg = _touch.config();
      cfg.x_min = 300;
      cfg.x_max = 3900;
      cfg.y_min = 200;
      cfg.y_max = 3700;
      cfg.pin_int = 36;
      cfg.bus_shared = false;
      cfg.offset_rotation = 0;
      cfg.spi_host = VSPI_HOST;
      cfg.freq = 1000000;
      cfg.pin_sclk = 25;
      cfg.pin_mosi = 32;
      cfg.pin_miso = 39;
      cfg.pin_cs = 33;
      _touch.config(cfg);
      _panel.setTouch(&_touch);
    }
    setPanel(&_panel);
  }
};
