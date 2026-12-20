#pragma once

/**
 * MiniIotTransport.h
 * ---------------------------------------------------------------------------
 * 传输抽象接口。核心只通过它完成连接/保活/上报，
 * 因此 MQTT(PubSubClient)、AT4G、LoRa、串口等传输可以任意替换。
 */

#include "../MiniIotConfig.h"
#include <Client.h>

class MiniIotTransport
{
public:
    /** 析构函数 */
    virtual ~MiniIotTransport() { }

    // 绑定系统信息（产品ID/设备ID/秘钥/MAC/固件信息）
    /** 绑定系统信息 */
    virtual void begin(MiniIotSystemInfo_t *info) = 0;

    // 可选：绑定底层网络流。MQTT 类传输使用；AT 串口类传输可忽略。
    /** 绑定底层网络流 */
    virtual void setStream(Client *stream) { (void)stream; }

    /** 发起连接 */
    virtual bool connect() = 0;
    /** 查询连接状态 */
    virtual bool connected() = 0;
    /** 主循环处理 */
    virtual void loop() = 0;
    /** 断开连接 */
    virtual void disconnect() = 0;
    /** 发布/上报数据 */
    virtual bool publish(const String &topic, const String &payload) = 0;
    /** 获取状态 */
    virtual int state() = 0;
};
