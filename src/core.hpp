
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace nbot {

enum class EngineMode {
    Idle,
    Recording,
    Playing
};

struct InputEvent {
    std::uint64_t frame = 0;
    int button = 0;
    std::uint8_t player = 1;
    bool down = false;
};

struct MacroInfo {
    std::string name;
    std::uint64_t frames = 0;
    std::size_t inputs = 0;
};

class ReplayEngine {
public:
    static ReplayEngine& get();

    void setStorageDirectory(std::filesystem::path path);
    static std::string sanitizeName(const std::string& name);

    bool startRecording(std::string name, int tps);
    bool startPlayback(const std::string& name, float speed = 1.0f);

    void stop();
    void reset();

    void recordInput(bool down, int button, bool player1);
    void frameAdvance();

    std::vector<InputEvent> playbackEventsForCurrentFrame();

    bool saveRecording();
    bool loadMacro(const std::string& name);

    std::vector<MacroInfo> listMacros() const;

    EngineMode mode() const { return m_mode; }
    std::uint64_t frame() const { return m_frame; }
    int tps() const { return m_tps; }
    float speed() const { return m_speed; }

    const std::string& name() const { return m_name; }
    std::size_t inputCount() const { return m_events.size(); }

private:
    ReplayEngine() = default;

    std::filesystem::path macroPath(
        const std::string& name
    ) const;

    std::filesystem::path m_storageDir;
    std::string m_name;

    std::vector<InputEvent> m_events;

    EngineMode m_mode = EngineMode::Idle;

    std::uint64_t m_frame = 0;
    std::size_t m_playbackIndex = 0;

    int m_tps = 240;
    float m_speed = 1.0f;

    double m_playbackRemainder = 0.0;
};

}
