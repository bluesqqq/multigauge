#include <multigauge/value/ValueRef.h>

namespace mg {

ValueRef::ValueRef() noexcept = default;
ValueRef::ValueRef(const ValueRegistry& values, ValueHandle handle) noexcept {
    setHandle(values, handle);
}

ValueRef::ValueRef(BuiltInValue value) noexcept
    : handle_(ValueRegistry::definition(value) ? ValueRegistry::handle(value) : ValueHandle::invalid()) {}

ValueRef::ValueRef(const ValueRegistry& values, std::string_view id) noexcept {
    static_cast<void>(resolve(values, id));
}

bool ValueRef::resolve(const ValueRegistry& values, std::string_view id) noexcept {
    handle_ = values.resolve(id);
    return handle_.valid();
}

void ValueRef::clear() noexcept {
    handle_.clear();
}

ValueHandle ValueRef::handle() const noexcept {
    return handle_;
}

void ValueRef::setHandle(const ValueRegistry& values, ValueHandle handle) noexcept {
    handle_ = values.exists(handle) ? handle : ValueHandle::invalid();
}

std::string_view ValueRef::id(const ValueRegistry& values) const noexcept {
    return values.id(handle_);
}

std::string_view ValueRef::name(const ValueRegistry& values) const noexcept {
    return values.name(handle_);
}

const UnitType* ValueRef::unit(const ValueRegistry& values) const noexcept {
    return values.unit(handle_);
}

Measurement ValueRef::minimum(const ValueRegistry& values) const noexcept {
    return values.minimum(handle_);
}

Measurement ValueRef::maximum(const ValueRegistry& values) const noexcept {
    return values.maximum(handle_);
}

Measurement ValueRef::value(const ValueRegistry& values) const noexcept {
    return values.value(handle_);
}

bool ValueRef::setValue(ValueRegistry& values, Measurement value) noexcept {
    return values.set(handle_, value);
}

bool ValueRef::available(const ValueRegistry& values) const noexcept {
    return values.available(handle_);
}

bool ValueRef::invalidate(ValueRegistry& values) noexcept {
    return values.invalidate(handle_);
}

bool ValueRef::exists(const ValueRegistry& values) const noexcept {
    return values.exists(handle_);
}

bool operator==(const ValueRef& lhs, const ValueRef& rhs) noexcept {
    return lhs.handle_ == rhs.handle_;
}

} // namespace mg
