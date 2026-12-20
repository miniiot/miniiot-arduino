#pragma once

/**
 * MiniIotUtils.h
 * ---------------------------------------------------------------------------
 * 与平台无关的工具：SHA-1、芯片 ID、MAC 生成、随机串、JSON 转义。
 * SHA-1 实现位于独立命名空间且全部 inline，避免多编译单元重复定义。
 */

#include "MiniIotConfig.h"
#include <cstdlib>
#include <cstdio>
#include <cstdint>
#include <cstring>

#if defined(STM32F1)
    #define MiniIot_STM32_UID_BASE 0x1FFFF7E8U
#elif defined(STM32F4)
    #define MiniIot_STM32_UID_BASE 0x1FFF7A10U
#elif defined(STM32F2)
    #define MiniIot_STM32_UID_BASE 0x1FFF7A10U
#elif defined(STM32L4)
    #define MiniIot_STM32_UID_BASE 0x1FFF7590U
#elif defined(STM32H7)
    #define MiniIot_STM32_UID_BASE 0x1FF0F420U
#endif

namespace miniiot_sha1
{
    typedef struct
    {
        uint32_t h[5];
        uint32_t total_length;
        uint8_t  buffer[64];
        uint32_t buffer_pos;
    } SHA1_CTX;

    /** 32 位循环左移 */
    inline uint32_t rotl(uint32_t x, int n)
    {
        return (x << n) | (x >> (32 - n));
    }

    /** 压缩并处理一个 SHA-1 分组 */
    inline void compress(SHA1_CTX *ctx, const uint8_t *block)
    {
        uint32_t w[80];
        uint32_t a, b, c, d, e, temp;

        for (int i = 0; i < 16; i++)
        {
            w[i] = (uint32_t)block[4 * i] << 24 |
                   (uint32_t)block[4 * i + 1] << 16 |
                   (uint32_t)block[4 * i + 2] << 8  |
                   (uint32_t)block[4 * i + 3];
        }
        for (int i = 16; i < 80; i++)
        {
            w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        a = ctx->h[0]; b = ctx->h[1]; c = ctx->h[2]; d = ctx->h[3]; e = ctx->h[4];

        for (int i = 0; i < 80; i++)
        {
            if (i < 20)
                temp = rotl(a, 5) + ((b & c) | (~b & d)) + e + w[i] + 0x5A827999;
            else if (i < 40)
                temp = rotl(a, 5) + (b ^ c ^ d) + e + w[i] + 0x6ED9EBA1;
            else if (i < 60)
                temp = rotl(a, 5) + ((b & c) | (b & d) | (c & d)) + e + w[i] + 0x8F1BBCDC;
            else
                temp = rotl(a, 5) + (b ^ c ^ d) + e + w[i] + 0xCA62C1D6;

            e = d; d = c; c = rotl(b, 30); b = a; a = temp;
        }

        ctx->h[0] += a; ctx->h[1] += b; ctx->h[2] += c; ctx->h[3] += d; ctx->h[4] += e;
    }

    /** 初始化 SHA-1 上下文 */
    inline void init(SHA1_CTX *ctx)
    {
        memset(ctx, 0, sizeof(SHA1_CTX));
        ctx->h[0] = 0x67452301;
        ctx->h[1] = 0xEFCDAB89;
        ctx->h[2] = 0x98BADCFE;
        ctx->h[3] = 0x10325476;
        ctx->h[4] = 0xC3D2E1F0;
    }

    /** 向 SHA-1 上下文追加数据 */
    inline void update(SHA1_CTX *ctx, const uint8_t *data, uint32_t len)
    {
        if (len == 0 || data == NULL) return;
        ctx->total_length += (uint64_t)len * 8;

        while (len > 0)
        {
            uint32_t copy_len = 64 - ctx->buffer_pos;
            if (copy_len > len) copy_len = len;

            memcpy(ctx->buffer + ctx->buffer_pos, data, copy_len);
            ctx->buffer_pos += copy_len;
            data += copy_len;
            len -= copy_len;

            if (ctx->buffer_pos == 64)
            {
                compress(ctx, ctx->buffer);
                ctx->buffer_pos = 0;
            }
        }
    }

    /** 输出 SHA-1 摘要并清理上下文 */
    inline void final(SHA1_CTX *ctx, uint8_t *hash)
    {
        uint32_t i = ctx->buffer_pos;
        ctx->buffer[i++] = 0x80;
        while (i % 64 != 56)
        {
            if (i >= 64) { compress(ctx, ctx->buffer); i = 0; }
            ctx->buffer[i++] = 0x00;
        }

        uint64_t total_len = ctx->total_length;
        for (int j = 7; j >= 0; j--)
        {
            ctx->buffer[i++] = (uint8_t)(total_len >> (8 * j));
        }

        compress(ctx, ctx->buffer);

        for (int j = 0; j < 5; j++)
        {
            hash[j * 4]     = (uint8_t)(ctx->h[j] >> 24);
            hash[j * 4 + 1] = (uint8_t)(ctx->h[j] >> 16);
            hash[j * 4 + 2] = (uint8_t)(ctx->h[j] >> 8);
            hash[j * 4 + 3] = (uint8_t)(ctx->h[j]);
        }
        memset(ctx, 0, sizeof(SHA1_CTX));
    }

    /** 计算字符串的 SHA-1 十六进制摘要 */
    inline void calculate(const char *input, char *output)
    {
        if (input == NULL || output == NULL) return;
        SHA1_CTX ctx;
        uint8_t hash[20];
        init(&ctx);
        update(&ctx, (const uint8_t *)input, (uint32_t)strlen(input));
        final(&ctx, hash);
        for (int i = 0; i < 20; i++)
        {
            sprintf(output + 2 * i, "%02x", hash[i]);
        }
        output[40] = '\0';
    }
}

class MiniIotUtils
{
public:
    /** 计算字符串的 SHA-1 摘要 */
    static String ESPsha1(const String &str)
    {
        char output[41];
        miniiot_sha1::calculate(str.c_str(), output);
        return String(output);
    }

    // 芯片唯一 ID（平台差异集中在这里）
    /** 获取芯片唯一 ID */
    static String chipId()
    {
#if defined(MiniIot_PLATFORM_ESP8266)
        return String(ESP.getChipId());
#elif defined(MiniIot_PLATFORM_ESP32)
        uint32_t id = 0;
        for (int i = 0; i < 17; i += 8)
        {
            id |= ((ESP.getEfuseMac() >> (40 - i)) & 0xff) << i;
        }
        return String(id);
#elif defined(MiniIot_PLATFORM_STM32) && defined(MiniIot_STM32_UID_BASE)
        const volatile uint32_t *uid = (const volatile uint32_t *)MiniIot_STM32_UID_BASE;
        return String(uid[0], HEX) + String(uid[1], HEX) + String(uid[2], HEX);
#else
        return String((uint32_t)micros());
#endif
    }

    /** 根据芯片 ID 生成合法的 6 字节 MAC 地址（本地管理单播） */
    static String getMacByChipId()
    {
        // 用 FNV-1a 把任意长度的芯片 ID 折叠成 64 位，再取低 48 位作为 MAC，
        // 避免旧实现按"字符 ASCII 码"拼装导致的高位碰撞与非法字节。
        uint64_t hash = 1469598103934665603ULL;   // FNV-1a 64 位偏移基
        String id = chipId();
        for (unsigned int i = 0; i < id.length(); i++)
        {
            hash ^= (unsigned char)id[i];
            hash *= 1099511628211ULL;             // FNV-1a 64 位质数
        }

        byte mac[6];
        for (int i = 0; i < 6; i++)
            mac[i] = (byte)((hash >> (8 * i)) & 0xFF);
        // 首字节清最低位(单播)、置次低位(本地管理)，确保不与真实厂商 OUI 冲突
        mac[0] = (byte)((mac[0] & 0xFE) | 0x02);

        char buf[18];
        snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        return String(buf);
    }

    /** 生成随机小写字母串（首次调用时以芯片 ID + 启动时刻播种） */
    static String randomString(int length)
    {
        static bool seeded = false;
        if (!seeded)
        {
            seeded = true;
            // 混合芯片 ID（区分设备）与 micros()（区分同设备的不同上电），
            // 避免所有设备开机后产生完全相同的报文 id 序列。
            uint32_t seed = (uint32_t)micros();
            String id = chipId();
            for (unsigned int i = 0; i < id.length(); i++)
            {
                seed ^= (unsigned char)id[i];
                seed *= 16777619UL;   // FNV-1a 32 位质数
            }
            srand(seed ? seed : 1);   // 某些 libc 下 seed=0 表现退化，规避之
        }

        String s;
        s.reserve(length);
        for (int i = 0; i < length; i++)
        {
            s += (char)(rand() % 26 + 'a');
        }
        return s;
    }

    // JSON 字符串转义，避免属性名/值中的引号破坏报文
    /** 转义 JSON 字符串中的特殊字符 */
    static String escapeJson(const String &s)
    {
        String out;
        out.reserve(s.length() + 8);
        for (unsigned int i = 0; i < s.length(); i++)
        {
            char c = s[i];
            switch (c)
            {
                case '"':  out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n";  break;
                case '\r': out += "\\r";  break;
                case '\t': out += "\\t";  break;
                default:   out += c;      break;
            }
        }
        return out;
    }
};
