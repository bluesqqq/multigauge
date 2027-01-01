# Host integration

This repository is a portable library. The host provides implementations of
`GraphicsContext`, `FileSystem`, and `Time`; `Logger` is optional.

`FileSystem::open(path, FileMode)` provides streaming access through an
exclusively owned `io::File`. Backends implement `openImpl`, `listFiles`, and
directory/file queries.
Whole-file helpers use streams rather than backend overrides. Write and append
opens create parent directories. Read opens never create files. Write truncates;
append always writes at EOF, including after a seek. Handles support bounded
reads, full writes, absolute seeks within the file, position queries (`tell`),
flush, and idempotent close.
EOF is a successful read of zero bytes; failures may transfer a prefix. Destroying
a handle closes it, but callers should explicitly flush/close when they need to
observe failures. Backends cannot necessarily detect all device errors or guarantee
power-loss durability. Keep the filesystem alive until all its handles are closed,
and serialize access to handles on the host. `listFiles` and `listDirectories`
return immediate child names rather than full paths.

`FileSystem::create(path)` creates missing parent directories and asks
the backend to create a new writable file atomically. Its result distinguishes
an occupied path from other failures. Recording destinations must implement
`createImpl()` using an exclusive creation primitive supplied by the
backend. Backends that lack this operation report a creation failure.

`readBytes` and `readText` require a `maxBytes` content limit. They reject oversized
files before allocating, enforce the limit while reading growing files, and leave
the output unchanged on failure. Zero permits only empty files. The limit does
not cap total RAM usage (text conversion and caller-owned output can coexist).
Use streams for recordings and other large files. `json::readJsonFile` defaults
to 256 KiB and accepts an explicit override; image reads are limited to 64 KiB.

Construct and initialize `mg::Runtime`, register a render surface with `runtime.contexts().add(...)`,
and call `Runtime::frame()` from the host frame loop. Keep the registered graphics
context dimensions current when its render surface changes size.

`Runtime::init()` initializes the borrowed logger and primary filesystem, constructs
one complete owned session, loads persisted settings, sensor definitions and controls,
establishes the package cache and clock baseline, then publishes readiness. A false
result or allocation failure leaves the runtime stopped. Unexpected exceptions
release owned state before propagating. The host must supply retry-safe backend
initialization and keep those borrowed services alive throughout the Runtime lifetime.
Backend initialization and committed storage changes have their own guarantees.

All owned-state accessors require a successful initialized session. Access outside
that session terminates in Debug and Release. `initialized()` is available while
stopped and `frame()` is a no-op. Calling `init()` on an active runtime retains its
session. Calls to `shutdown()` and destruction are nonthrowing, mark the session
unavailable, release recordings, contexts, editor state and providers in dependency
order, and discard transient state. Repeated shutdown is safe. Reinit constructs a
fresh session with default readings/preferences, loads saved settings and definitions,
and starts with empty contexts, providers, editors and clipboard. The host reapplies
host-persisted unit preferences, re-registers providers and graphics, and restores
the saved selection. No shutdown-time save of dirty configuration is implicit.

Treat manager, provider, sensor, editor and context borrows and handles as belonging
to the creating session. Discard them when that session shuts down. The next session
may reuse handle bits and addresses. Persist stable names and IDs instead. The host
quiesces all borrowers, pending requests, callbacks and any delegated storage owner
before shutdown, and keeps provider hardware/transport services and graphics backends
alive through teardown.

The portable core supplies no scheduler or locks. The host may delegate a
recording manager exclusively to its storage owner, and may serialize existing
independent package/cache/storage and active-selection operations under a host
lock. Package admission and face construction consult the live value registry and
remain on the runtime owner. The package lock does not grant access to values,
preferences, sensors, editors, contexts or controls from other tasks. A
quiescent session can be transferred between owners with external synchronization.
Clay construction, layout and destruction remain serialized process-wide.

The runtime owner reads and writes measurements through `runtime.values()` and
configures display defaults through `runtime.unitPreferences()`. Queries and
mutations run sequentially on that owner, including during rendering and
serialization. Ports publish owned copies to other tasks. Use
`runtime.sensors().defineUserValue()` and `removeUserValue()` for persisted user
definitions so bindings and the sensor configuration remain consistent. The
standalone `ValueRegistry` exposes fixed-capacity definition operations for
applications that own their own definition lifecycle. Built-in definitions and
unit-type descriptors are immutable and shared.

`ValueRef` contains only a compact handle. Resolve strings, query or encode
references using the originating registry. A `ValueView` also receives the
display preferences for converted values. Standalone property serialization
accepts a `const ValueRegistry*` in `decodeAny`, `encodeAny`, and property
get/set/load/save and inspector operations. Pass `&runtime.values()` when a
document uses registered values. A null codec context can handle null value
references and pure properties, but cannot resolve a non-null ID. Custom
element updates receive the owning registry. Draw value-dependent elements
within a graphics frame refreshed with that registry, its preferences and
palette. ColorFrame snapshots measurements and preferences and borrows the
registry metadata and palette for the frame.

Multiple runtimes can operate on the same owner thread, subject to the shared
serialized Clay contract. Use independent filesystems or distinct data roots
for independent installed package, sensor and settings storage. Serialized
value IDs and unit overrides retain their existing formats. Editor raw preview
assets still use the shared `/assets/images` filesystem namespace, so use
independent filesystems for independent preview asset storage.

Keep the graphics backend alive until its render context is removed or the
runtime is shut down. Core screen callbacks execute sequentially on the context
owner. Custom screens acquire resources in `Screen::prepare()`, which can fail,
and receive nonthrowing `onShow()` once activated. `releaseResources()` must be
nonthrowing and safe after partial preparation or repeated calls. A replacement
suspends the previous screen, prepares the candidate and, on failure, restores
the previous screen without activating it again. `onHide()` is called once on
deactivation and may occur after resources were suspended. If restoration fails,
the context renders its background. Callbacks must not reenter context or screen
mutation. Editor previews borrow their editor manager and require one active
render binding per editor face across contexts. Remove the context before
destroying its graphics backend, even if the editor or its face was deleted first.

After `Runtime::init()` succeeds, `runtime.recordings()` returns a borrowed
[recording manager](../include/multigauge/runtime/RecordingManager.h) valid until
`Runtime::shutdown()`. It uses the runtime filesystem by default. A host can set
`RuntimeConfig::recordingFileSystem` to a separate destination, such as an SD
backend, and keep it alive for the lifetime of the runtime. The host initializes
that separate destination before recording. `Runtime::init()` only initializes
the primary filesystem, so missing separate recording media affects only logging.

The host chooses the channels, applies the Fast, Normal, and Slow sampling
presets, and decides when to omit unchanged values. On the playback timeline, a
channel has no value until its first sample, then holds its last recorded value
until its next update. The host supplies the RTC start time when it has a trusted
UTC clock. Samples and the final duration use monotonic elapsed time, so clock
adjustments leave the timeline intact. The duration also preserves time after
the last update.

On a real-time host, use a bounded handoff from the sampler to a storage task that
calls the manager with ordered batches. The frame loop, sensor acquisition, and
controls should continue without waiting for recording I/O. The storage task can
call `flush()` approximately every 1–5 seconds to limit buffered data and publish
a copy of the manager's status for other tasks. To finish a recording,
the storage task drains its pending batches and checks the result of
`stop(duration)` before the host shuts down `Runtime` or unmounts the destination.
Shutting down with an active recording closes its file without a final duration.
The [binary recording format](./recording-format.md) supports recovering complete
blocks before a partial tail. Listing and playback belong to the reader and its
consumers.

`RuntimeConfig::dataRoot` selects the storage root used by package, settings, and
sensor persistence. See [storage.md](./storage.md) for its file contract. Hosts
can read `runtime.settings().activeFace()` after creating a graphics context and
restore it with `runtime.navigation().showGauge(...)`.

To support physical controls, persist user assignments with
`runtime.controls().bind(...)` and `save()`, then call
`trigger(contextId, portIndex)` when an input activates. On a gauge screen, `NEXT`
and `PREVIOUS` cycle the faces in
the current package's stored order. `trigger` returns a `control::Result`; `SELECT`
returns `OpenMenu` until a menu screen is available. Other screens can handle
controls through their optional `Screen::onControl(action)` override. Bindings are
local to one runtime; they do not identify or route to another gauge.

The host owns its physical pin table and maps its pins to zero-based control slot
indices. Core has no knowledge of GPIOs or user-facing port labels. Targets can
set their fixed storage capacity with `MG_CONTROL_MAX_PORTS` (the ESP32 target
currently sets it to zero until CONTROL pins are assigned); the CMake equivalent
is `MULTIGAUGE_CONTROL_MAX_PORTS`.
