#include <catch2/catch_test_macros.hpp>

#include "ocean/dsp/capture/TakeRecorder.h"

#include <vector>

using ocean::dsp::capture::TakeRecorder;

namespace
{
    /** Runs one chunk: input -> (optional "effect": x * gain) -> output. Returns the processed chunk (left). */
    std::vector<float> runChunk (TakeRecorder& r, int n, float startValue, float fxGain = 1.0f)
    {
        std::vector<float> l (static_cast<size_t> (n)), rr (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i) l[static_cast<size_t> (i)] = rr[static_cast<size_t> (i)] = startValue + static_cast<float> (i);
        float* ch[2] { l.data(), rr.data() };
        r.processInput (ch, 2, n);
        for (auto& x : l)  x *= fxGain;
        for (auto& x : rr) x *= fxGain;
        const float* cch[2] { l.data(), rr.data() };
        r.processOutput (cch, 2, n);
        return l;
    }
}

TEST_CASE ("take recorder: record, then play back the exact take")
{
    TakeRecorder r;
    r.prepare (1000.0, 2.0);               // 2000-sample capacity
    r.setLoop (false);

    r.requestRecord();
    runChunk (r, 100, 0.0f);               // values 0..99
    runChunk (r, 100, 100.0f);             // 100..199
    r.requestStop();
    runChunk (r, 10, -5.0f);               // stop applied, nothing recorded
    REQUIRE (r.state() == TakeRecorder::State::Idle);
    REQUIRE (r.takeLength() == 200);

    r.requestPlay();
    auto a = runChunk (r, 150, -1000.0f);  // live input is replaced by the take
    for (int i = 0; i < 150; ++i) REQUIRE (a[static_cast<size_t> (i)] == static_cast<float> (i));
    auto b = runChunk (r, 100, -1000.0f);  // take ends after 50 samples -> silence, then idle
    for (int i = 0; i < 50; ++i)   REQUIRE (b[static_cast<size_t> (i)] == static_cast<float> (150 + i));
    for (int i = 50; i < 100; ++i) REQUIRE (b[static_cast<size_t> (i)] == 0.0f);
    REQUIRE (r.state() == TakeRecorder::State::Idle);
}

TEST_CASE ("take recorder: print holds the processed playback, aligned to the take")
{
    TakeRecorder r;
    r.prepare (1000.0, 1.0);
    r.setLoop (false);
    r.requestRecord();
    runChunk (r, 64, 1.0f);
    r.requestStop();
    runChunk (r, 1, 0.0f);

    r.requestPlay();
    runChunk (r, 40, 0.0f, 0.5f);          // "effect" halves the signal
    runChunk (r, 40, 0.0f, 0.5f);
    REQUIRE (r.printLength() == 64);
    for (int i = 0; i < 64; ++i)
        REQUIRE (r.print (0)[static_cast<size_t> (i)] == 0.5f * (1.0f + static_cast<float> (i)));
}

TEST_CASE ("take recorder: loop wraps seamlessly")
{
    TakeRecorder r;
    r.prepare (1000.0, 1.0);
    r.setLoop (true);
    r.requestRecord();
    runChunk (r, 30, 0.0f);
    r.requestStop();
    runChunk (r, 1, 0.0f);

    r.requestPlay();
    auto a = runChunk (r, 100, 0.0f);
    for (int i = 0; i < 100; ++i) REQUIRE (a[static_cast<size_t> (i)] == static_cast<float> (i % 30));
    REQUIRE (r.state() == TakeRecorder::State::Playing);
}

TEST_CASE ("take recorder: recording stops by itself at capacity; clear empties the take")
{
    TakeRecorder r;
    r.prepare (100.0, 1.0);                // 100 samples
    r.requestRecord();
    runChunk (r, 64, 0.0f);
    runChunk (r, 64, 0.0f);
    REQUIRE (r.takeLength() == 100);
    REQUIRE (r.state() == TakeRecorder::State::Idle);

    r.requestClear();
    runChunk (r, 8, 0.0f);
    REQUIRE (r.takeLength() == 0);
    r.requestPlay();                       // nothing to play
    runChunk (r, 8, 0.0f);
    REQUIRE (r.state() == TakeRecorder::State::Idle);
}

TEST_CASE ("take recorder: idle passes live input through untouched")
{
    TakeRecorder r;
    r.prepare (1000.0, 1.0);
    auto a = runChunk (r, 50, 7.0f);
    for (int i = 0; i < 50; ++i) REQUIRE (a[static_cast<size_t> (i)] == 7.0f + static_cast<float> (i));
}

TEST_CASE ("take recorder: print is shifted back by the FX latency so it lines up with the take")
{
    TakeRecorder r;
    r.prepare (1000.0, 1.0);
    r.setLoop (false);
    r.requestRecord();
    runChunk (r, 50, 1.0f);                // take = 1..50
    r.requestStop();
    runChunk (r, 1, 0.0f);

    // "Effect" = pure 10-sample delay (like a plugin with latency 10)
    std::vector<float> delayLine (10, 0.0f);
    r.setPrintLatency (10);
    r.requestPlay();
    for (int chunk = 0; chunk < 4; ++chunk)
    {
        std::vector<float> l (20), rr (20);
        float* ch[2] { l.data(), rr.data() };
        r.processInput (ch, 2, 20);
        for (size_t i = 0; i < 20; ++i)
        {
            delayLine.push_back (l[i]);
            l[i] = rr[i] = delayLine.front();
            delayLine.erase (delayLine.begin());
        }
        const float* cch[2] { l.data(), rr.data() };
        r.processOutput (cch, 2, 20);
    }
    REQUIRE (r.printLength() == 50);
    for (int i = 0; i < 50; ++i)
        REQUIRE (r.print (0)[static_cast<size_t> (i)] == 1.0f + static_cast<float> (i));
    REQUIRE (r.state() == TakeRecorder::State::Idle);
}
