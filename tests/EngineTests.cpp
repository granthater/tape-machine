// Drives the real engine and real reel files with simulated audio, no sound card.
#include "TapeMachine.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <string>

using namespace tape;
namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(x) do { if (! (x)) { std::printf ("FAIL line %d: %s\n", __LINE__, #x); ++failures; } } while (0)
#define NEED(x)  do { if (! (x)) { std::printf ("FAIL line %d: %s\n", __LINE__, #x); std::exit (1); } } while (0)

static float noise (int64_t n, int seed)        // repeatable, never exactly 0
{
    auto h = (uint64_t) n * 0x9E3779B97F4A7C15ull + (uint64_t) seed * 0xD1B54A32D192ED03ull;
    h ^= h >> 31; h *= 0x94D049BB133111EBull; h ^= h >> 29;
    return ((float) (h % 100000) + 1.0f) / 100001.0f - 0.5f;
}

struct Rig
{
    fs::path dir;
    std::unique_ptr<TapeStore> store;
    std::unique_ptr<TapeMachine> m;
    static constexpr int B = 128;
    int latency = 0;
    int64_t clock = 0;
    std::deque<float> wire;                     // left output, as heard `latency` samples later
    std::function<float (int input, int64_t clock, float heard)> player = [] (int, int64_t, float) { return 0.0f; };

    explicit Rig (const std::string& name, int lat = 0, int secs = 30, bool fresh = true) : latency (lat)
    {
        dir = fs::temp_directory_path() / ("tapetest_" + name);
        if (fresh) fs::remove_all (dir);
        store = std::make_unique<TapeStore> (dir, secs);
        m = std::make_unique<TapeMachine> (*store);
        m->setLatency (lat);
        wire.assign ((size_t) lat, 0.0f);
        for (int i = 0; i < kInputs; ++i) m->inputs[(size_t) i].destL = i;
        for (int i = 0; i < 40; ++i) block();   // let the input gains settle
    }
    void block()
    {
        // The input arriving now was played against output from `latency` samples ago, so
        // feed it in latency-sized pieces when that is smaller than a block.
        int left = B;
        while (left > 0)
        {
            const int n = latency > 0 ? std::min (left, latency) : left;
            float inb[kInputs][B], L[B], R[B];
            const float* ip[kInputs]; float* op[2] = { L, R };
            for (int s = 0; s < n; ++s)
            {
                const float heard = latency > 0 ? wire[(size_t) s] : 0.0f;
                for (int i = 0; i < kInputs; ++i) inb[i][s] = player (i, clock + s, heard);
            }
            for (int i = 0; i < kInputs; ++i) ip[i] = inb[i];
            m->process (ip, kInputs, op, 2, n);
            if (latency > 0) for (int s = 0; s < n; ++s) { wire.pop_front(); wire.push_back (L[s]); }
            clock += n; left -= n;
        }
        // Tests run faster than real time, so give the disk thread its fair share.
        const auto s = m->state();
        if (s == State::cueing) std::this_thread::sleep_for (std::chrono::milliseconds (1));
        else if (s == State::playing)
            for (int i = 0; i < 5000 && ! store->ready (std::min (m->position() + 2 * B, store->length() - 1)); ++i)
                std::this_thread::sleep_for (std::chrono::milliseconds (1));
    }
    void until (State s)
    {
        for (int i = 0; i < 200000; ++i) { block(); if (m->state() == s) return; }
        std::printf ("never reached state %d\n", (int) s); std::exit (1);
    }
    void run (int64_t samples) { for (int64_t e = clock + samples; clock < e;) block(); }
    void stop() { m->stop(); until (State::stopped); run (latency + 2 * B); store->flush(); }
    void go (int64_t p) { m->locate (p); block(); if (m->state() != State::stopped) until (State::stopped); NEED (m->position() == p); }
    void arm (uint32_t mask) { for (int t = 0; t < kTracks; ++t) m->tracks[(size_t) t].armed = mask >> t & 1; }
    std::vector<float> tapeOf (int track)
    {
        store->flush();
        std::vector<float> v ((size_t) store->length());
        std::FILE* f = _wfsopen ((dir / "tape.raw").c_str(), L"rb", 0x40);
        NEED (f);
        for (int c = 0; c < store->length() / kChunk; ++c)
        {
            _fseeki64 (f, ((int64_t) c * kTracks + track) * kChunk * 4, SEEK_SET);
            NEED (std::fread (v.data() + (size_t) c * kChunk, 4, kChunk, f) == (size_t) kChunk);
        }
        std::fclose (f);
        return v;
    }
    // Record `mask` from the current position for about n samples.
    void take (uint32_t mask, int64_t n) { arm (mask); m->record(); until (State::playing); run (n); stop(); arm (0); }
};

// Overdub by playing back exactly what is heard: it must land on the same samples.
static void overdub (const char* name, int lat)
{
    Rig r (name, lat);
    r.player = [] (int i, int64_t c, float) { return i == 0 ? noise (c, 1) : 0.0f; };
    r.take (1, 5 * kRate);
    const auto first = r.tapeOf (0);
    r.go (0);
    r.player = [] (int i, int64_t, float heard) { return i == 1 ? heard : 0.0f; };
    r.take (2, 4 * kRate);
    const auto a = r.tapeOf (0), b = r.tapeOf (1);
    CHECK (a == first);
    double err = 0, sig = 0;
    for (size_t i = 1000; i < 4 * kRate - 1000; ++i) { err += std::pow (b[i] - a[i], 2); sig += std::pow (a[i], 2); }
    CHECK (sig > 1000);
    CHECK (err / sig < 1e-6);
    std::printf ("latency %d: overdub error %.3g of signal\n", lat, err / sig);
    CHECK (r.m->dropouts() == 0);
}

static void punch()
{
    const int lat = 700;
    Rig r ("punch", lat);
    r.player = [] (int, int64_t c, float) { return noise (c, 1); };
    r.take (0b11, 8 * kRate);
    const auto old0 = r.tapeOf (0), old1 = r.tapeOf (1);
    r.go (0);
    r.player = [] (int, int64_t, float) { return 0.9f; };
    r.arm (1);
    r.m->play(); r.until (State::playing);
    r.run (2 * kRate);
    r.m->record(); r.block(); const auto in = r.m->position() - Rig::B;
    CHECK (r.m->isRecording());
    r.run (2 * kRate);
    r.m->record(); r.block(); const auto out = r.m->position() - Rig::B;
    CHECK (! r.m->isRecording());
    r.run (kRate); r.stop();
    const auto n0 = r.tapeOf (0), n1 = r.tapeOf (1);
    CHECK (n1 == old1);
    bool before = true, inside = true, after = true;
    for (int64_t i = 0; i < 8 * kRate; ++i)
    {
        const auto k = (size_t) i;
        if (i < in) before &= n0[k] == old0[k];
        else if (i >= in + 240 && i < out) inside &= std::abs (n0[k] - 0.9f) < 1e-4f;
        else if (i >= out + 240) after &= n0[k] == old0[k];
    }
    CHECK (before); CHECK (inside); CHECK (after);
    std::printf ("punch %lld..%lld, neighbours untouched\n", (long long) in, (long long) out);
}

static void multitrack()
{
    Rig r ("multitrack", 512);
    r.player = [] (int i, int64_t c, float) { return noise (c, 10 + i); };
    r.arm (0xff); r.m->record(); r.until (State::playing);
    const int64_t clock0 = r.clock - Rig::B;    // clock at tape position 0
    r.run (6 * kRate); r.stop();
    for (int t = 0; t < 8; ++t)
    {
        const auto v = r.tapeOf (t);
        bool same = true;
        for (int64_t i = 300; i < 6 * kRate - 300; ++i) same &= std::abs (v[(size_t) i] - noise (i + clock0 + 512, 10 + t)) < 1e-4f;
        CHECK (same);
    }
    for (int t = 8; t < 16; ++t) for (float x : r.tapeOf (t)) if (x != 0) { CHECK (! "blank track has audio"); break; }
    CHECK (r.m->dropouts() == 0);
}

static void submix()    // seven drum mics to a stereo pair
{
    Rig r ("submix");
    for (int i = 0; i < 7; ++i)
    {
        auto& c = r.m->inputs[(size_t) i];
        c.destL = 4; c.destR = 5; c.level = 0.5f; c.pan = i == 0 ? -1.0f : i == 1 ? 1.0f : 0.0f;
    }
    r.m->inputs[7].destL = -1;
    r.player = [] (int, int64_t, float) { return 0.2f; };
    r.run (kRate);
    r.take (0b110000, 2 * kRate);
    const auto l = r.tapeOf (4), rr = r.tapeOf (5);
    const float want = 0.1f + 5 * 0.1f * 0.70710678f;
    CHECK (std::abs (l[kRate] - want) < 1e-3f);
    CHECK (std::abs (rr[kRate] - want) < 1e-3f);
}

static void tail()      // the last notes before STOP still reach the tape
{
    const int lat = 3000;
    Rig r ("tail", lat);
    r.player = [] (int, int64_t, float) { return 0.5f; };
    r.arm (1); r.m->record(); r.until (State::playing); r.run (kRate);
    const auto pressed = r.m->position();
    r.m->stop(); r.until (State::stopped);
    r.m->rewind(); r.run (lat + 1000); r.until (State::stopped); r.store->flush();
    const auto v = r.tapeOf (0);
    CHECK (std::abs (v[(size_t) pressed - 1] - 0.5f) < 1e-4f);
    CHECK (std::abs (v[(size_t) pressed - 2500] - 0.5f) < 1e-4f);
}

static void reopen()
{
    std::vector<float> a;
    {
        Rig r ("reopen");
        r.player = [] (int, int64_t c, float) { return noise (c, 3); };
        r.arm (1); r.m->record(); r.until (State::playing); r.run (3 * kRate);
        r.m->halt();                            // cable pulled mid-take, app closed
    }
    Rig r ("reopen", 0, 30, false);
    a = r.tapeOf (0);
    CHECK (a[2 * kRate] != 0 && a[3 * kRate - 500] != 0);
    bool locked = false;
    try { TapeStore second (r.dir, 30); } catch (const std::exception&) { locked = true; }
    CHECK (locked);
}

static void restore()
{
    Rig r ("restore");
    r.player = [] (int, int64_t c, float) { return noise (c, 1); };
    r.take (0b101, 4 * kRate);
    const auto a0 = r.tapeOf (0), a2 = r.tapeOf (2);
    r.go (kRate);
    r.player = [] (int, int64_t, float) { return 0.3f; };
    r.take (0b101, 2 * kRate);
    CHECK (r.tapeOf (0) != a0);
    CHECK (r.store->restoreLastPass());
    CHECK (r.tapeOf (0) == a0 && r.tapeOf (2) == a2);
    CHECK (r.store->restoreLastPass());         // and the first take: back to blank tape
    CHECK (r.tapeOf (0) == std::vector<float> (a0.size(), 0.0f));
    CHECK (! r.store->restoreLastPass());
}

static void wind()
{
    Rig r ("wind", 0, 600);
    r.go (400 * (int64_t) kRate + 123);
    const auto t0 = r.clock;
    r.m->rewind(); r.block(); r.until (State::stopped);
    CHECK (r.m->position() == 0);
    const double secs = (double) (r.clock - t0) / kRate;
    std::printf ("rewinding 400 s took %.1f s\n", secs);
    CHECK (secs > 10 && secs < 25);
    r.go (77777); r.go (77000); r.go (500000);
    r.m->fastForward(); r.run (kRate); r.m->play(); r.until (State::playing);
    CHECK (r.m->position() > 500000);
    r.run (kRate); r.stop();
    CHECK (r.m->dropouts() == 0);
}

static void reelEnd()
{
    Rig r ("reel_end", 256, 10);
    r.player = [] (int, int64_t, float) { return 0.4f; };
    r.go (8 * kRate);
    r.arm (1); r.m->record(); r.until (State::playing); r.until (State::stopped);
    CHECK (r.m->position() == 10 * kRate);
    CHECK (! r.m->isRecording());
    r.run (1000);
    CHECK (std::abs (r.tapeOf (0).back() - 0.4f) < 1e-4f);
    r.m->play(); r.run (1000);
    CHECK (r.m->state() == State::stopped);
}

static void realtime()  // 8 tracks recording over 8 playing, 64-sample buffer, real clock
{
    using clk = std::chrono::steady_clock;
    Rig r ("realtime", 512, 60);
    r.arm (0xffff);
    for (int i = 0; i < kInputs; ++i) { r.m->inputs[(size_t) i].destR = i + 8; }
    std::vector<float> buf (64); std::vector<float> L (64), R (64);
    const float* in[kInputs]; for (auto& p : in) p = buf.data();
    float* out[2] = { L.data(), R.data() };
    r.m->record();
    const auto start = clk::now();
    double worst = 0, total = 0;
    const int blocks = 20 * kRate / 64;
    for (int b = 0; b < blocks; ++b)
    {
        for (int s = 0; s < 64; ++s) buf[(size_t) s] = noise (b * 64 + s, 5);
        const auto due = start + std::chrono::nanoseconds ((int64_t) (b * 64.0 / kRate * 1e9));
        while (clk::now() < due) std::this_thread::yield();
        const auto a = clk::now();
        r.m->process (in, kInputs, out, 2, 64);
        const double ms = std::chrono::duration<double, std::milli> (clk::now() - a).count();
        worst = std::max (worst, ms); total += ms;
    }
    CHECK (r.m->isRecording());
    CHECK (r.m->dropouts() == 0);
    CHECK (! r.store->hasError());
    std::printf ("64-sample block (1.33 ms budget): average %.3f ms, worst %.3f ms\n", total / blocks, worst);
    CHECK (total / blocks < 0.4);
}

int main (int argc, char** argv)
{
    std::map<std::string, std::function<void()>> all {
        { "sync", [] { overdub ("sync", 937); } }, { "latency_zero", [] { overdub ("zero", 1); } },
        { "punch", punch }, { "multitrack", multitrack }, { "submix", submix }, { "tail", tail },
        { "reopen", reopen }, { "restore", restore }, { "wind", wind }, { "reel_end", reelEnd }, { "realtime", realtime } };
    if (argc != 2 || ! all.count (argv[1])) { std::puts ("usage: engine_tests <case>"); return 2; }
    all[argv[1]]();
    if (failures == 0) std::printf ("%s ok\n", argv[1]);
    return failures ? 1 : 0;
}
