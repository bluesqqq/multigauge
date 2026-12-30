#include <multigauge/Runtime.h>

#include <multigauge/graphics/UserPalette.h>
#include <multigauge/io/Logger.h>

#include <utility>

namespace mg {

Runtime::Runtime(
    io::FileSystem& fs,
    io::Time& time,
    RuntimeConfig config,
    io::Logger* logger
) : dataRoot_(config.dataRoot.empty() ? "/multigauge" : std::move(config.dataRoot)),
    resources_(config.resources),
    sensors_(fs, dataRoot_, values_),
    settings_(fs, dataRoot_),
#if MG_BUILD_EDITOR
    editors_(values_, logger),
#endif
    fs_(fs),
    recordingFileSystem_(config.recordingFileSystem ? *config.recordingFileSystem : fs),
    time_(time),
    logger_(logger) {}

Runtime::~Runtime() { shutdown(); }

bool Runtime::init() {
    try {
    constexpr const char* TAG = "init";
    if (initialized_) return true;

    if (logger_ && !logger_->init()) return false;

    if (!fs_.init()) {
        if (logger_) logger_->log(io::LogLevel::Error, TAG, "Failed to initialize filesystem.");
        return false;
    }

    packages_ = std::make_unique<package::Manager>(fs_, dataRoot_, values_, resources_, logger_);
    if (!packages_->rebuildLibrary()) {
        if (logger_) logger_->log(io::LogLevel::Error, TAG, "Failed to initialize package cache.");
        shutdown();
        return false;
    }

    if (!settings_.load(userPalette_)) return false;
    if (!sensors_.load()) return false;

    contexts_ = std::make_unique<context::Manager>(fs_, dataRoot_, userPalette_, values_, unitPreferences_, logger_);
    navigation_ = std::make_unique<navigation::Manager>(
        *contexts_, *packages_, values_
#if MG_BUILD_EDITOR
        , editors_
#endif
    );
    controls_ = std::make_unique<control::Manager>(fs_, dataRoot_, *navigation_);
    if (!controls_->load()) return false;
    recordings_.emplace(recordingFileSystem_, logger_);
    lastElapsed_ = time_.elapsed();
    initialized_ = true;
    return true;
    } catch (const std::bad_alloc&) {
        shutdown();
        return false;
    }
}

void Runtime::shutdown() {
    recordings_.reset();
    controls_.reset();
    navigation_.reset();
    contexts_.reset();
    packages_.reset();
    sensors_.clearProviders();
    initialized_ = false;
    lastElapsed_ = {};
}

bool Runtime::initialized() const noexcept { return initialized_; }

void Runtime::frame() {
    if (!initialized_) return;

    const auto now = time_.elapsed();
    const auto delta = now >= lastElapsed_ ? now - lastElapsed_ : std::chrono::microseconds{};
    lastElapsed_ = now;
    sensors_.update(delta, now);
    contexts_->frame(delta, now);
}

package::Manager& Runtime::packages() { return *packages_; }

const package::Manager& Runtime::packages() const { return *packages_; }

context::Manager& Runtime::contexts() { return *contexts_; }

const context::Manager& Runtime::contexts() const { return *contexts_; }

navigation::Manager& Runtime::navigation() { return *navigation_; }

const navigation::Manager& Runtime::navigation() const { return *navigation_; }

sensor::Manager& Runtime::sensors() { return sensors_; }

const sensor::Manager& Runtime::sensors() const { return sensors_; }

settings::Manager& Runtime::settings() { return settings_; }

const settings::Manager& Runtime::settings() const { return settings_; }

control::Manager& Runtime::controls() { return *controls_; }

const control::Manager& Runtime::controls() const { return *controls_; }

RecordingManager& Runtime::recordings() { return *recordings_; }

const RecordingManager& Runtime::recordings() const { return *recordings_; }

#if MG_BUILD_EDITOR
editor::Manager& Runtime::editors() { return editors_; }

const editor::Manager& Runtime::editors() const { return editors_; }
#endif

bool Runtime::setUserColor(std::size_t slot, graphics::rgba color) {
    if (!settings_.setUserColor(slot, color) || !settings_.save()) return false;
    return userPalette_.setColor(slot, color);
}

graphics::rgba Runtime::userColor(std::size_t slot) const {
    return userPalette_.color(slot);
}

} // namespace mg
