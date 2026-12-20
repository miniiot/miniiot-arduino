#pragma once

/**
 * MiniIotAdminWebServer.h
 * 可选模块：本地管理后台。仅在 MiniIot_ENABLE_ADMIN 时编译。
 * WebServer 实现按 MCU 平台选择：
 *   - ESP8266 → ESP8266WebServer（监听 WiFi / AP 的 IP）
 *   - ESP32   → WebServer（监听 WiFi / AP 的 IP）
 *   - STM32   → EthernetWebServer（监听 W5500 的 IP）
 * 各平台只有承载它的那个接口提供管理后台，避免两个 WebServer 库共存时的
 * HTTPMethod / 类名冲突（EthernetWebServer 在 ESP 上会跳过自身 HTTPMethod
 * 定义而依赖平台库，顺序敏感，故 ESP 平台不引入以太网 WebServer）。
 */

#include "../MiniIotConfig.h"
#include "../MiniIotFs.h"
#include "../MiniIotUtils.h"
#include "../MiniIotMessage.h"

#if MiniIot_ENABLE_ADMIN
    #if defined(MiniIot_PLATFORM_ESP8266)
        #include <ESP8266WebServer.h>
        using MiniIotWebServer = ESP8266WebServer;
    #elif defined(MiniIot_PLATFORM_ESP32)
        #include <WebServer.h>
        using MiniIotWebServer = WebServer;
    #elif defined(MiniIot_PLATFORM_STM32)
        #include <EthernetWebServer.h>
        using MiniIotWebServer = EthernetWebServer;
    #endif
#endif

#if MiniIot_ENABLE_ADMIN

/** 获取 Web 服务单例 */
inline MiniIotWebServer &adminServer()
{
    static MiniIotWebServer server(MiniIot_ADMIN_PORT);
    return server;
}

class MiniIotAdminWebServer
{
private:
    static String &configPath()
    {
        static String path = "/adminConfig.json";
        return path;
    }
    static bool &loaded()
    {
        static bool value = false;
        return value;
    }

    /** 获取管理账号引用 */
    static String &usernameRef()
    {
        static String value = MiniIot_ADMIN_DEFAULT_USERNAME;
        return value;
    }
    /** 获取管理密码引用 */
    static String &passwordRef()
    {
        static String value = MiniIot_ADMIN_DEFAULT_PASSWORD;
        return value;
    }

    /** 从文件系统加载管理后台配置 */
    static void loadConfig()
    {
        if (loaded()) return;
        String def = String("{\"username\":\"") + MiniIot_ADMIN_DEFAULT_USERNAME +
                     "\",\"passwd\":\"" + MiniIot_ADMIN_DEFAULT_PASSWORD + "\"}";
        String raw = miniIotFs().read(configPath(), def);

        JsonDocument doc;
        if (deserializeJson(doc, raw))
        {
            MiniIot_LOG_LN(F("[ADMIN] 配置解析失败，使用默认配置"));
            usernameRef() = MiniIot_ADMIN_DEFAULT_USERNAME;
            passwordRef() = MiniIot_ADMIN_DEFAULT_PASSWORD;
            return;
        }

        usernameRef() = doc["username"] | MiniIot_ADMIN_DEFAULT_USERNAME;
        passwordRef() = doc["passwd"] | MiniIot_ADMIN_DEFAULT_PASSWORD;
        loaded() = true;
        MiniIot_LOG_LN(F("[ADMIN] 已加载配置"));
    }

    /** 校验管理后台鉴权信息 */
    static bool auth()
    {
        if (!adminServer().authenticate(usernameRef().c_str(), passwordRef().c_str()))
        {
            adminServer().send(200, "application/json; charset=utf-8",
                               "{\"code\":200,\"data\":[],\"msg\":\"鉴权失败\"}");
            return false;
        }
        return true;
    }

    /** 处理 /info 请求 */
    static void handleInfo()
    {
        MiniIot_LOG_LN(F("[ADMIN] /info"));
        if (!auth()) return;
        adminServer().send(200, "application/json; charset=utf-8",
                           "{\"code\":200,\"data\":{},\"msg\":\"OK\"}");
    }

    /** 处理 /syscmd 请求 */
    static void handleSyscmd()
    {
        MiniIot_LOG_LN(F("[ADMIN] /syscmd"));
        if (!auth()) return;

        String cmd = adminServer().arg("cmdData");
        JsonDocument doc;
        if (deserializeJson(doc, cmd))
        {
            adminServer().send(200, "application/json; charset=utf-8",
                               "{\"code\":400,\"data\":{},\"msg\":\"JSON解析错误\"}");
            return;
        }

        JsonObject obj = doc.as<JsonObject>();
        if (obj["id"].isNull() || obj["version"].isNull() ||
            obj["method"].isNull() || obj["params"].isNull())
        {
            adminServer().send(200, "application/json; charset=utf-8",
                               "{\"code\":400,\"data\":{},\"msg\":\"缺少必要字段\"}");
            return;
        }

        if (obj["version"].as<String>() != "1.0")
        {
            adminServer().send(200, "application/json; charset=utf-8",
                               "{\"code\":400,\"data\":{},\"msg\":\"协议版本不支持\"}");
            return;
        }

        if (obj["method"].as<String>() == "service.control.sys")
        {
            // 与 MQTT 共用系统命令注册表
            MiniIotMessage::dispatchSysCommand(obj["params"].as<JsonObject>());
            adminServer().send(200, "application/json; charset=utf-8",
                               "{\"code\":200,\"data\":{},\"msg\":\"OK\"}");
            return;
        }

        adminServer().send(200, "application/json; charset=utf-8",
                           "{\"code\":400,\"data\":{},\"msg\":\"不支持的服务调用\"}");
    }

    /** 处理未匹配路由 */
    static void handleNotFound()
    {
        adminServer().send(200, "application/json; charset=utf-8",
                           "{\"code\":404,\"data\":[],\"msg\":\"NotFound\"}");
    }

public:
    /** 初始化（系统命令统一走 MiniIotMessage 注册表） */
    void init()
    {
        loadConfig();
        adminServer().on("/info", HTTP_POST, MiniIotAdminWebServer::handleInfo);
        adminServer().on("/syscmd", HTTP_POST, MiniIotAdminWebServer::handleSyscmd);
        adminServer().onNotFound(MiniIotAdminWebServer::handleNotFound);
        adminServer().begin();
        MiniIot_LOG_LN("[ADMIN] 服务已启动，端口: " + String(MiniIot_ADMIN_PORT));
    }

    /** 主循环处理 */
    void loop()
    {
        adminServer().handleClient();
    }

    /** 更新并持久化管理后台账号密码 */
    void update(const String &username, const String &password)
    {
        usernameRef() = username;
        passwordRef() = password;
        loaded() = true;
        String data = String("{\"username\":\"") + MiniIotUtils::escapeJson(username) +
                      "\",\"passwd\":\"" + MiniIotUtils::escapeJson(password) + "\"}";
        if (!miniIotFs().write(configPath(), data))
        {
            MiniIot_LOG_LN(F("[ADMIN] 配置写入失败"));
        }
    }

    /** 清除已保存的管理后台配置，恢复默认 */
    void clear()
    {
        miniIotFs().remove(configPath());
        usernameRef() = MiniIot_ADMIN_DEFAULT_USERNAME;
        passwordRef() = MiniIot_ADMIN_DEFAULT_PASSWORD;
        loaded() = false;
    }
};

/** 获取管理后台单例 */
inline MiniIotAdminWebServer &adminWebServer()
{
    static MiniIotAdminWebServer server;
    return server;
}

#endif // MiniIot_ENABLE_ADMIN
