# ESPsand scene anthology

The product catalogue contains **20 scenes**: four retained physically tuned scenes, eight advanced material worlds and eight resource-driven ecologies. The catalogue and order are defined in [`model.hpp`](../../lib/espsand_core/include/espsand/sim/model.hpp); user-facing descriptions and presentation choices are shared by firmware and native evaluator through [`product_view.cpp`](../../lib/espsand_core/src/product_view.cpp).

These scenes are deliberately stylized. Viscosity, heat, phase change, metabolism and resource units make visible processes understandable on an 8×8 matrix; they do not constitute calibrated fluid mechanics, chemistry or biology. No real reactive metal, fuel, living organism or additional optical equipment is required.

## Product boundary and sparsity

The world has 16×16 logical positions. Its finite array provides containment; the display is not surrounded by a hidden wall ring. Authored interior obstacles are permitted where they explain a phenomenon: Density Tumbler, for example, uses two short sides of an open vial so its three liquid layers remain legible.

The accepted population rule remains:

```text
maximum product population = 15 logical cells per non-empty MaterialId
```

Autonomous replenishment, touch interventions, biological growth and all phase/reaction products respect this ceiling. Existing reaction and scene regression tests remain, with additional material/ecology long-run tests and integrated catalogue tests.

This is a **logical population and composition rule**, not a count of illuminated physical LEDs. Coverage projection, subpixel markers and temporal persistence can distribute a small feature across neighbouring LEDs. The logical cap still prevents a material from becoming a broad pre-filled slab. Agents occupy separately bounded slots: three legacy mite slots, or eight microorganism slots in the new ecology module.

## Catalogue and product order

The table is the complete long-BOOT cycle, in order. IDs 0 and 1 remain diagnostic fixtures outside product cycling. Product IDs 2–5 retain their accepted identities; IDs 6–21 are appended.

| Scene ID | Scene | Distinct process and visual identity | Direct slider intervention |
| --- | --- | --- | --- |
| 2 | **Lava + Water** | Sparse hot flow, dark crust and bright reaction steam. | Water near the selected X. |
| 3 | **Sodium-like + Water** | Pale reactive drops create finite fire, steam and a local impulse. | Water near the selected X. |
| 4 | **Oil + Fire** | Amber fuel, a finite flame front and an extinguished interval before refill. | Ignite nearby existing oil. |
| 5 | **Moss Garden** | Sparse wet shoots and one initially active autonomous mite. | Local water/rain. |
| 6 | **Hydrothermal Vent** | A heated mineral vent drives water/vapour exchange around dark rock. | Cool water. |
| 7 | **Density Tumbler** | Oil, water and slow gel rearrange inside an open vial, with falling grains above. | Additional water. |
| 8 | **Fluorescent Vapour** | Warm steam and smoke rise toward a cool crystal ceiling; the gases have finite lifetimes. | A cool droplet. |
| 9 | **Crystal Geode** | Brine deposits at existing crystal edges; sustained fresh-water contact dissolves them. | Fresh water beside a nearby crystal when space permits. |
| 10 | **Granular Tide** | Sparse sand slips over stepped shelves while water explores the gaps. | Water near the selected X. |
| 11 | **Thawing Spring** | Suspended ice and a settled basin respond to alternating warm and cold patches. | Warm water. |
| 12 | **Cohesive Drops** | Slow gel clusters retain neighbours while fast water moves around them. | Water near the selected X. |
| 13 | **Ember Vein** | Two wax strands melt to fuel, burn locally and leave finite smoke. | Heat nearby existing wax or oil. |
| 14 | **Rainshadow** | Moss islands pass through wet growth, dim dormancy and seasonal recovery. | Local water/rain. |
| 15 | **Root Wells** | An ochre root network seeks resources and conducts moisture to a green canopy. | Local water/rain. |
| 16 | **Mycelial Exchange** | Pale fungal strands explore finite nutrient stores and maintain a shared reserve. | Local water/rain. |
| 17 | **Predator / Prey** | Gold grazers consume teal algae while a red hunter pursues them. | Local water/rain. |
| 18 | **Floating Colonies** | Cyan colonies gather, separate, rise when fed and seek wet resources when hungry. | Local moisture supply. |
| 19 | **Lichen Mutualism** | Green phototrophs and pale fungus exchange carbon and mineral support. | Local water/rain. |
| 20 | **Spore Succession** | A mobile violet spore band settles, germinates and is replaced by later releases. | Local water/rain. |
| 21 | **Metabolic Reef** | A connected magenta biofilm carries a sparse excitation front and refractory interval. | Water plus feeding/excitation of the nearest existing patch. |

After Metabolic Reef the cycle returns to Lava + Water. Cold boot starts at Lava + Water. Short BOOT resets the current scene at the **same seed**; long BOOT advances one entry and increments the deterministic seed. Tilt, shake and capacitive input do not change scenes.

## Retained scenes and accepted physical tuning

The four original product scenes keep their accepted initialization, transport, sparse composition and interaction semantics. Net reaction-product admission now also enforces the established population cap; direct ignition cannot create a sixteenth Fire cell. This corrects overflow found by the long-running product witness without enabling advanced physics. Lava + Water, Sodium-like + Water and Oil + Fire therefore advance from schema **4** to **5**. Moss Garden remains schema **2**. Their default presentation uses the retained legacy path; comparison modes in the evaluator are additional inspection choices.

**Lava + Water** begins with roughly seven lava cells and twelve water cells. Cap-aware vents and slower rivulets sustain encounters. Shared transport, heat and reactions create crust/steam; strong motion may perform bounded mass-preserving crust remixing. Broad combo contact inserts one bounded lava/water pair.

**Sodium-like + Water** begins with roughly four sodium-like cells and twelve water cells. Sparse drops/rivulets sustain the shared reaction. Combo contact inserts a bounded reactive pair. Its name describes visual simulation content and supplies no real reactive-metal procedure.

Lava and Sodium can mature into capped reaction-product populations. In the hour-equivalent qualification runs they had no further chemistry during the final quarter, while fluid transport continued. Their retained physics does not recycle every accumulated product; reset restores the early reactive phase. The newer Hydrothermal and phase-change worlds provide continuing thermal cycles.

**Oil + Fire** begins with roughly ten fuel cells and eight water cells. A short fuel column provides a genuine shared-propagation opportunity without restoring a wide fuel layer. Fire consumes fuel, expires to smoke and leaves a quiet interval before later refill/re-ignition. Combo ignites one existing oil cell.

**Moss Garden** begins with roughly eight water cells, twelve moss cells and **one** mite on actual biomass. Moisture gates growth energy. Reinforcement, spreading and gravity-biased shoots respect the material cap. A fixed three-slot mite array supports autonomous feeding/energy loss; touch does not create mites. Combo seeds bounded moss near moisture, and strong motion scatters active mites under event budget.

## Advanced material worlds

All eight new material scenes use the opt-in advanced `DynamicsEngine`; their scene code arranges sources, sinks and environmental heat. Material transport, thermal propagation, contact reactions and phase transitions stay in the shared engine. Source reserve and thermal charge are explicit bounded state, not unrestricted per-frame creation.

**Hydrothermal Vent** heats a small patch around its vent and periodically supplies sparse lava/water. Cooling, boiling, gas movement and mineral identity provide the contrast. Combo increases the bounded thermal drive.

**Density Tumbler** starts with ten water cells, ten oil cells and eight gel cells. Their different density, mobility, inertia and cohesion produce different settling and disturbance responses. An open six-cell-wide interior vial gives these sparse layers more vertical extent. Shaking and tilting mix the contents; shared density swaps allow subsequent ordering.

**Fluorescent Vapour** couples a small warm bottom region to a cool upper region. Steam can condense, smoke can escape, and bounded sources keep replacing finite plumes. The fluorescent colour is a display choice rather than a model of fluorescence or a requirement for UV hardware. Combo warms the lower region.

**Crystal Geode** feeds brine toward existing mineral seeds. Deposition requires mature brine beside an existing seed; brine maturity advances independently of contact, and new crystals cannot instantly nucleate an entire row within one update. Touch supplies fresh solvent near an existing crystal so dissolution follows the ordinary shared contact rule. Combo supplies a bounded brine pulse.

**Granular Tide** uses staggered shelves to show several heights of diagonal grain descent. Slow sand replacement and alternating water inlets make motion visible at rest; tilt and shake reveal settling and avalanches. Combo adds a bounded grain source.

**Thawing Spring** alternates environmental warm/cold phases, with bounded moving thermal patches reaching both the initial suspended ice and the settled basin. Melt and freeze identity changes remain shared dynamics. Combo warms the suspended region.

**Cohesive Drops** contrasts slow gel clusters with faster water. Neighbour-dependent cohesion restrains unforced breakup; disturbance increases mobility. Bounded source/sink cycles keep replacement droplets sparse. Combo adds water.

**Ember Vein** places small wax strands above refractory cups. Heat melts wax to oil before finite flames consume the fuel. Origin-tagged cooled wax melt can solidify again; ordinary oil is not reclassified as wax. Touch/combo heats existing fuel instead of inserting arbitrary flame pixels.

See [SIMULATION.md](SIMULATION.md) for the opt-in dynamics boundary and [RENDERING.md](RENDERING.md) for projection and luminance rules.

## Living ecologies

The new ecology scenes use biological material cells plus four bounded substrate/state fields and, where appropriate, eight Q8 organism slots. Distinct behaviour comes from resource transport, topology, feeding and lifetime rules. Randomness only resolves bounded authored choices; the organisms are not interchangeable random walkers.

The full mechanisms, state limits, causal fixtures and host qualification are specified in [ECOLOGY.md](ECOLOGY.md). The important distinctions are:

- **Rainshadow:** a wet/dry environmental cycle, tissue dormancy hysteresis and turnover create visible growth/recovery phases.
- **Root Wells:** resource-directed sparse extension and moisture conduction through connected tissue give the canopy a causal dependence on the root path.
- **Mycelial Exchange:** one-neighbour extension favours filaments; local uptake depletes substrate and terminal retirement permits exploration at the population cap.
- **Predator / Prey:** grazers eat actual algae, the hunter consumes active grazers, and recovery requires elapsed rest plus environmental/food cues.
- **Floating Colonies:** cohesion and separation shape the group; feeding and energy determine whether it rises or seeks resources.
- **Lichen Mutualism:** phototrophs supply carbon but cannot directly extract substrate minerals; fungal uptake supplies mineral support and consumes carbon.
- **Spore Succession:** germination spends nutrient/moisture, mature release spends biomass, and unsuccessful spores expire so the bank can turn over.
- **Metabolic Reef:** excitation spreads through connected biofilm, consumes resources and must pass through a refractory decay before reactivation.

Shake/tap disturbances have a 36-tick ecology cooldown, affect at most two biomass cells and visibly scatter bounded organisms. Dormant tissue and organisms render more quietly than active ones. These changes are driven by simulation state, not a decorative brightness cycle.

## Direct physical interaction

The admitted coarse pinch-slider means “introduce the scene's secondary material or event near this X.” It is not a precision touchscreen. Direct spatial actions run **after shared dynamics and before presentation**, so the newly introduced state appears near the chosen X before the next tick transports or reacts it. Occupied sites, depleted source budgets, material caps and cadence gates can defer an action.

Broad combo input supplies a separate bounded intervention. In the ecology anthology it hydrates and feeds one weak existing patch; it never adds organisms. Independent A/B touch zones remain unsupported. Missing or noisy touch degrades through the shared admitted input path.

Tilt follows the established board transform and normalized input contract. Strong motion disturbs scene state under bounds; BOOT remains the scene-selection control. The board profile and prior physical correction records remain authoritative: see [HARDWARE.md](HARDWARE.md) and [INPUTS.md](INPUTS.md).

## Luminance and quality bar

Ordinary/non-energetic base shading remains in the 0–127 code domain, with sparse 128–255 accents for energetic phenomena and active agent highlights. Every final frame passes through the centralized **4096-unit aggregate RGB-load limiter**. This software load is not a physical current measurement.

A scene must have a recognizable sparse topology, characteristic autonomous evolution, a causal input response, and a readable distinction between matter and energetic/agent accents. Quiet phases are legitimate; immediate permanent saturation or extinction is not a substitute for an evolving scene.

The native evaluator executes the firmware's C++ core, provides enlarged LEDs and internal state inspection, deterministic stepping/replay, tilt/shake/tap/touch controls, diagnostics and simultaneous presentation comparisons. Captured RGB sequences are actual software output. Host tests verify state bounds, determinism, causal resource relationships and late-run activity; physical LED readability, comfort, current and sustained device timing still require the owner's board.
