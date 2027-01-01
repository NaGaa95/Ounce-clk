#include "updater.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <iterator>
#include <mutex>
#include <cJSON.h>
#include <curl/curl.h>
#include <plugin_cores.h>
#include <switch.h>
#include <ounceclk/client/ipc.h>
#include <ultra.hpp>
#include "ui/display.h"

namespace
{
    constexpr const char* ReleaseUrl = "https://api.github.com/repos/NaGaa95/Ounce-clk/releases/latest";
    constexpr const char* FileUrl = "https://github.com/NaGaa95/Ounce-clk/releases/download/";
    constexpr const char* HashPrefix = "sha256:";

    constexpr const char* ConfigSection = "update";
    constexpr const char* VersionKey = "version";
    constexpr const char* TimeKey = "checked";
    constexpr std::time_t CheckInterval = 12 * 60 * 60;

    constexpr const char* RootPath = "sdmc:/";
    constexpr const char* TempPath = "sdmc:/config/Ounce-clk/update/";
    constexpr const char* Folders[] = {"config/", "kaihen/", "switch/"};
    constexpr const char* NeededFiles[] = {"kaihen/plugins/Ounce-clk/Ounce-clk.nso", "switch/.overlays/Ounce-clk.ovl"};

    constexpr int RestartTries = 80;
    constexpr int RestartAnswers = 12;
    constexpr s64 RestartIntervalNs = 250000000;

    constexpr std::size_t StackSize = 0x20000;
    constexpr std::size_t MaxAnswerSize = 0x80000;

    struct Release
    {
        std::string version;
        std::string notes;
        std::string url;
        std::string hash;
    };

    struct Download
    {
        std::FILE* file;
        Sha256Context hash;
    };

    Thread g_thread;
    bool g_hasThread = false;
    std::atomic_bool g_isCancelled = false;
    std::atomic<Updater::State> g_state = Updater::State::Idle;
    std::atomic_int g_percent = 0;
    std::mutex g_mutex;
    std::string g_version;
    std::string g_notes;

    class Connection
    {
      public:
        Connection()
        {
            NifmInternetConnectionStatus status = {};
            if(R_SUCCEEDED(nifmInitialize(NifmServiceType_User)))
            {
                nifmGetInternetConnectionStatus(nullptr, nullptr, &status);
                nifmExit();
            }
            if(status != NifmInternetConnectionStatus_Connected || R_FAILED(socketInitializeDefault()))
            {
                return;
            }
            this->isOpen = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
            if(!this->isOpen)
            {
                this->Close();
            }
        }

        ~Connection()
        {
            if(this->isOpen)
            {
                this->Close();
            }
        }

        bool IsOpen() const { return this->isOpen; }

      private:
        // Also after a failure, else curl thinks that it's ready the next time
        void Close()
        {
            curl_global_cleanup();
            socketExit();
        }

        bool isOpen = false;
    };

    bool IsNewer(const std::string& version)
    {
        const char* next = version.c_str();
        const char* own = TARGET_VERSION;
        for(int i = 0; i < 3; i++)
        {
            char* nextEnd = nullptr;
            char* ownEnd = nullptr;
            const unsigned long nextNumber = std::strtoul(next, &nextEnd, 10);
            const unsigned long ownNumber = std::strtoul(own, &ownEnd, 10);
            if(nextNumber != ownNumber)
            {
                return nextNumber > ownNumber;
            }
            next = nextEnd + (*nextEnd == '.');
            own = ownEnd + (*ownEnd == '.');
        }
        return false;
    }

    void SetRelease(const Release& release)
    {
        std::scoped_lock lock{g_mutex};
        g_version = release.version;
        g_notes = release.notes;
    }

    int OnProgress(void*, curl_off_t size, curl_off_t doneSize, curl_off_t, curl_off_t)
    {
        g_percent = size > 0 ? static_cast<int>(doneSize * 100 / size) : 0;
        return g_isCancelled;
    }

    std::size_t OnText(char* data, std::size_t size, std::size_t count, void* out)
    {
        std::string* const text = static_cast<std::string*>(out);
        if(text->size() + size * count > MaxAnswerSize)
        {
            return 0;
        }
        text->append(data, size * count);
        return size * count;
    }

    std::size_t OnFile(char* data, std::size_t size, std::size_t count, void* out)
    {
        Download* const download = static_cast<Download*>(out);
        sha256ContextUpdate(&download->hash, data, size * count);
        return std::fwrite(data, 1, size * count, download->file);
    }

    // curl has the console check the certificate
    CURLcode Request(const std::string& url, curl_write_callback write, void* out)
    {
        CURL* const curl = curl_easy_init();
        if(!curl)
        {
            return CURLE_FAILED_INIT;
        }
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "Ounce-clk/" TARGET_VERSION);
        curl_easy_setopt(curl, CURLOPT_PROTOCOLS, CURLPROTO_HTTPS);
        curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTPS);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 15L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, out);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, OnProgress);
        const CURLcode rc = curl_easy_perform(curl);
        curl_easy_cleanup(curl);
        return rc;
    }

    CURLcode GetRelease(Release* out)
    {
        std::string text;
        const CURLcode rc = Request(ReleaseUrl, OnText, &text);
        cJSON* const answer = rc == CURLE_OK ? cJSON_Parse(text.c_str()) : nullptr;
        const auto getText = [](const cJSON* item, const char* name) -> std::string
        {
            const char* const value = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, name));
            return value ? value : "";
        };

        const std::string tag = getText(answer, "tag_name");
        const cJSON* asset = nullptr;
        cJSON_ArrayForEach(asset, cJSON_GetObjectItemCaseSensitive(answer, "assets"))
        {
            const std::string url = getText(asset, "browser_download_url");
            const std::string hash = getText(asset, "digest");
            if(url.starts_with(FileUrl) && url.ends_with(".zip") && hash.starts_with(HashPrefix))
            {
                *out = {tag.starts_with('v') ? tag.substr(1) : tag, getText(answer, "body"), url, hash.substr(std::char_traits<char>::length(HashPrefix))};
                break;
            }
        }
        cJSON_Delete(answer);
        return rc;
    }

    bool GetFile(const Release& release, const std::string& path)
    {
        Download download = {std::fopen(path.c_str(), "wb"), {}};
        if(!download.file)
        {
            return false;
        }
        sha256ContextCreate(&download.hash);
        const CURLcode rc = Request(release.url, OnFile, &download);
        const bool isWritten = !std::fclose(download.file);

        std::uint8_t hash[SHA256_HASH_SIZE];
        sha256ContextGetHash(&download.hash, hash);
        std::string hashText;
        for(const std::uint8_t byte : hash)
        {
            constexpr const char* digits = "0123456789abcdef";
            hashText += {digits[byte >> 4], digits[byte & 0xF]};
        }
        return rc == CURLE_OK && isWritten && hashText == release.hash;
    }

    bool InstallRelease()
    {
        const std::string zipPath = std::string(TempPath) + "release.zip";
        const std::string filesPath = std::string(TempPath) + "files/";
        ult::createDirectory(filesPath);
        {
            const Connection connection;
            Release release;
            if(!connection.IsOpen() || GetRelease(&release) != CURLE_OK || !IsNewer(release.version))
            {
                return false;
            }
            SetRelease(release);
            if(!GetFile(release, zipPath))
            {
                return false;
            }
        }

        g_state = Updater::State::Installing;
        if(!ult::unzipFile(zipPath, filesPath) ||
           !std::all_of(std::begin(NeededFiles), std::end(NeededFiles), [&](const char* file) { return ult::isFile(filesPath + file); }))
        {
            return false;
        }
        bool isInstalled = true;
        for(const std::string& path : ult::getFilesListFromDirectory(filesPath))
        {
            const std::string name = path.substr(filesPath.size());
            if(std::any_of(std::begin(Folders), std::end(Folders), [&](const char* folder) { return name.starts_with(folder); }))
            {
                isInstalled &= ult::moveFile(path, RootPath + name);
            }
        }
        return isInstalled;
    }

    // After its first start the new plugin restarts once more by itself, so it has to answer for a while
    bool RestartPlugin()
    {
        ounceclkIpcExit();
        bool isRestarted = false;
        int answers = 0;
        for(int i = 0; i < RestartTries && answers < RestartAnswers && !g_isCancelled; i++)
        {
            OunceClkIpc_Version plugin = {};
            if(!isRestarted)
            {
                isRestarted = R_SUCCEEDED(ounceclkIpcRestartPlugin());
            }
            else if(R_SUCCEEDED(ounceclkIpcInitialize()))
            {
                ounceclkIpcGetVersion(&plugin);
                ounceclkIpcExit();
            }
            plugin.version[sizeof(plugin.version) - 1] = '\0';
            answers = IsNewer(plugin.version) ? answers + 1 : 0;
            svcSleepThread(RestartIntervalNs);
        }
        return answers == RestartAnswers;
    }

    void Check()
    {
        Release release;
        {
            const Connection connection;
            const CURLcode rc = connection.IsOpen() ? GetRelease(&release) : CURLE_COULDNT_CONNECT;
            // Without a release there's an error 404
            if(rc != CURLE_OK && rc != CURLE_HTTP_RETURNED_ERROR)
            {
                return;
            }
        }
        ult::setIniFileValue(OVERLAY_CONFIG_PATH, ConfigSection, VersionKey, release.version);
        ult::setIniFileValue(OVERLAY_CONFIG_PATH, ConfigSection, TimeKey, std::to_string(std::time(nullptr)));
        if(IsNewer(release.version))
        {
            SetRelease(release);
            g_state = Updater::State::Available;
        }
        else
        {
            g_state = Updater::State::Idle;
        }
    }

    void CheckThread(void*)
    {
        Check();
        Updater::State state = Updater::State::Checking;
        g_state.compare_exchange_strong(state, Updater::State::Idle);
    }

    void InstallThread(void*)
    {
        const bool isInstalled = InstallRelease();
        ult::deleteFileOrDirectory(TempPath);
        if(isInstalled)
        {
            g_state = RestartPlugin() ? Updater::State::Installed : Updater::State::ReloadNeeded;
        }
        else
        {
            g_state = g_isCancelled ? Updater::State::Available : Updater::State::Failed;
        }
    }

    void StartThread(ThreadFunc function)
    {
        g_isCancelled = false;
        g_hasThread = R_SUCCEEDED(pluginThreadCreate(&g_thread, function, nullptr, nullptr, StackSize, 0x2c));
        if(g_hasThread && R_FAILED(threadStart(&g_thread)))
        {
            threadClose(&g_thread);
            g_hasThread = false;
        }
    }
}

// The system gives memory it had borrowed for the network back a bit later, nobody can use it until then
extern "C" void __libnx_free(void* memory)
{
    for(int i = 0; memory && i < 500; i++)
    {
        MemoryInfo info = {};
        u32 page = 0;
        if(R_SUCCEEDED(svcQueryMemory(&info, &page, reinterpret_cast<u64>(memory))) && (info.perm & Perm_Rw) == Perm_Rw)
        {
            std::free(memory);
            return;
        }
        svcSleepThread(1000000);
    }
}

void Updater::Start()
{
    const std::string version = ult::parseValueFromIniSection(OVERLAY_CONFIG_PATH, ConfigSection, VersionKey);
    if(IsNewer(version))
    {
        SetRelease({.version = version});
        g_state = State::Available;
    }

    const std::time_t now = std::time(nullptr);
    const std::time_t last = std::strtoll(ult::parseValueFromIniSection(OVERLAY_CONFIG_PATH, ConfigSection, TimeKey).c_str(), nullptr, 10);
    if(now >= last && now - last < CheckInterval)
    {
        return;
    }
    if(g_state == State::Idle)
    {
        g_state = State::Checking;
    }
    StartThread(CheckThread);
    if(!g_hasThread && g_state == State::Checking)
    {
        g_state = State::Idle;
    }
}

void Updater::Stop()
{
    Cancel();
    if(g_hasThread)
    {
        threadWaitForExit(&g_thread);
        threadClose(&g_thread);
        g_hasThread = false;
    }
}

void Updater::Install()
{
    Stop();
    g_percent = 0;
    g_state = State::Downloading;
    StartThread(InstallThread);
    if(!g_hasThread)
    {
        g_state = State::Failed;
    }
}

void Updater::Cancel()
{
    g_isCancelled = true;
    State state = State::Failed;
    g_state.compare_exchange_strong(state, State::Available);
}

Updater::State Updater::GetState()
{
    return g_state;
}

std::string Updater::GetVersion()
{
    std::scoped_lock lock{g_mutex};
    return g_version;
}

std::string Updater::GetNotes()
{
    std::scoped_lock lock{g_mutex};
    return g_notes;
}

int Updater::GetPercent()
{
    return g_percent;
}
