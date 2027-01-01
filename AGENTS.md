# Portable Core Guide

This repository is the portable multigauge core library.

## Portability and public contracts

- Build as C++20. Keep headers and sources platform-independent: no Arduino/ESP32, Emscripten/DOM, OS filesystem, or concrete graphics-backend APIs.
- Express platform needs through the interfaces in `include/multigauge/graphics/GraphicsContext.h` and `include/multigauge/io/`; initialization flows through an explicit `mg::Runtime` instance.
- Runtime owns one initialized session. Access its managers, values, preferences and palette only while initialized, on the serialized session owner. Quiesce any delegated storage caller or externally serialized package operation before shutdown. Reinitialization reconstructs and reloads durable state, and hosts discard old borrows and handles before registering fresh contexts/providers. See [porting.md](docs/porting.md).
- Core diagnostics use explicit nullable borrowed Logger dependencies. Runtime passes its sink to the managers that emit diagnostics; the host owns the logger and configures it before sharing it across tasks.
- `include/multigauge/` is public; `src/` is implementation-only. Preserve source compatibility unless a break is intentional, and document non-obvious public contracts in the headers themselves.
- The core uses value types plus `std::unique_ptr` for exclusive ownership of screens, gauge elements, faces, and colors, and `std::shared_ptr` for shared editor-history state. Treat raw pointers/references as borrowed unless the API explicitly says otherwise. Preserve documented lifetime rules such as `Value`'s borrowed `std::string_view` identity/name and `UnitType` reference.
- Dynamic allocation is supported and common; there is no repository rule banning it. Still avoid unnecessary allocation/copying in per-frame `update`/`draw`, image decode, and other hot paths.
- Face construction, destruction, layout and scroll updates follow the process-wide serialized Clay contract in [GaugeFace.h](include/multigauge/gauge/GaugeFace.h). Keep current-context selection scoped inside GaugeFace.cpp.
- The context manager owns address-stable, nonmovable render contexts, one per initialized graphics backend. Host backends and other borrowed dependencies outlive their context registrations.
- `Runtime::values()` and `Runtime::unitPreferences()` own measurements, definitions and display defaults for that runtime. Keep registry accesses on the runtime owner and use `sensors()` to modify persisted user definitions. Compact value handles are local to their registry. Pass the registry explicitly to value-dependent property codecs and rendering, with a null codec context reserved for operations that need no value lookup.
- Screen preparation is fallible, and activation, suspension and deactivation follow the nonthrowing callback contract in [Screen.h](include/multigauge/screens/Screen.h). One active preview per editor face is permitted. Context teardown releases native resources before the graphics backend is destroyed.
- Core and its CMake consumers compile without compiler RTTI (`-fno-rtti` or MSVC `/GR-`). Do not use `dynamic_cast` or `typeid`. Use virtual capabilities or the existing explicit serialization identifiers; virtual methods and exceptions remain supported. Core CMake does not override exception mode.
- `MULTIGAUGE_BUILD_EDITOR=OFF` excludes editor implementation and editor screens, and also disables editor-facing property metadata. Keep a no-editor build free of editor dependencies; port builds that do not expose editing should use the equivalent `MG_BUILD_EDITOR=0` define.

## Serialization and registries

- `MG_PROP` keys and `MG_TYPE_ID` strings are serialized and editor-facing. Keep element/color registries, property codecs/metadata, `docs/schemas/gauge.schema.json`, examples, and JS editor widgets consistent.
- Built-in IDs in `src/value/Value.cpp`, unit-type lookup names and unit ordering in `src/value/UnitType.cpp`, and `ValueRef` string encoding are compatibility-sensitive.
- Use RapidJSON through the existing codecs/helpers and check decode failures. Keep its checked pool, parser-stack and serialization allocators aligned; allocating callbacks must not escape `noexcept` boundaries. Do not silently rename or discard serialized fields.

Runtime admission and target limits are owned by [resource-policy.md](docs/resource-policy.md).
Keep package admission, installed readers, Clay capacity, and navigation on the
same policy. The publication/recovery contract is in [storage.md](docs/storage.md).

## Repository Layout

- `include/` holds the public API and should stay portable.
- `src/` holds implementation code only.
- `tests/` contains the doctest unit suite and its CMake wiring.
- `cmake/` is for helper modules only.
- The build fetches its third-party dependencies during configure and should not depend on pre-populated local vendor folders or parent-directory paths.

## Build and tests

From the repository root, configure, build, and run the doctest suite. With a Visual Studio generator, `ctest` needs the active configuration:

```powershell
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

To verify the lean runtime configuration, configure with `-DMULTIGAUGE_BUILD_EDITOR=OFF`; its test target intentionally omits editor-specific test files.

Tests live in `tests/` and are registered through CTest. Add focused doctest cases and list new files in `tests/CMakeLists.txt`.

## Dependency Fetching

- The root `CMakeLists.txt` fetches pinned third-party sources during configure with `FetchContent`.
- Do not commit third-party source trees into this repository.
- Keep dependency versions pinned and update them intentionally when changing the fetch URLs or tags.

Display defaults use runtime-owned `UnitPreferences` outside the immutable `UnitType` tables.
Hosts own persistence and publish defaults between frames. Explicit ValueView
unit indices and EmbeddedText `=unitIndex` overrides retain their semantics;
unit registry order is not a serialized identifier. See `docs/storage.md`.

The sensor manager exclusively owns registered providers and removes their
borrowed index entries before destruction. Provider definitions and bindings
remain available after unregister/clear. Reacquire borrowed sensor pointers
after configuration; platform dependencies must outlive providers.

Sensor `sampleInfo()` is an owner-thread metadata view of the selected binding.
It reuses sequence/last-sample tracking; it does not change sensor persistence
or claim hardware acquisition timestamps. Ports snapshot it before crossing tasks.
