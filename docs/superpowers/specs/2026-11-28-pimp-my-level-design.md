# Pimp My Level: design (approved by LEO 2026-11-28)

**Intent.** A vocal leveler that sounds like riding clip gain by hand. Waves Vocal Rider feels too subtle and iZotope's leveler is too strong (it lifts breaths). Target: totally flat voice level, breaths left alone, audio otherwise identical (gain changes only).

**Goals.** Flat level per syllable. S sounds level with their word (LEO de-esses separately). Breaths untouched by default; a RESPIRACIONES knob (mute..+6 dB) and per-breath edits on screen. No cuts and no clicks: one continuous, smooth gain curve. Resizable window.
**Anti-goals.** Compression, coloration, pumping, raising noise in pauses, inflating note tails.

**Approaches considered.** (1) Real-time rider: can't know what comes next, so it reacts late. Rejected. (2) **Capture, then offline analysis + gain curve**: picked; same capture flow as Pimp My Background. (3) Render a processed copy: unnecessary, since the live input times the curve gives the same result with zero quality loss.

**Design.**
- Capture during PLAY (song timeline stamps), stereo, up to 10 min, in 1 s blocks allocated ahead on the message thread.
- Analysis every 5 ms: K-weighted loudness (45 ms), pitch periodicity on an 8 kHz copy, share of energy above 4 kHz. Frames are silence / voiced / unvoiced. Unvoiced runs become breaths when they are long, quiet next to the voice, not hissy, and next to a pause.
- Target per frame = reference (median voiced loudness) minus the syllable envelope (loudest voiced frame within 40 ms), times CUÁNTO, plus NIVEL. Breaths aim at 0 dB + RESPIRACIONES + their own offset. Silences weakly at 0 dB.
- Curve = weighted least squares with a smoothness term (tridiagonal solve): tau 25 ms inside phrases, loose in gaps. Gain is interpolated per sample. A curve of 0 dB means not even a multiply (bit-exact).
- Playback: live input × curve at the matching song position; ESCUCHAR NIVELADA crossfades 30 ms. Auto-exports a 32-bit WAV (from the capture saved on disk) for drag and drop. The analysis is saved in the plugin state (about 1 KB per second).
- UI: dark graphite console with amber light (distinct from the purple, blue-HUD and sunburst plugins). Whole panel scaled by a transform; size remembered.

**Left to later.** Pitch-aware leveling, tempo changes, editing clips after capture (needs a new capture).
