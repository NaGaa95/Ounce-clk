/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <ounceclk.h>
#include "lock.h"
#include "text_buffer.h"

// Any thread
class Config
{
  public:
    static constexpr std::size_t MaxTitles = 256;

    Config();

    void Parse(const char* text, std::size_t size);
    bool Format(TextBuffer* out);

    bool TakeUnsaved();

    void GetProfiles(std::uint64_t tid, OunceClkTitleProfileList* out);
    bool SetProfiles(const OunceClkTitleProfileList& profiles);
    std::uint32_t GetClockHz(std::uint64_t tid, OunceClkModule module, OunceClkProfile profile);
    OunceClkFanProfile GetFanProfile(std::uint64_t tid, OunceClkProfile profile);

    void SetEnabled(bool enabled);
    bool IsEnabled();
    void SetOverrideHz(OunceClkModule module, std::uint32_t hz);
    std::uint32_t GetOverrideHz(OunceClkModule module);

    std::uint32_t GetValue(OunceClkConfigValue val);
    void GetValues(OunceClkConfigValueList* out);
    bool SetValue(OunceClkConfigValue val, std::uint32_t input);

    OunceClkFanCurve GetFanCurve();
    bool SetFanCurve(const OunceClkFanCurve& curve);

    OunceClkSpeedo GetSpeedo();
    void SetSpeedo(const OunceClkSpeedo& speedo);

  private:
    void Reset();
    void ParseValue(const char* key, const char* value);
    void ParseFanPoint(const char* key, const char* value);
    void ParseSpeedo(const char* key, const char* value);
    void ParseTitle(std::uint64_t tid, const char* key, const char* value);

    OunceClkTitleProfileList* FindTitle(std::uint64_t tid);
    OunceClkTitleProfileList* AddTitle(std::uint64_t tid);
    void RemoveTitle(OunceClkTitleProfileList* title);

    LockableMutex mutex;
    OunceClkTitleProfileList titles[MaxTitles];
    std::size_t titleCount;
    std::uint32_t values[OunceClkConfigValue_EnumMax];
    OunceClkFanCurve fanCurve;
    OunceClkSpeedo speedo;

    bool enabled = false;
    std::uint32_t overrideHz[OunceClkModule_EnumMax] = {};

    bool isUnsaved = false;
};
