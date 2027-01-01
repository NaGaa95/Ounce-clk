/*
 * --------------------------------------------------------------------------
 * "THE BEER-WARE LICENSE" (Revision 42):
 * <p-sam@d3vs.net>, <natinusala@gmail.com>, <m4x@m4xw.net>
 * wrote this file. As long as you retain this notice you can do whatever you
 * want with this stuff. If you meet any of us some day, and you think this
 * stuff is worth it, you can buy us a beer in return.  - The sys-clk authors
 * --------------------------------------------------------------------------
 */

#include "config.h"

#include <algorithm>
#include <cinttypes>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <mutex>
#include <utility>
#include "log.h"

namespace
{
    constexpr const char* ValuesSection = "values";
    constexpr const char* FanCurveSection = "fan_curve";
    constexpr const char* SpeedoSection = "speedo";
    constexpr const char* FanProfileKey = "fan";

    constexpr struct
    {
        const char* key;
        std::uint32_t OunceClkSpeedo::*value;
    } SpeedoValues[] = {
        {"cpu", &OunceClkSpeedo::cpuSpeedo},
        {"soc", &OunceClkSpeedo::socSpeedo},
        {"cpu_iddq", &OunceClkSpeedo::cpuIddq},
        {"soc_iddq", &OunceClkSpeedo::socIddq},
    };

    constexpr std::uint32_t MaxMHz = UINT32_MAX / 1000000;

    bool IsSpace(char c)
    {
        return c == ' ' || c == '\t' || c == '\r';
    }

    char* Trim(char* text)
    {
        while(IsSpace(*text))
        {
            text++;
        }

        char* end = text + std::strlen(text);
        while(end > text && IsSpace(end[-1]))
        {
            end--;
        }
        *end = '\0';
        return text;
    }

    bool ParseNumber(const char* text, std::uint32_t* out)
    {
        char* end = nullptr;
        const unsigned long long number = std::strtoull(text, &end, 10);
        if(end == text || *text == '-' || number > UINT32_MAX)
        {
            return false;
        }

        if(*end == '.')
        {
            for(end++; *end >= '0' && *end <= '9'; end++)
            {
            }
        }
        *out = static_cast<std::uint32_t>(number);
        return !*end;
    }

    bool ParseTitleId(const char* text, std::uint64_t* out)
    {
        char* end = nullptr;
        *out = std::strtoull(text, &end, 16);
        return std::strlen(text) == 16 && !*end && *out;
    }

    bool IsWithin(const OunceClkTitleProfileList& title, std::uint32_t maxMHz, OunceClkFanProfile maxFanProfile)
    {
        const auto areWithin = [maxMHz](const auto& clocks)
        {
            return std::all_of(std::begin(clocks), std::end(clocks), [maxMHz](std::uint16_t mhz) { return mhz <= maxMHz; });
        };
        return std::all_of(std::begin(title.mhzMap), std::end(title.mhzMap), areWithin) &&
            std::all_of(std::begin(title.fanProfiles), std::end(title.fanProfiles), [maxFanProfile](std::uint8_t fan) { return fan <= maxFanProfile; });
    }

    std::uint16_t LimitMHz(int profile, int module, std::uint32_t mhz)
    {
        const std::uint32_t maxMHz = ounceclkGetMaxMHz(static_cast<OunceClkProfile>(profile), static_cast<OunceClkModule>(module));
        return static_cast<std::uint16_t>(maxMHz ? std::min(mhz, maxMHz) : mhz);
    }

    bool IsValid(const OunceClkTitleProfileList& title)
    {
        return title.tid && IsWithin(title, MaxMHz, OunceClkFanProfile_Custom);
    }

    bool IsValid(const OunceClkFanCurve& curve)
    {
        return std::all_of(std::begin(curve.percent), std::end(curve.percent), [](std::uint8_t percent) { return percent <= 100; });
    }

    bool IsEmpty(const OunceClkTitleProfileList& title)
    {
        return IsWithin(title, 0, OunceClkFanProfile_None);
    }
}

Config::Config()
{
    this->Reset();
}

void Config::Reset()
{
    this->titleCount = 0;
    this->fanCurve = ounceclkGetFanPreset(OunceClkFanProfile_Custom);
    this->speedo = {};
    for(int i = 0; i < OunceClkConfigValue_EnumMax; i++)
    {
        this->values[i] = ounceclkDefaultConfigValue(static_cast<OunceClkConfigValue>(i));
    }
}

bool Config::TakeUnsaved()
{
    std::scoped_lock lock{this->mutex};
    return std::exchange(this->isUnsaved, false);
}

OunceClkTitleProfileList* Config::FindTitle(std::uint64_t tid)
{
    OunceClkTitleProfileList* end = this->titles + this->titleCount;
    OunceClkTitleProfileList* title = std::find_if(this->titles, end, [tid](const OunceClkTitleProfileList& t) { return t.tid == tid; });
    return title == end ? nullptr : title;
}

OunceClkTitleProfileList* Config::AddTitle(std::uint64_t tid)
{
    OunceClkTitleProfileList* title = this->FindTitle(tid);
    if(!title && this->titleCount < MaxTitles)
    {
        title = &this->titles[this->titleCount++];
        *title = {};
        title->tid = tid;
    }
    return title;
}

void Config::RemoveTitle(OunceClkTitleProfileList* title)
{
    std::move(title + 1, this->titles + this->titleCount, title);
    this->titleCount--;
}

std::uint32_t Config::GetClockHz(std::uint64_t tid, OunceClkModule module, OunceClkProfile profile)
{
    std::scoped_lock lock{this->mutex};
    const OunceClkTitleProfileList* title = this->FindTitle(tid);
    for(; title && OUNCECLK_ENUM_VALID(OunceClkProfile, profile); profile = ounceclkGetFallbackProfile(profile))
    {
        if(title->mhzMap[profile][module])
        {
            return title->mhzMap[profile][module] * 1000000U;
        }
    }
    return 0;
}

OunceClkFanProfile Config::GetFanProfile(std::uint64_t tid, OunceClkProfile profile)
{
    std::scoped_lock lock{this->mutex};
    const OunceClkTitleProfileList* title = this->FindTitle(tid);
    for(; title && OUNCECLK_ENUM_VALID(OunceClkProfile, profile); profile = ounceclkGetFallbackProfile(profile))
    {
        if(title->fanProfiles[profile])
        {
            return static_cast<OunceClkFanProfile>(title->fanProfiles[profile]);
        }
    }
    return static_cast<OunceClkFanProfile>(this->values[OunceClkConfigValue_FanProfile]);
}

void Config::GetProfiles(std::uint64_t tid, OunceClkTitleProfileList* out)
{
    std::scoped_lock lock{this->mutex};
    const OunceClkTitleProfileList* title = this->FindTitle(tid);
    *out = title ? *title : OunceClkTitleProfileList{};
    out->tid = tid;
}

bool Config::SetProfiles(const OunceClkTitleProfileList& profiles)
{
    if(!IsValid(profiles))
    {
        return false;
    }

    std::scoped_lock lock{this->mutex};
    if(IsEmpty(profiles))
    {
        OunceClkTitleProfileList* title = this->FindTitle(profiles.tid);
        if(!title)
        {
            return true;
        }
        this->RemoveTitle(title);
    }
    else
    {
        OunceClkTitleProfileList* title = this->AddTitle(profiles.tid);
        if(!title)
        {
            return false;
        }
        *title = profiles;
        for(int profile = 0; profile < OunceClkProfile_EnumMax; profile++)
        {
            for(int module = 0; module < OunceClkModule_EnumMax; module++)
            {
                title->mhzMap[profile][module] = LimitMHz(profile, module, title->mhzMap[profile][module]);
            }
        }
    }

    this->isUnsaved = true;
    return true;
}

void Config::SetEnabled(bool newEnabled)
{
    std::scoped_lock lock{this->mutex};
    this->enabled = newEnabled;
}

bool Config::IsEnabled()
{
    std::scoped_lock lock{this->mutex};
    return this->enabled;
}

void Config::SetOverrideHz(OunceClkModule module, std::uint32_t hz)
{
    std::scoped_lock lock{this->mutex};
    this->overrideHz[module] = hz;
}

std::uint32_t Config::GetOverrideHz(OunceClkModule module)
{
    std::scoped_lock lock{this->mutex};
    return this->overrideHz[module];
}

std::uint32_t Config::GetValue(OunceClkConfigValue val)
{
    std::scoped_lock lock{this->mutex};
    return this->values[val];
}

void Config::GetValues(OunceClkConfigValueList* out)
{
    std::scoped_lock lock{this->mutex};
    std::copy_n(this->values, std::size(this->values), out->values);
}

bool Config::SetValue(OunceClkConfigValue val, std::uint32_t input)
{
    if(!ounceclkValidConfigValue(val, input))
    {
        return false;
    }

    std::scoped_lock lock{this->mutex};
    if(this->values[val] != input)
    {
        this->values[val] = input;
        this->isUnsaved = true;
    }
    return true;
}

OunceClkFanCurve Config::GetFanCurve()
{
    std::scoped_lock lock{this->mutex};
    return this->fanCurve;
}

bool Config::SetFanCurve(const OunceClkFanCurve& curve)
{
    if(!IsValid(curve))
    {
        return false;
    }

    std::scoped_lock lock{this->mutex};
    this->fanCurve = curve;
    this->isUnsaved = true;
    return true;
}

OunceClkSpeedo Config::GetSpeedo()
{
    std::scoped_lock lock{this->mutex};
    return this->speedo;
}

void Config::SetSpeedo(const OunceClkSpeedo& newSpeedo)
{
    std::scoped_lock lock{this->mutex};
    this->speedo = newSpeedo;
    this->isUnsaved = true;
}

void Config::ParseValue(const char* key, const char* value)
{
    for(int i = 0; i < OunceClkConfigValue_EnumMax; i++)
    {
        const OunceClkConfigValue val = static_cast<OunceClkConfigValue>(i);
        if(!std::strcmp(key, ounceclkFormatConfigValue(val, false)))
        {
            std::uint32_t input = 0;
            if(ParseNumber(value, &input) && ounceclkValidConfigValue(val, input))
            {
                this->values[i] = input;
            }
            else
            {
                Log::Line("[cfg] Invalid value for %s: using %u", key, this->values[i]);
            }
            return;
        }
    }
    Log::Line("[cfg] Skipping %s in [%s]: unknown", key, ValuesSection);
}

void Config::ParseFanPoint(const char* key, const char* value)
{
    std::uint32_t celsius = 0;
    std::uint32_t percent = 0;
    const bool isNumber = ParseNumber(key, &celsius) && ParseNumber(value, &percent) && percent <= 100;
    const std::uint32_t index = (celsius - OUNCECLK_FAN_FIRST_CELSIUS) / OUNCECLK_FAN_STEP_CELSIUS;
    if(!isNumber || celsius < OUNCECLK_FAN_FIRST_CELSIUS || index >= OUNCECLK_FAN_POINT_COUNT || celsius % OUNCECLK_FAN_STEP_CELSIUS)
    {
        Log::Line("[cfg] Skipping %s=%s in [%s]: not a point of the curve", key, value, FanCurveSection);
        return;
    }
    this->fanCurve.percent[index] = static_cast<std::uint8_t>(percent);
}

void Config::ParseSpeedo(const char* key, const char* value)
{
    for(const auto& speedoValue : SpeedoValues)
    {
        std::uint32_t number = 0;
        if(!std::strcmp(key, speedoValue.key) && ParseNumber(value, &number))
        {
            this->speedo.*speedoValue.value = number;
        }
    }
}

void Config::ParseTitle(std::uint64_t tid, const char* key, const char* value)
{
    for(int profile = 0; profile < OunceClkProfile_EnumMax; profile++)
    {
        const char* profileCode = ounceclkFormatProfile(static_cast<OunceClkProfile>(profile), false);
        const std::size_t profileCodeLen = std::strlen(profileCode);
        if(std::strncmp(key, profileCode, profileCodeLen) || key[profileCodeLen] != '_')
        {
            continue;
        }

        const char* name = key + profileCodeLen + 1;
        const bool isFan = !std::strcmp(name, FanProfileKey);
        int module = 0;
        while(module < OunceClkModule_EnumMax && std::strcmp(name, ounceclkFormatModule(static_cast<OunceClkModule>(module), false)))
        {
            module++;
        }
        if(!isFan && module == OunceClkModule_EnumMax)
        {
            continue;
        }

        std::uint32_t number = 0;
        const bool isNumber = ParseNumber(value, &number);
        if(!*value || (isNumber && !number))
        {
            return;
        }

        const bool isValid = isNumber && (isFan ? number < OunceClkFanProfile_EnumMax : number <= MaxMHz);
        OunceClkTitleProfileList* title = isValid ? this->AddTitle(tid) : nullptr;
        if(!title)
        {
            Log::Line("[cfg] Skipping %s of %016" PRIX64 ": %s", key, tid, isValid ? "too many titles" : "not a valid number");
        }
        else if(isFan)
        {
            title->fanProfiles[profile] = static_cast<std::uint8_t>(number);
        }
        else
        {
            title->mhzMap[profile][module] = LimitMHz(profile, module, number);
        }
        return;
    }
    Log::Line("[cfg] Skipping %s of %016" PRIX64 ": unknown", key, tid);
}

void Config::Parse(const char* text, std::size_t size)
{
    enum class Section
    {
        None,
        Values,
        FanCurve,
        Speedo,
        Title,
    };

    std::scoped_lock lock{this->mutex};
    const OunceClkSpeedo knownSpeedo = this->speedo;
    this->Reset();
    this->isUnsaved = false;

    Section section = Section::None;
    std::uint64_t tid = 0;
    char line[256];
    const char* const end = text + size;
    // Byte order mark
    if(size >= 3 && !std::memcmp(text, "\xEF\xBB\xBF", 3))
    {
        text += 3;
    }

    while(text < end)
    {
        const char* lineEnd = std::find(text, end, '\n');
        const std::size_t length = std::min<std::size_t>(static_cast<std::size_t>(lineEnd - text), sizeof(line) - 1);
        std::memcpy(line, text, length);
        line[length] = '\0';
        line[std::strcspn(line, ";#")] = '\0';
        text = lineEnd < end ? lineEnd + 1 : end;

        char* const trimmed = Trim(line);
        if(*trimmed == '[')
        {
            trimmed[std::strcspn(trimmed, "]")] = '\0';
            const char* name = Trim(trimmed + 1);
            section = Section::None;
            if(!std::strcmp(name, ValuesSection))
            {
                section = Section::Values;
            }
            else if(!std::strcmp(name, FanCurveSection))
            {
                section = Section::FanCurve;
            }
            else if(!std::strcmp(name, SpeedoSection))
            {
                section = Section::Speedo;
            }
            else if(ParseTitleId(name, &tid))
            {
                section = Section::Title;
            }
            else
            {
                Log::Line("[cfg] Skipping [%s]: not a title ID", name);
            }
            continue;
        }

        char* const equals = std::strchr(trimmed, '=');
        if(!equals)
        {
            continue;
        }

        *equals = '\0';
        const char* key = Trim(trimmed);
        const char* value = Trim(equals + 1);
        switch(section)
        {
            case Section::Values:
                this->ParseValue(key, value);
                break;
            case Section::FanCurve:
                this->ParseFanPoint(key, value);
                break;
            case Section::Speedo:
                this->ParseSpeedo(key, value);
                break;
            case Section::Title:
                this->ParseTitle(tid, key, value);
                break;
            default:
                break;
        }
    }

    if(knownSpeedo.cpuSpeedo && !this->speedo.cpuSpeedo)
    {
        this->speedo = knownSpeedo;
        this->isUnsaved = true;
    }
}

bool Config::Format(TextBuffer* out)
{
    std::scoped_lock lock{this->mutex};

    out->Add("; Explained in config.ini.template. This file is written again when something is changed in the overlay.\n\n");

    out->Add("[%s]\n", ValuesSection);
    for(int i = 0; i < OunceClkConfigValue_EnumMax; i++)
    {
        out->Add("%s=%u\n", ounceclkFormatConfigValue(static_cast<OunceClkConfigValue>(i), false), this->values[i]);
    }

    out->Add("\n[%s]\n", FanCurveSection);
    for(int i = 0; i < OUNCECLK_FAN_POINT_COUNT; i++)
    {
        out->Add("%u=%u\n", OUNCECLK_FAN_FIRST_CELSIUS + i * OUNCECLK_FAN_STEP_CELSIUS, this->fanCurve.percent[i]);
    }

    if(this->speedo.cpuSpeedo)
    {
        out->Add("\n[%s]\n", SpeedoSection);
        for(const auto& speedoValue : SpeedoValues)
        {
            out->Add("%s=%u\n", speedoValue.key, this->speedo.*speedoValue.value);
        }
    }

    for(std::size_t i = 0; i < this->titleCount; i++)
    {
        const OunceClkTitleProfileList& title = this->titles[i];
        out->Add("\n[%016" PRIX64 "]\n", title.tid);
        for(int profile = 0; profile < OunceClkProfile_EnumMax; profile++)
        {
            const char* profileCode = ounceclkFormatProfile(static_cast<OunceClkProfile>(profile), false);
            for(int module = 0; module < OunceClkModule_EnumMax; module++)
            {
                if(title.mhzMap[profile][module])
                {
                    out->Add("%s_%s=%u\n", profileCode, ounceclkFormatModule(static_cast<OunceClkModule>(module), false), title.mhzMap[profile][module]);
                }
            }
            if(title.fanProfiles[profile])
            {
                out->Add("%s_%s=%u\n", profileCode, FanProfileKey, title.fanProfiles[profile]);
            }
        }
    }

    return !out->HasFailed();
}
