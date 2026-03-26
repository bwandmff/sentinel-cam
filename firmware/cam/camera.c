/**
 * @file camera.c
 * @brief Camera Driver for Sentinel Cam
 */

#include "camera.h"
#include "app_main.h"
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "esp_log.h"
#include "esp_camera.h"
#include "driver/gpio.h"

static const char *TAG = "camera";

// Camera configuration
#define CAMERA_PIN_PWDN    -1
#define CAMERA_PIN_RESET    -1
#define CAMERA_PIN_XCLK    GPIO_NUM_41
#define CAMERA_PIN_SIOD    GPIO_NUM_42
#define CAMERA_PIN_SIOC    GPIO_NUM_45

#define CAMERA_PIN_D0      GPIO_NUM_38
#define CAMERA_PIN_D1      GPIO_NUM_40
#define CAMERA_PIN_D2      GPIO_NUM_39
#define CAMERA_PIN_D3      GPIO_NUM_48
#define CAMERA_PIN_D4      GPIO_NUM_47
#define CAMERA_PIN_D5      GPIO_NUM_43
#define CAMERA_PIN_D6      GPIO_NUM_44
#define CAMERA_PIN_D7      GPIO_NUM_46

#define CAMERA_PIN_VSYNC   GPIO_NUM_36
#define CAMERA_PIN_HREF    GPIO_NUM_37
#define CAMERA_PIN_PCLK    GPIO_NUM_35

static bool s_initialized = false;
static bool s_capturing = false;
static QueueHandle_t s_frame_queue = NULL;
static TaskHandle_t s_capture_task = NULL;

// Frame buffer
static camera_fb_t *s_current_frame = NULL;
static portMUX_TYPE s_frame_lock = portMUX_INITIALIZER_UNLOCKED;

// ============================================================================
// Camera Configuration
// ============================================================================

static camera_config_t camera_config = {
    .pin_pwdn = CAMERA_PIN_PWDN,
    .pin_reset = CAMERA_PIN_RESET,
    .pin_xclk = CAMERA_PIN_XCLK,
    .pin_sccb_sda = CAMERA_PIN_SIOD,
    .pin_sccb_scl = CAMERA_PIN_SIOC,
    
    .pin_d0 = CAMERA_PIN_D0,
    .pin_d1 = CAMERA_PIN_D1,
    .pin_d2 = CAMERA_PIN_D2,
    .pin_d3 = CAMERA_PIN_D3,
    .pin_d4 = CAMERA_PIN_D4,
    .pin_d5 = CAMERA_PIN_D5,
    .pin_d6 = CAMERA_PIN_D6,
    .pin_d7 = CAMERA_PIN_D7,
    
    .pin_vsync = CAMERA_PIN_VSYNC,
    .pin_href = CAMERA_PIN_HREF,
    .pin_pclk = CAMERA_PIN_PCLK,
    
    .xclk_freq_hz = 20000000,  // 20MHz XCLK
    .ledc_timer = LEDC_TIMER_0,
    .ledc_channel = LEDC_CHANNEL_0,
    
    .pixel_format = PIXFORMAT_JPEG,
    .frame_size = FRAMESIZE_HD,  // 1280x720
    
    .jpeg_quality = 12,  // 0-63, lower is better
    .fb_count = 2,  // Double buffer
    .fb_location = CAMERA_FB_IN_PSRAM,
    
    .grab_mode = CAMERA_GRAB_WHEN_EMPTY
};

// ============================================================================
// Static Functions
// ============================================================================

static void IRAM_ATTR gpio_isr_handler(void *arg) {
    // Frame sync interrupt if needed
}

static void capture_task(void *pvParameters) {
    (void)pvParameters;
    
    ESP_LOGI(TAG, "Capture task started");
    
    while (s_capturing) {
        // Wait for frame sync signal
        // In practice, this is handled by the camera driver
        
        vTaskDelay(pdMS_TO_TICKS(33));  // ~30fps
    }
    
    ESP_LOGI(TAG, "Capture task stopped");
    vTaskDelete(NULL);
}

// ============================================================================
// Public API
// ============================================================================

esp_err_t Camera_Init(void) {
    if (s_initialized) {
        return ESP_OK;
    }
    
    ESP_LOGI(TAG, "Initializing camera...");
    
    // Initialize GPIO
    gpio_config_t io_conf = {
        .pin_bit_mask = 0,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io_conf);
    
    // Initialize camera
    esp_err_t err = esp_camera_init(&camera_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Camera init failed: 0x%x", err);
        return err;
    }
    
    // Get sensor handle for configuration
    sensor_t *s = esp_camera_sensor_get();
    if (s) {
        // Mirror and flip for front-facing camera
        s->set_brightness(s, 0);
        s->set_contrast(s, 0);
        s->set_saturation(s, 0);
        s->set_whitebal(s, 1);
        s->set_awb_gain(s, 1);
        s->set_wb_mode(s, 0);
        s->set_exposure_ctrl(s, 1);
        s->set_aec2(s, 0);
        s->set_ae_level(s, 0);
        s->set_aec_value(s, 300);
        s->set_gain_ctrl(s, 0);
        s->set_agc_gain(s, 0);
        s->set_gainceiling(s, (gainceiling_t)0);
        s->set_bpc(s, 0);
        s->set_wpc(s, 1);
        s->set_raw_gma(s, 1);
        s->set_lenc(s, 1);
        s->set_hmirror(s, 0);
        s->set_vflip(s, 0);
        s->set_dcw(s, 1);
        s->set_colorbar(s, 0);
    }
    
    // Create frame queue
    s_frame_queue = xQueueCreate(2, sizeof(camera_fb_t*));
    if (!s_frame_queue) {
        ESP_LOGE(TAG, "Failed to create frame queue");
        return ESP_ERR_NO_MEM;
    }
    
    s_initialized = true;
    ESP_LOGI(TAG, "Camera initialized successfully");
    
    return ESP_OK;
}

esp_err_t Camera_StartCapture(void) {
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    if (s_capturing) {
        return ESP_OK;
    }
    
    ESP_LOGI(TAG, "Starting capture");
    s_capturing = true;
    
    xTaskCreatePinnedToCore(capture_task, "camera_capture", 
                          4096, NULL, 5, &s_capture_task, 0);
    
    return ESP_OK;
}

esp_err_t Camera_StopCapture(void) {
    if (!s_capturing) {
        return ESP_OK;
    }
    
    ESP_LOGI(TAG, "Stopping capture");
    s_capturing = false;
    
    if (s_capture_task) {
        vTaskDelete(s_capture_task);
        s_capture_task = NULL;
    }
    
    return ESP_OK;
}

camera_fb_t *Camera_GetFrame(void) {
    if (!s_initialized) {
        return NULL;
    }
    
    portENTER_CRITICAL(&s_frame_lock);
    
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
        ESP_LOGW(TAG, "Camera frame grab failed");
    }
    
    portEXIT_CRITICAL(&s_frame_lock);
    
    return fb;
}

void Camera_ReturnFrame(camera_fb_t *fb) {
    if (fb) {
        esp_camera_fb_return(fb);
    }
}

camera_fb_t *Camera_CaptureOneFrame(void) {
    if (!s_initialized) {
        return NULL;
    }
    
    return esp_camera_fb_get();
}

esp_err_t Camera_SetResolution(framesize_t size) {
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    sensor_t *s = esp_camera_sensor_get();
    if (s) {
        return s->set_framesize(s, size);
    }
    
    return ESP_ERR_INVALID_ARG;
}

esp_err_t Camera_SetBrightness(int8_t level) {
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    sensor_t *s = esp_camera_sensor_get();
    if (s) {
        return s->set_brightness(s, level);
    }
    
    return ESP_ERR_INVALID_ARG;
}

esp_err_t Camera_SetNightMode(bool enable) {
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    sensor_t *s = esp_camera_sensor_get();
    if (s) {
        if (enable) {
            s->set_brightness(s, -2);
            s->set_ae_level(s, 2);
            s->set_aec2(s, 1);
        } else {
            s->set_brightness(s, 0);
            s->set_ae_level(s, 0);
            s->set_aec2(s, 0);
        }
        return ESP_OK;
    }
    
    return ESP_ERR_INVALID_ARG;
}

esp_err_t Camera_Deinit(void) {
    if (!s_initialized) {
        return ESP_OK;
    }
    
    Camera_StopCapture();
    
    if (s_frame_queue) {
        vQueueDelete(s_frame_queue);
        s_frame_queue = NULL;
    }
    
    esp_camera_deinit();
    s_initialized = false;
    
    ESP_LOGI(TAG, "Camera deinitialized");
    
    return ESP_OK;
}
