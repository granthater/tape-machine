#pragma once
#include "TapeStore.h"

namespace tape
{
enum class State { stopped, cueing, playing, stopping, winding };

// Transport, record head and monitor mixer. process() is the audio thread; everything
// public below it is for the UI thread.
class TapeMachine
{
public:
    explicit TapeMachine (TapeStore&);

    void process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples);

    void play()                { send (Cmd::play); }
    void stop()                { send (Cmd::stop); }
    void rewind()              { send (Cmd::rew); }
    void fastForward()         { send (Cmd::ff); }
    void record()              { send (Cmd::rec); }            // toggles: punch in / punch out
    void locate (int64_t where) { send (Cmd::locate, where); }

    // Only while process() isn't being called:
    void setLatency (int samples);              // full round trip, output + input
    void halt();                                // device went away: stop dead

    struct Track
    {
        std::atomic<bool>  armed { false }, mute { false }, solo { false };
        std::atomic<float> level { 1.0f }, pan { 0.0f };
        std::atomic<float> vu { 0.0f }, peak { 0.0f };          // meters (peak: UI resets)
    };
    struct Input
    {
        std::atomic<int>   destL { -1 }, destR { -1 };          // destR < 0 = mono, pan ignored
        std::atomic<float> level { 1.0f }, pan { 0.0f };
        std::atomic<float> peak { 0.0f };
    };
    std::array<Track, kTracks> tracks;
    std::array<Input, kInputs> inputs;
    std::atomic<float> master { 1.0f };
    std::atomic<bool>  monitorInputs { false };

    State   state() const       { return pubState; }
    bool    isRecording() const { return pubRec; }
    int64_t position() const    { return pubPos; }
    double  tapeSpeed() const   { return pubSpeed; }            // 1 = play speed
    int     dropouts() const    { return drops; }
    TapeStore& store()          { return tape; }

private:
    enum class Cmd { none, play, stop, rew, ff, rec, locate };
    struct Msg { Cmd cmd; int64_t arg; };
    void send (Cmd, int64_t = 0);
    void handle (Msg);
    void startWind (Msg);
    void windBlock (int n);
    void finished();                            // tape has come to rest: do whatever was queued

    TapeStore& tape;
    std::array<Msg, 64> fifo {};
    std::atomic<uint32_t> fifoW { 0 }, fifoR { 0 };

    State st = State::stopped;
    bool recording = false;
    Msg next { Cmd::none, 0 };
    int64_t pos = 0;

    double windSpeed = 0, windFrac = 0;
    int windDir = 0;
    int64_t windTarget = -1;

    // What the record head should do, delayed by the round trip, so a note played along
    // to the tape lands exactly where the player heard it.
    struct Gate { int64_t pos; uint32_t mask; };
    static constexpr uint32_t kRing = 1u << 16;
    std::vector<Gate> ring;
    uint32_t ringW = 0, latency = 0;

    float env = 0;
    std::array<float, kTracks> recGain {}, tapeGain {}, inGain {}, gl {}, gr {};
    struct Send { float l = 0, r = 0; int dl = -1, dr = -1; };
    std::array<Send, kInputs> sends;

    std::atomic<State>   pubState { State::stopped };
    std::atomic<bool>    pubRec { false };
    std::atomic<int64_t> pubPos { 0 };
    std::atomic<double>  pubSpeed { 0 };
    std::atomic<int>     drops { 0 };
};
}
