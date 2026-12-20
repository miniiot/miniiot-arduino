#pragma once

/**
 * MiniIot.h
 * ---------------------------------------------------------------------------
 * MiniIot 核心门面。
 *
 * 设计要点：
 *  - 只依赖 MiniIotNetwork / MiniIotTransport 抽象接口；
 *  - 状态机中没有任何 WiFi / W5500 / MQTT 的平台条件编译；
 *  - 网络与传输都可在运行时注入 setNetwork() / setTransport()；
 *  - 数据上报可由外部传输接管（AT4G 等），核心不感知其实现。
 */

#include "MiniIotConfig.h"
#include "MiniIotPort.h"
#include "MiniIotFs.h"
#include "MiniIotUtils.h"
#include "MiniIotMessage.h"
#include "net/MiniIotNetwork.h"
#include "transport/MiniIotTransport.h"

#if MiniIot_ENABLE_WIFI
    #include "net/MiniIotWifi.h"
#endif
#if MiniIot_ENABLE_ETHERNET
    #include "net/MiniIotEthernet.h"
#endif
#if MiniIot_ENABLE_MQTT
    #include "transport/MiniIotMqtt.h"
#endif
#if MiniIot_ENABLE_ADMIN
    #include "service/MiniIotAdminWebServer.h"
#endif
#if MiniIot_ENABLE_AP
    #include "service/MiniIotAP.h"
#endif
#if MiniIot_ENABLE_OTA
    #include "service/MiniIotOTA.h"
#endif

class MiniIotClass
{
private:
    MiniIotWorkState _state = MiniIot_WORK_STATE_INIT;
    MiniIotSystemInfo_t _info;

    MiniIotNetwork *_network = nullptr;
    MiniIotTransport *_transport = nullptr;

    StringCallbackFunction _pushCallback = nullptr;

    int _serverErrNum = 0;
    uint32_t _serverConnectAt = 0;

    int _networkErrNum = 0;
    uint32_t _networkConnectAt = 0;

#if MiniIot_ENABLE_OTA
    // OTA 升级请求：回调上下文只置标志、存地址，实际升级延迟到主循环执行
    bool _otaPending = false;
    String _otaUrl;
#endif

    /** 指数退避间隔：base * 2^(errNum-1)，封顶 max，并防止左移溢出 */
    static uint32_t backoffInterval(int errNum, uint32_t base, uint32_t max)
    {
        if (errNum <= 0) return base;
        uint32_t interval = base;
        for (int i = 1; i < errNum; ++i)
        {
            if (interval >= max / 2) return max;
            interval *= 2;
        }
        return interval > max ? max : interval;
    }

    /** 进入网络错误：递增计数，并以当前时刻作为退避起点 */
    void enterNetworkError()
    {
        _networkErrNum++;
        _networkConnectAt = millis();
        _state = MiniIot_WORK_STATE_NETWORK_ERROR;
    }

    /** 进入服务器错误：递增计数，并以当前时刻作为退避起点 */
    void enterServerError()
    {
        _serverErrNum++;
        _serverConnectAt = millis();
        _state = MiniIot_WORK_STATE_SERVER_ERROR;
    }

#if MiniIot_ENABLE_OTA
    /** 登记 OTA 升级请求（仅保存参数，不在回调栈里执行升级） */
    void requestOta(const String &url)
    {
        if (url.length() == 0)
        {
            MiniIot_LOG_LN(F("[OTA] 升级地址为空，忽略"));
            return;
        }
        _otaUrl = url;
        _otaPending = true;
    }

    /** 在主循环中执行挂起的 OTA 升级，脱离 MQTT 回调栈 */
    void processPendingOta()
    {
        if (!_otaPending) return;
        _otaPending = false;                 // 先清标志，避免反复触发
        String url = _otaUrl;
        _otaUrl = "";

        // 升级前断开业务链路：避免升级期间 MQTT 保活/回调与固件写入相互干扰
        if (_transport != nullptr) _transport->disconnect();
        MiniIot_LOG_LN(F("[OTA] 主循环执行升级"));
        MiniIotOTA::updateBin(url);          // 成功会重启；失败则返回
    }
#endif

    /** 打印系统信息到日志 */
    void printSystemInfo()
    {
        MiniIot_LOG_LN();
#if !defined(MiniIot_PLATFORM_STM32) && defined(ARDUINO_BOARD)
        MiniIot_LOG(F("[MiniIot] 开发板: "));
        MiniIot_LOG_LN(ARDUINO_BOARD);
#endif
        MiniIot_LOG_LN(String(F("[MiniIot] RTOS: ")) + String(MiniIot_RTOS ? "是" : "否"));
        MiniIot_LOG_LN("[MiniIot] 库版本: " + String(MiniIot_VERSION));
        MiniIot_LOG_LN("[MiniIot] 程序版本: " + String(MiniIot_APP_VERSION));
        MiniIot_LOG_LN("[MiniIot] 产品ID: " + _info.ProductId);
        MiniIot_LOG_LN("[MiniIot] 设备ID: " + _info.DeviceId);
    }

    // ---------- 系统命令处理器（各自注册到命令注册表，核心不再硬编码分发） ----------
    /** 更新 WiFi 配置 */
    static void onWifiUpdate(JsonObject params)
    {
        MiniIot_LOG_LN(F("[SYSTEM] 更新 WiFi 配置"));
#if MiniIot_ENABLE_WIFI
        wifiNetwork().update(params["serviceParams"]["ssid"].as<String>(),
                             params["serviceParams"]["password"].as<String>());
        // 只保存配置，不立即重启：当前连接继续工作，新配置下次启动生效
        MiniIot_LOG_LN(F("[SYSTEM] WiFi 配置已保存，将在下次重启后生效"));
#else
        (void)params;
        MiniIot_LOG_LN(F("[SYSTEM] 当前固件未编译 WiFi 模块"));
#endif
    }

    /** 请求 OTA 升级（只登记，主循环执行） */
    static void onOtaUpdate(JsonObject params)
    {
        MiniIot_LOG_LN(F("[SYSTEM] OTA 升级"));
#if MiniIot_ENABLE_OTA
        // 只登记请求，升级放到主循环执行，避免在此回调栈里阻塞/重启
        MiniIotClass::instance().requestOta(params["serviceParams"]["url"].as<String>());
#else
        (void)params;
        MiniIot_LOG_LN(F("[SYSTEM] 当前固件未编译 OTA 模块"));
#endif
    }

    /** 更新管理后台账号密码 */
    static void onAdminUpdate(JsonObject params)
    {
        MiniIot_LOG_LN(F("[ADMIN] 更新账号密码"));
#if MiniIot_ENABLE_ADMIN
        adminWebServer().update(params["serviceParams"]["username"].as<String>(),
                                params["serviceParams"]["password"].as<String>());
#else
        (void)params;
        MiniIot_LOG_LN(F("[ADMIN] 当前固件未编译管理后台"));
#endif
    }

    /** 重启设备 */
    static void onReboot(JsonObject)
    {
        MiniIot_LOG_LN(F("[SYSTEM] 重启"));
        MiniIotClass::instance().disconnect();
        MiniIotPort::delayMs(50);
        MiniIotPort::restart();
    }

    /** 向系统命令注册表注册所有内置处理器 */
    static void registerSystemCommands()
    {
        MiniIotMessage::registerSysCommand("miniiot_wifi_update", onWifiUpdate);
        MiniIotMessage::registerSysCommand("miniiot_ota_update",  onOtaUpdate);
        MiniIotMessage::registerSysCommand("miniiot_admin_update", onAdminUpdate);
        MiniIotMessage::registerSysCommand("miniiot_reboot",      onReboot);
    }

    /** 解析默认网络实现 */
    MiniIotNetwork *resolveDefaultNetwork()
    {
#if MiniIot_NETWORK_DEFAULT == MiniIot_NET_WIFI && MiniIot_ENABLE_WIFI
        return &wifiNetwork();
#elif MiniIot_NETWORK_DEFAULT == MiniIot_NET_ETHERNET && MiniIot_ENABLE_ETHERNET
        return &ethernetNetwork();
#else
        return nullptr;   // 自定义传输（AT4G 等）不需要本地网络
#endif
    }

    /** 解析默认传输实现 */
    MiniIotTransport *resolveDefaultTransport()
    {
#if MiniIot_ENABLE_MQTT
        return &mqttTransport();
#else
        return nullptr;
#endif
    }

    /** 初始化可选服务模块 */
    void initServices()
    {
#if MiniIot_ENABLE_AP
        miniIotAp().begin(_info.DeviceId);   // 持久单例：加载配置并开启热点
#endif
#if MiniIot_ENABLE_ADMIN
        adminWebServer().init();   // 系统命令统一走注册表，无需再传单一回调
#endif
    }

    /** 启动核心状态机 */
    void start(MiniIotNetwork *net, MiniIotTransport *transport)
    {
        printSystemInfo();

        _network = (net != nullptr) ? net : resolveDefaultNetwork();
        _transport = (transport != nullptr) ? transport : resolveDefaultTransport();

        registerSystemCommands();   // 注册内置系统命令处理器到统一注册表

        if (_network != nullptr) _network->begin();
        if (_transport != nullptr)
        {
            _transport->setStream(_network != nullptr ? _network->stream() : nullptr);
            _transport->begin(&_info);
        }

        initServices();

    }

    /** 构造上报报文字串 */
    String buildPayload(const char *method, const String &params)
    {
        // 不使用 std::stringstream：在 STM32 等小容量 MCU 上 C++ 流会引入
        // locale/iostream 运行时，额外占用约 100KB Flash。
        String payload;
        payload.reserve(128 + params.length() + _info.ProductId.length() + _info.DeviceId.length());
        payload += F("{\"id\":\"");
        payload += MiniIotUtils::randomString(32);
        payload += F("\",\"version\":\"1.0\",\"method\":\"");
        payload += method;
        payload += F("\",\"sys\":{\"ack\":0,\"product\":\"");
        payload += _info.ProductId;
        payload += F("\",\"device\":\"");
        payload += _info.DeviceId;
        payload += F("\"},\"params\":");
        payload += params;
        payload += F("}");
        return payload;
    }

    /** 将报文投递到传输层 */
    void deliver(const String &topic, const String &payload)
    {
        if (_pushCallback != nullptr)
        {
            _pushCallback(topic, payload);   // 数据由外部传输接管
            return;
        }
        if (_transport != nullptr) _transport->publish(topic, payload);
    }

public:
    /** 获取单例实例 */
    static MiniIotClass &instance()
    {
        static MiniIotClass obj;
        return obj;
    }

    // 产品密钥认证（设备不存在时平台自动注册）
    /** 初始化并启动 MiniIot（产品密钥认证） */
    void begin(const String &productId, const String &secret,
               MiniIotNetwork *net = nullptr, MiniIotTransport *transport = nullptr)
    {
        String deviceId = "A" + MiniIotUtils::ESPsha1(MiniIotUtils::chipId()).substring(0, 9);
        _info.ProductId = productId;
        _info.DeviceId = deviceId;
        _info.Secret = secret;
        _info.SecretType = "1";
        _info.BinInfo = "{\"MiniIot_Version\":\"" + String(MiniIot_VERSION) +
                        "\",\"App_Version\":\"" + String(MiniIot_APP_VERSION) + "\"}";
        _info.Mac = MiniIotUtils::getMacByChipId();
        start(net, transport);
    }

    // 设备密钥认证（需先在平台添加设备）
    /** 初始化并启动 MiniIot（设备密钥认证） */
    void begin(const String &productId, const String &deviceId, const String &secret,
               MiniIotNetwork *net = nullptr, MiniIotTransport *transport = nullptr)
    {
        _info.ProductId = productId;
        _info.DeviceId = deviceId;
        _info.Secret = secret;
        _info.SecretType = "2";
        _info.BinInfo = "{\"MiniIot_Version\":\"" + String(MiniIot_VERSION) +
                        "\",\"App_Version\":\"" + String(MiniIot_APP_VERSION) + "\"}";
        _info.Mac = MiniIotUtils::getMacByChipId();
        start(net, transport);
    }

    // 运行时替换网络 / 传输（解耦的核心 API）
    /** 运行时切换网络实现 */
    void setNetwork(MiniIotNetwork *net)
    {
        if (_transport != nullptr) _transport->disconnect();   // 切换网络前断开旧链路
        _network = net;
        if (_network != nullptr) _network->begin();
        if (_transport != nullptr)
            _transport->setStream(_network != nullptr ? _network->stream() : nullptr);
        // 新链路从头计算退避，避免沿用旧网络的错误计数
        _networkErrNum = 0;
        _serverErrNum = 0;
        _state = MiniIot_WORK_STATE_NETWORK_CONNECTING;
    }

    /** 运行时切换传输实现 */
    void setTransport(MiniIotTransport *transport)
    {
        _transport = transport;
        if (_transport != nullptr)
        {
            _transport->setStream(_network != nullptr ? _network->stream() : nullptr);
            _transport->begin(&_info);
        }
        _serverErrNum = 0;   // 新传输从头计算服务器退避
        _serverConnectAt = millis();
        _state = MiniIot_WORK_STATE_SERVER_CONNECTING;
    }

    /** 获取当前网络实现 */
    MiniIotNetwork *network() const { return _network; }
    /** 获取当前传输实现 */
    MiniIotTransport *transport() const { return _transport; }

    /** 获取系统信息结构体 */
    MiniIotSystemInfo_t *getSystemInfo() { return &_info; }

    /** 绑定对象或注册回调 */
    void attach(JsonObjectCallbackFunction callback)
    {
        MiniIotMessage::attachAppCallback(callback);
    }

    /** 注册外部数据上报接管回调 */
    void attachDataPushService(StringCallbackFunction callback)
    {
        _pushCallback = callback;
    }

    /** 注销外部数据上报接管回调 */
    void deregisterDataPushService()
    {
        _pushCallback = nullptr;
    }

    // 外部传输收到下行消息时调用
    /** 外部传输收到下行消息时调用 */
    void dataPull(const String &topic, const String &data)
    {
        MiniIotMessage::handleMessage(topic, data);
    }

    /** 断开连接 */
    void disconnect()
    {
        if (_transport != nullptr) _transport->disconnect();
    }

    /** 判断是否处于工作状态 */
    bool running() const
    {
        return _state == MiniIot_WORK_STATE_WORKING;
    }

    // 恢复出厂设置（只在 RESET 时格式化文件系统）
    /** 恢复出厂设置并重启 */
    void RESET()
    {
        miniIotFs().begin();
        miniIotFs().format();
        miniIotFs().end();
        MiniIot_LOG_LN(F("[SYSTEM] 已恢复出厂设置，重启"));
        MiniIotPort::restart();
    }

    // 协作式延时：等待期间无条件驱动状态机（含重连退避），并维持心跳与管理服务
    /** 协作式延时（期间维持心跳与服务） */
    void delay(unsigned long ms)
    {
        uint32_t start = millis();
        while (millis() - start < ms)
        {
            loop();   // 不能在仅 WORKING 时才调用，否则断线/退避期间状态机会被冻结
            MiniIotPort::yield();
        }
    }

    // ---------- 数据上报 ----------
    /** 上报属性数据 */
    void propertyPost(const String &name, int value)      { propertyPost(name, String(value)); }
    /** 上报属性数据 */
    void propertyPost(const String &name, float value)    { propertyPost(name, String(value)); }
    /** 上报属性数据 */
    void propertyPost(const String &name, bool value)     { propertyPost(name, String(value)); }

    /** 上报属性数据 */
    void propertyPost(const String &name, const String &value)
    {
        String params = "{\"" + MiniIotUtils::escapeJson(name) + "\":{\"value\":\"" +
                        MiniIotUtils::escapeJson(value) + "\"}}";
        deliver("sys/" + _info.ProductId + "/" + _info.DeviceId + "/property",
                buildPayload("property.post", params));
    }

    /** 上报属性数据 */
    void propertyPost(const String &name, const char *value)
    {
        propertyPost(name, String(value));
    }

    // 批量属性上报：ArduinoJson 7 JsonObject
    /** 上报属性数据 */
    void propertyPost(JsonObject dataObj)
    {
        String params = "{";
        bool first = true;
        for (JsonPair kv : dataObj)
        {
            if (!first) params += ",";
            first = false;
            String key = MiniIotUtils::escapeJson(String(kv.key().c_str()));
            String value = MiniIotUtils::escapeJson(kv.value().as<String>());
            params += "\"" + key + "\":{\"value\":\"" + value + "\"}";
        }
        params += "}";
        deliver("sys/" + _info.ProductId + "/" + _info.DeviceId + "/property",
                buildPayload("property.post", params));
    }

    // 原样上报已经组装好的 params（跨 ArduinoJson 版本 / 特殊结构时使用）
    /** 上报原始属性报文 */
    void propertyPostRaw(const String &paramsJson)
    {
        deliver("sys/" + _info.ProductId + "/" + _info.DeviceId + "/property",
                buildPayload("property.post", paramsJson));
    }

    /** 上报事件数据 */
    void eventPost(const String &eventName, JsonObject eventData)
    {
        String data;
        serializeJson(eventData, data);
        String params = "{\"" + MiniIotUtils::escapeJson(eventName) + "\":" + data + "}";
        deliver("sys/" + _info.ProductId + "/" + _info.DeviceId + "/event",
                buildPayload("event.post", params));
    }

    // ---------- 主循环 ----------
    /** 主循环处理 */
    void loop()
    {
#if MiniIot_ENABLE_ADMIN
        adminWebServer().loop();
#endif
#if MiniIot_ENABLE_OTA
        processPendingOta();   // 在主循环（而非回调栈）执行挂起的 OTA 升级
#endif
        if (_pushCallback != nullptr) return;   // 数据上报由外部传输接管

        switch (_state)
        {
        case MiniIot_WORK_STATE_INIT:
            _state = MiniIot_WORK_STATE_NETWORK_CONNECTING;
            break;

        case MiniIot_WORK_STATE_NETWORK_CONNECTING:
            if (_network == nullptr || _network->connect())
            {
                if (_network != nullptr)
                {
                    String mac = _network->macAddress();
                    if (mac.length() > 0) _info.Mac = mac;
                }
                // 链路恢复：清空两级退避，服务器立即开始连接
                _networkErrNum = 0;
                _serverErrNum = 0;
                _state = MiniIot_WORK_STATE_SERVER_CONNECTING;
            }
            else
            {
                enterNetworkError();
            }
            break;

        case MiniIot_WORK_STATE_SERVER_CONNECTING:
            if (_transport == nullptr || _transport->connect())
            {
                _serverErrNum = 0;
                _state = MiniIot_WORK_STATE_WORKING;
            }
            else
            {
                enterServerError();
            }
            break;

        case MiniIot_WORK_STATE_WORKING:
            if (_transport != nullptr)
            {
                _transport->loop();
                if (!_transport->connected())
                {
                    if (_network != nullptr && !_network->isConnected())
                    {
                        enterNetworkError();   // 网络先断，进入网络级退避
                    }
                    else
                    {
                        enterServerError();    // 仅服务端断开，进入服务器级退避
                    }
                }
            }
            break;

        case MiniIot_WORK_STATE_SERVER_ERROR:
            // 若网络已断，优先退回网络级恢复，而不是反复重试服务器
            if (_network != nullptr && !_network->isConnected())
            {
                enterNetworkError();
                break;
            }
            // 按递增次数计算的指数退避；连接成功后 _serverErrNum 归零会自动降回基准
            if (millis() - _serverConnectAt >= backoffInterval(
                    _serverErrNum, MiniIot_SERVER_RECONNECT_BASE_MS,
                    MiniIot_SERVER_RECONNECT_MAX_MS))
            {
                _state = MiniIot_WORK_STATE_SERVER_CONNECTING;
            }
            break;

        case MiniIot_WORK_STATE_NETWORK_ERROR:
            // 网络级退避，避免每次 loop 都重新 WiFi.begin() / 复位 W5500 造成忙等
            if (millis() - _networkConnectAt >= backoffInterval(
                    _networkErrNum, MiniIot_NETWORK_RECONNECT_BASE_MS,
                    MiniIot_NETWORK_RECONNECT_MAX_MS))
            {
                _state = MiniIot_WORK_STATE_NETWORK_CONNECTING;
            }
            break;

        default:
            break;
        }
    }
};

// 全局单例（与 Arduino 的 Serial 用法一致）
/** 获取 MiniIot 全局单例 */
inline MiniIotClass &miniIotInstance()
{
    return MiniIotClass::instance();
}
#define MiniIot (miniIotInstance())
