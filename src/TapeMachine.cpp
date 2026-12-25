#include "TapeMachine.h"
#include "Rules.h"
#include <algorithm>
#include <cmath>

namespace tape
{
static constexpr float  kPunchStep = 1.0f / 240.0f;             // 5 ms crossfade at punches
static constexpr float  kStartStep = 1.0f / 480.0f;             // 10 ms start / coast to stop
static constexpr double kWindSpeed = 24.0;                      // a full reel in about 75 s
static constexpr double kWindAccel = kWindSpeed / (1.5 * kRate);

static float approach (float v, float target, float step)
{
    return v < target ? std::min (target, v + step) : std::max (target, v - step);
}

TapeMachine::TapeMachine (TapeStore& s) : tape (s), ring (kRing, Gate { -1, 0 }) {}

void TapeMachine::setLatency (int samples)
{
    latency = (uint32_t) std::clamp (samples, 0, (int) kRing - 1);
    std::fill (ring.begin(), ring.end(), Gate { -1, 0 });
}

void TapeMachine::halt()
{
    st = State::stopped;
    recording = false;
    next = { Cmd::none, 0 };
    env = 0;
    windSpeed = 0;
    recGain.fill (0);
    std::fill (ring.begin(), ring.end(), Gate { -1, 0 });
    tape.setHeads (pos, -1, false);
    pubState = st; pubRec = false; pubSpeed = 0;
}

void TapeMachine::send (Cmd c, int64_t arg)
{
    const auto w = fifoW.load();
    if (w - fifoR.load() >= fifo.size()) return;
    fifo[w % fifo.size()] = { c, arg };
    fifoW = w + 1;
}

void TapeMachine::startWind (Msg m)
{
    if (m.cmd == Cmd::locate && rules::instantLocate)
    {
        pos = std::clamp<int64_t> (m.arg, 0, tape.length());
        st = State::stopped;
        return;
    }
    st = State::winding;
    windFrac = 0;
    windDir = m.cmd == Cmd::rew ? -1 : m.cmd == Cmd::ff ? 1 : 0;
    windTarget = m.cmd == Cmd::locate ? std::clamp<int64_t> (m.arg, 0, tape.length()) : -1;
}

void TapeMachine::handle (Msg m)
{
    const bool anyArmed = std::any_of (tracks.begin(), tracks.end(), [] (auto& t) { return t.armed.load(); });
    const bool isWind = m.cmd == Cmd::rew || m.cmd == Cmd::ff || m.cmd == Cmd::locate;

    switch (st)
    {
        case State::stopped:
        case State::cueing:
            if (m.cmd == Cmd::stop) { st = State::stopped; recording = false; }
            else if (isWind) { recording = false; startWind (m); }
            else if (m.cmd == Cmd::play && pos < tape.length()) st = State::cueing;
            else if (m.cmd == Cmd::rec && anyArmed && pos < tape.length())
            {
                if (! recording) tape.newPass();
                recording = true;
                st = State::cueing;
            }
            break;

        case State::playing:
            if (m.cmd == Cmd::rec)
            {
                if (recording) recording = false;
                else if (anyArmed) { recording = true; tape.newPass(); }
            }
            else if (m.cmd != Cmd::play)
            {
                recording = false;
                st = State::stopping;
                next = isWind ? m : Msg { Cmd::none, 0 };
            }
            break;

        case State::stopping:
            next = m.cmd == Cmd::stop ? Msg { Cmd::none, 0 } : m;
            break;

        case State::winding:
            if (isWind) { next = { Cmd::none, 0 }; startWind (m); }
            else        // brake first, then do it
            {
                windDir = 0; windTarget = -1;
                next = m.cmd == Cmd::stop ? Msg { Cmd::none, 0 } : m;
            }
            break;
    }
}

void TapeMachine::finished()
{
    st = State::stopped;
    env = 0;
    windSpeed = 0;
    const auto m = next;
    next = { Cmd::none, 0 };
    if (m.cmd != Cmd::none) handle (m);
}

void TapeMachine::windBlock (int n)
{
    double want = windDir * kWindSpeed;
    if (windTarget >= 0)
    {
        const double dist = (double) (windTarget - pos);
        want = std::copysign (std::min (kWindSpeed, std::sqrt (2 * kWindAccel * std::abs (dist))), dist);
    }
    const double step = kWindAccel * n;
    windSpeed = want > windSpeed ? std::min (want, windSpeed + step) : std::max (want, windSpeed - step);

    const int64_t before = pos;
    windFrac += windSpeed * n;
    const auto whole = (int64_t) windFrac;
    windFrac -= (double) whole;
    pos += whole;

    if (windTarget >= 0 && ((before <= windTarget && pos >= windTarget && windSpeed >= 0)
                         || (before >= windTarget && pos <= windTarget && windSpeed <= 0)
                         || std::abs (windTarget - pos) < 64))
    {
        pos = windTarget;
        finished();
    }
    else if (pos <= 0 && windSpeed < 0)                 { pos = 0; finished(); }
    else if (pos >= tape.length() && windSpeed > 0)     { pos = tape.length(); finished(); }
    else if (windTarget < 0 && windDir == 0 && windSpeed == 0) finished();
}

void TapeMachine::process (const float* const* in, int numIn, float* const* out, int numOut, int n)
{
    tape.beginCallback();

    while (fifoR.load() != fifoW.load())
    {
        const auto r = fifoR.load();
        const auto m = fifo[r % fifo.size()];
        fifoR = r + 1;
        handle (m);
    }
    if (st == State::winding) windBlock (n);
    if (st == State::cueing && tape.ready (pos)) st = State::playing;

    // Snapshot the controls once per block and glide to them.
    uint32_t armed = 0;
    bool anySolo = false;
    for (int t = 0; t < kTracks; ++t)
    {
        armed |= (tracks[(size_t) t].armed ? 1u : 0u) << t;
        anySolo |= tracks[(size_t) t].solo;
    }
    const bool software = monitorInputs;
    const float glide = 1.0f / (float) std::max (n, 64), mst = master;
    std::array<float, kTracks> dl {}, dr {}, vu {}, peak {};
    for (size_t t = 0; t < kTracks; ++t)
    {
        auto& k = tracks[t];
        const bool on = ! k.mute && (! anySolo || k.solo);
        const float g = on ? k.level * mst : 0.0f, a = (k.pan + 1.0f) * 0.78539816f;
        // -3 dB centre, scaled so centre is unity
        dl[t] = (std::min (1.41421356f * g * std::cos (a), 2.0f * g) - gl[t]) * glide;
        dr[t] = (std::min (1.41421356f * g * std::sin (a), 2.0f * g) - gr[t]) * glide;
        vu[t] = k.vu;
    }
    std::array<Send, kInputs> target;
    std::array<float, kInputs> inPeak {};
    for (size_t i = 0; i < kInputs; ++i)
    {
        auto& c = inputs[i];
        auto& g = target[i];
        g.dl = c.destL; g.dr = c.destR;
        const float a = (c.pan + 1.0f) * 0.78539816f;
        g.l = g.dr >= 0 ? c.level * std::cos (a) : c.level.load();
        g.r = g.dr >= 0 ? c.level * std::sin (a) : 0.0f;
        if (sends[i].dl != g.dl || sends[i].dr != g.dr) sends[i] = { 0, 0, g.dl, g.dr };
    }
    static const float vuCoef = 1.0f - std::exp (-1.0f / (0.065f * kRate));   // ~300 ms to 99%

    int readChunk = -1, writeChunk = -1;
    float *readPtr = nullptr, *writePtr = nullptr;
    uint32_t wrote = 0;
    int64_t recPos = -1;
    bool dropped = false;

    for (int s = 0; s < n; ++s)
    {
        // ---- inputs through the input mixer onto the 16 record buses
        std::array<float, kTracks> bus {};
        for (size_t i = 0; i < kInputs; ++i)
        {
            auto& g = sends[i];
            g.l += (target[i].l - g.l) * 0.005f;
            g.r += (target[i].r - g.r) * 0.005f;
            if ((int) i >= numIn || in[i] == nullptr) continue;
            const float x = in[i][s];
            inPeak[i] = std::max (inPeak[i], std::abs (x));
            if (g.dl >= 0) bus[(size_t) g.dl] += x * g.l;
            if (g.dr >= 0) bus[(size_t) g.dr] += x * g.r;
        }

        // ---- transport
        const bool moving = st == State::playing || st == State::stopping;
        const uint32_t mask = recording && st == State::playing ? armed : 0;
        const int64_t here = moving ? pos : -1;
        env = approach (env, st == State::playing ? 1.0f : 0.0f, kStartStep);

        // ---- play head (read before the record head: with zero latency they coincide)
        const float* rd = nullptr;
        size_t ro = 0;
        if (moving)
        {
            const int c = (int) (here / kChunk);
            if (c != readChunk) { readChunk = c; readPtr = tape.chunkData (c); }
            rd = readPtr;
            ro = (size_t) (here % kChunk);
            if (! rd) dropped = true;
        }
        float L = 0, R = 0;
        for (size_t t = 0; t < kTracks; ++t)
        {
            const bool rec = mask >> t & 1, arm = armed >> t & 1;
            const float x = rd ? rd[t * kChunk + ro] : 0.0f;
            tapeGain[t] = approach (tapeGain[t], rec ? 0.0f : 1.0f, kPunchStep);
            inGain[t] = approach (inGain[t], software && arm && (rec || ! moving) ? 1.0f : 0.0f, kPunchStep);
            gl[t] += dl[t] * (s < 1.0f / glide ? 1.0f : 0.0f);
            gr[t] += dr[t] * (s < 1.0f / glide ? 1.0f : 0.0f);
            const float y = x * tapeGain[t] * env + bus[t] * inGain[t];
            L += y * gl[t];
            R += y * gr[t];
            const float shown = std::abs (arm && (rec || ! moving) ? bus[t] : x);
            vu[t] += (shown - vu[t]) * vuCoef;
            peak[t] = std::max (peak[t], shown);
        }
        if (numOut > 0 && out[0]) out[0][s] = numOut > 1 ? L : (L + R) * 0.5f;
        if (numOut > 1 && out[1]) out[1][s] = R;
        for (int c = 2; c < numOut; ++c) if (out[c]) out[c][s] = 0;

        // ---- erase + record head, one round trip behind
        ring[ringW & (kRing - 1)] = { here, mask };
        const Gate gate = ring[(ringW - latency) & (kRing - 1)];
        ++ringW;
        if (gate.pos < 0) recGain.fill (0);
        else
        {
            const auto off = (size_t) (gate.pos % kChunk);
            for (size_t t = 0; t < kTracks; ++t)
            {
                auto& g = recGain[t];
                g = approach (g, (gate.mask >> t & 1) ? 1.0f : 0.0f, kPunchStep);
                if (g <= 0) continue;
                const int c = (int) (gate.pos / kChunk);
                if (c != writeChunk)
                {
                    if (writePtr && wrote) tape.markDirty (writeChunk, wrote);
                    wrote = 0;
                    writeChunk = c;
                    writePtr = tape.chunkData (c);
                }
                if (! writePtr) { dropped = true; break; }
                float& cell = writePtr[t * kChunk + off];
                cell = g >= 1.0f ? bus[t] : cell * (1.0f - g) + bus[t] * g;
                wrote |= 1u << t;
                recPos = gate.pos;
            }
        }

        // ---- move the tape
        if (moving)
        {
            if (++pos >= tape.length()) { recording = false; next = { Cmd::none, 0 }; finished(); }
            else if (st == State::stopping && env <= 0) finished();
        }
    }
    if (writePtr && wrote) tape.markDirty (writeChunk, wrote);
    if (dropped) drops.fetch_add (1);

    for (size_t t = 0; t < kTracks; ++t)
    {
        tracks[t].vu = vu[t];
        if (peak[t] > tracks[t].peak) tracks[t].peak = peak[t];
    }
    for (size_t i = 0; i < kInputs; ++i)
        if (inPeak[i] > inputs[i].peak) inputs[i].peak = inPeak[i];

    tape.setHeads (std::min (pos, tape.length() - 1), recPos, st == State::winding);
    pubState = st;
    pubRec = recording;
    pubPos = pos;
    pubSpeed = st == State::winding ? windSpeed : (st == State::playing || st == State::stopping ? 1.0 : 0.0);
    tape.endCallback();
}
}
