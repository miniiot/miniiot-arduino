#pragma once

/**
 * MiniIotPort.h
 * ---------------------------------------------------------------------------
 * 平台 / RTOS 抽象层。
 * 上层代码只调用 MiniIotPort::delayMs() / yield() / restart()，
 * 不再散落 #ifdef ESP32 / vTaskDelay / delay / ESP.restart 等平台代码。
 */

#include "MiniIotConfig.h"

#if MiniIot_RTOS
    #if defined(MiniIot_PLATFORM_ESP32) || defined(MiniIot_PLATFORM_ESP8266)
        #include <freertos/FreeRTOS.h>
        #include <freertos/task.h>
    #elif defined(MiniIot_PLATFORM_STM32)
        #include <STM32FreeRTOS.h>
    #endif
#endif

#if defined(STM32F1)
    #include <stm32f1xx_hal.h>
#endif

namespace MiniIotPort
{
    /** 获取当前毫秒时间 */
    inline uint32_t now()
    {
        return millis();
    }

    // 阻塞式毫秒延时：FreeRTOS 下交给调度器，裸机下使用 delay()
    /** 毫秒延时 */
    inline void delayMs(uint32_t ms)
    {
#if MiniIot_RTOS
        uint32_t ticks = ms / portTICK_PERIOD_MS;
        if (ticks == 0 && ms > 0) ticks = 1;
        vTaskDelay(ticks);
#else
        delay(ms);
#endif
    }

    // 让出 CPU：FreeRTOS 下延时 1 tick，裸机下调用平台 yield()
    /** 让出 CPU */
    inline void yield()
    {
#if MiniIot_RTOS
        vTaskDelay(1);
#elif defined(MiniIot_PLATFORM_ESP8266) || defined(MiniIot_PLATFORM_ESP32)
        ::yield();
#else
        delay(1);
#endif
    }

    // 统一重启入口
    /** 重启设备 */
    inline void restart()
    {
#if defined(MiniIot_PLATFORM_ESP8266)
        ESP.reset();
#elif defined(MiniIot_PLATFORM_ESP32)
        ESP.restart();
#elif defined(MiniIot_PLATFORM_STM32)
        NVIC_SystemReset();
#else
        while (true) { }   // 无重启能力的平台停在这里，由看门狗处理
#endif
    }
}
