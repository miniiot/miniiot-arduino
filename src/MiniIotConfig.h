#pragma once

/**
 * MiniIotConfig.h
 * ---------------------------------------------------------------------------
 * 统一配置文件：所有平台识别、功能开关、网络/传输选择、服务器地址、
 * IO 定义、状态常量、日志宏、公共类型都集中在此处。
 *
 * 用户只需在 #include <MiniIot.h> 之前定义需要的宏，例如：
 *   #define MiniIot_ENABLE_ETHERNET 1
 *   #define MiniIot_NETWORK_DEFAULT MiniIot_NET_ETHERNET
 *   #define MiniIot_ENABLE_MQTT 0        // 使用自定义传输时关闭内置 MQTT
 *   #define MiniIot_RTOS 1               // 强制 FreeRTOS 抽象
 */

#include <Arduino.h>
#include <ArduinoJson.h>   // 统一使用 ArduinoJson 7 的 JsonDocument API

// ===========================================================================
// 1. 版本信息
// ===========================================================================
#ifndef MiniIot_VERSION
    #define MiniIot_VERSION "miniiot_v3.0.1_261222"
#endif

#ifndef MiniIot_APP_VERSION
    #define MiniIot_APP_VERSION "0.0.1"
#endif

// ===========================================================================
// 2. 平台归一化
//    把各平台五花八门的预定义宏统一成 MiniIot_PLATFORM_xxx
// ===========================================================================
#if !defined(MiniIot_PLATFORM_ESP8266) && !defined(MiniIot_PLATFORM_ESP32) && !defined(MiniIot_PLATFORM_STM32)
    #if defined(ESP8266) || defined(ARDUINO_ARCH_ESP8266)
        #define MiniIot_PLATFORM_ESP8266 1
    #elif defined(ESP32) || defined(ARDUINO_ARCH_ESP32)
        #define MiniIot_PLATFORM_ESP32 1
    #elif defined(STM32F1) || defined(STM32F2) || defined(STM32F4) || defined(STM32F7) || \
          defined(STM32H7) || defined(STM32L4) || defined(STM32L5) || defined(ARDUINO_ARCH_STM32)
        #define MiniIot_PLATFORM_STM32 1
    #else
        #define MiniIot_PLATFORM_UNKNOWN 1
    #endif
#endif

// ===========================================================================
// 3. 运行环境：裸机 / FreeRTOS
//    MiniIot_RTOS 为 0 或 1，代码中统一用 #if MiniIot_RTOS 判断
// ===========================================================================
#ifndef MiniIot_RTOS
    #if defined(MiniIot_FORCE_RTOS)
        #define MiniIot_RTOS 1
    #elif defined(MiniIot_FORCE_BAREMETAL)
        #define MiniIot_RTOS 0
    #elif defined(FREERTOS) || defined(configUSE_PREEMPTION) || defined(USE_FREERTOS) || \
          defined(MiniIot_PLATFORM_ESP32) || defined(MiniIot_PLATFORM_STM32) || \
          defined(ARDUINO_PORTENTA_H7_M7) || defined(ARDUINO_PORTENTA_H7_M4)
        #define MiniIot_RTOS 1
    #else
        #define MiniIot_RTOS 0
    #endif
#endif

// ===========================================================================
// 4. 功能模块开关（相互独立，可任意组合）
// ===========================================================================

// 4.1 WiFi 网络模块：ESP 平台默认开启
#ifndef MiniIot_ENABLE_WIFI
    #if defined(MiniIot_PLATFORM_ESP8266) || defined(MiniIot_PLATFORM_ESP32)
        #define MiniIot_ENABLE_WIFI 1
    #else
        #define MiniIot_ENABLE_WIFI 0
    #endif
#endif

// 4.2 W5500 以太网模块
//   STM32 默认开启（W5500 是其常见网络方案），其他平台默认关闭
#ifndef MiniIot_ENABLE_ETHERNET
    #if defined(MiniIot_PLATFORM_STM32)
        #define MiniIot_ENABLE_ETHERNET 1
    #else
        #define MiniIot_ENABLE_ETHERNET 0
    #endif
#endif

// 4.3 默认网络。与具体模块是否编译解耦：两个模块可同时编译，运行时可切换。
#define MiniIot_NET_NONE      0
#define MiniIot_NET_WIFI      1
#define MiniIot_NET_ETHERNET  2
#define MiniIot_NET_CUSTOM    3

#ifndef MiniIot_NETWORK_DEFAULT
    #if MiniIot_ENABLE_WIFI
        #define MiniIot_NETWORK_DEFAULT MiniIot_NET_WIFI
    #elif MiniIot_ENABLE_ETHERNET
        #define MiniIot_NETWORK_DEFAULT MiniIot_NET_ETHERNET
    #else
        #define MiniIot_NETWORK_DEFAULT MiniIot_NET_CUSTOM
    #endif
#endif

// 4.4 MQTT 传输模块：可关闭并注入任意自定义传输（AT4G / LoRa / 串口等）
#ifndef MiniIot_ENABLE_MQTT
    #define MiniIot_ENABLE_MQTT 1
#endif

// 4.5 文件系统：ESP 平台默认开启
#ifndef MiniIot_ENABLE_FS
    #if defined(MiniIot_PLATFORM_ESP8266) || defined(MiniIot_PLATFORM_ESP32)
        #define MiniIot_ENABLE_FS 1
    #else
        #define MiniIot_ENABLE_FS 0
    #endif
#endif

// 4.6 可选服务：OTA / 管理后台 / AP
#ifndef MiniIot_ENABLE_OTA
    #if defined(MiniIot_PLATFORM_ESP8266) || defined(MiniIot_PLATFORM_ESP32)
        #define MiniIot_ENABLE_OTA 1
    #else
        #define MiniIot_ENABLE_OTA 0
    #endif
#endif

#ifndef MiniIot_ENABLE_ADMIN
    #define MiniIot_ENABLE_ADMIN 0
#endif

#ifndef MiniIot_ENABLE_AP
    #if MiniIot_ENABLE_ADMIN && (defined(MiniIot_PLATFORM_ESP8266) || defined(MiniIot_PLATFORM_ESP32))
        #define MiniIot_ENABLE_AP 1
    #else
        #define MiniIot_ENABLE_AP 0
    #endif
#endif

// 4.7 W5500 底层以太网库选择
//   0 = Arduino 官方 Ethernet（默认，ESP8266/ESP32 用）
//   1 = Ethernet_Generic（EthernetWebServer 的依赖库）
// 冲突背景：EthernetWebServer 内部硬依赖 Ethernet_Generic，而官方 Ethernet 与它
// 定义了同名的 EthernetClass/EthernetClient/EthernetUDP/DhcpClass 等类，
// 同一程序中同时引入两者将重复定义、编译失败。
// 自动判断：Admin WebServer 按平台选择——ESP 用 WiFi 版（ESP8266WebServer/WebServer，
// 不碰 EthernetWebServer），只有 STM32 平台的 WebServer 恒走 EthernetWebServer，
// 因此仅 STM32 + Admin 时网络层才同步选 Ethernet_Generic。
// 用户可在 include 之前显式定义本宏覆盖自动判断。
#ifndef MiniIot_ETH_USE_GENERIC
    #if MiniIot_ENABLE_ADMIN && defined(MiniIot_PLATFORM_STM32)
        #define MiniIot_ETH_USE_GENERIC 1
    #else
        #define MiniIot_ETH_USE_GENERIC 0
    #endif
#endif

// ===========================================================================
// 5. 服务器与协议参数
// ===========================================================================
#ifndef MiniIot_HTTP_HOST
    #define MiniIot_HTTP_HOST "service.miniiot.top"
#endif
#ifndef MiniIot_HTTP_PORT
    #define MiniIot_HTTP_PORT 8880
#endif
#ifndef MiniIot_MQTT_HOST
    #define MiniIot_MQTT_HOST "mqtt.miniiot.top"
#endif
#ifndef MiniIot_MQTT_PORT
    #define MiniIot_MQTT_PORT 2082
#endif
#ifndef MiniIot_MQTT_KEEPALIVE
    #if MiniIot_NETWORK_DEFAULT == MiniIot_NET_ETHERNET
        #define MiniIot_MQTT_KEEPALIVE 5
    #else
        #define MiniIot_MQTT_KEEPALIVE 30
    #endif
#endif

// MQTT HOST 是否为 IP：1=直接使用，0=自动拼接 ProductId 前缀
#ifndef MiniIot_MQTT_HOST_AS_IP
    #define MiniIot_MQTT_HOST_AS_IP 0
#endif

// MQTT 鉴权盐值（集中配置，便于私有部署）
#ifndef MiniIot_MQTT_SALT
    #define MiniIot_MQTT_SALT "天才小坑Bi-<admin@dgwht.com>"
#endif

#ifndef MiniIot_HTTP_TIMEOUT_MS
    #define MiniIot_HTTP_TIMEOUT_MS 8000
#endif
#ifndef MiniIot_WIFI_CONNECT_TIMEOUT_MS
    #define MiniIot_WIFI_CONNECT_TIMEOUT_MS 10000
#endif
#ifndef MiniIot_ETH_RETRY_MS
    #define MiniIot_ETH_RETRY_MS 3000
#endif
#ifndef MiniIot_SERVER_RECONNECT_BASE_MS
    #define MiniIot_SERVER_RECONNECT_BASE_MS 2000
#endif
#ifndef MiniIot_SERVER_RECONNECT_MAX_MS
    #define MiniIot_SERVER_RECONNECT_MAX_MS 30000
#endif
// 网络层重连退避（与服务器退避相互独立），默认与服务器退避一致
#ifndef MiniIot_NETWORK_RECONNECT_BASE_MS
    #define MiniIot_NETWORK_RECONNECT_BASE_MS 2000
#endif
#ifndef MiniIot_NETWORK_RECONNECT_MAX_MS
    #define MiniIot_NETWORK_RECONNECT_MAX_MS 30000
#endif

// ===========================================================================
// 6. 板级 IO 定义
// ===========================================================================
#ifndef MiniIot_ADMIN_PORT
    #define MiniIot_ADMIN_PORT 10101
#endif

#ifndef MiniIot_ETH_RESET_PIN
    #if defined(MiniIot_PLATFORM_ESP8266)
        #define MiniIot_ETH_RESET_PIN 5
    #elif defined(MiniIot_PLATFORM_ESP32)
        #define MiniIot_ETH_RESET_PIN 15
    #elif defined(STM32F1)
        #define MiniIot_ETH_RESET_PIN PB0
    #else
        #define MiniIot_ETH_RESET_PIN 5
    #endif
#endif

// WIFI 默认配置
#ifndef MiniIot_WIFI_DEFAULT_SSID
    #define MiniIot_WIFI_DEFAULT_SSID "miniiot.top"
#endif
#ifndef MiniIot_WIFI_DEFAULT_PASSWORD
    #define MiniIot_WIFI_DEFAULT_PASSWORD "88888888"
#endif

// AP 热点默认配置（MQTT 未连上时用于配网；账号=SSID 前缀 + 设备名，密码≥8 位）
#ifndef MiniIot_AP_DEFAULT_SSID_PREFIX
    #define MiniIot_AP_DEFAULT_SSID_PREFIX "MiniIot."
#endif
#ifndef MiniIot_AP_DEFAULT_PASSWORD
    #define MiniIot_AP_DEFAULT_PASSWORD "88888888"
#endif

// 管理后台默认账号密码
#ifndef MiniIot_ADMIN_DEFAULT_USERNAME
    #define MiniIot_ADMIN_DEFAULT_USERNAME "admin"
#endif
#ifndef MiniIot_ADMIN_DEFAULT_PASSWORD
    #define MiniIot_ADMIN_DEFAULT_PASSWORD "admin"
#endif

// STM32 内部 Flash 配置存储（可选，通过 MiniIotStm32Flash.h 启用）
// 用法：MiniIot_ENABLE_FS 0 + setMiniIotFs(&stm32Flash) 注入
#ifndef MiniIot_STM32_FLASH_SLOT_PAGES
    #define MiniIot_STM32_FLASH_SLOT_PAGES 1   // 每槽页数，两槽共 2×N 页
#endif
#ifndef MiniIot_STM32_FLASH_DISABLE_IRQ
    #define MiniIot_STM32_FLASH_DISABLE_IRQ 1   // 擦写期间关中断
#endif

// ===========================================================================
// 7. 工作状态（具名常量，可直接当 int 使用）
// ===========================================================================
enum MiniIotWorkState {
    MiniIot_WORK_STATE_INIT              = 100,
    MiniIot_WORK_STATE_NETWORK_CONNECTING = 101,
    MiniIot_WORK_STATE_SERVER_CONNECTING  = 102,
    MiniIot_WORK_STATE_WORKING            = 103,
    MiniIot_WORK_STATE_SERVER_ERROR       = 104,
    MiniIot_WORK_STATE_NETWORK_ERROR      = 105
};

// ===========================================================================
// 8. 日志
// ===========================================================================
#ifndef MiniIot_DEBUG_SERIAL
    #define MiniIot_DEBUG_SERIAL Serial
#endif

#ifndef MiniIot_DEBUG
    #define MiniIot_DEBUG 0
#endif

#if MiniIot_DEBUG
    #define MiniIot_LOG(...)    MiniIot_DEBUG_SERIAL.print(__VA_ARGS__)
    #define MiniIot_LOG_LN(...) MiniIot_DEBUG_SERIAL.println(__VA_ARGS__)
#else
    #define MiniIot_LOG(...)    do { } while (0)
    #define MiniIot_LOG_LN(...) do { } while (0)
#endif

// ===========================================================================
// 9. 公共类型
// ===========================================================================
typedef void (*JsonObjectCallbackFunction)(JsonObject dataObj);
typedef void (*StringCallbackFunction)(String str1, String str2);

struct MiniIotSystemInfo_t
{
    String ProductId;   // 产品ID
    String DeviceId;    // 设备ID
    String Secret;      // 秘钥
    String SecretType;  // 秘钥类型："1" 产品密钥 / "2" 设备密钥
    String BinInfo;     // 固件信息
    String Mac;         // MAC 地址
};
