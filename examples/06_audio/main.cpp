#include <asi/sdk.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numbers>
#include <vector>

namespace {

asi::AudioStream g_tone;
asi::AudioStream g_beacon;
asi::AudioStream g_music;

void put16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<std::uint8_t>(value >> shift));
}

std::vector<std::uint8_t> makeTone(double frequency, double seconds) {
    constexpr std::uint32_t rate = 22050;
    auto samples = static_cast<std::uint32_t>(rate * seconds);
    std::vector<std::uint8_t> wav;
    wav.reserve(44 + samples * 2);
    wav.insert(wav.end(), {'R', 'I', 'F', 'F'});
    put32(wav, 36 + samples * 2);
    wav.insert(wav.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    put32(wav, 16);
    put16(wav, 1);
    put16(wav, 1);
    put32(wav, rate);
    put32(wav, rate * 2);
    put16(wav, 2);
    put16(wav, 16);
    wav.insert(wav.end(), {'d', 'a', 't', 'a'});
    put32(wav, samples * 2);
    for (std::uint32_t i = 0; i < samples; ++i) {
        double t = static_cast<double>(i) / rate;
        double envelope = std::min(1.0, std::min(t, seconds - t) * 20.0);
        auto value = static_cast<std::int16_t>(std::sin(2.0 * std::numbers::pi * frequency * t) * envelope * 12000.0);
        put16(wav, static_cast<std::uint16_t>(value));
    }
    return wav;
}

void toggle(const asi::AudioStream& stream) {
    auto state = asi::getAudioStreamState(stream);
    auto command = state == asi::AudioState::playing ? asi::AudioCommand::pause : state == asi::AudioState::paused ? asi::AudioCommand::resume : asi::AudioCommand::play;
    auto changed = asi::setAudioStreamState(stream, command);
    if (!changed) asi::log::warn(changed.error().message);
}

}

ASI_PLUGIN("AudioPlayback", "1.0") {
    asi::script_description(u8"Аудио без BASS: тон из памяти, 3D-источник у игрока и файл из папки плагина");

    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::gameReady();

        auto tone = makeTone(440.0, 0.8);
        auto loaded = asi::loadAudioStreamFromMemory(tone.data(), tone.size());
        if (loaded) {
            g_tone = *loaded;
            (void)asi::setAudioStreamVolume(g_tone, 0.7f).ok();
            if (auto length = asi::getAudioStreamLength(g_tone)) asi::print("тон загружен, длительность {:.2f} с", *length);
        } else {
            asi::log::warn("тон не загружен: " + loaded.error().message);
        }

        auto beep = makeTone(880.0, 0.25);
        auto beacon = asi::load3dAudioStreamFromMemory(beep.data(), beep.size());
        if (beacon) {
            g_beacon = *beacon;
            (void)asi::setAudioStreamLooped(g_beacon, true).ok();
            (void)asi::setPlay3dAudioStreamAtChar(g_beacon, asi::playerPed()).ok();
        }

        auto musicPath = asi::moduleDirectory() / L"AudioPlayback" / L"music.mp3";
        if (asi::doesFileExist(musicPath)) {
            auto music = asi::loadAudioStream(musicPath);
            if (music) g_music = *music;
            else asi::log::warn("music.mp3: " + music.error().message);
        }

        asi::print("F11 — тон, Shift+F11 — 3D-маяк у игрока, Ctrl+F11 — music.mp3 из папки AudioPlayback");
        while (true) {
            co_await asi::wait(0);
            if (!asi::wasKeyPressed(asi::Key::F11) || asi::sampIsChatInputActive() || asi::isSampfuncsConsoleActive()) continue;
            if (asi::isKeyDown(asi::Key::Shift) && g_beacon) {
                (void)asi::setPlay3dAudioStreamAtChar(g_beacon, asi::playerPed()).ok();
                toggle(g_beacon);
            } else if (asi::isKeyDown(asi::Key::Control) && g_music) toggle(g_music);
            else if (g_tone) {
                (void)asi::setAudioStreamState(g_tone, asi::AudioCommand::stop).ok();
                (void)asi::setAudioStreamState(g_tone, asi::AudioCommand::play).ok();
            }
        }
    });
}
