#pragma once
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace tape
{
constexpr int kTracks = 16;
constexpr int kInputs = 8;
constexpr int kRate   = 48000;
constexpr int kChunk  = kRate;          // one second of tape

// The reel itself: a sparse float32 file, streamed through a small RAM window that
// follows the play head. Only the IO thread touches the disk.
class TapeStore
{
public:
    TapeStore (std::filesystem::path folder, int seconds);   // throws std::runtime_error
    ~TapeStore();                                            // flushes everything
    TapeStore (const TapeStore&) = delete;

    int64_t length() const { return (int64_t) numChunks * kChunk; }

    // ---- audio thread ----
    void beginCallback() { epoch.fetch_add (1); }
    void endCallback()   { epoch.fetch_add (1); }
    float* chunkData (int chunk) const          // kTracks * kChunk floats, or null if not loaded
    {
        if (chunk < 0 || chunk >= numChunks) return nullptr;
        auto* s = table[(size_t) chunk].load();
        return s ? s->data.data() : nullptr;
    }
    void markDirty (int chunk, uint32_t tracks)
    {
        if (auto* s = table[(size_t) chunk].load()) s->dirty.fetch_or (tracks);
    }
    bool ready (int64_t pos) const
    {
        const int c = (int) (pos / kChunk);
        return chunkData (c) && (c + 1 >= numChunks || chunkData (c + 1));
    }
    void setHeads (int64_t play, int64_t record, bool isWinding)
    {
        playHead = play; recHead = record; winding = isWinding;
    }
    void newPass() { pass.fetch_add (1); }

    // ---- any other thread ----
    void flush();                               // blocks until all recorded audio is on disk
    bool restoreLastPass();                     // transport must be stopped
    bool hasError() const { return ioError; }

private:
    struct Slot { std::vector<float> data; int chunk = -1; std::atomic<uint32_t> dirty { 0 }; };

    void run();
    bool service();                             // true if it did some work
    bool flushSlot (Slot&);
    void backup (int chunk, uint32_t tracks);
    void detach (Slot&);
    bool doRestore();
    void prune();
    bool readTrack (int chunk, int track, float*);
    bool writeTrack (int chunk, int track, const float*);
    std::filesystem::path passFile (int) const;

    std::filesystem::path dir, safety;
    void* file = nullptr;
    int numChunks;
    std::vector<std::atomic<Slot*>> table;
    std::vector<std::unique_ptr<Slot>> slots;
    std::vector<int> backupPass;
    std::vector<uint32_t> backupMask;

    std::atomic<uint64_t> epoch { 0 };
    std::atomic<int64_t> playHead { 0 }, recHead { -1 };
    std::atomic<bool> winding { false }, ioError { false }, quit { false };
    std::atomic<int> pass { 0 };

    std::mutex m;
    std::condition_variable cv;
    bool wantFlush = false, wantRestore = false, restoreResult = false;
    std::thread thread;
};
}
