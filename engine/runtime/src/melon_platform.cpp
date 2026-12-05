// melonDS Platform interface: host services the emulation core calls back into.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

#include "Platform.h"
#include "SPI_Firmware.h"
#include "gx_hook.hpp"
#include "runtime_internal.hpp"
#include "mic_sample_data.hpp"

namespace ntr {
namespace {
std::atomic<bool> g_mic_blow{false};
std::atomic<bool> g_mic_sample{false};
std::atomic<bool> g_lid_closed{false};
}
void set_mic_blow(bool on) { g_mic_blow.store(on, std::memory_order_relaxed); }
void set_render_timing(bool on) { melonDS::FfccRenderTiming = on ? 1 : 0; }
bool mic_blow() { return g_mic_blow.load(std::memory_order_relaxed); }
void set_mic_sample(bool on) { g_mic_sample.store(on, std::memory_order_relaxed); }
bool mic_sample_active() { return g_mic_sample.load(std::memory_order_relaxed); }
void set_lid_closed(bool closed) { g_lid_closed.store(closed, std::memory_order_relaxed); }
bool lid_closed() { return g_lid_closed.load(std::memory_order_relaxed); }
}  // namespace ntr

namespace melonDS::Platform {

void SignalStop(StopReason reason, void* userdata) { ntr::log("melonDS stop signal (%d)\n", int(reason)); }

// ---- files ----

struct FileHandle {
    std::FILE* f;
};

std::string GetLocalFilePath(const std::string& filename) { return filename; }

FileHandle* OpenFile(const std::string& path, FileMode mode) {
    if ((mode & FileMode::ReadWrite) == FileMode::None) return nullptr;
    bool exists = std::filesystem::exists(path);
    if ((mode & FileMode::NoCreate) && !exists) return nullptr;
    const char* m;
    if (mode & FileMode::Append)
        m = (mode & FileMode::Read) ? "a+b" : "ab";
    else if ((mode & FileMode::Write) && (mode & FileMode::Read))
        m = ((mode & FileMode::Preserve) && exists) ? "r+b" : "w+b";
    else if (mode & FileMode::Write)
        m = ((mode & FileMode::Preserve) && exists) ? "r+b" : "wb";
    else
        m = "rb";
    std::FILE* f = std::fopen(path.c_str(), m);
    if (!f) return nullptr;
    return new FileHandle{f};
}

FileHandle* OpenLocalFile(const std::string& path, FileMode mode) { return OpenFile(path, mode); }
bool FileExists(const std::string& name) { return std::filesystem::exists(name); }
bool LocalFileExists(const std::string& name) { return FileExists(name); }
bool CheckFileWritable(const std::string& filepath) {
    FileHandle* f = OpenFile(filepath, FileMode::Append);
    if (!f) return false;
    CloseFile(f);
    return true;
}
bool CheckLocalFileWritable(const std::string& filepath) { return CheckFileWritable(filepath); }
bool CloseFile(FileHandle* file) {
    bool ok = std::fclose(file->f) == 0;
    delete file;
    return ok;
}
bool IsEndOfFile(FileHandle* file) { return std::feof(file->f) != 0; }
bool FileReadLine(char* str, int count, FileHandle* file) { return std::fgets(str, count, file->f) != nullptr; }
u64 FilePosition(FileHandle* file) { return u64(std::ftell(file->f)); }
bool FileSeek(FileHandle* file, s64 offset, FileSeekOrigin origin) {
    int o = origin == FileSeekOrigin::Start ? SEEK_SET : origin == FileSeekOrigin::Current ? SEEK_CUR : SEEK_END;
    return std::fseek(file->f, long(offset), o) == 0;
}
void FileRewind(FileHandle* file) { std::rewind(file->f); }
u64 FileRead(void* data, u64 size, u64 count, FileHandle* file) { return std::fread(data, size_t(size), size_t(count), file->f); }
bool FileFlush(FileHandle* file) { return std::fflush(file->f) == 0; }
u64 FileWrite(const void* data, u64 size, u64 count, FileHandle* file) {
    return std::fwrite(data, size_t(size), size_t(count), file->f);
}
u64 FileWriteFormatted(FileHandle* file, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = std::vfprintf(file->f, fmt, ap);
    va_end(ap);
    return n < 0 ? 0 : u64(n);
}
u64 FileLength(FileHandle* file) {
    long pos = std::ftell(file->f);
    std::fseek(file->f, 0, SEEK_END);
    long len = std::ftell(file->f);
    std::fseek(file->f, pos, SEEK_SET);
    return u64(len);
}

// ---- logging ----

void Log(LogLevel level, const char* fmt, ...) {
    if (level == LogLevel::Debug) return;
    va_list ap;
    va_start(ap, fmt);
    std::fprintf(stderr, "[melonDS] ");
    std::vfprintf(stderr, fmt, ap);
    va_end(ap);
}

// ---- threads ----

struct Thread {
    std::thread t;
};
Thread* Thread_Create(std::function<void()> func) { return new Thread{std::thread(std::move(func))}; }
void Thread_Free(Thread* thread) {
    if (thread->t.joinable()) thread->t.detach();
    delete thread;
}
void Thread_Wait(Thread* thread) {
    if (thread->t.joinable()) thread->t.join();
}

struct Semaphore {
    std::mutex m;
    std::condition_variable cv;
    int count = 0;
};
Semaphore* Semaphore_Create() { return new Semaphore; }
void Semaphore_Free(Semaphore* sema) { delete sema; }
void Semaphore_Reset(Semaphore* sema) {
    std::lock_guard lock(sema->m);
    sema->count = 0;
}
void Semaphore_Wait(Semaphore* sema) {
    std::unique_lock lock(sema->m);
    sema->cv.wait(lock, [&] { return sema->count > 0; });
    sema->count--;
}
bool Semaphore_TryWait(Semaphore* sema, int timeout_ms) {
    std::unique_lock lock(sema->m);
    if (!sema->cv.wait_for(lock, std::chrono::milliseconds(timeout_ms), [&] { return sema->count > 0; })) return false;
    sema->count--;
    return true;
}
void Semaphore_Post(Semaphore* sema, int count) {
    {
        std::lock_guard lock(sema->m);
        sema->count += count;
    }
    sema->cv.notify_all();
}

struct Mutex {
    std::mutex m;
};
Mutex* Mutex_Create() { return new Mutex; }
void Mutex_Free(Mutex* mutex) { delete mutex; }
void Mutex_Lock(Mutex* mutex) { mutex->m.lock(); }
void Mutex_Unlock(Mutex* mutex) { mutex->m.unlock(); }
bool Mutex_TryLock(Mutex* mutex) { return mutex->m.try_lock(); }

void Sleep(u64 usecs) { std::this_thread::sleep_for(std::chrono::microseconds(usecs)); }
u64 GetMSCount() {
    using namespace std::chrono;
    return u64(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}
u64 GetUSCount() {
    using namespace std::chrono;
    return u64(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}

// ---- persistence ----

void WriteNDSSave(const u8* savedata, u32 savelen, u32 writeoffset, u32 writelen, void* userdata) {
    auto* rt = static_cast<ntr::RuntimeImpl*>(userdata);
    if (rt && !rt->loading_state) rt->host.on_save(savedata, savelen);
}
void WriteGBASave(const u8*, u32, u32, u32, void*) {}
void WriteFirmware(const Firmware&, u32, u32, void*) {}
void WriteDateTime(int, int, int, int, int, int, void*) {}

// ---- wireless and internet: none. The console's Wi-Fi sends into nothing and hears no one, as a DS out of range
// of every other DS and access point does (single player only: the game's battle mode finds no one) ----

void MP_Begin(void*) {}
void MP_End(void*) {}
int MP_SendPacket(u8*, int, u64, void*) { return 0; }
int MP_RecvPacket(u8*, u64*, void*) { return 0; }
int MP_SendCmd(u8*, int, u64, void*) { return 0; }
int MP_SendReply(u8*, int, u64, u16, void*) { return 0; }
int MP_SendAck(u8*, int, u64, void*) { return 0; }
int MP_RecvHostPacket(u8*, u64*, void*) { return 0; }
u16 MP_RecvReplies(u8*, u64, u16, void*) { return 0; }
int Net_SendPacket(u8*, int len, void*) { return len; }
int Net_RecvPacket(u8*, void*) { return 0; }

// ---- peripherals the game does not use ----

void Camera_Start(int, void*) {}
void Camera_Stop(int, void*) {}
void Camera_CaptureFrame(int, u32*, int, int, bool, void*) {}
void Mic_Start(void*) {}
void Mic_Stop(void*) {}
// The microphone hears loud noise while the frontend holds its "blow" input (ntr::set_mic_blow): enough for games
// that ask to blow into the mic or shout. Otherwise it hears nothing.
int Mic_ReadInput(s16* data, int maxlength, void*) {
    if (ntr::mic_sample_active()) {
        // The supplied sample is 8 kHz; the DS microphone is clocked at roughly 47.6 kHz.
        // Hold the last source value for the appropriate number of output samples and loop while held.
        static uint32_t source_pos = 0;
        static uint32_t rate_phase = 0;
        for (int i = 0; i < maxlength; i++) {
            data[i] = s16((int(ntr::mic_sample::kSamples[source_pos]) - 128) << 8);
            rate_phase += 8000;
            while (rate_phase >= 47619) {
                rate_phase -= 47619;
                source_pos++;
                if (source_pos >= ntr::mic_sample::kSampleCount) source_pos = 0;
            }
        }
        return maxlength;
    }
    if (!ntr::mic_blow()) return 0;
    static u32 seed = 0x12345678u;
    for (int i = 0; i < maxlength; i++) {
        seed = seed * 1664525u + 1013904223u;
        data[i] = s16((int(seed >> 16) - 32768) * 3 / 4);  // white noise, about +/-24000
    }
    return maxlength;
}
AACDecoder* AAC_Init() { return nullptr; }
void AAC_DeInit(AACDecoder*) {}
bool AAC_Configure(AACDecoder*, int, int) { return false; }
bool AAC_DecodeFrame(AACDecoder*, const void*, int, void*, int) { return false; }
bool Addon_KeyDown(KeyType, void*) { return false; }
void Addon_RumbleStart(u32, void*) {}
void Addon_RumbleStop(void*) {}
float Addon_MotionQuery(MotionQueryType, void*) { return 0.0f; }
DynamicLibrary* DynamicLibrary_Load(const char*) { return nullptr; }
void DynamicLibrary_Unload(DynamicLibrary*) {}
void* DynamicLibrary_LoadFunction(DynamicLibrary*, const char*) { return nullptr; }

}  // namespace melonDS::Platform
