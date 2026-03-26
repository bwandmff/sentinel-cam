# Sentinel Cam - 家庭 AI 哨兵摄像头

> 基于 ESP32-S3 的本地 AI 智能摄像头

## 功能特性

- 🤖 **本地 AI** — 无需云端，保护隐私
- 👤 **人形检测** — YOLOv8n 实时检测
- 👥 **人脸识别** — MobileFaceNet 特征比对
- 🎙️ **双向语音** — 实时对讲
- 🌙 **夜视模式** — 红外补光
- 💾 **本地存储** — TF 卡循环录制
- 📱 **远程查看** — Web/App 即时观看

## 硬件

| 组件 | 型号 |
|------|------|
| 主控 | ESP32-S3 (双核 240MHz, 8MB PSRAM) |
| 摄像头 | OV5640 (500万像素) |
| 音频 | MAX98357A + MSM261D |
| 夜视 | 850nm IR LED × 8 |
| 存储 | TF 卡 (32GB) |

## 固件架构

```
firmware/
├── main/
│   ├── app_main.c   # 主程序
│   └── app_main.h   # 头文件
├── cam/
│   └── camera.c     # 摄像头驱动
├── ai/
│   └── ai_engine.c  # AI 推理引擎
├── audio/
│   └── audio.c      # 音频
├── storage/
│   └── storage.c     # TF 卡存储
├── network/
│   └── network.c    # WiFi/网络
├── pir/
│   └── pir.c        # 人体感应
└── irled/
    └── irled.c       # 红外 LED
```

## 快速开始

### 1. 硬件连接

```
ESP32-S3  <--DVP-->  OV5640
ESP32-S3  <--I2S-->  MAX98357A + MSM261D
ESP32-S3  <--GPIO--> PIR + IR LED
```

### 2. 编译

```bash
cd firmware
idf.py set-target esp32s3
idf.py build
idf.py flash monitor
```

### 3. 配置 WiFi

```bash
idf.py menuconfig
# Camera Demo -> WiFi SSID/Password
```

## API

### WebSocket 流

```
ws://<ip>/stream
→ JPEG frames (binary)
```

### REST API

| 端点 | 方法 | 说明 |
|------|------|------|
| `/api/status` | GET | 设备状态 |
| `/api/capture` | GET | 抓拍 |
| `/api/faces` | GET/POST/DELETE | 人脸库 |
| `/api/config` | GET/PUT | 配置 |

## AI 模型

| 模型 | 输入 | 功能 |
|------|------|------|
| YOLOv8n | 320×320 | 人形检测 |
| RetinaFace | 320×320 | 人脸检测 |
| MobileFaceNet | 112×112 | 人脸识别 |

## 相关项目

- [tactical-arena](https://github.com/bwandmff/tactical-arena) — ESP32 激光对抗系统
- [cs-platform](https://github.com/bwandmff/cs-platform) — 游戏服务器

## License

MIT
