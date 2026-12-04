#include "core.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

namespace nbot {
namespace {
constexpr char kMagic[8] = {'N','B','O','T','M','A','C','1'};
constexpr std::uint32_t kVersion = 1;
constexpr std::uint64_t kMaxEvents = 20'000'000;

// Explicit field serialization avoids compiler padding and keeps files portable
// between Android (ARM64) and Windows (x64).
template <class T>
bool writeValue(std::ostream& out, T value) {
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(&value), sizeof(T)));
}
template <class T>
bool readValue(std::istream& in, T& value) {
    return static_cast<bool>(in.read(reinterpret_cast<char*>(&value), sizeof(T)));
}
}

ReplayEngine& ReplayEngine::get() {
    static ReplayEngine instance;
    return instance;
}

void ReplayEngine::setStorageDirectory(std::filesystem::path path) {
    m_storageDir = std::move(path);
    std::error_code ec;
    std::filesystem::create_directories(m_storageDir, ec);
}

std::string ReplayEngine::sanitizeName(const std::string& name) {
    std::string result;
    result.reserve(name.size());
    for (unsigned char c : name) {
        if (std::isalnum(c) || c == '_' || c == '-') result.push_back(static_cast<char>(c));
        else if (c == ' ' && !result.empty() && result.back() != '_') result.push_back('_');
        if (result.size() >= 48) break;
    }
    while (!result.empty() && result.back() == '_') result.pop_back();
    return result.empty() ? "untitled" : result;
}

std::filesystem::path ReplayEngine::macroPath(const std::string& name) const {
    return m_storageDir / (sanitizeName(name) + ".nbot");
}

bool ReplayEngine::startRecording(std::string name, int tps) {
    if (m_storageDir.empty()) return false;
    m_name = sanitizeName(name);
    m_tps = std::clamp(tps, 1, 1000);
    m_events.clear();
    m_frame = 0;
    m_playbackIndex = 0;
    m_playbackRemainder = 0.0;
    m_mode = EngineMode::Recording;
    return true;
}

bool ReplayEngine::startPlayback(const std::string& name, float speed) {
    if (!loadMacro(name) || m_events.empty()) return false;
    m_frame = 0;
    m_playbackIndex = 0;
    m_playbackRemainder = 0.0;
    m_speed = std::clamp(speed, 0.05f, 10.0f);
    m_mode = EngineMode::Playing;
    return true;
}

void ReplayEngine::stop() {
    if (m_mode == EngineMode::Recording) saveRecording();
    m_mode = EngineMode::Idle;
}

void ReplayEngine::reset() {
    stop();
    m_events.clear();
    m_frame = 0;
    m_playbackIndex = 0;
}

void ReplayEngine::recordInput(bool down, int button, bool player1) {
    if (m_mode != EngineMode::Recording) return;
    if (button < 0 || button > 32) return;
    m_events.push_back(InputEvent{m_frame, button, static_cast<std::uint8_t>(player1 ? 1 : 2), down});
}

void ReplayEngine::frameAdvance() {
    if (m_mode == EngineMode::Recording) {
        ++m_frame;
        return;
    }
    if (m_mode != EngineMode::Playing) return;

    // Speed is applied as a frame-rate multiplier. The hook adapter asks for
    // events at each logical replay frame; fractional rates are accumulated.
    m_playbackRemainder += m_speed;
    const auto steps = static_cast<std::uint64_t>(m_playbackRemainder);
    m_playbackRemainder -= static_cast<double>(steps);
    m_frame += std::max<std::uint64_t>(1, steps);
    if (m_playbackIndex >= m_events.size() && m_frame > m_events.back().frame) stop();
}

std::vector<InputEvent> ReplayEngine::playbackEventsForCurrentFrame() {
    std::vector<InputEvent> result;
    if (m_mode != EngineMode::Playing) return result;
    while (m_playbackIndex < m_events.size() && m_events[m_playbackIndex].frame <= m_frame) {
        if (m_events[m_playbackIndex].frame == m_frame) result.push_back(m_events[m_playbackIndex]);
        ++m_playbackIndex;
    }
    return result;
}

bool ReplayEngine::saveRecording() {
    if (m_storageDir.empty() || m_name.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(m_storageDir, ec);
    std::ofstream out(macroPath(m_name), std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(kMagic, sizeof(kMagic));
    if (!writeValue(out, kVersion) || !writeValue(out, m_tps)) return false;
    const auto count = static_cast<std::uint64_t>(m_events.size());
    if (!writeValue(out, count)) return false;
    for (const auto& event : m_events) {
        if (!writeValue(out, event.frame) || !writeValue(out, event.button) ||
            !writeValue(out, event.player) || !writeValue(out, static_cast<std::uint8_t>(event.down))) return false;
    }
    return static_cast<bool>(out);
}

bool ReplayEngine::loadMacro(const std::string& name) {
    std::ifstream in(macroPath(name), std::ios::binary);
    if (!in) return false;
    char magic[sizeof(kMagic)]{};
    in.read(magic, sizeof(magic));
    if (!in || !std::equal(std::begin(magic), std::end(magic), std::begin(kMagic))) return false;
    std::uint32_t version = 0;
    int tps = 0;
    std::uint64_t count = 0;
    if (!readValue(in, version) || version != kVersion || !readValue(in, tps) ||
        !readValue(in, count) || count > kMaxEvents) return false;
    std::vector<InputEvent> loaded;
    loaded.reserve(static_cast<std::size_t>(count));
    for (std::uint64_t i = 0; i < count; ++i) {
        InputEvent event;
        std::uint8_t down = 0;
        if (!readValue(in, event.frame) || !readValue(in, event.button) ||
            !readValue(in, event.player) || !readValue(in, down)) return false;
        if (event.button < 0 || event.button > 32 || event.player < 1 || event.player > 2 || down > 1) return false;
        event.down = down != 0;
        loaded.push_back(event);
    }
    m_events = std::move(loaded);
    m_name = sanitizeName(name);
    m_tps = std::clamp(tps, 1, 1000);
    return true;
}

std::vector<MacroInfo> ReplayEngine::listMacros() const {
    std::vector<MacroInfo> result;
    if (m_storageDir.empty()) return result;
    std::error_code ec;
    if (!std::filesystem::exists(m_storageDir, ec)) return result;
    for (std::filesystem::directory_iterator it(m_storageDir, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec) || it->path().extension() != ".nbot") continue;
        std::ifstream in(it->path(), std::ios::binary);
        char magic[sizeof(kMagic)]{};
        in.read(magic, sizeof(magic));
        std::uint32_t version = 0;
        int tps = 0;
        std::uint64_t count = 0;
        if (!in || !std::equal(std::begin(magic), std::end(magic), std::begin(kMagic)) ||
            !readValue(in, version) || version != kVersion || !readValue(in, tps) || !readValue(in, count) || count > kMaxEvents) continue;
        std::uint64_t lastFrame = 0;
        for (std::uint64_t i = 0; i < count; ++i) {
            InputEvent event;
            std::uint8_t down = 0;
            if (!readValue(in, event.frame) || !readValue(in, event.button) || !readValue(in, event.player) || !readValue(in, down)) break;
            lastFrame = std::max(lastFrame, event.frame);
        }
        result.push_back({it->path().stem().string(), lastFrame + 1, static_cast<std::size_t>(count)});
    }
    std::sort(result.begin(), result.end(), [](const MacroInfo& a, const MacroInfo& b) { return a.name < b.name; });
    return result;
}

} // namespace nbot
