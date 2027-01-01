#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <multigauge/context/Manager.h>
#include <multigauge/Config.h>
#include <multigauge/control/Manager.h>
#if MG_BUILD_EDITOR
#include <multigauge/editor/Manager.h>
#endif
#include <multigauge/graphics/UserPalette.h>
#include <multigauge/io/FileSystem.h>
#include <multigauge/io/Logger.h>
#include <multigauge/io/Time.h>
#include <multigauge/json/Json.h>
#include <multigauge/navigation/Manager.h>
#include <multigauge/package/Manager.h>
#include <multigauge/runtime/RecordingManager.h>
#include <multigauge/sensor/Manager.h>
#include <multigauge/value/UnitPreferences.h>
#include <multigauge/settings/Manager.h>

namespace mg {

class Screen;
namespace graphics { class GraphicsContext; }

/// @brief Configures a Runtime instance.
struct RuntimeConfig {
    std::string dataRoot = "/multigauge";

    /// Optional borrowed recording destination. Null uses the runtime filesystem.
    /// The host initializes a separate destination before recording and keeps it
    /// alive for the lifetime of the Runtime.
    io::FileSystem* recordingFileSystem = nullptr;
    ResourcePolicy resources;
};

/// @brief Owns one initialized Multigauge session at a time.
/// @note Drive init, frame, state access and shutdown on one serialized owner.
/// A quiescent session may change ownership through host synchronization.
/// Every accessor for owned state requires initialized() == true. Borrowed
/// references and handles expire at shutdown, even if a later session reuses
/// their address or bits. Persist stable serialized IDs instead.
class Runtime {
public:
    //----------[ CTOR + DTOR ]----------//

    /// The filesystem, time source and optional logger are borrowed for the runtime lifetime.
    /// Host backend initialization must be retry-safe. A separate recording
    /// filesystem is initialized by the host and outlives the recording owner.
    Runtime(
        io::FileSystem& fs,
        io::Time& time,
        RuntimeConfig config = {},
        io::Logger* logger = nullptr
    );

    ~Runtime() noexcept;

    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    //----------[ LIFECYCLE ]----------//

    /// Establish a complete session and load persisted state. Repeated calls
    /// while initialized retain the current session. False or an exception
    /// leaves the runtime stopped; a later call can retry. Unexpected
    /// exceptions propagate after owned state is released.
    [[nodiscard]] bool init();
    /// Mark the session unavailable and release all its owned state.
    /// Quiesce external borrowers first. Stop active recordings explicitly
    /// before shutdown to write the final duration and check storage errors.
    /// Repeated shutdown is safe; the next init reconstructs durable state.
    void shutdown() noexcept;
    [[nodiscard]] bool initialized() const noexcept;
    /// Advance the active session. While stopped, this is a no-op.
    void frame();

    //----------[ MANAGERS ]----------//

    [[nodiscard]] package::Manager& packages();
    [[nodiscard]] const package::Manager& packages() const;

    [[nodiscard]] context::Manager& contexts();
    [[nodiscard]] const context::Manager& contexts() const;

    [[nodiscard]] navigation::Manager& navigation();
    [[nodiscard]] const navigation::Manager& navigation() const;

    [[nodiscard]] sensor::Manager& sensors();
    [[nodiscard]] const sensor::Manager& sensors() const;

    [[nodiscard]] settings::Manager& settings();
    [[nodiscard]] const settings::Manager& settings() const;

    [[nodiscard]] control::Manager& controls();
    [[nodiscard]] const control::Manager& controls() const;

    /// Borrowed until shutdown(). Requires an initialized Runtime.
    [[nodiscard]] RecordingManager& recordings();
    [[nodiscard]] const RecordingManager& recordings() const;

#if MG_BUILD_EDITOR
    [[nodiscard]] editor::Manager& editors();
    [[nodiscard]] const editor::Manager& editors() const;
#endif

    //----------[ VALUES AND DISPLAY DEFAULTS ]----------//

    /// Single-owner measurement access. Persisted user definitions belong to sensors().
    [[nodiscard]] ValueRegistry& values() noexcept;
    [[nodiscard]] const ValueRegistry& values() const noexcept;
    [[nodiscard]] UnitPreferences& unitPreferences() noexcept;
    [[nodiscard]] const UnitPreferences& unitPreferences() const noexcept;

    //----------[ USER COLORS ]----------//

    [[nodiscard]] bool setUserColor(std::size_t slot, graphics::rgba color);
    [[nodiscard]] graphics::rgba userColor(std::size_t slot) const;

private:
    struct State {
        State(io::FileSystem& fs, io::FileSystem& recordingFileSystem,
              const std::string& dataRoot, const ResourcePolicy& resources, io::Logger* logger);

        // Dependencies precede their borrowers. Reverse destruction releases
        // recordings and screens while the managers and backends they use live.
        ValueRegistry values;
        UnitPreferences unitPreferences;
        graphics::UserPalette userPalette;
        package::Manager packages;
        sensor::Manager sensors;
        settings::Manager settings;
#if MG_BUILD_EDITOR
        editor::Manager editors;
#endif
        context::Manager contexts;
        navigation::Manager navigation;
        control::Manager controls;
        RecordingManager recordings;
        std::chrono::microseconds lastElapsed{};
    };

    [[nodiscard]] State& requireState() noexcept;
    [[nodiscard]] const State& requireState() const noexcept;

    std::string dataRoot_;
    ResourcePolicy resources_;
    io::FileSystem& fs_;
    io::FileSystem& recordingFileSystem_;
    io::Time& time_;
    io::Logger* logger_;

    // Construct directly in Runtime's storage, never as a large app-stack temporary.
    std::optional<State> state_;
    bool initialized_ = false;
};

} // namespace mg
