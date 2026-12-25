#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winioctl.h>
#include "TapeStore.h"
#include "Rules.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <stdexcept>

namespace fs = std::filesystem;
namespace tape
{
static constexpr int kSlots = 24, kAhead = 8, kBehind = 2;
static constexpr DWORD kTrackBytes = kChunk * sizeof (float);

struct BackupHeader { int32_t chunk, track, hasAudio; };

TapeStore::TapeStore (fs::path folder, int seconds)
    : dir (std::move (folder)), safety (dir / "safety"), numChunks (seconds),
      table ((size_t) seconds), backupPass ((size_t) seconds, 0), backupMask ((size_t) seconds, 0)
{
    fs::create_directories (safety);
    // No write sharing: two copies of the app must never record on one reel.
    HANDLE h = CreateFileW ((dir / "tape.raw").c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ,
                            nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        throw std::runtime_error ("Can't open this reel. Is it already open in another window?");
    file = h;

    LARGE_INTEGER want, have;
    want.QuadPart = (LONGLONG) numChunks * kTracks * kTrackBytes;
    GetFileSizeEx (h, &have);
    if (have.QuadPart < want.QuadPart)
    {
        DWORD got;
        DeviceIoControl (h, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &got, nullptr);
        if (! SetFilePointerEx (h, want, nullptr, FILE_BEGIN) || ! SetEndOfFile (h))
        {
            CloseHandle (h);
            throw std::runtime_error ("Can't make room for the reel on this disk.");
        }
    }

    int last = 0;
    for (auto& e : fs::directory_iterator (safety))
        last = std::max (last, std::atoi (e.path().stem().string().c_str()));
    pass = last;

    for (int i = 0; i < kSlots; ++i)
    {
        slots.push_back (std::make_unique<Slot>());
        slots.back()->data.assign ((size_t) kTracks * kChunk, 0.0f);
    }
    thread = std::thread ([this] { run(); });
}

TapeStore::~TapeStore()
{
    quit = true;
    cv.notify_all();
    thread.join();
    for (auto& s : slots) if (s->dirty) flushSlot (*s);
    FlushFileBuffers ((HANDLE) file);
    CloseHandle ((HANDLE) file);
}

static bool transfer (HANDLE h, int64_t offset, void* data, bool write)
{
    OVERLAPPED o {};
    o.Offset = (DWORD) (offset & 0xffffffff);
    o.OffsetHigh = (DWORD) (offset >> 32);
    DWORD done = 0;
    const BOOL ok = write ? WriteFile (h, data, kTrackBytes, &done, &o)
                          : ReadFile  (h, data, kTrackBytes, &done, &o);
    return ok && done == kTrackBytes;
}
static int64_t offsetOf (int chunk, int track) { return ((int64_t) chunk * kTracks + track) * kTrackBytes; }

bool TapeStore::readTrack (int c, int t, float* d)
{
    if (transfer ((HANDLE) file, offsetOf (c, t), d, false)) return true;
    ioError = true;
    return false;
}
bool TapeStore::writeTrack (int c, int t, const float* d)
{
    if (transfer ((HANDLE) file, offsetOf (c, t), const_cast<float*> (d), true)) return true;
    ioError = true;
    return false;
}

fs::path TapeStore::passFile (int p) const
{
    char name[32];
    std::snprintf (name, sizeof name, "%06d.take", p);
    return safety / name;
}

// Keep what a take is about to erase, once per track-second per take.
void TapeStore::backup (int chunk, uint32_t tracks)
{
    const int p = pass;
    if (backupPass[(size_t) chunk] != p) { backupPass[(size_t) chunk] = p; backupMask[(size_t) chunk] = 0; }
    const uint32_t todo = tracks & ~backupMask[(size_t) chunk];
    if (todo == 0) return;
    const bool fresh = ! fs::exists (passFile (p));
    std::ofstream out (passFile (p), std::ios::binary | std::ios::app);
    std::vector<float> old ((size_t) kChunk);
    for (int t = 0; t < kTracks; ++t)
    {
        if (! (todo >> t & 1) || ! readTrack (chunk, t, old.data())) continue;
        const bool audio = std::any_of (old.begin(), old.end(), [] (float x) { return x != 0.0f; });
        BackupHeader h { chunk, t, audio ? 1 : 0 };
        out.write ((const char*) &h, sizeof h);
        if (audio) out.write ((const char*) old.data(), kTrackBytes);
    }
    if (! out) ioError = true;
    backupMask[(size_t) chunk] |= todo;
    out.close();
    if (fresh) prune();
}

void TapeStore::prune()
{
    std::error_code ec;
    std::map<int, fs::path> files;
    long long total = 0;
    for (auto& e : fs::directory_iterator (safety, ec))
        if (e.path().extension() == ".take")
        {
            files[std::atoi (e.path().stem().string().c_str())] = e.path();
            total += (long long) e.file_size (ec);
        }
    while (total > rules::safetyBytes && files.size() > 1)
    {
        total -= (long long) fs::file_size (files.begin()->second, ec);
        fs::remove (files.begin()->second, ec);
        files.erase (files.begin());
    }
}

bool TapeStore::flushSlot (Slot& s)
{
    const uint32_t tracks = s.dirty.exchange (0);
    if (! tracks) return false;
    backup (s.chunk, tracks);
    uint32_t failed = 0;
    for (int t = 0; t < kTracks; ++t)
        if ((tracks >> t & 1) && ! writeTrack (s.chunk, t, s.data.data() + (size_t) t * kChunk))
            failed |= 1u << t;
    if (failed) s.dirty.fetch_or (failed);      // keep it in RAM and try again
    return ! failed;
}

// Take a chunk away from the audio thread, waiting out any callback that may be using it.
void TapeStore::detach (Slot& s)
{
    if (s.chunk < 0) return;
    table[(size_t) s.chunk].store (nullptr);
    const auto e = epoch.load();
    if (e & 1) while (epoch.load() == e) std::this_thread::yield();
}

bool TapeStore::service()
{
    const int64_t rec = recHead;
    const int recChunk = rec >= 0 ? (int) (rec / kChunk) : -100;

    // Write finished seconds; leave the one under the record head alone.
    bool worked = false;
    for (auto& s : slots)
        if (s->dirty && std::abs (s->chunk - recChunk) > 0)
            worked |= flushSlot (*s);

    if (winding) return worked;

    const int here = (int) (playHead.load() / kChunk);
    auto wanted = [&] (int c) { return (c >= here - kBehind - 1 && c <= here + kAhead) || std::abs (c - recChunk) <= 1; };

    for (int i = 0; i <= kAhead + kBehind; ++i)
    {
        const int c = i <= kAhead ? here + i : here - (i - kAhead);
        if (c < 0 || c >= numChunks || table[(size_t) c].load()) continue;
        Slot* victim = nullptr;
        for (auto& s : slots)
            if (! s->dirty && (s->chunk < 0 || ! wanted (s->chunk))) { victim = s.get(); if (s->chunk < 0) break; }
        if (! victim) return worked;
        detach (*victim);
        if (victim->dirty)                      // written between the check and the detach
        {
            table[(size_t) victim->chunk].store (victim);
            return true;
        }
        victim->chunk = -1;
        for (int t = 0; t < kTracks; ++t)
            if (! readTrack (c, t, victim->data.data() + (size_t) t * kChunk)) return false;
        victim->chunk = c;
        table[(size_t) c].store (victim);
        return true;                            // re-check priorities after each second loaded
    }
    return worked;
}

bool TapeStore::doRestore()
{
    int p = 0;
    for (auto& e : fs::directory_iterator (safety))
        if (e.path().extension() == ".take") p = std::max (p, std::atoi (e.path().stem().string().c_str()));
    if (p == 0) return false;

    for (auto& s : slots) { detach (*s); s->chunk = -1; }
    bool ok = true;
    {
        std::ifstream in (passFile (p), std::ios::binary);
        BackupHeader h;
        std::vector<float> d ((size_t) kChunk);
        while (in.read ((char*) &h, sizeof h))
        {
            if (h.chunk < 0 || h.chunk >= numChunks || h.track < 0 || h.track >= kTracks) { ok = false; break; }
            if (h.hasAudio) { if (! in.read ((char*) d.data(), kTrackBytes)) { ok = false; break; } }
            else std::fill (d.begin(), d.end(), 0.0f);
            ok &= writeTrack (h.chunk, h.track, d.data());
        }
    }
    if (ok) { std::error_code ec; fs::remove (passFile (p), ec); }
    pass.fetch_add (1);
    return ok;
}

void TapeStore::run()
{
    while (! quit)
    {
        const bool worked = service();
        std::unique_lock lock (m);
        if (wantFlush || wantRestore)
        {
            lock.unlock();
            bool clean = true;
            for (auto& s : slots) if (s->dirty) { flushSlot (*s); clean &= s->dirty == 0; }
            lock.lock();
            if (wantRestore) { restoreResult = clean && doRestore(); wantRestore = false; }
            wantFlush = false;
            cv.notify_all();
        }
        else if (! worked)
            cv.wait_for (lock, std::chrono::milliseconds (5));
    }
}

void TapeStore::flush()
{
    std::unique_lock lock (m);
    wantFlush = true;
    cv.notify_all();
    cv.wait (lock, [this] { return ! wantFlush; });
}

bool TapeStore::restoreLastPass()
{
    std::unique_lock lock (m);
    wantRestore = true;
    cv.notify_all();
    cv.wait (lock, [this] { return ! wantRestore; });
    return restoreResult;
}
}
