# Resource admission policy

`RuntimeConfig::resources` copies a portable `ResourcePolicy` into package and
navigation managers. Policies are not serialized; import/export retains original
face JSON and unknown fields. Unknown element IDs retain the existing custom
placeholder behavior; known properties must decode through their existing codecs.

Default installed documents remain 256 KiB. Imports check each serialized face
and manifest against that same reader limit. Raising it changes both admission
and installed readers. JSON nesting defaults to 128 and is scanned without
allocation before recursive parsing; quoted brackets and escapes are ignored.
The ESP32 profile uses nesting 48 and tree depth 16 for its 8 KiB application
stack; the portable tree default is 32. The existing Clay element setting
(default 64, configurable with MG_GAUGE_MAX_LAYOUT_ELEMENTS) becomes an enforced
node count, and explicitly raising the policy also sizes Clay to match.

Tick-work budgets are 65,536 portable and 2,048 embedded visits per face;
they count repeated traversal across subdivision levels, not only visible ticks.
They prevent billions of visits from compact definitions, not enforce 60 FPS.
Graphs allow 4,096 samples per graph (about 64 KiB for the current TimeValue),
retaining the requested window with progressively sampled history at capacity.
Embedded native image payloads total at most 512 KiB per face, counted per
reference, leaving PSRAM headroom on the 2 MiB board for decode, JSON and network
work. This is a payload quota, not allocator/sprite overhead or an availability
guarantee. Portable image budgets default to unlimited, subject to arithmetic
checks. Dynamic backend decode headroom still applies. The 8 MiB production
board can raise these limits explicitly after hardware validation.

These values are conservative engineering bounds derived from the current
layout capacity, task stack and 2 MiB memory profile, not exhaustive measured
capacity claims. Normal primitive, dynamic-text, radial, graph and saved-face
workloads remain regression fixtures. Limits reject unsafe definitions with an
error instead of truncating their JSON or silently dropping elements.

PNG inflate is bounded by checked source scanline bytes, including bit depth and
Adam7 passes. The pinned inflater can transiently overshoot its output check by
one decoding operation and reserve geometric capacity; this is not a hard total
allocator cap. ICC metadata expansion is bounded to at least 64 KiB (or the
scanline allowance for larger images); text metadata remains unconsumed as before.
This preserves ordinary profiles while preventing the previous 16 MiB metadata
allowance from bypassing small-image headroom. Native payload accounting excludes
sprite stride/metadata and allocator overhead; dynamic availability checks and
local failure handling remain necessary.

A gauge switch decodes/validates the candidate definition before touching the
old screen. Context activation then releases the old screen's backend resources,
prepares the candidate, and restores the old screen's resources on failure.
The previous tree, Clay arena, text caches and graph history remain owned during
this operation; two complete sets of images do not. Restoration failure clears
the screen; the existing context background is the allocation-free fallback.
Custom Screen subclasses can override prepare/releaseResources; prepare runs
before old onHide and activation, and must report resource failure. Direct
onShow calls retain their legacy void signature and cannot report success.

The 2,048 embedded tick allowance follows the Waveshare hardware sweep: 35.8 ms
median at 2,048 visits, 59.7 ms at 4,096, and 107.6 ms at 8,192. This is a
responsiveness bound, not a 60 FPS promise. Portable defaults and host overrides
remain configurable; higher production-board limits require measurements.

Package admission counts compact encoded face bytes and nesting directly from
the parsed reader before asset decoding or filesystem staging. The counter uses
the same JSON writer escaping/numeric rules as serialization, with bounded
traversal workspace and no output payload. Face output is then written into one
exact-reserved string, avoiding a copied face DOM, a growing C string buffer and
a second parse. Manifest encoding uses the same bounded path. Unknown fields
remain preserved. This bounds installed document payloads, not total parser/heap
usage for arbitrary packages.
