/**
 * OpenAL cross platform audio library: the LeptOS backend (ports/openal).
 *
 * Plays through audiod, LeptOS's playback service, with libgfx's <audio.h>:
 * one stream of 16-bit samples, mono or stereo, at the device's rate
 * (audiod resamples to the card's and mixes it with the other programs').
 * The stream is a ring shared with audiod; the mixer thread keeps about
 * mBufferSize frames in it, rendering mUpdateSize frames at a time, so
 * that is the latency. The stream is named after the program, which is
 * how the volume mixer lists it.
 *
 * Copyright 2026 The LeptOS devkit authors. LGPL-2.1-or-later, as OpenAL
 * Soft.
 */

#include "config.h"

#include "leptos.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <audio.h>

#include "althrd_setname.h"
#include "core/device.h"
#include "core/helpers.h"
#include "core/logging.h"

extern "C" char *program_invocation_short_name; /* in LeptOS's libc */

namespace {

using namespace std::string_view_literals;

[[nodiscard]] constexpr auto GetDeviceName() noexcept { return "LeptOS Audio"sv; }

/* audiod's limits (<rat/audio.h>). */
constexpr uint MinRate{AUDIO_RATE_MIN};
constexpr uint MaxRate{AUDIO_RATE_MAX};

auto StreamName() -> std::string
{
    const char *name{program_invocation_short_name};
    std::string ret{(name && *name) ? name : "openal"};
    if(ret.size() >= AUDIO_NAME_MAX)
        ret.resize(AUDIO_NAME_MAX-1);
    return ret;
}


struct LeptosPlayback final : public BackendBase {
    explicit LeptosPlayback(DeviceBase *device) noexcept : BackendBase{device} { }
    ~LeptosPlayback() override;

    void mixerProc();

    void open(std::string_view name) override;
    bool reset() override;
    void start() override;
    void stop() override;
    ClockLatency getClockLatency() override;

    void closeStream();

    audio_stream mStream{};
    bool mStreamOpen{false};
    std::vector<int16_t> mMixData;

    std::atomic<bool> mKillNow{true};
    std::thread mThread;
};

LeptosPlayback::~LeptosPlayback()
{ closeStream(); }

void LeptosPlayback::closeStream()
{
    if(mStreamOpen)
        audio_close(&mStream);
    mStreamOpen = false;
}


void LeptosPlayback::mixerProc()
{
    SetRTPriority();
    althrd_setname(GetMixerThreadName());

    const uint update_size{mDevice->mUpdateSize};
    const uint buffer_size{mDevice->mBufferSize};
    const uint frame_step{mDevice->channelsFromFmt()};
    const auto rate = mDevice->mSampleRate;
    /* Half an update's time: how long to wait for room in the ring. */
    const auto nap = std::chrono::microseconds{500000u * update_size / rate + 1};

    while(!mKillNow.load(std::memory_order_acquire)
        && mDevice->Connected.load(std::memory_order_acquire))
    {
        /* Keep at most buffer_size frames queued: audiod's ring may be
         * bigger than the latency asked for. */
        const uint queued{mStream.frames - std::min(audio_space(&mStream), mStream.frames)};
        if(queued + update_size > buffer_size)
        {
            std::this_thread::sleep_for(nap);
            continue;
        }

        mDevice->renderSamples(mMixData.data(), update_size, frame_step);
        if(audio_write(&mStream, mMixData.data(), update_size) != update_size)
        {
            mDevice->handleDisconnect("audiod stopped taking samples");
            break;
        }
    }
}


void LeptosPlayback::open(std::string_view name)
{
    if(name.empty())
        name = GetDeviceName();
    else if(name != GetDeviceName())
        throw al::backend_exception{al::backend_error::NoDevice, "Device name \"{}\" not found",
            name};

    /* Is audiod there? (A stream is opened in reset, once the format is
     * known.) */
    audio_info info{};
    if(const int err{audio_peek_info(&info)}; err < 0)
        throw al::backend_exception{al::backend_error::NoDevice,
            "No playback service (audiod): error {}", err};

    mDeviceName = name;
}

bool LeptosPlayback::reset()
{
    closeStream();

    /* audiod takes 16-bit samples, mono or stereo, at 4 to 96 kHz. */
    mDevice->FmtType = DevFmtShort;
    if(mDevice->FmtChans != DevFmtMono && mDevice->FmtChans != DevFmtStereo)
    {
        mDevice->FmtChans = DevFmtStereo;
        mDevice->mAmbiOrder = 0;
    }
    mDevice->mSampleRate = std::clamp(mDevice->mSampleRate, MinRate, MaxRate);
    const uint channels{mDevice->channelsFromFmt()};

    const std::string name{StreamName()};
    if(const int err{audio_open(&mStream, mDevice->mSampleRate, channels, name.c_str())}; err < 0)
    {
        ERR("audio_open({}, {}) failed: {}", mDevice->mSampleRate, channels, err);
        return false;
    }
    mStreamOpen = true;

    /* The latency asked for, within the ring audiod gave. */
    mDevice->mUpdateSize = std::clamp(mDevice->mUpdateSize, 64u, mStream.frames/2u);
    mDevice->mBufferSize = std::clamp(mDevice->mBufferSize, mDevice->mUpdateSize*2u,
        mStream.frames);
    TRACE("audiod stream \"{}\": {}Hz, {} channel(s), ring {}, update {}, buffer {}", name,
        mDevice->mSampleRate, channels, mStream.frames, mDevice->mUpdateSize,
        mDevice->mBufferSize);

    setDefaultChannelOrder();

    mMixData.resize(size_t{mDevice->mUpdateSize} * channels);
    return true;
}

void LeptosPlayback::start()
{
    try {
        mKillNow.store(false, std::memory_order_release);
        mThread = std::thread{&LeptosPlayback::mixerProc, this};
    }
    catch(std::exception& e) {
        throw al::backend_exception{al::backend_error::DeviceError,
            "Failed to start mixing thread: {}", e.what()};
    }
}

void LeptosPlayback::stop()
{
    if(mKillNow.exchange(true, std::memory_order_acq_rel) || !mThread.joinable())
        return;
    mThread.join();
}

ClockLatency LeptosPlayback::getClockLatency()
{
    ClockLatency ret{};
    ret.ClockTime = mDevice->getClockTime();
    if(mStreamOpen)
    {
        const uint queued{mStream.frames - std::min(audio_space(&mStream), mStream.frames)};
        ret.Latency = std::chrono::seconds{queued};
        ret.Latency /= mDevice->mSampleRate;
    }
    return ret;
}

} // namespace


bool LeptosBackendFactory::init()
{ return true; }

bool LeptosBackendFactory::querySupport(BackendType type)
{ return (type == BackendType::Playback); }

auto LeptosBackendFactory::enumerate(BackendType type) -> std::vector<std::string>
{
    switch(type)
    {
    case BackendType::Playback:
        return std::vector{std::string{GetDeviceName()}};
    case BackendType::Capture:
        break;
    }
    return {};
}

BackendPtr LeptosBackendFactory::createBackend(DeviceBase *device, BackendType type)
{
    if(type == BackendType::Playback)
        return BackendPtr{new LeptosPlayback{device}};
    return nullptr;
}

BackendFactory &LeptosBackendFactory::getFactory()
{
    static LeptosBackendFactory factory{};
    return factory;
}
