// main.c - versão corrigida (não usa FreeRTOS no core1)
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
#include "wav_data.h"

// encoder pins (ajuste se necessário)
#define ENC_A 3
#define ENC_B 4
#define ENC_BTN 5

#define LCK 6
#define DIN 7
#define BLK 9

#define PICO_AUDIO_I2S_DATA_PIN DIN
#define PICO_AUDIO_I2S_CLOCK_PIN_BASE BLK

// ===== motor =====
const int motor_pins[4] = {16,17,18,19};
const int motor_full_step[4][4] = {
    {1,0,0,1},
    {1,1,0,0},
    {0,1,1,0},
    {0,0,1,1}
};
void aciona(const int v[4]) { for (int i=0;i<4;i++) gpio_put(motor_pins[i], v[i]); }
void avanca_motor_step() { for (int j=0;j<4;j++){ aciona(motor_full_step[j]); sleep_ms(3);} }

// ===== audio =====
static audio_format_t audio_format = {
    .sample_freq = 22050,
    .pcm_format = AUDIO_PCM_FORMAT_S16,
    .channel_count = 2
};
static audio_buffer_pool_t *audio_pool = NULL;
static audio_buffer_format_t producer_format = {
    .format = &audio_format,
    .sample_stride = 4
};
static audio_i2s_config_t i2s_config = {
    .data_pin = PICO_AUDIO_I2S_DATA_PIN,
    .clock_pin_base = PICO_AUDIO_I2S_CLOCK_PIN_BASE,
    .dma_channel0 = 0,
    .dma_channel1 = 1,
    .pio_sm = 0
};

// ===== sinalização entre cores (sem usar FreeRTOS no core1) =====
volatile int audio_start_flag = 0;        // 0 = parado, 1 = tocar
volatile uint32_t audio_stop_time_us = 0; // quando parar (time_us_32())

// ===== fila e semáforos usados apenas no core0/FreeRTOS =====
QueueHandle_t encoderQueue = NULL;

// encoder.c deve implementar a ISR e declarar extern QueueHandle_t encoderQueue;
// Se encoder.c não registra IRQs, o main registra abaixo (ver comentário).

// ===== core1: toca o wav ENQUANTO audio_start_flag == 1 =====
void core1_audio() {
    // pula header WAV (44 bytes)
    const uint8_t *pcm = fur_elise_splited_wav + 44;
    uint32_t pcm_size = fur_elise_splited_wav_len - 44;
    uint32_t pos = 0;

    while (1) {
        // espera sinal para iniciar (não bloqueante do FreeRTOS)
        while (!audio_start_flag) {
            tight_loop_contents(); // economiza energia
        }

        // iniciou
        printf("[core1] audio start\n");

        // toca enquanto flag estiver 1 e não tiver passado stop time
        while (audio_start_flag && (time_us_32() < audio_stop_time_us)) {
            audio_buffer_t *ab = take_audio_buffer(audio_pool, true);
            if (!ab) continue;

            uint32_t frames = ab->max_sample_count;
            // cuidado com bounds
            if (pos + frames*2 > pcm_size) pos = 0;

            const int16_t *src = (const int16_t*)(pcm + pos);
            int16_t *dst = (int16_t*)ab->buffer->bytes;

            for (uint32_t i = 0; i < frames; i++) {
                int16_t s = src[i];
                dst[2*i]   = s;
                dst[2*i+1] = s;
            }

            pos += frames*2; // mono bytes (2 bytes * frames)
            ab->sample_count = frames;
            give_audio_buffer(audio_pool, ab);
        }

        // garantir que paramos
        audio_start_flag = 0;
        printf("[core1] audio stop\n");
    }
}

// ===== Task da bailarina (rodando sob FreeRTOS no core0) =====
void TaskBailarina(void *p) {
    uint32_t tempo_s = 0, tempo_s_last = 0, real_time = 0;
    aciona((int[4]){0,0,0,0});

    while (1) {
        if (xQueueReceive(encoderQueue, &tempo_s, portMAX_DELAY) == pdTRUE) {
            real_time = tempo_s - tempo_s_last;
            tempo_s_last = tempo_s;
            printf("[core0] Recebeu tempo: %u s\n", real_time);
            if (real_time == 0) continue;

            // seta hora de parada em micros
            audio_stop_time_us = time_us_32() + real_time * 1000000UL;

            // seta flag atômica para o core1 iniciar a reprodução
            // (usamos store com barrier para minimizar reorderings)
            __atomic_store_n(&audio_start_flag, 1, __ATOMIC_RELEASE);

            // gira motor enquanto tempo não acabar
            while (time_us_32() < audio_stop_time_us) {
                avanca_motor_step();
            }

            // garante que paramos (core1 também verifica tempo)
            __atomic_store_n(&audio_start_flag, 0, __ATOMIC_RELEASE);

            printf("[core0] Bailarina terminou\n");
        }
    }
}

// ===== main =====
int main() {
    stdio_init_all();

    sleep_ms(200);
    printf("Iniciando pico_ballerina (FreeRTOS+multicore) ...\n");

    // motor GPIO
    for (int i=0;i<4;i++){ gpio_init(motor_pins[i]); gpio_set_dir(motor_pins[i], GPIO_OUT); }
    aciona((int[4]){0,0,0,0});

    // cria fila que o encoder.c vai encher (encoder.c deve usar extern encoderQueue)
    encoderQueue = xQueueCreate(10, sizeof(uint32_t));
    if (!encoderQueue) panic("encoderQueue");

    // Opcional: inicializa pinos do encoder e registra callback se encoder.c
    // apenas fornece a ISR (void encoder_isr(uint gpio, uint32_t events))
    // Se seu encoder.c já registra IRQs, comente as linhas abaixo.
    gpio_init(ENC_A); gpio_init(ENC_B);
    gpio_set_dir(ENC_A, GPIO_IN); gpio_set_dir(ENC_B, GPIO_IN);
    gpio_pull_up(ENC_A); gpio_pull_up(ENC_B);
    // inicializa prev_state se encoder.c declarar extern volatile uint8_t prev_state
    extern volatile uint8_t prev_state;
    prev_state = (gpio_get(ENC_B) << 1) | gpio_get(ENC_A);
    // registra ISR definida em encoder.c (a função encoder_isr deve existir)
    extern void encoder_isr(uint gpio, uint32_t events);
    gpio_set_irq_enabled_with_callback(ENC_A, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true, &encoder_isr);
    gpio_set_irq_enabled(ENC_B, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true);


    audio_pool = audio_new_producer_pool(&producer_format, 3, 1024);
    if (!audio_pool) panic("audio pool");

    const audio_format_t *out = audio_i2s_setup(&audio_format, &audio_format, &i2s_config);
    if (!out) panic("audio setup");

    audio_i2s_connect(audio_pool);
    audio_i2s_set_enabled(true);

    // inicializa flags
    __atomic_store_n(&audio_start_flag, 0, __ATOMIC_RELAXED);
    audio_stop_time_us = 0;

    // lança core1 (sem usar FreeRTOS no core1)
    multicore_launch_core1(core1_audio);

    // cria a task da bailarina em FreeRTOS (core0)
    xTaskCreate(TaskBailarina, "bailarina", 256, NULL, 2, NULL);

    // start scheduler (não retorna)
    vTaskStartScheduler();

    // se chegar aqui, erro
    printf("Erro: scheduler retornou\n");
    while (1) tight_loop_contents();
    return 0;
}
