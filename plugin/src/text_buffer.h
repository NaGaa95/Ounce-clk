#pragma once

#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>

class TextBuffer
{
  public:
    TextBuffer() {}
    ~TextBuffer() { std::free(this->data); }
    TextBuffer(const TextBuffer&) = delete;
    TextBuffer& operator=(const TextBuffer&) = delete;

    bool Reserve(std::size_t newSize)
    {
        if(newSize < this->capacity)
        {
            return true;
        }

        std::size_t newCapacity = this->capacity ? this->capacity : 0x400;
        while(newCapacity <= newSize)
        {
            newCapacity *= 2;
        }

        char* newData = static_cast<char*>(std::realloc(this->data, newCapacity));
        if(!newData)
        {
            this->hasFailed = true;
            return false;
        }

        this->data = newData;
        this->capacity = newCapacity;
        return true;
    }

    void Add(const char* format, ...) __attribute__((format(printf, 2, 3)))
    {
        va_list args;
        va_start(args, format);
        this->AddList(format, args);
        va_end(args);
    }

    void AddList(const char* format, va_list args)
    {
        va_list copy;
        va_copy(copy, args);
        const int length = std::vsnprintf(nullptr, 0, format, copy);
        va_end(copy);

        if(length < 0 || !this->Reserve(this->size + static_cast<std::size_t>(length)))
        {
            this->hasFailed = true;
            return;
        }

        std::vsnprintf(this->data + this->size, static_cast<std::size_t>(length) + 1, format, args);
        this->size += static_cast<std::size_t>(length);
    }

    // After writing to GetData()
    void SetSize(std::size_t newSize)
    {
        this->size = newSize;
        if(this->data)
        {
            this->data[newSize] = '\0';
        }
    }

    bool HasFailed() const { return this->hasFailed; }
    std::size_t GetSize() const { return this->size; }
    char* GetData() { return this->data; }
    const char* GetText() const { return this->data ? this->data : ""; }

  private:
    char* data = nullptr;
    std::size_t size = 0;
    std::size_t capacity = 0;
    bool hasFailed = false;
};
