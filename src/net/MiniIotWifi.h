#pragma once

/**
 * MiniIotWifi.h
 * ---------------------------------------------------------------------------
 * WiFi 网络实现（ESP8266 / ESP32）。
 * 只依赖 MiniIotNetwork 接口 + MiniIotFs 抽象，与 MQTT、W5500 无任何耦合。
 */

#include "../MiniIotConfig.h"
#include "../MiniIotFs.h"
#include "../MiniIotUtils.h"
#include "MiniIotNetwork.h"

#if MiniIot_ENABLE_WIFI
    #if defined(MiniIot_PLATFORM_ESP8266)
        #include <ESP8266WiFi.h>
    #elif defined(MiniIot_PLATFORM_ESP32)
        #include <WiFi.h>
    #endif
#endif

#if MiniIot_ENABLE_WIFI

class MiniIotWifi : public MiniIotNetwork
{
private:
    WiFiClient _client;
    String _configPath = "/wifiConfig.json";
    String _ssid;
    String _password;
    bool _loaded = false;
    uint32_t _connectStart = 0;
    uint32_t _tick = 0;

    /** 从文件系统加载 WiFi 配置 */
    void loadConfig()
    {
        String def = String("{\"ssid\":\"") + MiniIot_WIFI_DEFAULT_SSID +
                     "\",\"passwd\":\"" + MiniIot_WIFI_DEFAULT_PASSWORD + "\"}";
        String raw = miniIotFs().read(_configPath, def);

        JsonDocument doc;
        if (deserializeJson(doc, raw))
        {
            MiniIot_LOG_LN(F("[WIFI] 配置解析失败，使用默认配置"));
            _ssid = MiniIot_WIFI_DEFAULT_SSID;
            _password = MiniIot_WIFI_DEFAULT_PASSWORD;
            return;
        }

        _ssid = doc["ssid"] | MiniIot_WIFI_DEFAULT_SSID;
        _password = doc["passwd"] | MiniIot_WIFI_DEFAULT_PASSWORD;
        _loaded = true;
        MiniIot_LOG(F("[WIFI] 已加载配置 SSID="));
        MiniIot_LOG_LN(_ssid);
    }

public:
    /** 初始化模块 */
    bool begin() override
    {
#if MiniIot_ENABLE_AP
        // AP 启用时必须保持 AP+STA 共存：切到 WiFi 不能降级为纯 STA，
        // 否则 setNetwork(&wifiNetwork()) 会把配网热点一起关掉。
        // AP 的 softAP 参数由 miniIotAp().begin() 设置，切换模式不会清除；
        // 若当前已是 AP_STA 则不重复设置，避免 ESP8266 重置 softAP 造成热点闪断。
        if (WiFi.getMode() != WIFI_AP_STA)
            WiFi.mode(WIFI_AP_STA);
#else
        WiFi.mode(WIFI_STA);
#endif
        return true;
    }

    /** 发起连接 */
    bool connect() override
    {
        if (_connectStart == 0)
        {
            _connectStart = millis();
            if (!_loaded) loadConfig();
            WiFi.begin(_ssid.c_str(), _password.c_str());
            MiniIot_LOG(F("[WIFI] SSID="));
            MiniIot_LOG(_ssid);
            MiniIot_LOG(F(",连接中 ."));
        }

        if (WiFi.status() == WL_CONNECTED)
        {
            _connectStart = 0;
            MiniIot_LOG_LN();
            MiniIot_LOG(F("[WIFI] 连接成功 IP="));
            MiniIot_LOG_LN(WiFi.localIP());
            return true;
        }

        if (millis() - _tick >= 1000)
        {
            _tick = millis();
            MiniIot_LOG(".");
        }

        if (millis() - _connectStart >= MiniIot_WIFI_CONNECT_TIMEOUT_MS)
        {
            _connectStart = 0;
            MiniIot_LOG_LN(F(" 超时，重试"));
        }
        return false;
    }

    /** 查询连接状态 */
    bool isConnected() override
    {
        return WiFi.status() == WL_CONNECTED;
    }

    /** 获取 MAC 地址 */
    String macAddress() override
    {
        return WiFi.macAddress();
    }

    /** 获取网络流对象 */
    Client *stream() override
    {
        return &_client;
    }

    /** 获取模块名称 */
    const char *name() const override
    {
        return "WiFi";
    }

    // 更新并持久化 WiFi 配置（供系统服务调用）
    /** 更新并持久化 WiFi 配置 */
    void update(const String &ssid, const String &password)
    {
        _ssid = ssid;
        _password = password;
        _loaded = true;
        String data = String("{\"ssid\":\"") + MiniIotUtils::escapeJson(ssid) +
                      "\",\"passwd\":\"" + MiniIotUtils::escapeJson(password) + "\"}";
        if (!miniIotFs().write(_configPath, data))
        {
            MiniIot_LOG_LN(F("[WIFI] 配置写入失败"));
        }
    }

    /** 清除已保存的 WiFi 配置 */
    void clear()
    {
        miniIotFs().remove(_configPath);
        _loaded = false;
    }
};

/** 获取 WiFi 网络单例 */
inline MiniIotWifi &wifiNetwork()
{
    static MiniIotWifi net;
    return net;
}

#endif // MiniIot_ENABLE_WIFI
