/**
 * MiniIot v3 - ESP32 + AT4G 自定义传输示例
 *
 * 关键：关闭内置 MQTT（MiniIot_ENABLE_MQTT 0），注入自定义传输。
 * 核心库完全不知道 4G 模块的存在——这就是"解耦 MQTT"的验证。
 */

#define MiniIot_APP_VERSION "3.0.0_esp_at4g"

#define MiniIot_ENABLE_MQTT 0
#define MiniIot_ENABLE_WIFI 0
#define MiniIot_NETWORK_DEFAULT MiniIot_NET_CUSTOM

#define MiniIot_DEBUG 1
#define MiniIot_DEBUG_SERIAL Serial

#include <MiniIot.h>
#include "At4gTransport.h"

HardwareSerial At4gSerial(1);
At4gTransport at4g(&At4gSerial);

uint32_t lastStatusCheck = 0;

int counter = 0;

void onService(JsonObject params)
{
    String serviceName = params["serviceName"].as<String>();
    if (serviceName == "miniiot_ping")
    {
        MiniIot.propertyPost("counter", counter++);
    }
}

void setup()
{
    Serial.begin(115200);
    At4gSerial.begin(115200, SERIAL_8N1, 6, 7);

    // 不传网络对象，传入自定义传输
    MiniIot.begin("OWO56Olq", "C2EsALWiPYwd4sAd", nullptr, &at4g);
    MiniIot.attach(onService);
}

void loop()
{
    MiniIot.loop();

    String topic, payload;
    while (at4g.readMessage(topic, payload))
    {
        // 下行消息经由核心统一解析、分发到业务回调
        MiniIot.dataPull(topic, payload);
    }

    if (millis() - lastStatusCheck > 30000)
    {
        lastStatusCheck = millis();
        at4g.checkStatus();
    }
}
