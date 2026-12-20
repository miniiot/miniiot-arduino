#pragma once

/**
 * MiniIotAP.h
 * 可选模块：管理后台配套的热点（ESP 平台）。仅在 MiniIot_ENABLE_AP 时编译。
 * 账号密码从配置文件加载，可通过 update() 持久化修改（与 MiniIotWifi 一致）。
 */

#include "../MiniIotConfig.h"
#include "../MiniIotFs.h"
#include "../MiniIotUtils.h"
#include "../MiniIotPort.h"

#if MiniIot_ENABLE_AP
    #if defined(MiniIot_PLATFORM_ESP8266)
        #include <ESP8266WiFi.h>
    #elif defined(MiniIot_PLATFORM_ESP32)
        #include <WiFi.h>
    #endif
#endif

#if MiniIot_ENABLE_AP

class MiniIotAP
{
private:
    String _configPath = "/apConfig.json";
    String _ssidPrefix = MiniIot_AP_DEFAULT_SSID_PREFIX;
    String _password = MiniIot_AP_DEFAULT_PASSWORD;
    bool _loaded = false;

    /** 从文件系统加载 AP 配置 */
    void loadConfig()
    {
        String def = String("{\"ssidPrefix\":\"") + MiniIot_AP_DEFAULT_SSID_PREFIX +
                     "\",\"passwd\":\"" + MiniIot_AP_DEFAULT_PASSWORD + "\"}";
        String raw = miniIotFs().read(_configPath, def);

        JsonDocument doc;
        if (deserializeJson(doc, raw))
        {
            MiniIot_LOG_LN(F("[AP] 配置解析失败，使用默认配置"));
            _ssidPrefix = MiniIot_AP_DEFAULT_SSID_PREFIX;
            _password = MiniIot_AP_DEFAULT_PASSWORD;
            return;
        }

        _ssidPrefix = doc["ssidPrefix"] | MiniIot_AP_DEFAULT_SSID_PREFIX;
        _password = doc["passwd"] | MiniIot_AP_DEFAULT_PASSWORD;
        _loaded = true;
        MiniIot_LOG_LN(String(F("[AP] 已加载配置，SSID 前缀=")) + _ssidPrefix);
    }

public:
    /** 构造函数：仅加载配置，不触碰 WiFi（与 WiFi/Admin 单例风格一致） */
    MiniIotAP()
    {
        if (!_loaded) loadConfig();
    }

    /**
     * 开启配网热点。
     * - SSID 截断到 32 字节上限（WiFi 协议限制）
     * - WiFi.mode() 后留稳定延时，避免 ESP8266 异步状态机切换未完成时 softAP 失败
     * - softAP() 检查返回值，失败延时后重试一次；成功才打印真实 IP，失败给出诊断信息
     */
    void begin(const String &deviceName)
    {
        String ssid = _ssidPrefix + deviceName;
        if (ssid.length() > 32) ssid = ssid.substring(0, 32);

        WiFi.mode(WIFI_AP_STA);
        MiniIotPort::delayMs(100);   // 等待 WIFI_AP_STA 模式切换稳定（ESP8266 尤其需要）

        WiFi.softAPConfig(IPAddress(192, 168, 101, 1),
                          IPAddress(192, 168, 101, 1),
                          IPAddress(255, 255, 255, 0));

        bool ok = WiFi.softAP(ssid.c_str(), _password.c_str(), 1, 0, 3);
        if (!ok)
        {
            MiniIotPort::delayMs(200);   // 首次失败：留时间给模式切换完成，重试一次
            ok = WiFi.softAP(ssid.c_str(), _password.c_str(), 1, 0, 3);
        }

        if (ok)
        {
            MiniIot_LOG_LN(String(F("[AP] 已开启 SSID=")) + ssid);
            MiniIot_LOG_LN(String(F("[AP] IP=")) + WiFi.softAPIP().toString());
        }
        else
        {
            MiniIot_LOG_LN(String(F("[AP] 开启失败！SSID=")) + ssid +
                           F(", SSID长度=") + String(ssid.length()) +
                           F(", 密码长度=") + String(_password.length()) +
                           F(", 信道=1（WPA2 密码需 >=8 位）"));
        }
    }

    /** 更新并持久化 AP 配置（下次开启热点生效） */
    void update(const String &ssidPrefix, const String &password)
    {
        _ssidPrefix = ssidPrefix;
        _password = password;
        _loaded = true;
        String data = String("{\"ssidPrefix\":\"") + MiniIotUtils::escapeJson(ssidPrefix) +
                      "\",\"passwd\":\"" + MiniIotUtils::escapeJson(password) + "\"}";
        if (!miniIotFs().write(_configPath, data))
        {
            MiniIot_LOG_LN(F("[AP] 配置写入失败"));
        }
    }

    /** 清除已保存的 AP 配置，恢复默认 */
    void clear()
    {
        miniIotFs().remove(_configPath);
        _ssidPrefix = MiniIot_AP_DEFAULT_SSID_PREFIX;
        _password = MiniIot_AP_DEFAULT_PASSWORD;
        _loaded = false;
    }
};

/** 获取 AP 单例（与 WiFi/Admin 一致，函数内静态，零动态分配） */
inline MiniIotAP &miniIotAp()
{
    static MiniIotAP ap;
    return ap;
}

#endif // MiniIot_ENABLE_AP
