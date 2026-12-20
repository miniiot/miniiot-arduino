/**
 * MiniIot v3 - STM32duino + FreeRTOS + W5500 示例
 *
 * 同一套库代码，仅需定义 MiniIot_RTOS 1：
 * 所有延时/让出 CPU 自动切换为 vTaskDelay()，不改动任何业务逻辑。
 */

Uart DebugSerial(PA10, PA9); // 串口1

#include <STM32FreeRTOS.h>

#define MiniIot_APP_VERSION "3.0.0_stm32_freertos"

#define MiniIot_RTOS 1
#define MiniIot_ENABLE_WIFI 0
#define MiniIot_ENABLE_ETHERNET 1
#define MiniIot_NETWORK_DEFAULT MiniIot_NET_ETHERNET

#define MiniIot_ETH_RESET_PIN PB0

#define MiniIot_DEBUG 1
#define MiniIot_DEBUG_SERIAL DebugSerial

#include <MiniIot.h>

int counter = 0;

void TaskMiniIot(void *pvParameters)
{
    (void)pvParameters;
    for (;;)
    {
        MiniIot.loop();
    }
}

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

    xTaskCreate(TaskMiniIot, "MiniIot", 1024, NULL, 2, NULL);
    vTaskStartScheduler();
    while (1) { }
}

void loop()
{
}
