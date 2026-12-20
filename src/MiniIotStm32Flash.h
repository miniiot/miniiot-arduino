#pragma once

/**
 * MiniIotStm32Flash.h
 * ---------------------------------------------------------------------------
 * 基于 STM32 内部 Flash 的 MiniIotFs 实现（可选模块，仅 STM32 平台编译）。
 *
 * 设计要点：
 *  - 用"两页双槽"交替写入实现磨损均衡与掉电安全：每次写备用槽（seq+1），
 *    校验通过后才成为新的有效槽；掉电时旧槽仍完整有效。
 *  - 每槽含页头 magic / version / seq / payloadLen / payloadCRC32，
 *    防止读到半写或擦除中的数据。
 *  - payload 是 [pathLen:u8][dataLen:u16][path][data] 记录序列，支持任意 key。
 *  - 存储区默认放在 Flash 最后两页（不与固件区重叠）；F103RB 页大小 1KB。
 *
 * 使用：在 #include <MiniIot.h> 之前定义 MiniIot_ENABLE_FS 0，然后在
 *       MiniIot.begin() 之前调用 setMiniIotFs(&stm32Flash) 注入单例。
 *
 * 注意：
 *  1. 不要与 STM32duino 的 EEPROM 库（默认占用最后一页）同时使用，需二选一
 *     或用 MiniIot_STM32_FLASH_START 指定不冲突的地址。
 *  2. 链接脚本的 Flash 长度需为本存储区留出空间（默认尾部 2KB），否则烧录
 *     可能覆盖配置区。
 *  3. 擦写是同步阻塞操作（毫秒级），擦写期间默认关中断；在 FreeRTOS 下
 *     建议在低优先级任务中调用，避免影响调度。
 */

#include "MiniIotConfig.h"
#include "MiniIotFs.h"

#if defined(MiniIot_PLATFORM_STM32) && !defined(MiniIot_STM32_FLASH_DISABLE)
    #define MiniIot_STM32_FLASH_DISABLE 0
#endif

#if defined(MiniIot_PLATFORM_STM32) && !MiniIot_STM32_FLASH_DISABLE

#include <cstring>
#if defined(STM32F1)
    #include <stm32f1xx_hal.h>
#endif

// ---------------------------------------------------------------------------
// 配置宏
// ---------------------------------------------------------------------------
/** 每个槽占用的页数（两个槽共 2×N 页） */
#ifndef MiniIot_STM32_FLASH_SLOT_PAGES
    #define MiniIot_STM32_FLASH_SLOT_PAGES 1
#endif
/** 存储区起始地址；默认放在 Flash 末尾（最后 2×N 页） */
#ifndef MiniIot_STM32_FLASH_START
    #define MiniIot_STM32_FLASH_START (FLASH_BASE + FLASH_SIZE - \
                                       2 * MiniIot_STM32_FLASH_SLOT_PAGES * FLASH_PAGE_SIZE)
#endif
/** 擦写期间是否关中断（默认关，避免 Flash busy 时取指/中断干扰） */
#ifndef MiniIot_STM32_FLASH_DISABLE_IRQ
    #define MiniIot_STM32_FLASH_DISABLE_IRQ 1
#endif

#define MINIIOT_SFLASH_SLOT_SIZE  ((uint32_t)MiniIot_STM32_FLASH_SLOT_PAGES * FLASH_PAGE_SIZE)
#define MINIIOT_SFLASH_TOTAL_SIZE (2 * MINIIOT_SFLASH_SLOT_SIZE)
#define MINIIOT_SFLASH_HEADER     20u
/** payload 上限：单槽减去页头 */
#define MINIIOT_SFLASH_PAYLOAD_MAX (MINIIOT_SFLASH_SLOT_SIZE - MINIIOT_SFLASH_HEADER)

class MiniIotStm32Flash : public MiniIotFs
{
private:
    static constexpr uint32_t MAGIC = 0x5346494D;   // "MIFS" 小端
    static constexpr uint8_t  VERSION = 1;
    static constexpr uint8_t  FLAGS = 0;

    uint8_t _buf[MINIIOT_SFLASH_SLOT_SIZE];   // 完整槽镜像（页头 + payload）

    /** 槽起始地址：slot 0 → 前槽，slot 1 → 后槽 */
    static uint32_t slotAddr(int slot)
    {
        return (uint32_t)MiniIot_STM32_FLASH_START + (uint32_t)slot * MINIIOT_SFLASH_SLOT_SIZE;
    }

    /** 标准 CRC32（多项式 0xEDB88320，初值/结果异或 0xFFFFFFFF） */
    static uint32_t crc32(const uint8_t *data, uint32_t len)
    {
        uint32_t crc = 0xFFFFFFFF;
        for (uint32_t i = 0; i < len; ++i)
        {
            crc ^= data[i];
            for (int j = 0; j < 8; ++j)
                crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1));
        }
        return ~crc;
    }

    static uint32_t rd32(const uint8_t *p)
    {
        return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
               ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    }
    static void wr32(uint8_t *p, uint32_t v)
    {
        p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
        p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
    }

    /** 读取一个槽到 _buf，返回 seq；槽无效返回 -1。有效时 _buf 为完整槽镜像 */
    int32_t readSlot(int slot, uint32_t &seq, uint32_t &payloadLen)
    {
        memcpy(_buf, (const void *)slotAddr(slot), MINIIOT_SFLASH_HEADER);
        if (rd32(_buf) != MAGIC || _buf[4] != VERSION) return -1;

        seq = rd32(_buf + 8);
        payloadLen = rd32(_buf + 12);
        if (payloadLen > MINIIOT_SFLASH_PAYLOAD_MAX) return -1;

        uint32_t crcStored = rd32(_buf + 16);
        memcpy(_buf + MINIIOT_SFLASH_HEADER,
               (const void *)(slotAddr(slot) + MINIIOT_SFLASH_HEADER), payloadLen);
        if (crc32(_buf + MINIIOT_SFLASH_HEADER, payloadLen) != crcStored) return -1;
        return (int32_t)seq;
    }

    /** 选出 seq 最大的有效槽；无有效槽返回 -1。有效时 _buf 为该槽镜像 */
    int activeSlot(uint32_t &seq, uint32_t &payloadLen)
    {
        uint32_t s0 = 0, s1 = 0, l0 = 0, l1 = 0;
        int32_t q0 = readSlot(0, s0, l0);
        int32_t q1 = readSlot(1, s1, l1);

        if (q0 < 0 && q1 < 0)
        {
            payloadLen = 0; seq = 0;
            return -1;
        }
        int chosen;
        if (q0 < 0) chosen = 1;
        else if (q1 < 0) chosen = 0;
        else chosen = (s1 > s0) ? 1 : 0;

        // 两次 readSlot 后 _buf 是槽 1 的内容，重读选中槽使其与返回值一致
        uint32_t s, l;
        readSlot(chosen, s, l);
        seq = s; payloadLen = l;
        return chosen;
    }

    /** 擦除一个槽 */
    bool eraseSlot(int slot)
    {
        FLASH_EraseInitTypeDef erase;
        erase.TypeErase = FLASH_TYPEERASE_PAGES;
        erase.PageAddress = slotAddr(slot);
        erase.NbPages = MiniIot_STM32_FLASH_SLOT_PAGES;
        uint32_t pageError = 0;
        bool ok = false;
#if MiniIot_STM32_FLASH_DISABLE_IRQ
        __disable_irq();
#endif
        if (HAL_FLASH_Unlock() == HAL_OK)
        {
            ok = (HAL_FLASHEx_Erase(&erase, &pageError) == HAL_OK);
            HAL_FLASH_Lock();
        }
#if MiniIot_STM32_FLASH_DISABLE_IRQ
        __enable_irq();
#endif
        return ok;
    }

    /** 把 _buf 前 total 字节按 word 写入槽（total 为 4 的倍数） */
    bool programSlot(int slot, uint32_t total)
    {
        uint32_t addr = slotAddr(slot);
        bool ok = true;
#if MiniIot_STM32_FLASH_DISABLE_IRQ
        __disable_irq();
#endif
        if (HAL_FLASH_Unlock() == HAL_OK)
        {
            for (uint32_t off = 0; off < total; off += 4)
            {
                uint32_t word = rd32(_buf + off);
                if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + off, (uint64_t)word) != HAL_OK)
                {
                    ok = false;
                    break;
                }
            }
            HAL_FLASH_Lock();
        }
        else ok = false;
#if MiniIot_STM32_FLASH_DISABLE_IRQ
        __enable_irq();
#endif
        return ok;
    }

    /**
     * 从 src 读取旧 payload，把"更新/删除 path 后"的新 payload 写入 _buf+HEADER。
     * 返回新 payloadLen；新记录超过容量时静默丢弃并记录日志。
     */
    uint32_t rebuild(const uint8_t *src, uint32_t srcLen,
                     const String &path, const String *data)
    {
        uint8_t *dst = _buf + MINIIOT_SFLASH_HEADER;
        uint32_t w = 0, r = 0;
        bool replaced = false;
        while (r + 3 <= srcLen)
        {
            uint8_t pathLen = src[r];
            uint16_t dataLen = (uint16_t)((uint16_t)src[r + 1] | ((uint16_t)src[r + 2] << 8));
            r += 3;
            if (r + (uint32_t)pathLen + dataLen > srcLen) break;   // 损坏记录，截断
            const char *p = (const char *)(src + r);
            bool match = (pathLen == path.length() &&
                          strncmp(p, path.c_str(), pathLen) == 0);
            if (match)
            {
                replaced = true;
                if (data != nullptr)   // 更新：写新值
                {
                    uint16_t nlen = (uint16_t)data->length();
                    if (w + 3 + (uint32_t)pathLen + nlen <= MINIIOT_SFLASH_PAYLOAD_MAX)
                    {
                        dst[w++] = pathLen;
                        dst[w++] = (uint8_t)(nlen & 0xFF);
                        dst[w++] = (uint8_t)((nlen >> 8) & 0xFF);
                        memcpy(dst + w, p, pathLen); w += pathLen;
                        memcpy(dst + w, data->c_str(), nlen); w += nlen;
                    }
                    else MiniIot_LOG_LN(F("[SFLASH] 空间不足，记录未写入"));
                }
                // 删除时不写这条记录
            }
            else
            {
                uint32_t need = 3 + (uint32_t)pathLen + dataLen;
                if (w + need <= MINIIOT_SFLASH_PAYLOAD_MAX)
                {
                    memcpy(dst + w, src + r - 3, need);
                    w += need;
                }
            }
            r += (uint32_t)pathLen + dataLen;
        }
        if (!replaced && data != nullptr)   // 新增记录
        {
            uint8_t pathLen = (uint8_t)path.length();
            uint16_t dataLen = (uint16_t)data->length();
            if (w + 3 + (uint32_t)pathLen + dataLen <= MINIIOT_SFLASH_PAYLOAD_MAX)
            {
                dst[w++] = pathLen;
                dst[w++] = (uint8_t)(dataLen & 0xFF);
                dst[w++] = (uint8_t)((dataLen >> 8) & 0xFF);
                memcpy(dst + w, path.c_str(), pathLen); w += pathLen;
                memcpy(dst + w, data->c_str(), dataLen); w += dataLen;
            }
            else MiniIot_LOG_LN(F("[SFLASH] 空间不足，记录未写入"));
        }
        return w;
    }

    /** 在 _buf 里填页头，返回需要写入的总字节数（4 的倍数） */
    uint32_t pack(uint32_t seq, uint32_t payloadLen)
    {
        wr32(_buf, MAGIC);
        _buf[4] = VERSION;
        _buf[5] = FLAGS;
        _buf[6] = 0; _buf[7] = 0;
        wr32(_buf + 8, seq);
        wr32(_buf + 12, payloadLen);
        wr32(_buf + 16, crc32(_buf + MINIIOT_SFLASH_HEADER, payloadLen));
        uint32_t total = (MINIIOT_SFLASH_HEADER + payloadLen + 3) & ~3u;
        for (uint32_t i = MINIIOT_SFLASH_HEADER + payloadLen; i < total; ++i)
            _buf[i] = 0xFF;
        return total;
    }

    /** 写备用槽：src 为旧 payload，data 为 nullptr 表示删除 */
    bool commit(int cur, uint32_t seq, uint32_t len,
                const uint8_t *src, const String &path, const String *data)
    {
        uint32_t newLen = rebuild(src, len, path, data);
        uint32_t total = pack(seq + 1, newLen);
        int target = (cur == 0) ? 1 : 0;
        if (!eraseSlot(target)) return false;
        return programSlot(target, total);
    }

public:
    bool begin() override
    {
        uint32_t seq = 0, len = 0;
        activeSlot(seq, len);   // 无有效槽也算正常（首次使用）
        return true;
    }

    void end() override { }

    bool format() override
    {
        return eraseSlot(0) && eraseSlot(1);
    }

    String read(const String &path, const String &defaultValue = String()) override
    {
        uint32_t seq = 0, len = 0;
        if (activeSlot(seq, len) < 0) return defaultValue;
        const uint8_t *p = _buf + MINIIOT_SFLASH_HEADER;
        uint32_t r = 0;
        while (r + 3 <= len)
        {
            uint8_t pathLen = p[r];
            uint16_t dataLen = (uint16_t)((uint16_t)p[r + 1] | ((uint16_t)p[r + 2] << 8));
            r += 3;
            if (r + (uint32_t)pathLen + dataLen > len) break;
            if (pathLen == path.length() &&
                strncmp((const char *)(p + r), path.c_str(), pathLen) == 0)
                return String((const char *)(p + r + pathLen), dataLen);
            r += (uint32_t)pathLen + dataLen;
        }
        return defaultValue;
    }

    bool write(const String &path, const String &data) override
    {
        if (path.length() > 255 || data.length() > 65535) return false;
        uint32_t seq = 0, len = 0;
        int cur = activeSlot(seq, len);
        uint8_t payload[MINIIOT_SFLASH_PAYLOAD_MAX];
        if (cur >= 0) memcpy(payload, _buf + MINIIOT_SFLASH_HEADER, len);
        else len = 0;
        return commit(cur, seq, len, payload, path, &data);
    }

    bool remove(const String &path) override
    {
        uint32_t seq = 0, len = 0;
        int cur = activeSlot(seq, len);
        if (cur < 0) return true;   // 无数据，删除成功
        uint8_t payload[MINIIOT_SFLASH_PAYLOAD_MAX];
        memcpy(payload, _buf + MINIIOT_SFLASH_HEADER, len);
        return commit(cur, seq, len, payload, path, nullptr);
    }
};

#endif // STM32 && !MiniIot_STM32_FLASH_DISABLE
