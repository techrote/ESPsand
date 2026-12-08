# Material specialist: integrated product review

Reviewed the final native C++ ProductView core at source fingerprint
`d7a5261b411b0f1559d5e6323ef4248c177094cc84dc56474613043334e53cd4`
(core freeze `bc90f90`). These are emitted RGB codes, not physical LED observations.

## Scope and result

All eight material scenes were inspected at the shipping seed `3842011143`, under
rest and handling traces, at ticks 0, 60, 180, 600 and 1800. Separate review strips
are in `material-review-shipping/{rest,handling}`; canonical delivery captures are
in `release-captures`. The canonical Ember event strip uses seed 7 and ticks
0, 6, 12, 18, 24 and 30.

No further mechanism change is recommended. The source was kept frozen during this
review. The parent adopted two wording corrections: mineral deposition is described
at the visible edge/seed scale, and thaw interaction describes melting/re-forming
ice rather than promising a directly visible temperature field.

| Scene | Observed identity and qualification |
| --- | --- |
| Hydrothermal Vent | Local amber thermal activity amid blue fluid and pale gas; tilt redirects the fluid around fixed mineral structure. |
| Density Tumbler | Open grey vial retains several optical rows of differently coloured phases at rest. Sustained tilt spills fluid toward the gravity-facing edge. |
| Fluorescent Vapour | Pale moving gas is spatially separate from darker water; the upper plume and finite gas cycle distinguish it from settled liquids. |
| Crystal Geode | Violet mineral points/edges persist while cyan brine and blue water move. Mature rest states can be structurally quiet; branching is not promised at LED scale. |
| Granular Tide | Amber grains settle among dark shelves and blue water, then collect differently after rotation. A quiet bed is an expected state. |
| Thawing Spring | Pale ice and blue liquid change occupancy under thermal cycling. Source heat is conveyed through material change rather than a literal temperature overlay. |
| Cohesive Drops | Magenta gel clusters persist while blue water moves more freely; handling changes their grouping and location. |
| Ember Vein | Cream wax and dark cups alternate with a finite golden rising front. Coarse 60-tick sampling misses the short initial release; the six-tick event strip is essential. |

Several handled worlds eventually occupy the gravity-facing edge. This agrees with
the sustained tilt in the trace; it is not evidence that simulation updates stopped.
Not every scene continuously grows across the whole display. These captures support
distinct quiet/active arcs, while long-running counters and paired replay provide
the separate evidence for continuing bounded dynamics.

## Population correction review

Core fix `6ce2f4b57e92ff25e1841d4446663380e8c64191` makes product admission
independent of advanced physics and guards direct Oil & Fire ignition. Nine causal
tests plus 54 existing selected tests passed. The new ignition test failed against
the unguarded source before the correction. Reviewer C found no blocking issue.

Parent Model wiring at `8f609a23e014fc440c8ed4c4b4be74b3c7360778` was reviewed:
all product paths explicitly enforce admission, the two diagnostic fixtures retain
their accepted default behavior, and only material scenes enable advanced physics.
Legacy Lava/Sodium/Oil schemas advance to 5. Full Smoke capacity causes expired
volatile Fire to escape, with an explicit diagnostic; no solid population is trimmed.

Matched-seed comparison against pre-cap fingerprint
`ece649620faf3e4ae0566c7b1245c8057f375f2938a93f665a96f3371109da37`
confirmed all 86 ProductView LED frames were byte-identical: eight scenes under
rest and handling at the historical preview seed `3842019335`, plus the six Ember
event frames at seed 7. The compact result is `material-cap-comparison.json`.
Every compared snapshot was valid and its exact RGB sum matched the reported load
at or below 4096. This comparison does not substitute for the parent's every-tick
full-model longevity witness or target-device qualification.
