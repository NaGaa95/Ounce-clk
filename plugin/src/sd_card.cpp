#include "sd_card.h"

#include <algorithm>

namespace
{
    FsFileSystem g_fileSystem;
    bool g_isOpen = false;

    // fs always reads FS_MAX_PATH bytes
    struct Path
    {
        char text[FS_MAX_PATH] = {};

        explicit Path(const char* path, const char* suffix = "")
        {
            std::snprintf(this->text, sizeof(this->text), "%s%s", path, suffix);
        }
    };

    bool WriteNew(const Path& path, const void* data, std::size_t size)
    {
        fsFsDeleteFile(&g_fileSystem, path.text);
        if(R_FAILED(fsFsCreateFile(&g_fileSystem, path.text, static_cast<s64>(size), 0)))
        {
            return false;
        }

        FsFile file;
        if(R_FAILED(fsFsOpenFile(&g_fileSystem, path.text, FsOpenMode_Write, &file)))
        {
            return false;
        }
        const Result rc = size ? fsFileWrite(&file, 0, data, size, FsWriteOption_Flush) : 0;
        fsFileClose(&file);
        return R_SUCCEEDED(rc);
    }

    bool Exists(const Path& path)
    {
        FsDirEntryType type;
        return R_SUCCEEDED(fsFsGetEntryType(&g_fileSystem, path.text, &type)) && type == FsDirEntryType_File;
    }

    constexpr const char* TemporarySuffix = ".tmp";
}

Result SdCard::Initialize()
{
    Result rc = fsInitialize();
    if(R_FAILED(rc))
    {
        return rc;
    }

    rc = fsOpenSdCardFileSystem(&g_fileSystem);
    if(R_FAILED(rc))
    {
        fsExit();
        return rc;
    }

    g_isOpen = true;
    return 0;
}

void SdCard::Exit()
{
    if(g_isOpen)
    {
        g_isOpen = false;
        fsFsClose(&g_fileSystem);
        fsExit();
    }
}

bool SdCard::Read(const char* path, TextBuffer* out, std::size_t maxSize)
{
    // Write() was interrupted
    const Path file(path);
    const Path temporary(path, TemporarySuffix);
    if(!Exists(file) && Exists(temporary))
    {
        fsFsRenameFile(&g_fileSystem, temporary.text, file.text);
    }

    FsFile handle;
    if(R_FAILED(fsFsOpenFile(&g_fileSystem, file.text, FsOpenMode_Read, &handle)))
    {
        return false;
    }

    s64 size = 0;
    u64 readSize = 0;
    Result rc = fsFileGetSize(&handle, &size);
    bool isRead = R_SUCCEEDED(rc) && size >= 0 && static_cast<u64>(size) <= maxSize && out->Reserve(static_cast<std::size_t>(size));
    if(isRead && size)
    {
        rc = fsFileRead(&handle, 0, out->GetData(), static_cast<u64>(size), FsReadOption_None, &readSize);
        isRead = R_SUCCEEDED(rc) && readSize == static_cast<u64>(size);
    }
    fsFileClose(&handle);

    out->SetSize(isRead ? static_cast<std::size_t>(readSize) : 0);
    return isRead;
}

bool SdCard::Write(const char* path, const void* data, std::size_t size)
{
    const Path file(path);
    const Path temporary(path, TemporarySuffix);
    if(!WriteNew(temporary, data, size))
    {
        return false;
    }

    fsFsDeleteFile(&g_fileSystem, file.text);
    return R_SUCCEEDED(fsFsRenameFile(&g_fileSystem, temporary.text, file.text));
}

bool SdCard::Append(const char* path, const void* data, std::size_t size, std::int64_t maxSize, const char* header)
{
    const Path file(path);
    FsFile handle;
    if(R_SUCCEEDED(fsFsOpenFile(&g_fileSystem, file.text, FsOpenMode_Write | FsOpenMode_Append, &handle)))
    {
        s64 fileSize = 0;
        Result rc = fsFileGetSize(&handle, &fileSize);
        const bool isFull = R_SUCCEEDED(rc) && fileSize > maxSize;
        if(R_SUCCEEDED(rc) && !isFull)
        {
            rc = fsFileWrite(&handle, fileSize, data, size, FsWriteOption_Flush);
        }
        fsFileClose(&handle);
        if(!isFull)
        {
            return R_SUCCEEDED(rc);
        }
    }

    TextBuffer text;
    text.Add("%s%.*s", header, static_cast<int>(size), static_cast<const char*>(data));
    return !text.HasFailed() && WriteNew(file, text.GetText(), text.GetSize());
}

std::uint64_t SdCard::GetModifiedTime(const char* path)
{
    FsTimeStampRaw timestamp = {};
    if(R_FAILED(fsFsGetFileTimeStampRaw(&g_fileSystem, Path(path).text, &timestamp)))
    {
        return 0;
    }
    return std::max<std::uint64_t>(timestamp.modified, 1);
}

void SdCard::CreateDirectory(const char* path)
{
    fsFsCreateDirectory(&g_fileSystem, Path(path).text);
}
