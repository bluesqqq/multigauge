#pragma once

#include <multigauge/properties/Codec.h>
#include <multigauge/value/ValueRegistry.h>

namespace mg {

/// Serializable two-byte reference to a registry value.
/// @note Resolve, evaluate and serialize using the registry that created the handle.
/// Decode succeeds only after the referenced value has been registered there.
class ValueRef {
    CODEC_FRIEND(ValueRef)

public:
    /* ----- CONSTRUCTORS ----- */

    ValueRef() noexcept;

    ValueRef(const ValueRegistry& values, ValueHandle handle) noexcept;

    explicit ValueRef(BuiltInValue value) noexcept;
    
    ValueRef(const ValueRegistry& values, std::string_view id) noexcept;

    /* ----- REFERENCE MANAGEMENT ----- */

    [[nodiscard]]
    bool resolve(const ValueRegistry& values, std::string_view id) noexcept;

    void clear() noexcept;

    [[nodiscard]]
    ValueHandle handle() const noexcept;

    void setHandle(const ValueRegistry& values, ValueHandle handle) noexcept;

    /* ----- METADATA ----- */

    [[nodiscard]]
    std::string_view id(const ValueRegistry& values) const noexcept;

    [[nodiscard]]
    std::string_view name(const ValueRegistry& values) const noexcept;

    [[nodiscard]]
    const UnitType* unit(const ValueRegistry& values) const noexcept;

    [[nodiscard]]
    Measurement minimum(const ValueRegistry& values) const noexcept;

    [[nodiscard]]
    Measurement maximum(const ValueRegistry& values) const noexcept;

    /* ----- VALUE ACCESS ----- */

    [[nodiscard]]
    Measurement value(const ValueRegistry& values) const noexcept;

    [[nodiscard]]
    bool available(const ValueRegistry& values) const noexcept;

    /* ----- VALUE MUTATION ----- */

    [[nodiscard]]
    bool setValue(ValueRegistry& values, Measurement value) noexcept;

    [[nodiscard]]
    bool invalidate(ValueRegistry& values) noexcept;

    /* ----- OPERATORS ----- */

    [[nodiscard]]
    bool exists(const ValueRegistry& values) const noexcept;

    friend bool operator==(
        const ValueRef& lhs,
        const ValueRef& rhs
    ) noexcept;

private:
    /* ----- DATA ----- */

    ValueHandle handle_{};
};

CODEC_BEGIN(ValueRef)
    DECODE() {
        if (v.isNull()) {
            out.clear();
            return true;
        }

        std::string_view id;
        if (!v.read(id)) return false;
        
        return values && out.resolve(*values, id);
    }

    ENCODE() {
        if (!v.handle().valid()) return out.null();
        if (!values) return false;
        const auto id = v.id(*values);
        return id.empty() ? out.null() : out.write(id);
    }
CODEC_END()

} // namespace mg
