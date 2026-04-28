#include <stdio.h>
#include <stdlib.h>
#include "sensor.h"
#include "esp_log.h"
#include "driver/i2s_pdm.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdint.h>
#include "edge-impulse-sdk/classifier/ei_run_classifier.h"
#include "driver/gpio.h"


// AIが要求するバッファサイズ（通常16000）
//#define EI_CLASSIFIER_SLICE_SIZE EI_CLASSIFIER_RAW_SAMPLE_COUNT 
#define SAMPLE_RATE         16000
#define I2S_PORT            I2S_NUM_0
#define MIC_PWR_PIN GPIO_NUM_43 // XIAO ESP32S3 Senseのマイク電源ピン


// グローバル変数
i2s_chan_handle_t rx_handle;

// 推論用の大きなバッファ (16000サンプル = 約64KB)
static const char *TAG_SENSOR = "AI_SENSOR";
static float inference_buffer[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
static int buffer_index = 0;

/**
 * Edge Impulseにデータを渡すためのコールバック関数
 */
static int get_signal_data(size_t offset, size_t length, float *out_ptr) {
    memcpy(out_ptr, inference_buffer + offset, length * sizeof(float));
    return 0;
}

void mic_init(void)
{
    // 1. マイク電源(GPIO 43)を確実にHIGHにする
    gpio_reset_pin(GPIO_NUM_43);
    gpio_set_direction(GPIO_NUM_43, GPIO_MODE_OUTPUT);
    gpio_set_level(GPIO_NUM_43, 1);
    
    // 電源が安定するまでしっかり待つ（重要）
    vTaskDelay(pdMS_TO_TICKS(100));

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_PORT, I2S_ROLE_MASTER);
    // タイムアウトを防ぐためDMAバッファを大きめに確保
    chan_cfg.dma_desc_num = 8;
    chan_cfg.dma_frame_num = 512;
    i2s_new_channel(&chan_cfg, NULL, &rx_handle);

    i2s_pdm_rx_config_t pdm_rx_cfg = {};
    pdm_rx_cfg.clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(SAMPLE_RATE);
    
    // XIAO Senseのマイク特性に合わせた設定
    pdm_rx_cfg.slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
    pdm_rx_cfg.slot_cfg.slot_mask = I2S_PDM_SLOT_LEFT; // XIAOのマイクは通常左チャンネル

    pdm_rx_cfg.gpio_cfg.clk = GPIO_NUM_42;
    pdm_rx_cfg.gpio_cfg.din = GPIO_NUM_41;
    // 内部プルダウンを無効化し、浮遊を防ぐ
    pdm_rx_cfg.gpio_cfg.invert_flags.clk_inv = false;

    i2s_channel_init_pdm_rx_mode(rx_handle, &pdm_rx_cfg);
    i2s_channel_enable(rx_handle);

    ESP_LOGI(TAG_SENSOR, "Mic power ON and I2S PDM enabled");
}

static void mic_task(void *arg)
{
    int16_t raw_samples[256]; 
    const float gain_factor = 6.0f; 
    
    // DCオフセット除去用の変数
    static float last_sample = 0;
    static float dc_offset = 0;

    for (;;) {
        size_t bytes_read = 0;
        esp_err_t err = i2s_channel_read(rx_handle, raw_samples, sizeof(raw_samples), &bytes_read, pdMS_TO_TICKS(1000));

        if (err == ESP_OK && bytes_read > 0) {
            int samples_count = bytes_read / sizeof(int16_t);
            for (int i = 0; i < samples_count; i++) {
                
                float current_sample = (float)raw_samples[i];

                // --- シンプルなハイパスフィルタ（DCオフセット除去） ---
                // 無音時の値の偏りを取り除き、中心を0に合わせます
                dc_offset = 0.999f * dc_offset + 0.001f * current_sample;
                float filtered_sample = (current_sample - dc_offset) * gain_factor;
                
                inference_buffer[buffer_index++] = filtered_sample;

                if (buffer_index >= EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE) {
                    // 推論実行（ここは変更なし）
                    signal_t signal;
                    signal.total_length = EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE;
                    signal.get_data = &get_signal_data;
                    ei_impulse_result_t result = { 0 };
                    run_classifier(&signal, &result, false);

                    for (size_t ix = 0; ix < EI_CLASSIFIER_LABEL_COUNT; ix++) {
                        // 判定の閾値を少し厳しめに（0.85以上）
                        if (result.classification[ix].value > 0.6f) {
                            ESP_LOGI(TAG_SENSOR, "Result: %s (%.2f)", 
                                     result.classification[ix].label, 
                                     result.classification[ix].value);
                        }
                    }

                    buffer_index = 0; 
                    i2s_channel_disable(rx_handle);
                    vTaskDelay(pdMS_TO_TICKS(10));
                    i2s_channel_enable(rx_handle);
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

void sensor_task_start(void)
{
    // AI処理は計算負荷が高いためスタックサイズを8KBに増やしています
    xTaskCreate(mic_task, "mic_task", 8192, NULL, 5, NULL);
}