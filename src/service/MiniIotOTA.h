#pragma once

/**
 * MiniIotOTA.h
 * 可选模块：ESP8266 / ESP32 固件升级。仅在 MiniIot_ENABLE_OTA 时编译。
 */

#include "../MiniIotConfig.h"

#if MiniIot_ENABLE_OTA
    #if defined(MiniIot_PLATFORM_ESP8266)
        #include <ESP8266WiFi.h>
        #include <ESP8266httpUpdate.h>
    #elif defined(MiniIot_PLATFORM_ESP32)
        #include <WiFi.h>
        #include <HTTPUpdate.h>
    #endif
#endif

#if MiniIot_ENABLE_OTA

class MiniIotOTA
{
private:
    /** OTA 开始回调 */
    static void onStart()
    {
        MiniIot_LOG_LN(F("[OTA] 开始升级"));
    }

    /** OTA 完成回调 */
    static void onFinish()
    {
        MiniIot_LOG_LN();
        MiniIot_LOG_LN(F("[OTA] 升级成功"));
    }

    /** OTA 进度回调 */
    static void onProgress(int cur, int total)
    {
        if (total <= 0) return;
        MiniIot_LOG(F("[OTA] 进度: "));
        MiniIot_LOG((cur * 100) / total);
        MiniIot_LOG_LN("%");
    }

    /** OTA 错误回调 */
    static void onError(int err)
    {
        MiniIot_LOG_LN();
        MiniIot_LOG("[OTA] 升级失败: " + String(err));
    }

public:
    /** 通过 HTTP 升级固件 */
    static void updateBin(const String &url)
    {
        WiFiClient updateClient;
#if defined(MiniIot_PLATFORM_ESP8266)
        ESPhttpUpdate.onStart(onStart);
        ESPhttpUpdate.onEnd(onFinish);
        ESPhttpUpdate.onProgress(onProgress);
        ESPhttpUpdate.onError(onError);
        ESPhttpUpdate.update(updateClient, url);
#elif defined(MiniIot_PLATFORM_ESP32)
        httpUpdate.onStart(onStart);
        httpUpdate.onEnd(onFinish);
        httpUpdate.onProgress(onProgress);
        httpUpdate.onError(onError);
        httpUpdate.update(updateClient, url);
#else
        (void)url;
        MiniIot_LOG_LN(F("[OTA] 当前平台不支持 OTA"));
#endif
    }
};

#endif // MiniIot_ENABLE_OTA
