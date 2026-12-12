#include <math.h>
#include <stdio.h>

#include "hardware/adc.h"
#include "hardware/pio.h"
#include "pico/stdlib.h"
#include "ws2812.pio.h"

#define BTN_PIN 27
#define LINE_DRIVER_IN_PIN 0
#define LINE_DRIVER_OUTPUT_ENABLE_PIN 7

#define COLOR_POT_PIN 28
#define COLOR_POT_ADC 2
#define BRIGHTNESS_POT_PIN 29
#define BRIGHTNESS_POT_ADC 3

#define NUM_LEDS 8

// max is 255, keeping it 128 to limit heating and since it was bright enough
// for me
#define MAX_BRIGHTNESS 128

#define NUM_MODES 9
#define TAU 6.28318530718f

typedef struct {
    uint8_t r, g, b;
} RGB;

static const RGB palette[] = {
    {255, 255, 255},  // White
    {255, 160, 60},   // Warm white
    {160, 210, 255},  // Cool white
    {255, 0, 0},      // Red
    {255, 70, 0},     // Orange
    {255, 255, 0},    // Yellow
    {0, 255, 0},      // Green
    {0, 255, 255},    // Cyan
    {0, 0, 255},      // Blue
    {80, 0, 255},     // Violet
    {255, 0, 255}     // Magenta
};

static uint16_t read_pot(uint gpio) {
    adc_select_input(gpio == COLOR_POT_PIN ? COLOR_POT_ADC
                                           : BRIGHTNESS_POT_ADC);
    uint32_t sum = 0;
    for (int i = 0; i < 16; i++) {
        sum += adc_read();
    }
    return sum / 16;
}

// Hue: 0-1535, one complete revolution around the color wheel
static RGB hue_to_rgb(uint16_t hue) {
    hue %= 1536;
    uint8_t sector = hue / 256;
    uint8_t x = hue % 256;

    switch (sector) {
        case 0:
            return (RGB){255, x, 0};
        case 1:
            return (RGB){255 - x, 255, 0};
        case 2:
            return (RGB){0, 255, x};
        case 3:
            return (RGB){0, 255 - x, 255};
        case 4:
            return (RGB){x, 0, 255};
        case 5:
            return (RGB){255, 0, 255 - x};
    }
    return (RGB){0, 0, 0};
}

static float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }

static float wave(float phase) { return 0.5f + 0.5f * sinf(phase); }

static RGB mix_rgb(RGB a, RGB b, float t) {
    t = clamp01(t);
    return (RGB){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                 a.b + (b.b - a.b) * t};
}

static RGB scale_rgb(RGB c, float gain) {
    gain = clamp01(gain);
    return (RGB){c.r * gain, c.g * gain, c.b * gain};
}

static uint32_t random_u32(void) {
    static uint32_t x = 123456789;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}

static void put_pixel(PIO pio, uint sm, RGB color, uint8_t brightness) {
    uint32_t r = (color.r * brightness + 127) / 255;
    uint32_t g = (color.g * brightness + 127) / 255;
    uint32_t b = (color.b * brightness + 127) / 255;

    // WS2812 expects GRB, MSB first
    uint32_t data = (g << 24) | (r << 16) | (b << 8);
    pio_sm_put_blocking(pio, sm, data);
}

static RGB render_effect(uint8_t mode, int i, uint16_t hue, uint32_t now_ms,
                         uint32_t flash_age, int flash_center) {
    // 120 seconds is a common multiple of the wave periods.
    float t = (now_ms % 120000u) / 1000.0f;
    const RGB white = {255, 255, 255};

    switch (mode) {
        case 4: {  // AURORA
            float w1 = sinf(i * 0.65f - TAU * t / 8.0f);
            float w2 = sinf(i * 0.30f + TAU * t / 12.0f);
            int shift = (int)(180 * w1 + 100 * w2);
            RGB color = hue_to_rgb(hue + 1536 + shift);
            float gain = 0.5f + 0.5f * wave(i * 0.8f - TAU * t / 6.0f);
            return scale_rgb(color, gain);
        }

        case 5: {  // DUAL-COLOR PLASMA
            RGB c1 = hue_to_rgb(hue);
            RGB c2 = hue_to_rgb(hue + 640);
            float boundary = 3.5f + 2.7f * sinf(TAU * t / 6.0f);
            float blend = clamp01((i - boundary + 1.5f) / 3.0f);
            blend = blend * blend * (3 - 2 * blend);
            return mix_rgb(c1, c2, blend);
        }

        case 6: {  // TRAVELLING COMET
            // One complete round trip every 10 seconds.
            float phase = (now_ms % 10000u) / 5000.0f;
            bool forward = phase < 1.0f;
            float progress = forward ? phase : 2.0f - phase;
            float head = -3.0f + progress * 13.0f;
            float distance = forward ? head - i : i - head;

            float glow = distance < 0 ? clamp01(1.0f + distance / 0.85f)
                                      : clamp01(1.0f - distance / 3.3f);
            glow *= glow;

            RGB color = hue_to_rgb(hue);
            color = mix_rgb(color, white, glow * 0.65f);
            return scale_rgb(color, 0.04f + 0.96f * glow);
        }

        case 7: {  // FROZEN LIGHTNING
            RGB ambient = hue_to_rgb(hue);
            float envelope = 0;
            if (flash_age < 40) {
                envelope = flash_age / 40.0f;
            } else if (flash_age < 440) {
                envelope = 1.0f - (flash_age - 40) / 400.0f;
                envelope *= envelope;
            }

            float spatial =
                clamp01(1.0f - fabsf((float)(i - flash_center)) / 4.0f);
            float flash = envelope * spatial;
            RGB color = mix_rgb(ambient, white, flash);
            return scale_rgb(color, 0.12f + 0.88f * flash);
        }

        case 8: {  // BREATHING GRADIENT
            float breathing = wave(TAU * t / 5.0f);
            float gain = 0.12f + 0.88f * breathing;
            int drift = (int)(70 * sinf(TAU * t / 10.0f));
            RGB color = hue_to_rgb(hue + 1536 + drift + i * 48);
            return scale_rgb(color, gain);
        }

        default:
            return white;
    }
}

int main(void) {
    stdio_init_all();

    gpio_init(BTN_PIN);
    gpio_set_dir(BTN_PIN, GPIO_IN);
    gpio_pull_up(BTN_PIN);

    gpio_init(LINE_DRIVER_OUTPUT_ENABLE_PIN);
    gpio_set_dir(LINE_DRIVER_OUTPUT_ENABLE_PIN, GPIO_OUT);
    gpio_put(LINE_DRIVER_OUTPUT_ENABLE_PIN, 1);

    adc_init();
    adc_gpio_init(BRIGHTNESS_POT_PIN);
    adc_gpio_init(COLOR_POT_PIN);

    PIO pio = pio0;
    uint sm = pio_claim_unused_sm(pio, true);
    uint offset = pio_add_program(pio, &ws2812_program);
    ws2812_program_init(pio, sm, offset, LINE_DRIVER_IN_PIN, 800000, false);

    gpio_put(LINE_DRIVER_OUTPUT_ENABLE_PIN, 0);
    sleep_ms(1);

    uint8_t mode = 0;
    uint16_t animation_hue = 0;
    uint32_t flash_start = 0;
    uint32_t flash_interval = 1600;
    int flash_center = 3;

    bool last_raw_btn = true;
    bool stable_btn = true;
    uint32_t last_btn_change = 0;

    while (true) {
        uint32_t now_ms = to_ms_since_boot(get_absolute_time());

        bool raw_btn = gpio_get(BTN_PIN);
        if (raw_btn != last_raw_btn) {
            last_btn_change = now_ms;
            last_raw_btn = raw_btn;
        }

        if (raw_btn != stable_btn && now_ms - last_btn_change >= 30) {
            stable_btn = raw_btn;
            if (!stable_btn) {
                mode = (mode + 1) % NUM_MODES;

                if (mode == 7) {
                    flash_start = now_ms - 600u;
                    flash_interval = 1600;
                }
                printf("Mode: %d\n", mode);
            }
        }

        uint16_t brightness_adc = read_pot(BRIGHTNESS_POT_PIN);
        uint16_t color_adc = read_pot(COLOR_POT_PIN);

        // Quadratic brightness correction
        float b = brightness_adc / 4095.0f;
        uint8_t brightness = (uint8_t)(b * b * MAX_BRIGHTNESS + 0.5f);
        uint16_t hue = color_adc * 1536u / 4096u;

        if (mode == 3) {
            uint16_t speed = 1 + color_adc * 15u / 4095u;
            animation_hue = (animation_hue + speed) % 1536;
        }

        // Schedule occasional random lightning flashes.
        if (mode == 7 && now_ms - flash_start >= flash_interval) {
            flash_start = now_ms;
            flash_interval = 2000 + random_u32() % 4000;
            flash_center = random_u32() % NUM_LEDS;
        }

        for (int i = 0; i < NUM_LEDS; i++) {
            RGB color;
            switch (mode) {
                case 0:  // Solid color
                    color = hue_to_rgb(hue);
                    break;

                case 1: {  // Predefined palette
                    uint32_t count = sizeof(palette) / sizeof(palette[0]);
                    uint32_t idx = color_adc * count / 4096u;
                    color = palette[idx];
                    break;
                }

                case 2:  // Spatial gradient
                    color = hue_to_rgb(hue + i * 48);
                    break;

                case 3:  // Animated color
                    color = hue_to_rgb(animation_hue);
                    break;

                case 4:
                case 5:
                case 6:
                case 7:
                case 8:
                    color = render_effect(mode, i, hue, now_ms,
                                          now_ms - flash_start, flash_center);
                    break;

                default:
                    color = (RGB){255, 255, 255};
                    break;
            }
            put_pixel(pio, sm, color, brightness);
        }

        sleep_ms(20);
    }
}
