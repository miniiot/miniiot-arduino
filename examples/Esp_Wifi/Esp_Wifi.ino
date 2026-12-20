/**
 * MiniIot v3 - ESP8266 / ESP32 WiFi 示例（裸机风格 loop）
 * 官网：http://www.miniiot.top
 */

#define MiniIot_APP_VERSION "3.0.0_esp_wifi"

// 默认 WiFi（出厂配置，可通过管理后台修改并持久化）
#define MiniIot_WIFI_DEFAULT_SSID     "miniiot.top"
#define MiniIot_WIFI_DEFAULT_PASSWORD "88888888"

// 打印日志
#define MiniIot_DEBUG 1
#include <MiniIot.h>

int counter = 0;

// 业务服务回调
void onService(JsonObject params)
{
    String serviceName = params["serviceName"].as<String>();
    if (serviceName == "miniiot_ping")
    {
        MiniIot.propertyPost("counter", counter++);
    }
    else if (serviceName == "test")
    {
        MiniIot_LOG_LN("[APP] 收到参数 a1=" + params["serviceParams"]["a1"].as<String>());
    }
}

void setup()
{
    Serial.begin(115200);
    MiniIot.begin("OWO56Olq", "C2EsALWiPYwd4sAd");  // 产品ID + 产品密钥
    MiniIot.attach(onService);
}

void loop()
{
    MiniIot.loop();
    if (MiniIot.running())
    {
        // 不要用裸 delay()，否则 MQTT 会掉线
        MiniIot.delay(3000);
    }
}
