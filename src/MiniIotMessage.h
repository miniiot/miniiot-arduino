#pragma once

/**
 * MiniIotMessage.h
 * ---------------------------------------------------------------------------
 * 协议报文解析与分发层。它只认识"主题 + 字符串报文"，
 * 与具体传输无关；MQTT 回调只是把数据转交到这里。
 *
 * 系统服务走"命令注册表"：serviceName -> handler，MQTT 与管理后台共用
 * 同一张表，核心门面不再硬编码 if/else 链，各服务自行注册。
 */

#include "MiniIotConfig.h"
#include <cstring>

// 系统命令注册表容量（嵌入式固定数组，无动态分配）
#ifndef MiniIot_SYS_CMD_MAX
    #define MiniIot_SYS_CMD_MAX 8
#endif

class MiniIotMessage
{
private:
    struct SysCommandEntry
    {
        const char *name;
        JsonObjectCallbackFunction handler;
    };

    /** 获取系统命令注册表（函数内静态数组，避免多编译单元重复定义） */
    static SysCommandEntry *sysCommandTable()
    {
        static SysCommandEntry table[MiniIot_SYS_CMD_MAX];
        return table;
    }

    /** 获取已注册命令数量 */
    static int &sysCommandCount()
    {
        static int count = 0;
        return count;
    }

public:
    // 使用函数内静态变量，避免头文件中的静态成员在多个编译单元重复定义
    /** 获取业务服务回调引用 */
    static JsonObjectCallbackFunction &appCallback()
    {
        static JsonObjectCallbackFunction cb = nullptr;
        return cb;
    }
    /** 注册业务服务回调 */
    static void attachAppCallback(JsonObjectCallbackFunction cb) { appCallback() = cb; }

    /**
     * 注册一个系统命令处理器。
     * name 为 serviceName（如 "miniiot_ota_update"），需为静态字符串（字面量）。
     * 同名重复注册会覆盖；表满返回 false。
     */
    static bool registerSysCommand(const char *name, JsonObjectCallbackFunction handler)
    {
        if (name == nullptr || handler == nullptr) return false;
        SysCommandEntry *table = sysCommandTable();
        for (int i = 0; i < sysCommandCount(); ++i)
        {
            if (strcmp(table[i].name, name) == 0)
            {
                table[i].handler = handler;   // 覆盖同名
                return true;
            }
        }
        if (sysCommandCount() >= MiniIot_SYS_CMD_MAX) return false;
        table[sysCommandCount()].name = name;
        table[sysCommandCount()].handler = handler;
        ++sysCommandCount();
        return true;
    }

    /** 按 serviceName 分发系统命令（MQTT 与管理后台共用的统一入口） */
    static void dispatchSysCommand(JsonObject params)
    {
        const char *name = params["serviceName"].as<const char *>();
        if (name == nullptr)
        {
            MiniIot_LOG_LN(F("[MSG] 系统命令缺少 serviceName"));
            return;
        }
        SysCommandEntry *table = sysCommandTable();
        for (int i = 0; i < sysCommandCount(); ++i)
        {
            if (strcmp(table[i].name, name) == 0)
            {
                table[i].handler(params);
                return;
            }
        }
        // 注册表未命中：仅记录日志，不再回退到旧的单一回调
        MiniIot_LOG_LN(String(F("[MSG] 未注册的系统服务: ")) + name);
    }

    /** 解析并分发下行报文 */
    static void handleMessage(const String &topic, const String &payload)
    {
        MiniIot_LOG_LN(F("[MSG] 收到消息:"));
        MiniIot_LOG(F("[MSG] topic:"));
        MiniIot_LOG_LN(topic);
        MiniIot_LOG(F("[MSG] payload:"));
        MiniIot_LOG_LN(payload);

        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, payload);
        if (error)
        {
            MiniIot_LOG_LN(String(F("[MSG] JSON 解析错误: ")) + error.c_str());
            return;
        }

        JsonObject obj = doc.as<JsonObject>();
        if (obj["id"].isNull() || obj["version"].isNull() ||
            obj["method"].isNull() || obj["params"].isNull())
        {
            MiniIot_LOG_LN(F("[MSG] 缺少必要字段"));
            return;
        }

        if (obj["version"].as<String>() != "1.0")
        {
            MiniIot_LOG_LN(F("[MSG] 协议版本不支持"));
            return;
        }

        String method = obj["method"].as<String>();
        if (method == "service.control.sys")
        {
            dispatchSysCommand(obj["params"].as<JsonObject>());
        }
        else if (method == "service.control")
        {
            if (appCallback() != nullptr) appCallback()(obj["params"].as<JsonObject>());
        }
        else
        {
            MiniIot_LOG_LN(F("[MSG] 未知 method"));
        }
    }

    // PubSubClient 回调适配器
    /** MQTT 回调适配器 */
    static void onMqttMessage(char *topic, byte *payload, unsigned int length)
    {
        String msg;
        msg.reserve(length);
        for (unsigned int i = 0; i < length; i++)
        {
            msg += (char)payload[i];
        }
        handleMessage(String(topic), msg);
    }
};
