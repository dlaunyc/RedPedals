#include <atomic>
#include <cstring>
#include "daisy_seed.h"
#include "daisysp.h"
#include "usbd_def.h"
#include "util/scopedirqblocker.h"

extern "C" USBD_HandleTypeDef hUsbDeviceFS;

using namespace daisy;
using namespace daisysp;

namespace
{
constexpr uint32_t kDrive = 1;
constexpr uint32_t kTremolo = 2;
constexpr uint32_t kDelay = 4;
constexpr uint32_t kAllEffects = kDrive | kTremolo | kDelay;
constexpr float kSampleRate = 48000.0f;
constexpr size_t kDelaySamples = 16800; // 350 ms
constexpr size_t kSlotCount = 4;
constexpr uint32_t kSectorSize = 4096;
constexpr uint32_t kPresetStart = 0x800000 - 2 * kSlotCount * kSectorSize;
constexpr uint32_t kPresetMagic = 0x46585031; // FXP1

DaisySeed hw;
Overdrive drive;
Tremolo tremolo[2];
DelayLine<float, kDelaySamples + 1> DSY_SDRAM_BSS delayLine[2];
std::atomic<uint32_t> effects{0};
float bypassMix[3]{};
constexpr float kFadeStep = 1.0f / (0.005f * kSampleRate);

struct Preset
{
    uint32_t magic;
    uint32_t generation;
    uint32_t mask;
    uint32_t check;

    bool Valid() const
    {
        return magic == kPresetMagic && mask <= kAllEffects
               && check == ~(magic ^ generation ^ mask);
    }
};

Preset ReadPreset(uint32_t address)
{
    auto* bytes = static_cast<uint8_t*>(hw.qspi.GetData(address));
    dsy_dma_invalidate_cache_for_buffer(bytes, sizeof(Preset));
    Preset preset;
    std::memcpy(&preset, bytes, sizeof(preset));
    return preset;
}

// Two separate sectors per slot keep the previous record during a save.
uint32_t LatestPreset(size_t slot, Preset& preset)
{
    const uint32_t first = kPresetStart + 2 * slot * kSectorSize;
    const Preset a = ReadPreset(first);
    const Preset b = ReadPreset(first + kSectorSize);
    const bool useB = b.Valid() && (!a.Valid() ||
        (b.generation != a.generation && b.generation - a.generation < 0x80000000u));
    preset = useB ? b : a;
    return useB ? first + kSectorSize : first;
}

bool SavePreset(size_t slot, uint32_t mask)
{
    Preset previous;
    const uint32_t latest = LatestPreset(slot, previous);
    const bool hasPrevious = previous.Valid();
    if(hasPrevious && previous.mask == mask)
        return true;

    const uint32_t target = hasPrevious ? latest ^ kSectorSize : latest;
    const uint32_t generation = hasPrevious ? previous.generation + 1 : 0;
    Preset next{kPresetMagic, generation, mask, ~(kPresetMagic ^ generation ^ mask)};
    if(hw.qspi.Erase(target, target + kSectorSize) != QSPIHandle::Result::OK
       || hw.qspi.Write(target, sizeof(next), reinterpret_cast<uint8_t*>(&next))
              != QSPIHandle::Result::OK)
        return false;

    const Preset stored = ReadPreset(target);
    return stored.Valid() && stored.generation == generation && stored.mask == mask;
}

void AudioCallback(AudioHandle::InputBuffer in, AudioHandle::OutputBuffer out, size_t size)
{
    const uint32_t mask = effects.load(std::memory_order_relaxed);
    for(size_t i = 0; i < size; ++i)
    {
        for(size_t stage = 0; stage < 3; ++stage)
        {
            const float step = (mask & (1u << stage)) ? kFadeStep : -kFadeStep;
            bypassMix[stage] = fclamp(bypassMix[stage] + step, 0.0f, 1.0f);
        }

        for(size_t channel = 0; channel < 2; ++channel)
        {
            float sample = in[channel][i];
            if(bypassMix[0] > 0.0f)
            {
                const float driven = 0.25f * drive.Process(sample);
                sample += bypassMix[0] * (driven - sample);
            }
            const float pulsed = tremolo[channel].Process(sample);
            sample += bypassMix[1] * (pulsed - sample);

            const float echo = delayLine[channel].Read();
            delayLine[channel].Write(bypassMix[2] * (sample + 0.35f * echo));
            const float wetMix = bypassMix[2] * 0.40f;
            out[channel][i] = sample + wetMix * (echo - sample);
        }
    }
}

constexpr unsigned kQueueSize = 32;
uint8_t commands[kQueueSize];
std::atomic<unsigned> received{0};
std::atomic<unsigned> consumed{0};

void UsbReceive(uint8_t* bytes, uint32_t* size)
{
    unsigned write = received.load(std::memory_order_relaxed);
    const unsigned read = consumed.load(std::memory_order_acquire);
    for(uint32_t i = 0; i < *size; ++i)
    {
        const unsigned next = (write + 1) % kQueueSize;
        if(next == read)
            break;
        commands[write] = bytes[i];
        write = next;
    }
    received.store(write, std::memory_order_release);
}

const char* Describe(uint32_t mask)
{
    static const char* const names[] = {
        "Clean\r\n", "Overdrive\r\n", "Tremolo\r\n", "Overdrive + Tremolo\r\n",
        "Delay\r\n", "Overdrive + Delay\r\n", "Tremolo + Delay\r\n",
        "Overdrive + Tremolo + Delay\r\n"
    };
    return names[mask];
}

const char* RunCommand(uint8_t key)
{
    uint32_t mask = effects.load(std::memory_order_relaxed);
    if(key >= '1' && key <= '3')
        mask ^= 1u << (key - '1');
    else if(key == '0')
        mask = 0;
    else if(key >= 'a' && key <= 'd')
    {
        Preset preset;
        LatestPreset(key - 'a', preset);
        if(!preset.Valid())
            return "Slot is empty.\r\n";
        mask = preset.mask;
    }
    else if(key >= 'A' && key <= 'D')
        return SavePreset(key - 'A', mask) ? "Preset saved.\r\n" : "Save failed.\r\n";
    else if(key == '?')
        return "0 clean | 1 drive | 2 tremolo | 3 delay | A-D save | a-d load | s status\r\n";
    else if(key != 's')
        return nullptr;

    effects.store(mask, std::memory_order_relaxed);
    return Describe(mask);
}
} // namespace

int main()
{
    hw.Init();
    hw.SetAudioSampleRate(SaiHandle::Config::SampleRate::SAI_48KHZ);
    hw.SetAudioBlockSize(4);
    drive.Init();
    drive.SetDrive(0.66f);
    for(size_t channel = 0; channel < 2; ++channel)
    {
        tremolo[channel].Init(hw.AudioSampleRate());
        tremolo[channel].SetFreq(5.0f);
        tremolo[channel].SetDepth(0.9f);
        delayLine[channel].Init();
        delayLine[channel].SetDelay(kDelaySamples);
    }
    hw.usb_handle.Init(UsbHandle::FS_INTERNAL);
    hw.usb_handle.SetReceiveCallback(UsbReceive, UsbHandle::FS_INTERNAL);
    hw.StartAudio(AudioCallback);

    const char* reply = nullptr;
    for(;;)
    {
        // USB uses the response buffer asynchronously. All responses are
        // string literals and remain valid until transmission completes.
        if(reply != nullptr)
        {
            // This libDaisy version assumes the USB class is initialized.
            ScopedIrqBlocker lock;
            if(hUsbDeviceFS.dev_state != USBD_STATE_CONFIGURED
               || hUsbDeviceFS.pClassData == nullptr
               || hw.usb_handle.TransmitInternal(
                   reinterpret_cast<uint8_t*>(const_cast<char*>(reply)), std::strlen(reply))
               == UsbHandle::Result::OK)
                reply = nullptr;
        }
        const unsigned read = consumed.load(std::memory_order_relaxed);
        if(reply == nullptr && read != received.load(std::memory_order_acquire))
        {
            const uint8_t key = commands[read];
            consumed.store((read + 1) % kQueueSize, std::memory_order_release);
            reply = RunCommand(key);
        }
        System::Delay(1);
    }
}
