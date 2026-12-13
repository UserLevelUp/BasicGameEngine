#pragma once
#include <Windows.h>
#include <cstdint>
#include <cstddef>
#include <string>
#include <type_traits>

// Cross-process ABI v1. ID 1 is the Studio preview material.
// The fixed-size mapping never contains addresses, handles or C++ containers.
struct BgeMaterial {
    uint32_t id = 1, revision = 1, rgb = 0x38bdb0, spin = 30;
};
class BgeMaterialExchange {
    struct Data {
        uint32_t magic, size, offset;
        LONG active;
        BgeMaterial slots[2];
    };
    static_assert(sizeof(Data) == 48 && std::is_trivially_copyable_v<Data>);
    static constexpr uint32_t Magic = 0x31454742;
    HANDLE mutex_ = nullptr, mapping_ = nullptr;
    Data* data_ = nullptr;
    struct Lock {
        HANDLE handle;
        DWORD result;
        explicit Lock(HANDLE h) : handle(h), result(h ? WaitForSingleObject(h,0) : WAIT_FAILED) {}
        explicit operator bool() const { return result == WAIT_OBJECT_0 || result == WAIT_ABANDONED; }
        ~Lock() { if (*this) ReleaseMutex(handle); }
    };
    bool Valid() const {
        if (!data_ || data_->magic != Magic || data_->size != sizeof(Data) ||
            data_->offset != offsetof(Data,slots) || (data_->active != 0 && data_->active != 1)) return false;
        const auto& v = data_->slots[data_->active];
        return v.id == 1 && v.revision != 0 && v.rgb <= 0xffffff && v.spin <= 360;
    }
public:
    BgeMaterialExchange() = default;
    BgeMaterialExchange(const BgeMaterialExchange&) = delete;
    BgeMaterialExchange& operator=(const BgeMaterialExchange&) = delete;
    ~BgeMaterialExchange() {
        if (data_) UnmapViewOfFile(data_);
        if (mapping_) CloseHandle(mapping_);
        if (mutex_) CloseHandle(mutex_);
    }
    bool Open(const std::wstring& session, bool create) {
        if (mutex_ || session.empty()) return false;
        const auto name = L"Local\\BGE.Material.v1." + session;
        const auto guard = name + L".Lock";
        mutex_ = create ? CreateMutexW(nullptr,FALSE,guard.c_str())
                        : OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE,FALSE,guard.c_str());
        Lock lock(mutex_);
        if (!lock) return false;
        mapping_ = create ? CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Data),name.c_str())
                          : OpenFileMappingW(FILE_MAP_WRITE,FALSE,name.c_str());
        if (!mapping_) return false;
        bool fresh = create && GetLastError() != ERROR_ALREADY_EXISTS;
        data_ = static_cast<Data*>(MapViewOfFile(mapping_,FILE_MAP_WRITE,0,0,sizeof(Data)));
        if (!data_) return false;
        if (fresh) *data_ = Data{Magic,sizeof(Data),offsetof(Data,slots),0,{}};
        return Valid();
    }
    bool Read(BgeMaterial& result) const {
        Lock lock(mutex_);
        if (!lock || !Valid()) return false;
        result = data_->slots[data_->active];
        return true;
    }
    enum class Update { Ok, Busy, Invalid, Stale };
    Update Commit(BgeMaterial value) {
        Lock lock(mutex_);
        if (!lock) return Update::Busy;
        if (!Valid() || value.id != 1 || value.rgb > 0xffffff || value.spin > 360 ||
            value.revision == UINT32_MAX) return Update::Invalid;
        if (value.revision != data_->slots[data_->active].revision) return Update::Stale;
        ++value.revision;
        LONG next = 1 - data_->active;
        data_->slots[next] = value;
        // On abandonment only the published slot is authoritative.
        InterlockedExchange(&data_->active,next);
        return Update::Ok;
    }
};
