/**
 * @file app_main.c
 * @brief Sentinel Cam - Home AI Camera
 * @version 1.0
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_camera.h"
#include "driver/sdcard.h"
#include "nvs_flash.h"

#include "app_main.h"
#include "camera.h"
#include "ai_engine.h"
#include "audio.h"
#include "storage.h"
#include "network.h"
#include "pir.h"
#include "irled.h"

static const char *TAG = "sentinel";

// ============================================================================
// Global State
// ============================================================================

static device_state_t g_state = STATE_INIT;
static bool g_recording = false;
static bool g_armed = true;

// ============================================================================
// Event Handlers
// ============================================================================

static void pir_event_handler(bool detected) {
    if (!g_armed) return;
    
    if (detected) {
        ESP_LOGI(TAG, "PIR motion detected");
        
        if (g_state == STATE_IDLE) {
            // Wake up and start detection
            g_state = STATE_DETECT;
            
            // Turn on IR LEDs for night vision
            IRled_Set(true);
            
            // Start camera capture
            Camera_StartCapture();
            
            // Trigger AI detection
            AI_Trigger();
        }
    } else {
        ESP_LOGI(TAG, "PIR motion ended");
    }
}

static void ai_event_handler(ai_result_t *result) {
    if (!result) return;
    
    switch (result->type) {
        case AI_EVENT_PERSON:
            ESP_LOGI(TAG, "Person detected, confidence: %.2f", result->confidence);
            
            // Check if it's a known face
            if (result->face_id > 0) {
                ESP_LOGI(TAG, "Known face: user_%03d", result->face_id);
                
                // Known person - just log
                Storage_LogEvent("face_recognized", result->face_id);
            } else {
                // Unknown person - trigger alert
                g_state = STATE_ALERT;
                
                // Send notification
                Network_SendAlert(result);
                
                // Start recording if armed
                if (g_armed) {
                    Storage_StartRecording();
                    g_recording = true;
                }
            }
            break;
            
        case AI_EVENT_NO_PERSON:
            ESP_LOGI(TAG, "No person in frame");
            
            if (g_state == STATE_DETECT || g_state == STATE_ALERT) {
                // Return to idle after delay
                vTaskDelay(pdMS_TO_TICKS(5000));
                
                if (g_state != STATE_ALERT || !g_recording) {
                    g_state = STATE_IDLE;
                    Camera_StopCapture();
                    IRled_Set(false);
                }
            }
            break;
            
        default:
            break;
    }
}

static void network_event_handler(network_event_t event, void *data) {
    switch (event) {
        case NETWORK_CONNECTED:
            ESP_LOGI(TAG, "WiFi connected");
            g_state = STATE_IDLE;
            break;
            
        case NETWORK_DISCONNECTED:
            ESP_LOGI(TAG, "WiFi disconnected");
            g_state = STATE_CONNECTING;
            break;
            
        case NETWORK_STREAM_REQUEST:
            ESP_LOGI(TAG, "Stream request received");
            // Start streaming to client
            Network_StartStream(data);
            break;
            
        default:
            break;
    }
}

// ============================================================================
// Main Application
// ============================================================================

void app_main(void) {
    ESP_LOGI(TAG, "===========================================");
    ESP_LOGI(TAG, "   Sentinel Cam - Home AI Camera v1.0");
    ESP_LOGI(TAG, "===========================================");
    
    // Initialize NVS
    ESP_ERROR_CHECK(nvs_flash_init());
    
    // Initialize events
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    
    // Initialize subsystems
    ESP_LOGI(TAG, "Initializing subsystems...");
    
    // Camera
    if (Camera_Init() != ESP_OK) {
        ESP_LOGE(TAG, "Camera init failed!");
    }
    
    // AI Engine
    if (AI_Init() != ESP_OK) {
        ESP_LOGE(TAG, "AI init failed!");
    }
    AI_RegisterCallback(ai_event_handler);
    
    // Audio
    if (Audio_Init() != ESP_OK) {
        ESP_LOGE(TAG, "Audio init failed!");
    }
    
    // Storage
    if (Storage_Init() != ESP_OK) {
        ESP_LOGE(TAG, "Storage init failed!");
    }
    
    // Network
    Network_Init();
    Network_RegisterCallback(network_event_handler);
    
    // PIR sensor
    PIR_Init();
    PIR_RegisterCallback(pir_event_handler);
    
    // IR LED
    IRled_Init();
    
    ESP_LOGI(TAG, "All subsystems initialized");
    
    // Connect to WiFi
    g_state = STATE_CONNECTING;
    Network_Connect(CONFIG_WIFI_SSID, CONFIG_WIFI_PASS);
    
    // Main loop - handle state machine
    while (1) {
        switch (g_state) {
            case STATE_INIT:
                ESP_LOGI(TAG, "System initializing...");
                vTaskDelay(pdMS_TO_TICKS(1000));
                break;
                
            case STATE_CONNECTING:
                ESP_LOGI(TAG, "Connecting to WiFi...");
                vTaskDelay(pdMS_TO_TICKS(1000));
                break;
                
            case STATE_IDLE:
                // Low power mode, PIR armed
                ESP_LOGD(TAG, "Idle state, PIR armed");
                
                // Periodic status update
                static uint32_t idle_count = 0;
                if (++idle_count > 600) {  // Every 10 minutes
                    Storage_LogStatus();
                    idle_count = 0;
                }
                
                vTaskDelay(pdMS_TO_TICKS(1000));
                break;
                
            case STATE_DETECT:
                ESP_LOGI(TAG, "Detection active");
                
                // Get camera frame
                camera_fb_t *fb = Camera_GetFrame();
                if (fb) {
                    // Run AI inference
                    AI_Run(fb);
                    
                    // Return frame
                    Camera_ReturnFrame(fb);
                }
                
                vTaskDelay(pdMS_TO_TICKS(100));
                break;
                
            case STATE_ALERT:
                ESP_LOGI(TAG, "ALERT - Unknown person!");
                
                // Play alert sound
                Audio_PlaySound(SOUND_ALERT);
                
                // Record for 30 seconds
                Storage_StartRecording();
                g_recording = true;
                
                vTaskDelay(pdMS_TO_TICKS(30000));
                
                if (g_recording) {
                    Storage_StopRecording();
                    g_recording = false;
                }
                
                g_state = STATE_IDLE;
                break;
                
            case STATE_STREAMING:
                // Stream video to clients
                Camera_StartCapture();
                
                while (g_state == STATE_STREAMING) {
                    camera_fb_t *fb = Camera_GetFrame();
                    if (fb) {
                        Network_SendFrame(fb);
                        Camera_ReturnFrame(fb);
                    }
                    vTaskDelay(pdMS_TO_TICKS(33));  // ~30fps
                }
                
                Camera_StopCapture();
                break;
                
            default:
                vTaskDelay(pdMS_TO_TICKS(1000));
                break;
        }
    }
}

// ============================================================================
// Application API
// ============================================================================

void App_SetArmed(bool armed) {
    g_armed = armed;
    ESP_LOGI(TAG, "System %s", armed ? "ARMED" : "DISARMED");
}

bool App_IsArmed(void) {
    return g_armed;
}

device_state_t App_GetState(void) {
    return g_state;
}

void App_StartStream(void) {
    g_state = STATE_STREAMING;
}

void App_StopStream(void) {
    if (g_state == STATE_STREAMING) {
        g_state = STATE_IDLE;
    }
}

void App_Capture(uint8_t **out_buf, size_t *out_len) {
    camera_fb_t *fb = Camera_CaptureOneFrame();
    if (fb) {
        *out_buf = fb->buf;
        *out_len = fb->len;
        // Note: caller must not free the buffer
    } else {
        *out_buf = NULL;
        *out_len = 0;
    }
}

int App_AddFace(const char *name, uint8_t *embedding, size_t len) {
    return Storage_AddFace(name, embedding, len);
}

int App_ListFaces(face_info_t *faces, int max) {
    return Storage_ListFaces(faces, max);
}

int App_DeleteFace(int face_id) {
    return Storage_DeleteFace(face_id);
}
