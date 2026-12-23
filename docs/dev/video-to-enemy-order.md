# Turn encounter footage into an enemy order

Start with a single room, not an entire mission. A video can establish when enemies are visible and where they stand; it does not expose the engine's trigger or the name of an AI task.

1. Identify the activity, variant and room. Watch two independent runs of the same retail version. Record timestamps for arrival, first visible enemies, later arrivals and the first time the exit is usable. Mark cuts, obscured parts of the room and disagreements. If you cannot distinguish a late spawn from an enemy walking in, write “first visible,” not “spawned.”
2. Match the landmarks and spawn positions to the world's content rows. Identify the squad, objective and candidate task in the same encounter. A nearby polygon or a similar name alone is not enough: overlapping floors and reused names are common. Record what the data confirms separately from what the two videos agree on. Do not commit footage or extracted content.
3. Change the generator that owns the world. For The Devils' Lair, edit its story generator or the shared [Lair order table](../../tools/script-host/tools/strike-gen/lair_orders.mjs). Only `sq_objective_suppressors03` gets the task `suppression`; its neighbours have other tasks. From the repo root, set `D1_BUNDLES_DIR` to the absolute path of your authorized content export, then regenerate in a disposable checkout:

   ```sh
   (cd tools/script-host && D1_BUNDLES_DIR="${D1_BUNDLES_DIR:?set the export directory first}" node tools/story-gen/gen.mjs)
   ```

   This command regenerates several worlds. Inspect the resulting diff; do not include unrelated output. The [regression](../../tools/script-host/test/lair_orders.test.mjs) checks the generated sequence: select the objective, set its task, then place the squad. A transport is not automatically a combat squad. If you choose a visible event to release a wave, label it as the project's choice rather than a recovered retail trigger.
4. From the repo root, run the example's committed-script check with Node:

   ```sh
   node --test --test-name-pattern="every squad that fights" tools/script-host/test/lair_orders.test.mjs
   ```

   Both world cases should pass. This checks emitted order, not movement. To check task membership too, run `node --test tools/script-host/test/lair_orders.test.mjs` with `D1_BUNDLES_DIR` exported in the shell and pointing to the directory containing both worlds' JSON files. Without that export the membership checks skip. In a disposable copy, remove a task assignment from the generated refinery script and verify the committed-script check fails.
5. Hand a tester the start point, the room, which group should already be there, which arrives later and what should open next. Ask for a fresh run with assist off. A passing order test is not a playthrough.
