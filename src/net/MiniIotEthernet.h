#pragma once

/**
 * MiniIotEthernet.h
 * ---------------------------------------------------------------------------
 * W5500 以太网实现。与 MiniIotWifi 平级、互不引用，
 * 两者可同时编译，由 MiniIot.setNetwork() 或 MiniIot_NETWORK_DEFAULT 选择。
 */

#include "../MiniIotConfig.h"
#include "../MiniIotPort.h"
#include "../MiniIotUtils.h"
#include "MiniIotNetwork.h"

#if MiniIot_ENABLE_ETHERNET
    #include <SPI.h>

    // ESP8266 上 ESP8266WiFi 与 Ethernet(W5500) 都定义了以下两个宏，但取值不同：
    //   MAX_SOCK_NUM            WiFi=4 / Ethernet=8
    //   UDP_TX_PACKET_MAX_SIZE  WiFi=8192 / Ethernet=24
    // 同时包含会产生重定义警告，并可能让后包含的库覆盖前一个库的值。
    // 用 push/pop_macro 暂存并隔离，让各自头文件按自身预期解析。
    #pragma push_macro("MAX_SOCK_NUM")
    #undef MAX_SOCK_NUM
    #pragma push_macro("UDP_TX_PACKET_MAX_SIZE")
    #undef UDP_TX_PACKET_MAX_SIZE

    // 与 AdminWebServer 保持同一底层库：STM32+Admin 时它走 EthernetWebServer，
    // 内部硬依赖 Ethernet_Generic；若这里仍用官方 Ethernet，两者同名类会重复定义。
    #if MiniIot_ETH_USE_GENERIC
        #include <Ethernet_Generic.h>
    #else
        #include <Ethernet.h>
        #include <EthernetClient.h>
    #endif

    #pragma pop_macro("UDP_TX_PACKET_MAX_SIZE")
    #pragma pop_macro("MAX_SOCK_NUM")
#endif

#if MiniIot_ENABLE_ETHERNET

class MiniIotEthernet : public MiniIotNetwork
{
private:
    EthernetClient _client;
    String _mac;
    uint32_t _initAt = 0;
    uint32_t _checkAt = 0;

    /** 解析 MAC 地址字符串 */
    static bool parseMac(const String &str, byte out[6])
    {
        if (str.length() < 17) return false;
        for (int i = 0; i < 6; i++)
        {
            String hex = str.substring(i * 3, i * 3 + 2);
            out[i] = (byte)strtol(hex.c_str(), NULL, 16);
        }
        return true;
    }

    /** 查询以太网链路状态 */
    bool linkUp() const
    {
        if (Ethernet.hardwareStatus() == 0) return false;
#if defined(LinkON)
        return Ethernet.linkStatus() == LinkON;
#else
        return Ethernet.linkStatus() == 1;
#endif
    }

    /** 复位 W5500 模块 */
    void resetModule()
    {
        digitalWrite(MiniIot_ETH_RESET_PIN, LOW);
        MiniIotPort::delayMs(200);
        digitalWrite(MiniIot_ETH_RESET_PIN, HIGH);
        MiniIotPort::delayMs(200);
    }

public:
    /** 初始化模块 */
    bool begin() override
    {
        pinMode(MiniIot_ETH_RESET_PIN, OUTPUT);
        Ethernet.init(SS);
        _mac = MiniIotUtils::getMacByChipId();
        return true;
    }

    /** 发起连接 */
    bool connect() override
    {
        if (_initAt == 0)
        {
            _initAt = millis();
            resetModule();

            byte mac[6];
            if (!parseMac(_mac, mac))
            {
                MiniIot_LOG_LN(F("[ETH] MAC 格式错误"));
            }

            MiniIot_LOG_LN(F("[ETH] 初始化 W5500，获取 IP..."));
            if (Ethernet.begin(mac) == 0)
            {
                MiniIot_LOG_LN(F("[ETH] DHCP 失败，使用静态 IP"));
                // 避开 AP 热点的 192.168.101.1，否则两个接口同 IP 会冲突
                IPAddress ip(192, 168, 102, 1);
                IPAddress dns(119, 29, 29, 29);
                Ethernet.begin(mac, ip, dns);
            }
            MiniIot_LOG(F("[ETH] IP="));
            MiniIot_LOG_LN(Ethernet.localIP());
        }

        if (linkUp())
        {
            _initAt = 0;
            return true;
        }

        if (millis() - _checkAt >= MiniIot_ETH_RETRY_MS)
        {
            _checkAt = millis();
            MiniIot_LOG_LN(F("[ETH] 等待链路..."));
            if (millis() - _initAt >= 9000) _initAt = 0;   // 超时重新初始化
        }
        return false;
    }

    /** 查询连接状态 */
    bool isConnected() override
    {
        return linkUp();
    }

    /** 获取 MAC 地址 */
    String macAddress() override
    {
        return _mac;
    }

    /** 获取网络流对象 */
    Client *stream() override
    {
        return &_client;
    }

    /** 获取模块名称 */
    const char *name() const override
    {
        return "W5500";
    }
};

/** 获取 W5500 网络单例 */
inline MiniIotEthernet &ethernetNetwork()
{
    static MiniIotEthernet net;
    return net;
}

#endif // MiniIot_ENABLE_ETHERNET
