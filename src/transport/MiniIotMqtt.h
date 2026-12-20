#pragma once

/**
 * MiniIotMqtt.h
 * ---------------------------------------------------------------------------
 * 基于 PubSubClient 的 MQTT 传输实现。
 * 通过 MiniIotStreamProxy 只依赖 Arduino Client，不再直接 include
 * ESP8266WiFi.h / WiFi.h / Ethernet.h，从而与网络模块彻底解耦。
 */

#include "../MiniIotConfig.h"
#include "../MiniIotUtils.h"
#include "../MiniIotMessage.h"
#include "MiniIotTransport.h"
#include "MiniIotHttp.h"

#include <Client.h>
#include <PubSubClient.h>

#if MiniIot_ENABLE_MQTT

/**
 * Client 代理：把 PubSubClient 的调用转发给运行时注入的 Client。
 * 这样 MQTT 对象可以在构造时创建，而网络客户端可在 begin() 时才确定。
 */
class MiniIotStreamProxy : public Client
{
private:
    Client *_target = nullptr;

private:
    /**
     * 补偿底层 Client::write 的返回值异常。
     * Ethernet_Generic 2.8.1 的 EthernetClient::write() 在数据完整写入后，
     * 函数末尾仍无条件 setWriteError() 并返回 0（见其 EthernetClient_Impl.h）。
     * PubSubClient::write() 要求返回值精确等于请求字节数（rc == hlen+length），
     * 收到 0 即判定 publish/subscribe 失败，于是出现"数据到了却报失败"的误报。
     * 补救：底层返回 0 但连接仍存活时，视为已写入全部字节。
     * 该补偿仅在 Ethernet_Generic 场景编译，官方 Ethernet / WiFiClient 不受影响。
     */
    size_t compensateWrite(size_t written, size_t size)
    {
#if MiniIot_ETH_USE_GENERIC
        if (written == 0 && size > 0 && _target != nullptr && _target->connected())
            return size;
#else
        (void)size;
#endif
        return written;
    }

public:
    /** 绑定对象或注册回调 */
    void attach(Client *target) { _target = target; }

    /** 发起连接 */
    int connect(IPAddress ip, uint16_t port) override
    {
        return _target ? _target->connect(ip, port) : 0;
    }
    /** 发起连接 */
    int connect(const char *host, uint16_t port) override
    {
        return _target ? _target->connect(host, port) : 0;
    }
    /** 向网络流写入数据 */
    size_t write(uint8_t b) override
    {
        return compensateWrite(_target ? _target->write(b) : 0, 1);
    }
    /** 向网络流写入数据 */
    size_t write(const uint8_t *buf, size_t size) override
    {
        return compensateWrite(_target ? _target->write(buf, size) : 0, size);
    }
    /** 获取可读字节数 */
    int available() override
    {
        return _target ? _target->available() : 0;
    }
    /** 读取数据 */
    int read() override
    {
        return _target ? _target->read() : -1;
    }
    /** 读取数据 */
    int read(uint8_t *buf, size_t size) override
    {
        return _target ? _target->read(buf, size) : 0;
    }
    /** 预览下一个字节 */
    int peek() override
    {
        return _target ? _target->peek() : -1;
    }
    /** 刷新发送缓冲区 */
    void flush() override
    {
        if (_target) _target->flush();
    }
    /** 关闭连接 */
    void stop() override
    {
        if (_target) _target->stop();
    }
    /** 查询连接状态 */
    uint8_t connected() override
    {
        return _target ? _target->connected() : 0;
    }
    /** 判断代理是否已绑定目标 */
    operator bool() override
    {
        return connected() != 0;
    }
};

class MiniIotMqttTransport : public MiniIotTransport
{
private:
    MiniIotSystemInfo_t *_info = nullptr;
    MiniIotStreamProxy _proxy;
    PubSubClient _mqtt;

    /** 解析服务器时间与随机数 */
    static bool parseDateTime(const String &html, String &out)
    {
        JsonDocument doc;
        if (deserializeJson(doc, html))
        {
            MiniIot_LOG_LN(F("[MQTT] 时间解析错误"));
            return false;
        }
        JsonObject obj = doc.as<JsonObject>();
        if (obj["date_time"].isNull() || obj["rand"].isNull())
        {
            MiniIot_LOG_LN(F("[MQTT] 时间响应缺少必要字段"));
            return false;
        }
        out = obj["date_time"].as<String>() + ";" + obj["rand"].as<String>();
        MiniIot_LOG(F("[MQTT] 服务器时间: "));
        MiniIot_LOG_LN(out);
        return true;
    }

    /** 将 MQTT 状态码转换为中文描述 */
    static String errorMsg(int state)
    {
        switch (state)
        {
            case -4: return F("服务器在保持活动时间内没有响应");
            case -3: return F("网络连接中断");
            case -2: return F("网络连接失败");
            case -1: return F("客户端已断开");
            case  0: return F("已连接");
            case  1: return F("服务器不支持请求的 MQTT 版本");
            case  2: return F("服务器拒绝客户端标识符");
            case  3: return F("服务器无法接受连接");
            case  4: return F("用户名/密码被拒绝");
            case  5: return F("客户端无权连接");
            default: return "未知错误[" + String(state) + "]";
        }
    }

    /** 订阅设备服务主题 */
    void subscribe()
    {
        String topic = "sys/" + _info->ProductId + "/" + _info->DeviceId + "/service";
        if (_mqtt.subscribe(topic.c_str()))
        {
            MiniIot_LOG_LN("[MQTT] 订阅成功: " + topic);
        }
        else
        {
            MiniIot_LOG_LN("[MQTT] 订阅失败: " + topic);
        }
    }

public:
    /** 构造函数：初始化 MQTT 客户端 */
    MiniIotMqttTransport() : _mqtt(_proxy) { }

    /** 绑定系统信息 */
    void begin(MiniIotSystemInfo_t *info) override
    {
        _info = info;
    }

    /** 绑定底层网络流 */
    void setStream(Client *stream) override
    {
        _proxy.attach(stream);
    }

    /** 发起连接 */
    bool connect() override
    {
        if (_info == nullptr) return false;

#if MiniIot_MQTT_HOST_AS_IP
        String host = MiniIot_MQTT_HOST;
#else
        String host = _info->ProductId + "." + MiniIot_MQTT_HOST;
#endif
        MiniIot_LOG(F("[MQTT] HOST:"));
        MiniIot_LOG_LN(host);

        _mqtt.setBufferSize(512);
        _mqtt.setKeepAlive(MiniIot_MQTT_KEEPALIVE);
        _mqtt.setServer(host.c_str(), MiniIot_MQTT_PORT);
        _mqtt.setCallback(MiniIotMessage::onMqttMessage);

        String html;
        if (!MiniIotHttp::get(MiniIot_HTTP_HOST, MiniIot_HTTP_PORT,
                              "/miniiot/device/common/date_time", _proxy, html))
        {
            return false;
        }

        String datetime;
        if (!parseDateTime(html, datetime)) return false;

        String clientId = _info->ProductId + "_" + _info->DeviceId;
        String user = _info->ProductId + ";" + _info->DeviceId + ";" + _info->Mac + ";" +
                      _info->SecretType + ";1;" + datetime + ";" + _info->BinInfo;
        String password = MiniIotUtils::ESPsha1(user + ";" + MiniIot_MQTT_SALT + ";" + _info->Secret);

        MiniIot_LOG_LN(F("[MQTT] 连接中..."));
        if (_mqtt.connect(clientId.c_str(), user.c_str(), password.c_str()))
        {
            MiniIot_LOG_LN(F("[MQTT] 连接成功"));
            subscribe();
            return true;
        }

        MiniIot_LOG(F("[MQTT] 连接失败: "));
        MiniIot_LOG_LN(errorMsg(_mqtt.state()));
        return false;
    }

    /** 查询连接状态 */
    bool connected() override
    {
        if (!_mqtt.connected())
        {
            MiniIot_LOG_LN("[MQTT] 连接断开: " + errorMsg(_mqtt.state()));
            return false;
        }
        return true;
    }

    /** 主循环处理 */
    void loop() override
    {
        _mqtt.loop();
    }

    /** 断开连接 */
    void disconnect() override
    {
        _mqtt.disconnect();
    }

    /** 发布/上报数据 */
    bool publish(const String &topic, const String &payload) override
    {
        MiniIot_LOG_LN(F("[MQTT] 数据上报:"));
        MiniIot_LOG(F("[MQTT] topic:"));
        MiniIot_LOG_LN(topic);
        MiniIot_LOG(F("[MQTT] payload:"));
        MiniIot_LOG_LN(payload);
        bool ok = _mqtt.publish(topic.c_str(), payload.c_str());
        MiniIot_LOG_LN(ok ? F("[MQTT] 上报成功") : F("[MQTT] 上报失败"));
        return ok;
    }

    /** 获取状态 */
    int state() override
    {
        return _mqtt.state();
    }
};

/** 获取 MQTT 传输单例 */
inline MiniIotMqttTransport &mqttTransport()
{
    static MiniIotMqttTransport transport;
    return transport;
}

#endif // MiniIot_ENABLE_MQTT
