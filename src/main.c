#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/audio_i2s.h"
#include <string.h>
#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "event_groups.h"


#define LCK 6 
#define DIN 7 
#define BLK 9

#define PICO_AUDIO_I2S_DATA_PIN DIN
#define PICO_AUDIO_I2S_CLOCK_PIN_BASE BLK

// ======================= MOTOR =======================
const int motor_pins[4] = {16, 17, 18, 19};

const int motor_full_step[4][4] = {
    {1, 0, 0, 1},
    {1, 1, 0, 0},
    {0, 1, 1, 0},
    {0, 0, 1, 1}
};

void aciona(const int v[4]) {
    for (int i = 0; i < 4; i++)
        gpio_put(motor_pins[i], v[i]);
}

void avanca(int steps) {
    for (int i = 0; i < steps; i++) {
        for (int j = 0; j < 4; j++) {
            aciona(motor_full_step[j]);
            sleep_ms(3);
        }
    }
}

// ======================= ÁUDIO =======================
#include "wav_data.h"   // contém wav[] e wav_len

// Agora: INTERNO será stereo, mesmo que o arquivo seja mono
static audio_format_t audio_format = {
    .sample_freq = 22050,
    .pcm_format = AUDIO_PCM_FORMAT_S16,
    .channel_count = 2        // <--- IMPORTANTE!
};

static audio_buffer_format_t producer_format = {
    .format = &audio_format,
    .sample_stride = 4        // 2 bytes * 2 canais (stereo)
};

static audio_i2s_config_t i2s_config = {
    .data_pin = PICO_AUDIO_I2S_DATA_PIN,
    .clock_pin_base = PICO_AUDIO_I2S_CLOCK_PIN_BASE,
    .dma_channel0 = 0,
    .dma_channel1 = 1,
    .pio_sm = 0
};

audio_buffer_pool_t *audio_pool;

// ======== CORE 1: toca o WAV em loop ========
void core1_audio() {
    // WAV é MONO, então só 2 bytes por amostra
    const uint8_t* pcm = fur_elise_splited_wav + 44;            // pula header
    uint32_t pcm_size = fur_elise_splited_wav_len - 44;

    uint32_t pos = 0;

    while (true) {
        audio_buffer_t *ab = take_audio_buffer(audio_pool, true);

        uint32_t frames = ab->max_sample_count;   // quantos frames stereo devo fornecer
        uint32_t mono_bytes = frames * 2;         // quanto preciso ler do WAV (mono = 2 bytes)

        // loop
        if (pos + mono_bytes > pcm_size)
            pos = 0;

        const int16_t *src = (const int16_t *)(pcm + pos);
        int16_t *dst = (int16_t *)ab->buffer->bytes;

        // expande MONO -> STEREO
        for (uint32_t i = 0; i < frames; i++) {
            int16_t s = src[i];
            dst[2*i]   = s; // L
            dst[2*i+1] = s; // R
        }

        pos += mono_bytes;

        ab->sample_count = frames;   // frames stereo entregues
        give_audio_buffer(audio_pool, ab);
    }
}

// ======================= MAIN =======================
int main() {
    stdio_init_all();

    // Inicializa motor
    for (int i = 0; i < 4; i++) {
        gpio_init(motor_pins[i]);
        gpio_set_dir(motor_pins[i], GPIO_OUT);
    }
    aciona((int[4]){0,0,0,0});

    // Inicializa áudio
    audio_pool = audio_new_producer_pool(&producer_format, 3, 1024);
    if (!audio_pool) panic("audio pool error");

    const audio_format_t *out = audio_i2s_setup(&audio_format, &audio_format, &i2s_config);
    if (!out) panic("audio setup error");

    audio_i2s_connect(audio_pool);
    audio_i2s_set_enabled(true);

    // Core 1 toca o áudio
    multicore_launch_core1(core1_audio);

    // Core 0 controla o motor
    while (true) {
        avanca(1024);
        sleep_ms(500);
    }
}
