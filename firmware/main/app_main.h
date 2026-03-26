/**
 * @file app_main.h
 * @brief Sentinel Cam Application Header
 */

#ifndef __APP_MAIN_H__
#define __APP_MAIN_H__

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/camera.h"

// ============================================================================
// Configuration
// ============================================================================

#define CONFIG_WIFI_SSID     "MyHomeWiFi"
#define CONFIG_WIFI_PASS     "password123"
#define CONFIG_DEVICE_NAME   "SentinelCam-001"

// ============================================================================
// Device States
// ============================================================================

typedef enum {
    STATE_INIT = 0,
    STATE_CONNECTING,
    STATE_IDLE,
    STATE_DETECT,
    STATE_ALERT,
    STATE_STREAMING,
    STATE_SLEEP
} device_state_t;

// ============================================================================
// AI Result
// ============================================================================

typedef enum {
    AI_EVENT_NONE = 0,
    AI_EVENT_PERSON,
    AI_EVENT_FACE,
    AI_EVENT_NO_PERSON,
    AI_EVENT_MOTION
} ai_event_type_t;

typedef struct {
    ai_event_type_t type;
    float confidence;
    int face_id;
    int x, y, w, h;  // Bounding box
    uint64_t timestamp;
} ai_result_t;

// ============================================================================
// Network Events
// ============================================================================

typedef enum {
    NETWORK_CONNECTED,
    NETWORK_DISCONNECTED,
    NETWORK_STREAM_REQUEST,
    NETWORK_STREAM_STOP
} network_event_t;

// ============================================================================
// Face Info
// ============================================================================

typedef struct {
    int id;
    char name[32];
    uint8_t embedding[128];  // 512-dim float = 128 * 4 bytes
    uint64_t created_at;
    uint64_t last_seen;
    int seen_count;
} face_info_t;

// ============================================================================
// Sound Effects
// ============================================================================

typedef enum {
    SOUND_ALERT = 0,
    SOUND_DOORBELL,
    SOUND_SUCCESS,
    SOUND_ERROR
} sound_effect_t;

// ============================================================================
// Application API
// ============================================================================

/**
 * @brief Set armed mode
 */
void App_SetArmed(bool armed);

/**
 * @brief Check if armed
 */
bool App_IsArmed(void);

/**
 * @brief Get current device state
 */
device_state_t App_GetState(void);

/**
 * @brief Start video streaming
 */
void App_StartStream(void);

/**
 * @brief Stop video streaming
 */
void App_StopStream(void);

/**
 * @brief Capture one frame
 */
void App_Capture(uint8_t **out_buf, size_t *out_len);

/**
 * @brief Add a known face to the database
 */
int App_AddFace(const char *name, uint8_t *embedding, size_t len);

/**
 * @brief List all known faces
 */
int App_ListFaces(face_info_t *faces, int max);

/**
 * @brief Delete a face from database
 */
int App_DeleteFace(int face_id);

// ============================================================================
// Subsystem Callbacks
// ============================================================================

typedef void (*ai_callback_t)(ai_result_t *result);
typedef void (*pir_callback_t)(bool detected);
typedef void (*network_callback_t)(network_event_t event, void *data);

/**
 * @brief Register AI callback
 */
void AI_RegisterCallback(ai_callback_t cb);

/**
 * @brief Register PIR callback
 */
void PIR_RegisterCallback(pir_callback_t cb);

/**
 * @brief Register network callback
 */
void Network_RegisterCallback(network_callback_t cb);

#endif /* __APP_MAIN_H__ */
