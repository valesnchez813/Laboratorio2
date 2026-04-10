#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "TOWER";

static const gpio_num_t CATHODE[5] = {
    GPIO_NUM_13, GPIO_NUM_27, GPIO_NUM_33,
    GPIO_NUM_4,  GPIO_NUM_15
};


static const gpio_num_t ANODE_RED[5] = {
    GPIO_NUM_12, GPIO_NUM_26, GPIO_NUM_32,
    GPIO_NUM_18, GPIO_NUM_0
};


static const gpio_num_t ANODE_GREEN[5] = {
    GPIO_NUM_14, GPIO_NUM_25, GPIO_NUM_23,
    GPIO_NUM_5,  GPIO_NUM_2
};

static const gpio_num_t BTN_LEFT  = GPIO_NUM_19;
static const gpio_num_t BTN_RIGHT = GPIO_NUM_21;

static volatile uint8_t fb[5][5] = {0};

static int board[5][5] = {0};
static int piece_row = 0;
static int piece_col = 2;
static int piece_color = 0;


static void gpio_init_all(void)
{
    for (int i = 0; i < 5; i++) {
        gpio_reset_pin(CATHODE[i]);
        gpio_set_direction(CATHODE[i], GPIO_MODE_OUTPUT);
        gpio_set_level(CATHODE[i], 1);  // OFF


        gpio_reset_pin(ANODE_RED[i]);
        gpio_set_direction(ANODE_RED[i], GPIO_MODE_OUTPUT);
        gpio_set_level(ANODE_RED[i], 0);  // OFF


        gpio_reset_pin(ANODE_GREEN[i]);
        gpio_set_direction(ANODE_GREEN[i], GPIO_MODE_OUTPUT);
        gpio_set_level(ANODE_GREEN[i], 0);  // OFF
    }


    gpio_reset_pin(BTN_LEFT);
    gpio_set_direction(BTN_LEFT, GPIO_MODE_INPUT);
    gpio_set_pull_mode(BTN_LEFT, GPIO_PULLUP_ONLY);


    gpio_reset_pin(BTN_RIGHT);
    gpio_set_direction(BTN_RIGHT, GPIO_MODE_INPUT);
    gpio_set_pull_mode(BTN_RIGHT, GPIO_PULLUP_ONLY);
}


static void everything_off(void)
{
    for (int i = 0; i < 5; i++) {
        gpio_set_level(ANODE_RED[i], 0);
        gpio_set_level(ANODE_GREEN[i], 0);
        gpio_set_level(CATHODE[i], 1);
    }
}


static void refresh_task(void *arg)
{
    while (1) {
        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < 5; c++) {
                uint8_t val = fb[r][c];
                if (val == 0) continue;


                everything_off();


                // Activar catodo de esta posicion
                gpio_set_level(CATHODE[c], 0);


                // Activar anodo(s) segun color
                if (val == 1 || val == 3)
                    gpio_set_level(ANODE_RED[r], 1);
                if (val == 2 || val == 3)
                    gpio_set_level(ANODE_GREEN[r], 1);


                esp_rom_delay_us(800);


                // Apagar
                gpio_set_level(ANODE_RED[r], 0);
                gpio_set_level(ANODE_GREEN[r], 0);
                gpio_set_level(CATHODE[c], 1);
            }
        }
        vTaskDelay(1);
    }
}

static void fb_clear(void)
{
    for (int r = 0; r < 5; r++)
        for (int c = 0; c < 5; c++)
            fb[r][c] = 0;
}


static void fb_fill(uint8_t color)
{
    for (int r = 0; r < 5; r++)
        for (int c = 0; c < 5; c++)
            fb[r][c] = color;
}


static void flash(uint8_t color, int times)
{
    for (int i = 0; i < times; i++) {
        fb_fill(color);
        vTaskDelay(pdMS_TO_TICKS(400));
        fb_clear();
        vTaskDelay(pdMS_TO_TICKS(400));
    }
}


static void render(void)
{
    fb_clear();
    for (int r = 0; r < 5; r++)
        for (int c = 0; c < 5; c++)
            if (board[r][c]) fb[r][c] = board[r][c];


    if (piece_color > 0)
        fb[piece_row][piece_col] = piece_color;
}


static int column_full(int c)
{
    return (board[0][c] != 0);
}


static int column_same_color(int c)
{
    int first = 0;
    for (int r = 4; r >= 0; r--) {
        if (board[r][c] == 0) continue;
        if (first == 0)
            first = board[r][c];
        else if (board[r][c] != first)
            return 0;
    }
    return 1;
}

static void new_piece(void)
{
    piece_row = 0;
    piece_col = 2;
    piece_color = (rand() % 2) + 1;
    ESP_LOGI(TAG, "Nueva pieza: %s", piece_color == 1 ? "ROJA" : "VERDE");
}

static void game_task(void *arg)
{
    srand((unsigned)esp_timer_get_time());


    while (1) {
        ESP_LOGI(TAG, "=== COLOR TOWER ===");
        ESP_LOGI(TAG, "IZQ=GPIO19  DER=GPIO21");


        int anim = 0;
        while (1) {
            fb_clear();
            fb[4][2] = 1;
            fb[3][2] = 2;
            fb[2][2] = 1;
            fb[1][2] = (anim % 2) + 1;
            anim++;
            if (gpio_get_level(BTN_LEFT) == 0 ||
                gpio_get_level(BTN_RIGHT) == 0) break;
            vTaskDelay(pdMS_TO_TICKS(500));
        }
        vTaskDelay(pdMS_TO_TICKS(400));


        memset(board, 0, sizeof(board));
        int game_over = 0;
        int fall_tick = 0;
        int fall_speed = 8;  // cae cada 8*150ms = 1.2 segundos
        int prev_left = 1, prev_right = 1;

        new_piece();

        while (!game_over) {
            int cur_left  = gpio_get_level(BTN_LEFT);
            int cur_right = gpio_get_level(BTN_RIGHT);


            if (cur_left == 0 && prev_left == 1) {
                if (piece_col > 0) {
                    // Verificar que no hay bloque al lado
                    if (board[piece_row][piece_col - 1] == 0)
                        piece_col--;
                }
            }
            if (cur_right == 0 && prev_right == 1) {
                if (piece_col < 4) {
                    if (board[piece_row][piece_col + 1] == 0)
                        piece_col++;
                }
            }

            prev_left = cur_left;
            prev_right = cur_right;

            fall_tick++;
            if (fall_tick >= fall_speed) {
                fall_tick = 0;


                int next_row = piece_row + 1;


                if (next_row > 4 || board[next_row][piece_col] != 0) {
                    board[piece_row][piece_col] = piece_color;
                    ESP_LOGI(TAG, "Bloque en [%d][%d] = %s",
                             piece_row, piece_col,
                             piece_color == 1 ? "ROJO" : "VERDE");

                    if (column_full(piece_col)) {
                        render();
                        vTaskDelay(pdMS_TO_TICKS(600));
                        if (column_same_color(piece_col)) {
                            ESP_LOGI(TAG, "GANASTE!");
                            flash(2, 5);
                        } else {
                            ESP_LOGI(TAG, "PERDISTE!");
                            flash(1, 5);
                        }
                        game_over = 1;
                    } else {
                        new_piece();


                        // Si donde aparece ya hay bloque
                        if (board[0][piece_col] != 0) {
                            int found = 0;
                            for (int cc = 0; cc < 5; cc++) {
                                if (board[0][cc] == 0) {
                                    piece_col = cc;
                                    found = 1;
                                    break;
                                }
                            }
                            if (!found) {
                                ESP_LOGI(TAG, "TABLERO LLENO");
                                flash(1, 5);
                                game_over = 1;
                            }
                        }
                    }
                } else {
                    piece_row = next_row;
                }
            }
            render();
            vTaskDelay(pdMS_TO_TICKS(150));
        }


        fb_clear();
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "=== COLOR TOWER 5x5 ===");
    gpio_init_all();
    xTaskCreatePinnedToCore(refresh_task, "refresh", 2048, NULL, 5, NULL, 1);
    xTaskCreatePinnedToCore(game_task, "game", 4096, NULL, 3, NULL, 0);
}