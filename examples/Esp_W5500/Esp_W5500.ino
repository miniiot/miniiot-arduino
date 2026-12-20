/**
 * MiniIot v3 - ESP8266 / ESP32 + W5500 以太网示例
 *
 * 要点：W5500 与 WiFi 是两个独立模块，可以同时编译。
 * 这里选择以太网作为默认网络，也可以随时调用 MiniIot.setNetwork(&wifiNetwork()) 切换。
 */

#define MiniIot_APP_VERSION "3.0.0_esp_w5500"

#define MiniIot_ENABLE_ETHERNET 1
#define MiniIot_NETWORK_DEFAULT MiniIot_NET_ETHERNET
#define MiniIot_ETH_RESET_PIN 2

#define MiniIot_DEBUG 1
#include <MiniIot.h>

int counter = 0;

void onService(JsonObject params)
{
    if (params["serviceName"].as<String>() == "miniiot_ping")
    {
        MiniIot.propertyPost("counter", counter++);
    }

    if (params["serviceName"].as<String>() == "setNetwork")
    {
        if(params["serviceParams"]["type"].as<int>() == 1){
            MiniIot.setNetwork(&wifiNetwork());
        }
        if(params["serviceParams"]["type"].as<int>() == 2){
            MiniIot.setNetwork(&ethernetNetwork());
        }
    }
}

void setup()
{
    Serial.begin(115200);

    // 当前默认网络：W5500
    MiniIot.begin("OWO56Olq", "C2EsALWiPYwd4sAd");

    // 运行时切换为 WiFi（因为两个模块彼此解耦，可以随时互换）：
    // MiniIot.setNetwork(&wifiNetwork());

    MiniIot.attach(onService);
}

void loop()
{
    MiniIot.loop();
    if (MiniIot.running()) MiniIot.delay(3000);
}
