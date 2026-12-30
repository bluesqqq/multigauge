#pragma once

#include <chrono>
#include <memory>
#include <string>

#include <multigauge/graphics/Graphics.h>
#include <multigauge/runtime/AssetManager.h>

namespace mg {

class Screen;
using OwnedScreen = std::unique_ptr<Screen>;

namespace context {

/// @brief Owns the rendering state and active screen for one graphics context.
class Context {
public:
    //----------[ CTOR + DTOR ]----------//

    /// The graphics backend, filesystem, values, preferences, palette and optional logger must outlive this context.
    Context(
        graphics::GraphicsContext& graphicsContext,
        io::FileSystem& fs,
        std::string dataRoot,
        const graphics::UserPalette& userPalette,
        const ValueRegistry& values,
        const UnitPreferences& preferences,
        io::Logger* logger = nullptr
    );

    ~Context();

    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
    Context(Context&&) = delete;
    Context& operator=(Context&&) = delete;


    //----------[ GRAPHICS ]----------//

    graphics::GraphicsContext& getGraphicsContext();

    const graphics::GraphicsContext& getGraphicsContext() const;

    graphics::Graphics& getGraphics();

    const graphics::Graphics& getGraphics() const;

    void setBackgroundColor(graphics::rgba color);

    graphics::rgba getBackgroundColor() const;

    //----------[ ASSET MANAGER ]----------//

    AssetManager& getAssetManager();

    const AssetManager& getAssetManager() const;

    //----------[ SCREEN ]----------//

    /// Deactivate and release the active screen while the backend is alive. Idempotent.
    void clearScreen() noexcept;

    /// Prepare and activate a candidate. On failure, restore the suspended screen if possible.
    /// A null candidate leaves the active screen untouched. If restoration fails, clear it.
    bool setScreen(OwnedScreen screen);

    Screen* getScreen();

    const Screen* getScreen() const;

    //----------[ LIFECYCLE ]----------//

    const ValueRegistry& values() const noexcept { return values_; }

    void frame(std::chrono::microseconds delta, std::chrono::microseconds elapsed);

private:
    graphics::GraphicsContext* graphicsContext_;
    graphics::Graphics graphics_;
    AssetManager assets_;
    OwnedScreen screen_;
    graphics::rgba backgroundColor_ = graphics::rgba(0, 0, 0, 255);
    graphics::ColorFrame colorFrame_;
    const graphics::UserPalette* userPalette_;
    const ValueRegistry& values_;
    const UnitPreferences& preferences_;

};

} // namespace context

} // namespace mg
