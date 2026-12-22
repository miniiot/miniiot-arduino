# MiniIot v3（分层解耦版）

将 ESP8266 / ESP32 / STM32duino 设备连接到 [www.miniiot.top](http://www.miniiot.top) 物联网平台。

## 安装库文件

> 直接在Arduino IDE或者PlatformIO的库管理里搜索miniiot即可安装。



## 最小示例

```cpp
#define MiniIot_APP_VERSION "1.0.0"
#define MiniIot_DEBUG 1
#include <MiniIot.h>

void onService(JsonObject params) {
  if (params["serviceName"].as<String>() == "miniiot_ping") {
    MiniIot.propertyPost("counter", 1);
  }
}

void setup() {
  Serial.begin(115200);
  MiniIot.begin("产品ID", "产品密钥");
  MiniIot.attach(onService);
}

void loop() {
  MiniIot.loop();
  if (MiniIot.running()) MiniIot.delay(3000);
}
```

批量上报：

```cpp
JsonDocument doc;
doc["switch_1"] = "1";
doc["switch_2"] = "2";
MiniIot.propertyPost(doc.as<JsonObject>());
```



## 更新日志
```
v3.0.1_261222
1.优化依赖声明（兼容PlatformIO）。
2.stm32默认启用rtos与w5500。
```



## 目录结构

```
Miniiot/
├── src/
│   ├── MiniIotConfig.h          # ① 统一配置：平台、功能开关、地址、引脚、状态、日志、类型
│   ├── MiniIotPort.h            # 平台/RTOS 抽象：delayMs / yield / restart
│   ├── MiniIotFs.h              # 文件系统抽象（STM32 自动降级为默认配置）
│   ├── MiniIotUtils.h           # SHA1 / 芯片ID / MAC / JSON 转义
│   ├── MiniIotMessage.h         # 协议解析与回调分发（与传输无关）
│   ├── MiniIot.h                # 核心门面与状态机（无任何平台 #ifdef 分支）
│   ├── net/
│   │   ├── MiniIotNetwork.h     # ② 网络抽象接口
│   │   ├── MiniIotWifi.h        #    WiFi 实现
│   │   └── MiniIotEthernet.h    #    W5500 实现
│   ├── transport/
│   │   ├── MiniIotTransport.h   # ③ 传输抽象接口
│   │   ├── MiniIotHttp.h        #    基于 Client 的最小 HTTP（不依赖各家 HTTPClient）
│   │   └── MiniIotMqtt.h        #    PubSubClient 实现
│   └── service/                 # 可选：OTA / AP / 管理后台
└── examples/
    ├── Esp_Wifi/                # ESP8266 / ESP32 WiFi
    ├── Esp_W5500/               # ESP8266 / ESP32 + W5500
    ├── Esp_At4gTransport/     # 关闭内置 MQTT，注入 AT4G 自定义传输
    ├── STM32_BareMetal/         # STM32 + W5500 裸机
    └── STM32_FreeRTOS/          # STM32 + W5500 + FreeRTOS
```

---

## V3特点

### 1. 解耦 WiFi 与 W5500

- 二者都实现 `MiniIotNetwork` 接口，彼此**不互相引用**，可同时编译进固件。
- 核心状态机只调用 `network->connect() / isConnected() / macAddress() / stream()`，
  原来的 `#ifdef __UseWifiClient__ ... #ifdef __UseEthernetClient__` 分支全部删除。
- 默认网络由 `MiniIot_NETWORK_DEFAULT` 决定，也可运行时切换：

```cpp
MiniIot.setNetwork(&wifiNetwork());      // 切到 WiFi
MiniIot.setNetwork(&ethernetNetwork());  // 切到 W5500
```

### 2. 解耦 MQTT

- 定义 `MiniIotTransport` 接口（`connect / connected / loop / publish / disconnect`）。
- MQTT 只是其中一个实现，且通过 `MiniIotStreamProxy` 仅依赖 Arduino `Client`，
  不再直接 include WiFi/Ethernet 头文件。
- 关闭内置 MQTT 并注入任意传输（AT4G、LoRa、串口等）：

```cpp
#define MiniIot_ENABLE_MQTT 0
MiniIot.begin(pid, secret, nullptr, &myTransport);
```

- 外部传输收到下行报文时调用 `MiniIot.dataPull(topic, payload)`，
  属性上报走 `attachDataPushService()` 回调，核心不感知传输实现。

### 3. 统一配置文件

平台识别、功能开关、网络/传输选择、服务器地址、鉴权盐值、引脚、状态常量、
超时时间、日志宏、公共类型**全部集中在 `src/MiniIotConfig.h`**。
用户只需在 `#include <MiniIot.h>` 之前定义宏即可。

### 4. 兼容 ESP8266 / ESP32 / STM32duino

- 各平台宏统一归一化为 `MiniIot_PLATFORM_*`；芯片 ID、重启、HTTP、文件系统差异
  分别收敛到 `MiniIotUtils` / `MiniIotPort` / `MiniIotHttp` / `MiniIotFs`。
- STM32 无 LittleFS 时 WiFi 配置自动使用默认值，不会编译失败。
- 移除了 `Arduino_JSON.h` 依赖，批量上报改用 ArduinoJson 7 `JsonObject`。

### 5. 兼容裸机与 FreeRTOS

- 统一以 `MiniIot_RTOS`（0/1）判断环境；ESP32、STM32 默认 1（FreeRTOS），
  ESP8266 默认 0（裸机），也可用 `MiniIot_RTOS 1/0` 强制指定。
- STM32 默认开启 W5500 + FreeRTOS。STM32 裸机工程必须显式定义
  `MiniIot_FORCE_BAREMETAL 1`（没有 `__has_include` 自动降级，缺 FreeRTOS 库会直接编译失败）。
- 所有延时/让出 CPU 通过 `MiniIotPort::delayMs()` / `MiniIotPort::yield()`，
  RTOS 下使用 `vTaskDelay()`，裸机下使用 `delay()/yield()`。

---

## 常用配置宏

| 宏 | 默认值 | 说明 |
| --- | --- | --- |
| `MiniIot_ENABLE_WIFI` | ESP=1，其它=0 | 是否编译 WiFi 模块 |
| `MiniIot_ENABLE_ETHERNET` | STM32=1，其它=0 | 是否编译 W5500 模块（STM32 默认开） |
| `MiniIot_NETWORK_DEFAULT` | WiFi（STM32=W5500） | `MiniIot_NET_WIFI` / `MiniIot_NET_ETHERNET` / `MiniIot_NET_CUSTOM` |
| `MiniIot_ENABLE_MQTT` | 1 | 是否编译内置 MQTT 传输 |
| `MiniIot_ENABLE_FS` | ESP=1 | 文件系统（保存 WiFi、AP、Admin 配置） |
| `MiniIot_ENABLE_ADMIN` | 0 | 管理后台 |
| `MiniIot_ENABLE_OTA` | ESP=1 | 固件升级 |
| `MiniIot_ENABLE_AP` | 跟随 ADMIN | 管理后台热点 |
| `MiniIot_RTOS` | ESP32/STM32=1，ESP8266=0 | 1=FreeRTOS，0=裸机；STM32 裸机用 `MiniIot_FORCE_BAREMETAL 1` 关闭 |
| `MiniIot_DEBUG` | 0 | 1=打开日志 |
| `MiniIot_DEBUG_SERIAL` | `Serial` | 日志串口 |
| `MiniIot_ETH_RESET_PIN` | 按平台 | W5500 复位引脚 |
| `MiniIot_ADMIN_PORT` | 10101 | 管理后台端口 |
| `MiniIot_MQTT_HOST/PORT` | 云端默认 | MQTT 服务地址 |
| `MiniIot_MQTT_HOST_AS_IP` | 0 | 1=HOST 已是 IP，不拼接 ProductId 前缀 |
| `MiniIot_MQTT_KEEPALIVE` | 30 | MQTT 心跳秒数（以太网默认网络时为 5） |
| `MiniIot_MQTT_SALT` | 云端默认 | 鉴权盐值，私有部署可改 |
| `MiniIot_HTTP_HOST/PORT` | 云端默认 | 时间接口地址 |
| `MiniIot_WIFI_DEFAULT_SSID/PASSWORD` | 默认热点 | 无配置文件时使用的 WiFi 凭据 |
| `MiniIot_APP_VERSION` | 0.0.1 | 用户固件版本 |

> v3 只保留上表这一套宏；所有 v2 兼容别名（如 `MiniIot_USE_ETH`）已从源码中移除，无法再使用。

> v3 中所有配置宏统一为 `MiniIot_` 前缀 + 全大写，旧别名不再兼容；布尔/数值宏必须带值（例如
`#define MiniIot_DEBUG 1`、`#define MiniIot_RTOS 1`），不再支持仅定义宏名表示开启。

---

## 依赖

- [ArduinoJson](https://github.com/bblanchon/ArduinoJson) **7.x**（`JsonDocument` API）
- [PubSubClient](https://github.com/knolleary/pubsubclient)（仅 `MiniIot_ENABLE_MQTT=1` 时）
- [Ethernet](https://github.com/arduino-libraries/Ethernet)（仅使用 W5500 时）
- [STM32duino FreeRTOS](https://github.com/STMicroelectronics/STM32duino_FreeRTOS)（仅 STM32 RTOS 示例）
- [EthernetWebServer](https://github.com/khoih-prog/EthernetWebServer)（仅 STM32 + 管理后台）
