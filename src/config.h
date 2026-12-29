#pragma once
// Placa: Guition JC3248W535 (ESP32-S3 N16R8). Tela AXS15231B 320x480 QSPI, toque I2C 0x3B.

#define FW_VERSION "1.3.0"
// Fuso POSIX do relógio no rodapé. "<-03>3" = horário de Brasília.
#define DECK_TZ "<-03>3"

#define PIN_TFT_BL 1
#define PIN_TFT_CS 45
#define PIN_TFT_SCK 47
#define PIN_TFT_D0 21
#define PIN_TFT_D1 48
#define PIN_TFT_D2 40
#define PIN_TFT_D3 39
#define QSPI_HZ 40000000UL  // a 80 MHz esta placa dá defeito na imagem
#define PANEL_W 320
#define PANEL_H 480

#define PIN_TOUCH_SDA 4
#define PIN_TOUCH_SCL 8
#define TOUCH_ADDR 0x3B
// Limites crus do toque nesta placa.
#define TOUCH_X_MIN 12
#define TOUCH_X_MAX 301
#define TOUCH_Y_MIN 15
#define TOUCH_Y_MAX 461

// Cada computador usa uns 50 kB de RAM interna (TLS e tarefa).
#define MAX_COMPUTERS 3

#define FRAME_MS 40           // até 25 quadros por segundo
#define DIM_AFTER_MS 600000   // sem sessões ou sem computador por 10 min: luz baixa
