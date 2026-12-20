#pragma once

/**
 * MiniIotFs.h
 * ---------------------------------------------------------------------------
 * 文件系统抽象层（纯接口 + 可替换实现）。
 * 业务代码只依赖 MiniIotFs 接口，不再感知 LittleFS 或平台条件编译：
 *  - MiniIotLittleFs：MiniIot_ENABLE_FS=1 时的 LittleFS 实现；
 *  - MiniIotNullFs   ：无文件系统平台的降级实现（读返回默认值、写返回失败）。
 * 可通过 setMiniIotFs() 注入自定义实现（如 STM32 上的 SPI Flash）。
 */

#include "MiniIotConfig.h"

#if MiniIot_ENABLE_FS
    #include <LittleFS.h>
#endif

class MiniIotFs
{
public:
    /** 析构函数 */
    virtual ~MiniIotFs() { }

    /** 初始化模块 */
    virtual bool begin() = 0;
    /** 关闭模块 */
    virtual void end() = 0;
    /** 格式化文件系统 */
    virtual bool format() = 0;
    /** 删除文件 */
    virtual bool remove(const String &path) = 0;
    /** 读取数据，失败返回 defaultValue */
    virtual String read(const String &path, const String &defaultValue = String()) = 0;
    /** 写入数据 */
    virtual bool write(const String &path, const String &data) = 0;
};

#if MiniIot_ENABLE_FS

/** LittleFS 实现：真实的文件系统读写 */
class MiniIotLittleFs : public MiniIotFs
{
public:
    bool begin() override
    {
    #if defined(MiniIot_PLATFORM_ESP32)
        return LittleFS.begin(true);   // 挂载失败自动格式化
    #else
        return LittleFS.begin();
    #endif
    }

    void end() override
    {
        LittleFS.end();
    }

    bool format() override
    {
        return LittleFS.format();
    }

    bool remove(const String &path) override
    {
        if (!begin()) return false;
        bool ok = LittleFS.remove(path);
        end();
        return ok;
    }

    String read(const String &path, const String &defaultValue = String()) override
    {
        if (!begin()) return defaultValue;
        File f = LittleFS.open(path, "r");
        if (!f) { end(); return defaultValue; }
        String data = f.readString();
        f.close();
        end();
        return data.length() > 0 ? data : defaultValue;
    }

    bool write(const String &path, const String &data) override
    {
        if (!begin()) return false;
        File f = LittleFS.open(path, "w");
        if (!f) { end(); return false; }
        size_t written = f.print(data);
        f.close();
        end();
        return written == data.length();
    }
};

#else

/** 空实现：无文件系统平台自动降级，读返回默认值、写返回失败 */
class MiniIotNullFs : public MiniIotFs
{
public:
    bool begin() override { return false; }
    void end() override { }
    bool format() override { return false; }
    bool remove(const String &) override { return false; }
    String read(const String &, const String &defaultValue = String()) override { return defaultValue; }
    bool write(const String &, const String &) override { return false; }
};

#endif

/** 获取默认文件系统实现（函数内静态，零动态分配） */
inline MiniIotFs &defaultMiniIotFs()
{
#if MiniIot_ENABLE_FS
    static MiniIotLittleFs fs;
#else
    static MiniIotNullFs fs;
#endif
    return fs;
}

/** 获取当前文件系统单例（可被 setMiniIotFs 替换） */
inline MiniIotFs *&miniIotFsInstance()
{
    static MiniIotFs *instance = &defaultMiniIotFs();
    return instance;
}

/** 获取文件系统单例（业务代码统一入口，调用点保持不变） */
inline MiniIotFs &miniIotFs()
{
    return *miniIotFsInstance();
}

/** 注入自定义文件系统实现；传入 nullptr 恢复默认实现 */
inline void setMiniIotFs(MiniIotFs *fs)
{
    miniIotFsInstance() = (fs != nullptr) ? fs : &defaultMiniIotFs();
}
