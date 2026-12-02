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

Tick-work budgets are 65,536 portable and 16,384 embedded visits per face;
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
