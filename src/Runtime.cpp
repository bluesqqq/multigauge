#include <multigauge/Runtime.h>

#include <cassert>
#include <exception>
#include <new>
#include <utility>

namespace mg {

Runtime::Runtime(
    io::FileSystem& fs,
    io::Time& time,
    RuntimeConfig config,
    io::Logger* logger
) : dataRoot_(config.dataRoot.empty() ? "/multigauge" : std::move(config.dataRoot)),
    resources_(config.resources),
    fs_(fs),
    recordingFileSystem_(config.recordingFileSystem ? *config.recordingFileSystem : fs),
    time_(time),
    logger_(logger) {}

Runtime::State::State(
    io::FileSystem& fs,
    io::FileSystem& recordingFileSystem,
    const std::string& dataRoot,
    const ResourcePolicy& resources,
    io::Logger* logger
) : packages(fs, dataRoot, values, resources, logger),
    sensors(fs, dataRoot, values),
    settings(fs, dataRoot),
#if MG_BUILD_EDITOR
    editors(values, logger),
#endif
    contexts(fs, dataRoot, userPalette, values, unitPreferences, logger),
    navigation(contexts, packages, values
#if MG_BUILD_EDITOR
        , editors
#endif
    ),
    controls(fs, dataRoot, navigation),
    recordings(recordingFileSystem, logger) {}

Runtime::~Runtime() noexcept { shutdown(); }

bool Runtime::init() {
    if (initialized_) return true;
    constexpr const char* TAG = "init";

    try {
        if (logger_ && !logger_->init()) return false;
        if (!fs_.init()) {
            if (logger_) logger_->log(io::LogLevel::Error, TAG, "Failed to initialize filesystem.");
            return false;
        }

        auto& session = state_.emplace(fs_, recordingFileSystem_, dataRoot_, resources_, logger_);
        if (!session.settings.load(session.userPalette) ||
            !session.sensors.load() ||
            !session.controls.load()) {
            shutdown();
            return false;
        }

        if (!session.packages.rebuildLibrary()) {
            if (logger_) logger_->log(io::LogLevel::Error, TAG, "Failed to initialize package cache.");
            shutdown();
            return false;
        }

        session.lastElapsed = time_.elapsed();
        initialized_ = true;
        return true;
    } catch (const std::bad_alloc&) {
        shutdown();
        return false;
    } catch (...) {
        shutdown();
        throw;
    }
}

void Runtime::shutdown() noexcept {
    initialized_ = false;
    state_.reset();
}

bool Runtime::initialized() const noexcept { return initialized_; }

const Runtime::State& Runtime::requireState() const noexcept {
    assert(initialized_ && state_ && "Runtime session must be initialized before state access");
    if (!initialized_ || !state_) std::terminate();
    return *state_;
}

Runtime::State& Runtime::requireState() noexcept {
    return const_cast<State&>(std::as_const(*this).requireState());
}

void Runtime::frame() {
    if (!initialized_) return;

    auto& session = requireState();
    const auto now = time_.elapsed();
    const auto delta = now >= session.lastElapsed ? now - session.lastElapsed : std::chrono::microseconds{};
    session.lastElapsed = now;
    session.sensors.update(delta, now);
    session.contexts.frame(delta, now);
}

package::Manager& Runtime::packages() { return requireState().packages; }
const package::Manager& Runtime::packages() const { return requireState().packages; }

context::Manager& Runtime::contexts() { return requireState().contexts; }
const context::Manager& Runtime::contexts() const { return requireState().contexts; }

navigation::Manager& Runtime::navigation() { return requireState().navigation; }
const navigation::Manager& Runtime::navigation() const { return requireState().navigation; }

sensor::Manager& Runtime::sensors() { return requireState().sensors; }
const sensor::Manager& Runtime::sensors() const { return requireState().sensors; }

settings::Manager& Runtime::settings() { return requireState().settings; }
const settings::Manager& Runtime::settings() const { return requireState().settings; }

control::Manager& Runtime::controls() { return requireState().controls; }
const control::Manager& Runtime::controls() const { return requireState().controls; }

RecordingManager& Runtime::recordings() { return requireState().recordings; }
const RecordingManager& Runtime::recordings() const { return requireState().recordings; }

#if MG_BUILD_EDITOR
editor::Manager& Runtime::editors() { return requireState().editors; }
const editor::Manager& Runtime::editors() const { return requireState().editors; }
#endif

ValueRegistry& Runtime::values() noexcept { return requireState().values; }
const ValueRegistry& Runtime::values() const noexcept { return requireState().values; }

UnitPreferences& Runtime::unitPreferences() noexcept { return requireState().unitPreferences; }
const UnitPreferences& Runtime::unitPreferences() const noexcept { return requireState().unitPreferences; }

bool Runtime::setUserColor(std::size_t slot, graphics::rgba color) {
    auto& session = requireState();
    if (!session.settings.setUserColor(slot, color) || !session.settings.save()) return false;
    return session.userPalette.setColor(slot, color);
}

graphics::rgba Runtime::userColor(std::size_t slot) const {
    return requireState().userPalette.color(slot);
}

} // namespace mg
