#pragma once

/**
 * MiniIotHttp.h
 * ---------------------------------------------------------------------------
 * 基于 Arduino 标准 Client 的最小 HTTP GET 实现。
 * 不再依赖 ESP8266HTTPClient / HTTPClient / EthernetHttpClient，
 * 因此传输层不感知底层网络类型。
 */

#include "../MiniIotConfig.h"
#include "../MiniIotPort.h"
#include <Client.h>

class MiniIotHttp
{
public:
    /** 发起 HTTP GET 请求 */
    static bool get(const String &host, uint16_t port, const String &path,
                    Client &stream, String &out,
                    uint32_t timeoutMs = MiniIot_HTTP_TIMEOUT_MS)
    {
        if (stream.connect(host.c_str(), port) != 1)
        {
            MiniIot_LOG_LN(F("[HTTP] 连接失败"));
            return false;
        }

        stream.print(F("GET "));
        stream.print(path);
        stream.print(F(" HTTP/1.0\r\nHost: "));
        stream.print(host);
        stream.print(F("\r\nConnection: close\r\n\r\n"));

        String raw;
        raw.reserve(256);
        uint32_t last = millis();
        while (millis() - last < timeoutMs)
        {
            bool got = false;
            while (stream.available() > 0)
            {
                raw += (char)stream.read();
                last = millis();
                got = true;
            }
            if (!stream.connected()) break;
            if (!got) MiniIotPort::yield();
        }
        stream.stop();

        int begin = raw.indexOf('{');
        int end = raw.lastIndexOf('}');
        if (begin < 0 || end <= begin)
        {
            MiniIot_LOG_LN(F("[HTTP] 响应中未找到 JSON"));
            return false;
        }
        out = raw.substring(begin, end + 1);
        return true;
    }
};
