#pragma once

/**
 * MiniIotNetwork.h
 * ---------------------------------------------------------------------------
 * 网络抽象接口。核心状态机只认识这个接口，因此 WiFi 与 W5500 完全解耦：
 * 二者可各自独立编译、同时编译、运行时切换，甚至可以替换成任意自定义网络。
 *
 * stream() 返回 Arduino 标准 Client 对象，传输层只依赖 Client，
 * 因此 MQTT 层不需要知道底层是 WiFiClient 还是 EthernetClient。
 */

#include "../MiniIotConfig.h"
#include <Client.h>

class MiniIotNetwork
{
public:
    /** 析构函数 */
    virtual ~MiniIotNetwork() { }

    // 硬件初始化（引脚、SPI、工作模式等）
    /** 初始化模块 */
    virtual bool begin() = 0;

    // 非阻塞连接尝试，返回是否已连通
    /** 发起连接 */
    virtual bool connect() = 0;

    // 当前链路状态
    /** 查询连接状态 */
    virtual bool isConnected() = 0;

    // 用于 MQTT 鉴权的 MAC 地址
    /** 获取 MAC 地址 */
    virtual String macAddress() = 0;

    // 供传输层使用的网络流
    /** 获取网络流对象 */
    virtual Client *stream() = 0;

    // 模块名称，便于日志输出
    /** 获取模块名称 */
    virtual const char *name() const = 0;
};
