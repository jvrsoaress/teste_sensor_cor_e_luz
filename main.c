/**
 * Este código integra um sensor de cor (GY-33) e um sensor de luz (GY-302)
 * para controlar uma matriz de LEDs 5x5 (WS2812) e um buzzer.
 
 * Funcionalidades:
 * 1. Lê cor e luminosidade em tempo real.
 * 2. Exibe os dados em um display OLED.
 * 3. A cor da matriz de LEDs reflete a cor detectada pelo sensor.
 * 4. O brilho da matriz de LEDs é proporcional à luz ambiente.
 * 5. O buzzer (com PWM) emite alertas para baixa luminosidade ou vermelho intenso.
 */

// ==========================================================
// == INCLUDES
// ==========================================================
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "hardware/gpio.h"
#include "hardware/pio.h"
#include "hardware/pwm.h" 

// Bibliotecas dos projetos de exemplo
#include "ssd1306.h"
#include "font.h"
#include "bh1750_light_sensor.h"
#include "generated/ws2812.pio.h" 

// ==========================================================
// == DEFINES DE PINOS E CONSTANTES
// ==========================================================
// Sensores 
#define SDA_PIN_SENSORES 0
#define SCL_PIN_SENSORES 1
#define I2C_PORT_SENSORES i2c0
#define GY33_I2C_ADDR 0x29

// Display OLED 
#define I2C_SDA_DISP 14
#define I2C_SCL_DISP 15
#define I2C_PORT_DISP i2c1
#define DISP_ADDR 0x3C

// Atuadores
#define BUZZER_PIN 10     // Pino corrigido para o buzzer na BitDogLab
#define WS2812_PIN 7      // Pino de dados da matriz de LEDs
#define NUM_PIXELS 25     // Matriz 5x5

// ==========================================================
// == FUNÇÕES DO SENSOR DE COR GY-33 
// ==========================================================
#define ENABLE_REG 0x80
#define ATIME_REG 0x81
#define CONTROL_REG 0x8F
#define CDATA_REG 0x94
#define RDATA_REG 0x96
#define GDATA_REG 0x98
#define BDATA_REG 0x9A

void gy33_write_register(uint8_t reg, uint8_t value) {
    uint8_t buffer[2] = {reg, value};
    i2c_write_blocking(I2C_PORT_SENSORES, GY33_I2C_ADDR, buffer, 2, false);
}
uint16_t gy33_read_register(uint8_t reg) {
    uint8_t buffer[2];
    i2c_write_blocking(I2C_PORT_SENSORES, GY33_I2C_ADDR, &reg, 1, true);
    i2c_read_blocking(I2C_PORT_SENSORES, GY33_I2C_ADDR, buffer, 2, false);
    return (buffer[1] << 8) | buffer[0];
}
void gy33_init() {
    gy33_write_register(ENABLE_REG, 0x03);
    gy33_write_register(ATIME_REG, 0xD5);
    gy33_write_register(CONTROL_REG, 0x00);
}
void gy33_read_color(uint16_t *r, uint16_t *g, uint16_t *b, uint16_t *c) {
    *c = gy33_read_register(CDATA_REG);
    *r = gy33_read_register(RDATA_REG);
    *g = gy33_read_register(GDATA_REG);
    *b = gy33_read_register(BDATA_REG);
}

// ==========================================================
// == FUNÇÕES DA MATRIZ DE LEDS WS2812
// ==========================================================
static inline void put_pixel(uint32_t pixel_grb) {
    pio_sm_put_blocking(pio0, 0, pixel_grb << 8u);
}
static inline uint32_t urgb_u32(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)(g) << 16) | ((uint32_t)(r) << 8) | (uint32_t)(b);
}
void set_matrix_color(uint8_t r, uint8_t g, uint8_t b) {
    uint32_t color = urgb_u32(r, g, b);
    for (int i = 0; i < NUM_PIXELS; i++) {
        put_pixel(color);
    }
}

// ==========================================================
// == FUNÇÕES DO BUZZER COM PWM
// ==========================================================
void pwm_init_buzzer(uint gpio, uint freq) {
    gpio_set_function(gpio, GPIO_FUNC_PWM);
    uint slice_num = pwm_gpio_to_slice_num(gpio);
    float div = (float)clock_get_hz(clk_sys) / (1000.0f * freq);
    pwm_set_clkdiv(slice_num, div);
    pwm_set_wrap(slice_num, 1000);
    pwm_set_enabled(slice_num, true);
}

void buzzer_beep(bool on) {
    if (on) {
        // Você pode aumentar ou diminuir este valor (de 0 a 1000) para ajustar o volume
        pwm_set_gpio_level(BUZZER_PIN, 200); 
    } else {
        // Desliga o som
        pwm_set_gpio_level(BUZZER_PIN, 0);
    }
}

// ==========================================================
// == FUNÇÃO PRINCIPAL
// ==========================================================
int main() {
    stdio_init_all();
    sleep_ms(2000);

    // --- INICIALIZAÇÃO DOS PERIFÉRICOS ---
    // 1. Display OLED (em i2c1)
    i2c_init(I2C_PORT_DISP, 400 * 1000);
    gpio_set_function(I2C_SDA_DISP, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_DISP, GPIO_FUNC_I2C);
    ssd1306_t ssd;
    ssd1306_init(&ssd, WIDTH, HEIGHT, false, DISP_ADDR, I2C_PORT_DISP);
    ssd1306_config(&ssd);

    // 2. Sensores (em i2c0)
    i2c_init(I2C_PORT_SENSORES, 100 * 1000);
    gpio_set_function(SDA_PIN_SENSORES, GPIO_FUNC_I2C);
    gpio_set_function(SCL_PIN_SENSORES, GPIO_FUNC_I2C);
    bh1750_power_on(I2C_PORT_SENSORES);
    gy33_init();

    // 3. Buzzer (com PWM)
    pwm_init_buzzer(BUZZER_PIN, 1500); // Tom de 1500 Hz

    // 4. Matriz de LEDs (com PIO)
    PIO pio = pio0;
    uint offset = pio_add_program(pio, &ws2812_program);
    ws2812_program_init(pio, 0, offset, WS2812_PIN, 800000, false);

    // --- LOOP INFINITO ---
    char str_lux[16], str_r[10], str_g[10], str_b[10];
    while (1) {
        // --- ETAPA 1: LEITURA DOS SENSORES ---
        uint16_t lux = bh1750_read_measurement(I2C_PORT_SENSORES);
        uint16_t r, g, b, c;
        gy33_read_color(&r, &g, &b, &c);
        printf("Luz: %d Lux | Cor R:%d G:%d B:%d C:%d\n", lux, r, g, b, c);

        // --- ETAPA 2: LÓGICA DOS ATUADORES ---

        // Lógica do Buzzer com volume ajustado
        if (lux < 50 || r > 4000) { // Alerta para luz baixa OU vermelho intenso
            buzzer_beep(true);
        } else {
            buzzer_beep(false);
        }

        // Lógica da Matriz de LEDs
        // A. Processamento da Cor 
        if (c == 0) c = 1; // Proteção para evitar divisão por zero
        uint8_t r8 = (uint8_t)(r / (c / 255.0));
        uint8_t g8 = (uint8_t)(g / (c / 255.0));
        uint8_t b8 = (uint8_t)(b / (c / 255.0));
        
        // B. Processamento do Brilho
        float brilho = lux / 1000.0f; // Mapeia 0-1000 lux para 0.0-1.0
        if (brilho > 1.0f) brilho = 1.0f;
        if (brilho < 0.05f) brilho = 0.05f; // Garante um brilho mínimo visível

        // C. Combina Cor e Brilho e envia para a Matriz
        uint8_t final_r = (uint8_t)(r8 * brilho);
        uint8_t final_g = (uint8_t)(g8 * brilho);
        uint8_t final_b = (uint8_t)(b8 * brilho);
        set_matrix_color(final_r, final_g, final_b);


        // --- ETAPA 3: ATUALIZAÇÃO DO DISPLAY ---
        ssd1306_fill(&ssd, false);
        sprintf(str_lux, "Luz: %d Lux", lux);
        sprintf(str_r, "R:%d", r);
        sprintf(str_g, "G:%d", g);
        sprintf(str_b, "B:%d", b);
        ssd1306_draw_string(&ssd, "Monitoramento", 12, 4);
        ssd1306_draw_string(&ssd, str_lux, 4, 20);
        ssd1306_draw_string(&ssd, str_r, 4, 35);
        ssd1306_draw_string(&ssd, str_g, 68, 35);
        ssd1306_draw_string(&ssd, str_b, 4, 50);
        ssd1306_send_data(&ssd);

        sleep_ms(200); // Pequena pausa no loop
    }
}