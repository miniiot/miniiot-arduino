/**
 * MiniIot v3 - STM32duino 裸机 + W5500 示例
 *
 * 无 FreeRTOS、无 WiFi、无 LittleFS 依赖，
 * 核心自动走裸机分支（delay()），W5500 复位延时也自动适配。
 */

Uart DebugSerial(PA10, PA9); // 串口1

#define MiniIot_APP_VERSION "3.0.0_stm32_baremetal"

#define MiniIot_ENABLE_WIFI 0
#define MiniIot_ENABLE_ETHERNET 1
#define MiniIot_NETWORK_DEFAULT MiniIot_NET_ETHERNET
#define MiniIot_ENABLE_MQTT 1
#define MiniIot_FORCE_BAREMETAL 1   // 裸机模式

#define MiniIot_ETH_RESET_PIN PB0

#define MiniIot_DEBUG 1
#define MiniIot_DEBUG_SERIAL DebugSerial

#include <MiniIot.h>

int counter = 0;

void onService(JsonObject params)
{
    if (params["serviceName"].as<String>() == "miniiot_ping")
    {
        MiniIot.propertyPost("counter", counter++);
    }
}

void setup()
{
    MiniIot_DEBUG_SERIAL.begin(115200);
    MiniIot.begin("OWO56Olq", "C2EsALWiPYwd4sAd");
    MiniIot.attach(onService);
}

void loop()
{
    MiniIot.loop();
    if (MiniIot.running()) MiniIot.delay(3000);
}
