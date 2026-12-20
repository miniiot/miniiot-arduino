#pragma once

/**
 * At4gTransport.h
 * ---------------------------------------------------------------------------
 * 自定义传输示例：通过串口 AT 指令让 大夏龙雀4G 模块连接 MiniIot。
 *
 * 它只实现 MiniIotTransport 接口，核心库不需要任何修改；
 * 编译时使用 #define MiniIot_ENABLE_MQTT 0 关闭内置 MQTT 即可彻底解耦。
 *
 * 日志开关（两级控制）：
 *   1) 编译期：#define MiniIot_AT4G_DEBUG 1 / 0
 *      未定义时默认跟随核心库的 MiniIot_DEBUG；设为 0 时日志代码不参与编译。
 *   2) 运行时：at4g.setDebug(true / false)，可随时开关，无需重新烧录。
 *   日志输出到 MiniIot_DEBUG_SERIAL（默认 Serial）。
 *   注意：含鉴权凭据的 AT+MCONFIG 命令会自动脱敏，不会打印密码。
 */

#include <MiniIot.h>

// 编译期日志开关：默认跟随核心库 MiniIot_DEBUG
#ifndef MiniIot_AT4G_DEBUG
    #if MiniIot_DEBUG
        #define MiniIot_AT4G_DEBUG 1
    #else
        #define MiniIot_AT4G_DEBUG 0
    #endif
#endif

class At4gTransport : public MiniIotTransport
{
private:
    Stream *_at;
    MiniIotSystemInfo_t *_info = nullptr;
    bool _connected = false;
    bool _debug = (MiniIot_AT4G_DEBUG != 0);   // 运行时日志开关

    String _topic;
    String _buffer;
    int _remain = 0;

    /** 输出日志（编译期 + 运行时双重开关） */
    void _log(const char *tag, const String &msg)
    {
#if MiniIot_AT4G_DEBUG
        if (!_debug) return;
        MiniIot_DEBUG_SERIAL.print(F("[AT4G]["));
        MiniIot_DEBUG_SERIAL.print(tag);
        MiniIot_DEBUG_SERIAL.print(F("] "));
        MiniIot_DEBUG_SERIAL.println(msg);
#else
        (void)tag;
        (void)msg;
#endif
    }

    /** 对含鉴权凭据的命令脱敏后再输出 */
    String _safeCmd(const String &cmd)
    {
        if (cmd.startsWith(F("AT+MCONFIG"))) return String(F("AT+MCONFIG=***(凭据已隐藏)"));
        if (cmd.startsWith(F("AT$")) && cmd.length() > 80) return cmd.substring(0, 80) + F("...(已截断)");
        return cmd;
    }

    /** 发送 AT 指令并等待关键字（带日志） */
    bool sendCmd(const String &cmd, const String &keyword, uint32_t timeout)
    {
        _log("TX", _safeCmd(cmd));
        _at->flush();
        _at->println(cmd);
        uint32_t start = millis();
        while (millis() - start < timeout)
        {
            MiniIotPort::delayMs(10);
            while (_at->available())
            {
                String line = _at->readStringUntil('\n');
                line.trim();
                if (line.length()) _log("RX", line);
                if (keyword.length() == 0 || line.indexOf(keyword) >= 0)
                {
                    _log("OK", String(F("命中: ")) + (keyword.length() ? keyword : String(F("(任意响应)"))));
                    return true;
                }
            }
        }
        _log("FAIL", String(F("超时, 等待: ")) + (keyword.length() ? keyword : String(F("(任意响应)"))));
        return false;
    }

    /** HTTP GET 时间接口（带日志） */
    bool httpGet(const String &url, const String &port, String &out)
    {
        _log("HTTP", String(F("GET ")) + url + F(":") + port);
        if (!sendCmd("AT$HTTPOPEN", "OK", 2000)) return false;
        if (!sendCmd("AT$HTTPPARA=" + url + "," + port, "OK", 2000)) return false;
        if (!sendCmd("AT$HTTPACTION=0", "OK", 2000)) return false;

        _at->flush();
        _at->println("AT$HTTPACTION=0");
        String html;
        uint32_t start = millis();
        while (millis() - start < 2500)
        {
            MiniIotPort::delayMs(10);
            if (_at->available())
            {
                html = _at->readString();
                int b = html.indexOf('{');
                int e = html.lastIndexOf('}');
                if (b < 0 || e <= b)
                {
                    _log("HTTP", String(F("响应中未找到 JSON, 长度=")) + String(html.length()));
                    return false;
                }
                out = html.substring(b, e + 1);
                _log("HTTP", String(F("响应 JSON 长度=")) + String(out.length()));
                sendCmd("AT$HTTPCLOSE", "OK", 2000);
                return true;
            }
        }
        _log("HTTP", F("读取响应超时"));
        return false;
    }

    /** 解析服务器时间与随机数（带日志） */
    bool parseDateTime(const String &html, String &out)
    {
        JsonDocument doc;
        if (deserializeJson(doc, html))
        {
            _log("TIME", F("JSON 解析失败"));
            return false;
        }
        out = doc["date_time"].as<String>() + ";" + doc["rand"].as<String>();
        _log("TIME", out.length() > 1 ? String(F("解析成功")) : String(F("解析结果为空")));
        return out.length() > 1;
    }

public:
    /** 构造函数：绑定 AT 串口 */
    explicit At4gTransport(Stream *serial) : _at(serial) { }

    /** 设置日志开关（运行时） */
    void setDebug(bool enable) { _debug = enable; }

    /** 查询日志开关状态 */
    bool debug() const { return _debug; }

    /** 绑定系统信息 */
    void begin(MiniIotSystemInfo_t *info) override
    {
        _info = info;
    }

    /** 连接 4G 模块并完成 MQTT 鉴权订阅（带日志） */
    bool connect() override
    {
        if (_info == nullptr)
        {
            _log("CONN", F("系统信息为空"));
            return false;
        }
        _log("CONN", F("开始连接 4G 模块"));

        sendCmd("AT+RESET\r\n", "OK", 1500);
        MiniIotPort::delayMs(2000);
        sendCmd("ATE0\r\n", "OK", 1500);
        sendCmd("AT+NETOPEN\r\n", "NETOPEN:SUCCESS", 3000);

        String html;
        String url = String("http://") + MiniIot_HTTP_HOST + "/miniiot/device/common/date_time";
        if (!httpGet(url, String(MiniIot_HTTP_PORT), html))
        {
            _log("CONN", F("获取服务器时间失败"));
            return false;
        }

        String datetime;
        if (!parseDateTime(html, datetime))
        {
            _log("CONN", F("解析服务器时间失败"));
            return false;
        }

#if MiniIot_MQTT_HOST_AS_IP
        String host = MiniIot_MQTT_HOST;
#else
        String host = _info->ProductId + "." + MiniIot_MQTT_HOST;
#endif
        String clientId = _info->ProductId + "_" + _info->DeviceId;
        String user = _info->ProductId + ";" + _info->DeviceId + ";" + _info->Mac + ";" +
                      _info->SecretType + ";1;" + datetime + ";" + _info->BinInfo;
        String password = MiniIotUtils::ESPsha1(user + ";" + MiniIot_MQTT_SALT + ";" + _info->Secret);

        if (!sendCmd("AT+MCONFIG=\"" + clientId + "\",\"" + user + "\",\"" + password + "\",0\r\n", "OK", 3000))
        {
            _log("CONN", F("MCONFIG 失败"));
            return false;
        }
        if (!sendCmd("AT+MIPSTART=\"" + host + "\"," + String(MiniIot_MQTT_PORT) + ",4\r\n", "MIPSTART: SUCCESS", 3000))
        {
            _log("CONN", F("MIPSTART 失败"));
            return false;
        }
        if (!sendCmd("AT+MCONNECT=1,30\r\n", "MCONNECT: SUCCESS", 3000))
        {
            _log("CONN", F("MCONNECT 失败"));
            return false;
        }

        String topic = "sys/" + _info->ProductId + "/" + _info->DeviceId + "/service";
        sendCmd("AT+MSUB=\"" + topic + "\",0\r\n", "MSUB: SUCCESS", 3000);
        _connected = true;
        _log("CONN", String(F("连接成功, 已订阅: ")) + topic);
        return true;
    }

    /** 查询连接状态 */
    bool connected() override
    {
        return _connected;
    }

    /** 主循环处理（4G 串口数据由用户任务调用 readMessage() 处理） */
    void loop() override
    {
    }

    /** 断开 MQTT 连接 */
    void disconnect() override
    {
        _log("CONN", F("断开连接"));
        sendCmd("AT+MDISCONNECT\r\n", "", 500);
        _connected = false;
    }

    /** 上报数据（长消息模式：先发命令与长度，延时后再发正文） */
    bool publish(const String &topic, const String &payload) override
    {
        _log("PUB", String(F("topic=")) + topic + F(", 长度=") + String(payload.length()));
        // 主题名 QOS 是否保留 内容长度
        // 长消息模式：模块按长度读取正文，可包含逗号等特殊字符，发完不回显，不能等 OK
        String cmd = "AT+MPUBEX=\"" + topic + "\",0,0," + String(payload.length()) + "\r\n";
        _log("TX", _safeCmd(cmd));
        _at->flush();
        _at->print(cmd);
        MiniIotPort::delayMs(50);   // 等模块进入数据接收态（vTaskDelay(50/portTICK_PERIOD_MS) 的跨平台写法）
        _log("TX", String(F("DATA 长度=")) + String(payload.length()));
        _at->print(payload);
        return true;
    }

    /** 获取传输状态 */
    int state() override
    {
        return _connected ? 0 : -1;
    }

    /** 读取并解析 4G 模块推送的 MQTT 消息，交给核心统一分发（带日志） */
    bool readMessage(String &topic, String &payload)
    {
        if (!_at->available()) return false;
        String line = _at->readStringUntil('\n');

        if (line.indexOf("+MQTTSTATU:") >= 0)
        {
            bool now = line.indexOf("1") >= 0;
            if (now != _connected) _log("STATU", now ? F(" MQTT 已连接") : F(" MQTT 已断开"));
            _connected = now;
            return false;
        }

        if (line.startsWith("+MSUB:") || _remain > 0)
        {
            if (line.startsWith("+MSUB:"))
            {
                int f = line.indexOf('"');
                int s = line.indexOf('"', f + 1);
                if (f >= 0 && s > f) _topic = line.substring(f + 1, s);
                int comma = line.indexOf(',', s + 1);
                int bpos = line.indexOf('b', comma + 1);
                if (comma > 0 && bpos > comma)
                    _remain = line.substring(comma + 1, bpos - 1).toInt();

                _buffer = line.substring(line.indexOf(',', comma + 1) + 2) + "\n";
            }
            else
            {
                _buffer += line + "\n";
            }

            _remain -= (int)line.length() + 1;
            if (_remain <= 0)
            {
                _remain = 0;
                int end = _buffer.lastIndexOf('}');
                if (end > 0) _buffer = _buffer.substring(0, end + 1);
                topic = _topic;
                payload = _buffer;
                _log("DOWN", String(F("收到下发消息, topic=")) + topic + F(", 长度=") + String(payload.length()));
                _buffer = "";
                return true;
            }
        }
        return false;
    }

    /** 查询 MQTT 连接状态 */
    void checkStatus()
    {
        sendCmd("AT+MQTTSTATU\r\n", "", 1000);
    }
};
