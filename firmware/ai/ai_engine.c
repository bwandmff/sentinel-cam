/**
 * @file ai_engine.c
 * @brief AI Engine for Person Detection and Face Recognition
 */

#include "ai_engine.h"
#include "app_main.h"
#include "storage.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <string.h>

static const char *TAG = "ai_engine";

// Callback
static ai_callback_t s_callback = NULL;

// Face database
#define MAX_FACES 64
static face_info_t s_face_db[MAX_FACES];
static int s_face_count = 0;

// AI model parameters
#define INPUT_WIDTH  320
#define INPUT_HEIGHT 320
#define NUM_BOXES   20
#define NUM_CLASSES  1  // Person only

// ============================================================================
// Model Inference (Placeholder - Real implementation uses TensorFlow Lite)
// ============================================================================

/**
 * @brief Preprocess image for YOLO
 */
static void preprocess_yolo(const uint8_t *jpg_data, size_t jpg_len,
                         int8_t *output, size_t out_size) {
    // In real implementation:
    // 1. Decode JPEG
    // 2. Resize to 320x320
    // 3. Normalize to [-128, 127]
    // 4. Convert RGB to BGR
    
    // Placeholder: fill with zeros
    memset(output, 0, out_size);
}

/**
 * @brief Run YOLO inference
 */
static void run_yolo_inference(const int8_t *input, float *boxes, float *scores) {
    // In real implementation, this would run the TensorFlow Lite model
    // For now, return dummy results
    memset(boxes, 0, NUM_BOXES * 4 * sizeof(float));
    memset(scores, 0, NUM_BOXES * sizeof(float));
}

/**
 * @brief Non-Maximum Suppression
 */
static void nms(float *boxes, float *scores, int num_boxes, float threshold) {
    // Simple NMS implementation
    for (int i = 0; i < num_boxes; i++) {
        if (scores[i] < 0.5f) continue;  // Low confidence
        
        for (int j = i + 1; j < num_boxes; j++) {
            if (scores[j] < 0.5f) continue;
            
            // Calculate IoU
            float x1 = boxes[i * 4];
            float y1 = boxes[i * 4 + 1];
            float w1 = boxes[i * 4 + 2];
            float h1 = boxes[i * 4 + 3];
            
            float x2 = boxes[j * 4];
            float y2 = boxes[j * 4 + 1];
            float w2 = boxes[j * 4 + 2];
            float h2 = boxes[j * 4 + 3];
            
            float area1 = w1 * h1;
            float area2 = w2 * h2;
            
            float xx1 = (x1 > x2) ? x1 : x2;
            float yy1 = (y1 > y2) ? y1 : y2;
            float xx2 = (x1 + w1 < x2 + w2) ? x1 + w1 : x2 + w2;
            float yy2 = (y1 + h1 < y2 + h2) ? y1 + h1 : y2 + h2;
            
            float iou = 0;
            if (xx2 > xx1 && yy2 > yy1) {
                float inter = (xx2 - xx1) * (yy2 - yy1);
                iou = inter / (area1 + area2 - inter);
            }
            
            if (iou > threshold) {
                scores[j] = 0;  // Suppress
            }
        }
    }
}

/**
 * @brief Compare face embeddings (cosine similarity)
 */
static float compare_embeddings(const float *emb1, const float *emb2, int dim) {
    float dot = 0;
    float norm1 = 0;
    float norm2 = 0;
    
    for (int i = 0; i < dim; i++) {
        dot += emb1[i] * emb2[i];
        norm1 += emb1[i] * emb1[i];
        norm2 += emb2[i] * emb2[i];
    }
    
    if (norm1 < 1e-6 || norm2 < 1e-6) return 0;
    
    return dot / (sqrtf(norm1) * sqrtf(norm2));
}

/**
 * @brief Recognize face from database
 */
static int recognize_face(const float *embedding) {
    float best_sim = 0;
    int best_id = -1;
    
    for (int i = 0; i < s_face_count; i++) {
        float *db_emb = (float *)s_face_db[i].embedding;
        float sim = compare_embeddings(embedding, db_emb, 128);
        
        if (sim > best_sim && sim > 0.7f) {  // Threshold
            best_sim = sim;
            best_id = s_face_db[i].id;
        }
    }
    
    return best_id;
}

// ============================================================================
// Public API
// ============================================================================

esp_err_t AI_Init(void) {
    ESP_LOGI(TAG, "Initializing AI engine...");
    
    // Load face database from storage
    s_face_count = Storage_ListFaces(s_face_db, MAX_FACES);
    
    if (s_face_count < 0) {
        ESP_LOGW(TAG, "No face database found");
        s_face_count = 0;
    } else {
        ESP_LOGI(TAG, "Loaded %d known faces", s_face_count);
    }
    
    ESP_LOGI(TAG, "AI engine initialized");
    
    return ESP_OK;
}

void AI_RegisterCallback(ai_callback_t callback) {
    s_callback = callback;
}

void AI_Run(camera_fb_t *fb) {
    if (!fb || !s_callback) return;
    
    uint64_t start = esp_timer_get_time();
    
    ai_result_t result = {
        .type = AI_EVENT_NONE,
        .confidence = 0,
        .face_id = -1,
        .timestamp = start / 1000
    };
    
    // Preprocess image for YOLO
    int8_t input_data[INPUT_WIDTH * INPUT_HEIGHT * 3];
    preprocess_yolo(fb->buf, fb->len, input_data, sizeof(input_data));
    
    // Run YOLO person detection
    float boxes[NUM_BOXES * 4];
    float scores[NUM_BOXES];
    run_yolo_inference(input_data, boxes, scores);
    
    // Apply NMS
    nms(boxes, scores, NUM_BOXES, 0.5f);
    
    // Find highest scoring detection
    int best_idx = -1;
    float best_score = 0;
    for (int i = 0; i < NUM_BOXES; i++) {
        if (scores[i] > best_score) {
            best_score = scores[i];
            best_idx = i;
        }
    }
    
    if (best_idx >= 0 && best_score > 0.5f) {
        result.type = AI_EVENT_PERSON;
        result.confidence = best_score;
        result.x = (int)boxes[best_idx * 4];
        result.y = (int)boxes[best_idx * 4 + 1];
        result.w = (int)boxes[best_idx * 4 + 2];
        result.h = (int)boxes[best_idx * 4 + 3];
        
        // Try face recognition
        // In real implementation, would:
        // 1. Crop face region
        // 2. Run RetinaFace for face detection
        // 3. Run MobileFaceNet for embedding
        // 4. Compare with database
        
        // For now, skip face recognition
        result.face_id = -1;
    } else {
        result.type = AI_EVENT_NO_PERSON;
    }
    
    uint64_t inference_time = esp_timer_get_time() - start;
    ESP_LOGD(TAG, "Inference took %llu ms", inference_time / 1000);
    
    // Invoke callback
    s_callback(&result);
}

void AI_Trigger(void) {
    // This would trigger async AI processing
    // In current implementation, AI_Run is called directly
}

esp_err_t AI_AddFace(const char *name, const uint8_t *embedding, size_t len) {
    if (s_face_count >= MAX_FACES) {
        return ESP_ERR_NO_MEM;
    }
    
    face_info_t *face = &s_face_db[s_face_count];
    face->id = s_face_count + 1;
    strncpy(face->name, name, sizeof(face->name) - 1);
    memcpy(face->embedding, embedding, len < sizeof(face->embedding) ? len : sizeof(face->embedding));
    face->created_at = esp_timer_get_time() / 1000;
    face->last_seen = 0;
    face->seen_count = 0;
    
    s_face_count++;
    
    // Save to storage
    Storage_SaveFaces(s_face_db, s_face_count);
    
    ESP_LOGI(TAG, "Added face: %s (ID: %d)", name, face->id);
    
    return ESP_OK;
}

int AI_GetFaceCount(void) {
    return s_face_count;
}

esp_err_t AI_DeleteFace(int face_id) {
    // Find and remove face
    for (int i = 0; i < s_face_count; i++) {
        if (s_face_db[i].id == face_id) {
            // Shift remaining faces
            for (int j = i; j < s_face_count - 1; j++) {
                s_face_db[j] = s_face_db[j + 1];
            }
            s_face_count--;
            
            Storage_SaveFaces(s_face_db, s_face_count);
            return ESP_OK;
        }
    }
    
    return ESP_ERR_NOT_FOUND;
}
