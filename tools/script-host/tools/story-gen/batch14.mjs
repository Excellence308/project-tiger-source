// SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The fourteenth batch of story missions: A March of Fire, A Ranger Lost, A Khvostov Rising, Shadow Call and Knock Knock, each in its own spec file.
// Called from gen.mjs.
import { OUT, write } from "../strike-gen/lib.mjs";
import { buildBatch11 } from "./batch14_common.mjs";
import { spec as peekaboo } from "./peekaboo.mjs";
import { spec as oxygen } from "./oxygen.mjs";
import { spec as hydrogen } from "./hydrogen.mjs";
import { spec as apollo } from "./apollo.mjs";
import { spec as helium } from "./helium.mjs";
import { spec as lithium } from "./lithium.mjs";
import { spec as nitrogen } from "./nitrogen.mjs";
import { spec as paper } from "./paper.mjs";
import { spec as radium } from "./radium.mjs";
import { spec as memory } from "./memory.mjs";
import { readmesBatch14 } from "./readme_batch14.mjs";
import { spec as catalyst } from "./catalyst.mjs";
import { spec as sightline } from "./sightline.mjs";
import { spec as rook } from "./rook.mjs";
import { spec as deadflower } from "./deadflower.mjs";
import { spec as rock } from "./rock.mjs";
import { spec as scissors } from "./scissors.mjs";

export function batch14() {
  const stats = {};
  for (const spec of [rock, scissors, memory, helium, lithium, apollo, nitrogen, paper, hydrogen, oxygen, peekaboo, radium, catalyst, sightline, rook, deadflower]) {
    stats[spec.world] = buildBatch11(spec);
    if ([hydrogen, oxygen, peekaboo, catalyst, sightline, rook, deadflower].includes(spec)) write(OUT + "/" + spec.world + "/README.md",
      `<!-- SPDX-FileCopyrightText: Copyright 2026 Destiny 1 Preservation Project -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ${spec.world}

${spec.rootComment}

Replayed offline only so far. The phase order and the clearance conditions need a check in the game.
`);
  }
  readmesBatch14();
  return stats;
}
