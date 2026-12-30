#pragma once

#include <cstddef>

#include <multigauge/json/Json.h>

namespace mg {

class PropertyObject; // Forward declaration
class ValueRegistry;

/// Editor-only capabilities and metadata for a collection property.
struct CollectionMetadata {
    using ItemsGetter = bool (*)(const PropertyObject*, json::Writer&, const ValueRegistry*);
    using ItemGetter = bool (*)(const PropertyObject*, std::size_t, json::Writer&, const ValueRegistry*);
    using DefaultGetter = bool (*)(const PropertyObject*, json::Writer&, const ValueRegistry*);

    /// Applies a serialized collection operation.
    ///
    /// The operation is an object with an `action` member. Supported actions are
    /// `append`, `remove`, and `update`; inspector metadata lists the actions
    /// available for a particular property.
    using Mutator = bool (*)(PropertyObject*, json::Reader, const ValueRegistry*);

    ItemsGetter getItems = nullptr; ///< Writes inspector metadata for every collection item.
    ItemGetter getItem = nullptr; ///< Writes inspector metadata for one zero-based collection item.
    DefaultGetter getDefault = nullptr;
    Mutator mutate = nullptr;
};

/// @brief Semantic constraints for a property exposed through the property system.
struct PropertyMetadata {
    using Validator = bool (*)(const PropertyObject*, json::Reader, const ValueRegistry*);
    using OptionsGetter = bool (*)(json::Writer&);
    using TypeListGetter = bool (*)(json::Writer&);
    using DefaultGetter = bool (*)(json::Writer&);

    bool nullable = false; ///< Whether JSON null is a valid property value.
    Validator validate = nullptr; ///< Validates a serialized value without assigning it.
    OptionsGetter getOptions = nullptr; ///< Retrieves the finite set of valid values, when applicable.
    TypeListGetter getTypes = nullptr; ///< Retrieves valid concrete types for a polymorphic property.
    DefaultGetter getDefault = nullptr; ///< Retrieves the default serialized value, when available.
    const CollectionMetadata* collection = nullptr; ///< Editor-only collection capabilities, when applicable.
};

}
