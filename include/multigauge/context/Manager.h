#pragma once

#include <chrono>
#include <cstddef>
#include <memory>
#include <string>

#include <multigauge/container/GenerationalHandle.h>
#include <multigauge/container/HandlePool.h>
#include <multigauge/context/Context.h>

namespace mg {

// Forward declarations
class Screen;
namespace graphics { class GraphicsContext; class UserPalette; }
namespace io { class FileSystem; class Logger; }

using ContextId = GenerationalHandle<struct ContextTag>;

namespace context {

/// @brief Owns address-stable render contexts, installed screens, and frame dispatch for one runtime.
class Manager {
public:
    //----------[ CTOR + DTOR ]----------//
    /// The optional logger is borrowed by the manager and each owned context.
    Manager(
        io::FileSystem& fs,
        std::string dataRoot,
        const graphics::UserPalette& palette,
        const ValueRegistry& values,
        const UnitPreferences& preferences,
        io::Logger* logger = nullptr
    );
    ~Manager();
    Manager(const Manager&) = delete;
    Manager& operator=(const Manager&) = delete;

    //----------[ REGISTRY ]----------//

    /// @brief Registers one render context per initialized graphics backend.
    /// The host keeps the backend alive until the context is removed or the manager is destroyed.
    /// @return A context handle, or an invalid handle for a duplicate backend or failed allocation.
    [[nodiscard]] ContextId add(graphics::GraphicsContext& graphics);

    /// @brief Removes a registered context.
    /// @returns `true` if context was found and removed, `false` if not.
    [[nodiscard]] bool remove(ContextId id);

    /// @brief Checks if a context exists.
    [[nodiscard]] bool has(ContextId id) const noexcept;

    /// @brief The number of contexts currently registered.
    [[nodiscard]] std::size_t count() const noexcept;

    /// @brief Clears all registered contexts.
    void clear();

    //----------[ SCREENS ]----------//

    /// @brief Sets the screen of a context.
    [[nodiscard]] bool setScreen(ContextId id, std::unique_ptr<Screen> screen);

    /// @brief Clears the screen of a context.
    [[nodiscard]] bool clearScreen(ContextId id);

    /// @brief Checks if a context currently has a screen.
    [[nodiscard]] bool hasScreen(ContextId id) const;

    /// @brief Returns a borrowed pointer to a context's active screen, if any.
    [[nodiscard]] Screen* getScreen(ContextId id);

    /// @brief Returns a borrowed pointer to a context's active screen, if any.
    [[nodiscard]] const Screen* getScreen(ContextId id) const;

    //----------[ LIFECYCLE ]----------//

    void frame(std::chrono::microseconds delta, std::chrono::microseconds elapsed);

private:
    io::FileSystem& fs_;
    std::string root_;
    const graphics::UserPalette& palette_;
    const ValueRegistry& values_;
    const UnitPreferences& preferences_;
    io::Logger* logger_;
    HandlePool<std::unique_ptr<Context>, ContextId> contexts_;
};

} // namespace context

} // namespace mg
