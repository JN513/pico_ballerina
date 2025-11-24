#include "pico/stdlib.h"
#include <string.h>
#include <stdint.h>
#include <stdio.h>

#define LED 13

const int motor_pins[4] = {16, 17, 18, 19};
#define LCK 6
#define DIN 7
#define BLK 9

const int motor_full_step[4][4] = {
    {1, 0, 0, 1},
    {1, 1, 0, 0},
    {0, 1, 1, 0},
    {0, 0, 1, 1}
};

const int motor_half_step[4][4] = {
    {1, 0, 0, 0},
    {0, 1, 0, 0},
    {0, 0, 1, 0},
    {0, 0, 0, 1}
};

void aciona(const int val[4]){
    for(int i=0; i<4; i++){
        gpio_put(motor_pins[i], val[i]);
    }
}

void avanca(const int steps, int full_step){
    for(int i=0; i<steps; i++){
        for(int j=0; j<4; j++){
            if(full_step){
                aciona(motor_full_step[j]);
            } else {
                aciona(motor_half_step[j]);
            }
            sleep_ms(3);
        }
    }
}


void recua(const int steps, int full_step){
    for(int i=0; i<steps; i++){
        for(int j=3; j>=0; j--){
            if(full_step){
                aciona(motor_full_step[j]);
            } else {
                aciona(motor_half_step[j]);
            }
            sleep_ms(3);
        }
    }

}

int main(void) {
    stdio_init_all();


    printf("Hello, World!\n");

    for(int i=0; i<4; i++){
        gpio_init(motor_pins[i]);
        gpio_set_dir(motor_pins[i], GPIO_OUT);
    }

    aciona((const int[4]){0,0,0,0});

    while (true) {
        avanca(1024, 1);
        sleep_ms(500);
        recua(512, 1);
        sleep_ms(500);
    }
}