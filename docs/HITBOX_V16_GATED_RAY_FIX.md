# Hitbox v16 - gated Ray-only

Evidence from v15 gameplay log:
- 49 shot-ray corrections were applied and locally verified, but shots were reported as not validating.
- corrections reached 11.706 degrees, while the original shot trajectory had already been created by the caller.
- the log ended without ERROR8720_SOURCE/GLOBAL, so crash and remote shot validation are separate problems.

Changes:
- removed the hook of OEC0DB1B93 / RVA 0x1A4FA75; the shot Ray is never rewritten.
- restored Ray-only hitbox behavior; Threshold remains strict native passthrough.
- every expanded Ray hit must first pass the original Geometry threshold with unit_radius=false (native radius 3 in this build).
- effective expansion is hard-capped to 3.0x in both bridge and runtime.
- policy identity uses Geometry+0x30 config identity, not a cached Transform pointer.
- Unity main-thread detection accepts PID thread or thread named UnityMain.

This removes v15's hotpath roster scan and its modified-shot validation mismatch. It does not claim to bypass authoritative/server-side validation.
