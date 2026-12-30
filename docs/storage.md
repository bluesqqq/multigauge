# Package storage

Package summaries include the manifest description alongside name and author.
The manager retains this metadata rather than rereading manifests for list views.
Import, removal and `rebuildLibrary()` refresh the cache; callers that deliberately
modify installed files outside the manager must rebuild before using summaries.
A missing package directory is an empty library. Rebuild returns false if an
existing directory cannot be enumerated, preserving the previous usable cache.
Individual invalid manifests are skipped, and index persistence is best effort.
Runtime initialization requires a successful cache rebuild.
This does not change manifest, library-index or export JSON formats.

Multigauge stores runtime data below an implementation-selected data root:

```text
<dataRoot>/
  library.json
  settings.json
  sensors.json
  controls.json
  packages/<package-id>/
    manifest.json
    faces/<face-id>.json
```

`package::Manager::importPackage` accepts [package.schema.json](./schemas/package.schema.json), assigns
internal package and face IDs, and writes individual face documents. `exportPackage`
reconstructs the package document without those internal IDs.
Package name is required and non-empty. Author and description are optional
strings; absent values are stored as empty strings in installed manifests.

`manifest.json`, `library.json`, and each face document follow
[manifest.schema.json](./schemas/manifest.schema.json),
[library.schema.json](./schemas/library.schema.json), and
[gauge.schema.json](./schemas/gauge.schema.json), respectively.

`settings.json` follows [settings.schema.json](./schemas/settings.schema.json).
It is device-local user preference data owned by `mg::settings::Manager`: the
selected installed face and the shared user-color palette. The selected face is
restored by a host after it creates a graphics context. It is not included when
importing or exporting a gauge package.

`sensors.json` follows [sensors.schema.json](./schemas/sensors.schema.json). It is
device-local sensor configuration owned by `mg::sensor::Manager`: provider
instances, user-defined values, and sensor bindings. It is not included when
importing or exporting a gauge package and does not store live sensor readings.

`controls.json` follows [controls.schema.json](./schemas/controls.schema.json). It
stores device-local control-slot bindings owned by `mg::control::Manager`. Hosts
provide the fixed control-slot count at runtime; pin mappings and user-facing port
labels remain host responsibilities and are not persisted by core.

## Installation publication and recovery

Package mutations must be serialized by the host. An importer chooses an ID
unused by files or directories, exclusively creates `.installing` in its new
package directory, then writes and flushes assets, faces, and `manifest.json.tmp`.
Until `manifest.json.tmp` is renamed to `manifest.json`, neither enumeration nor
face lookup exposes the attempt. That same-directory rename is the commit point.
All allocating cache/result preparation precedes publication. Index failure after
publication does not roll back a committed package: `library.json` is derived,
replaced via `library.json.tmp`, and rebuilt at startup.

Startup retries deletion of marked directories without a committed manifest.
A marker beside a published manifest is simply removed. Unmarked directories,
including legacy packages and unknown data, are never reclaimed automatically.
Failed cleanup retains its marker for a later startup retry. This protocol does
not implement transactional package removal or replacement of an existing ID.

`FileSystem::writeBytes` checks write, flush, and close separately. The rename
contract requires atomic same-directory file replacement; durability depends on
the backend. The ESP32 adapter uses `fflush`, `fsync`, and `fclose`, then native
VFS rename. In pinned esp_littlefs 1.22.1 these map to LittleFS file sync and
`lfs_rename`; the latter commits directory metadata, including move recovery.
This establishes the intended ordering from the pinned implementation, not a
claim of tested arbitrary power-cut tolerance. Flash-controller faults remain
outside the protocol. The Linux host fixture verifies I/O failure handling but
its POSIX rename alone does not establish power-loss durability: a desktop disk
adapter additionally needs directory fsync. Emscripten MEMFS provides atomic
publication within a session, not persistent browser-storage durability.

Display unit defaults are published through `Runtime::unitPreferences()` for the built-in
unit types. ValueViews without an explicit unit and EmbeddedText without
`=unitIndex` follow these defaults. Explicit units, unit indices, package JSON
and recording formats remain unchanged. Persistence belongs to the host; the
ESP32 UI stores its preferences independently of this core settings format.
Each runtime owns its registry and display defaults, shared by its render contexts.
Hosts publish them between frames on the runtime owner. Defaults use ten indices, no recurring
allocation, and lookup bounded by the ten built-in groups. Unregistered unit
types retain base-unit defaults.

The sensor manager exposes selected-binding sample metadata without changing
stored sensor documents. Sample time is when the manager observed a provider
sequence change, not an invented hardware/UTC timestamp. Reads belong to the
manager owner thread; ports publish synchronized snapshots for other tasks.
