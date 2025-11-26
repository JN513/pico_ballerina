#include "pico/stdlib.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include <stdio.h>
#include <stdint.h>
#include "semphr.h"
#include "event_groups.h"


#define ENC_A 3   // CLK
#define ENC_B 4   // DT
#define ENC_BTN 5 // BTN

const int8_t quad_table[16] = {
    0,  // 0000
    +1, // 0001
    -1, // 0010
    0,  // 0013
    -1, // 0100
    0,  // 0101
    0,  // 0110
    +1, // 0111
    +1, // 1000
    0,  // 1001
    0,  // 1010
    -1, // 1011
    0,  // 1100
    -1, // 1101
    +1, // 1110
    0   // 1111
};


volatile uint8_t prev_state = 0;

// Interrupção dos canais A e B
void encoder_isr(uint gpio, uint32_t events) {
    uint32_t now = time_us_32();
    if (now - last_time < debounce_us) return;
    last_time = now;

    uint8_t a = gpio_get(ENC_A);
    uint8_t b = gpio_get(ENC_B);
    uint8_t curr = (b << 1) | a;

    uint8_t index = (prev_state << 2) | curr;
    int8_t movement = quad_table[index];

    encoder_count += movement;
    prev_state = curr;

    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xQueueSendFromISR(encoderQueue, &encoder_count, &xHigherPriorityTaskWoken);

    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}