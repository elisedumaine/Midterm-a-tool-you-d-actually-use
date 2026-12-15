# A Living Forest — from a World Builder tool to a small game

**Unreal Engine 5.8 · C++ · Python editor tools · Houdini**
Elise Dumaine, Fall 2026 — Midterm, Research Project 1 and Research Project 2 in one repo.

This repo started as an Unreal editor tool that builds a stylized low-poly forest
from one panel (the **Interactive World Builder**, midterm). I then made the
trees, rocks and characters in Houdini (**Low-Poly Nature Kit**, Research
Project 1), and finally turned the forest into a small survival game on an
island, **A Living Forest** (Research Project 2): animals with needs, building,
dangerous nights, four forest gods to keep happy, and a forest that remembers
how you treat it.

**Videos:**
[Midterm, the World Builder (3 min)](https://vimeo.com/1242638803?share=copy&fl=sv&fe=ci) ·
[Research Project 1, the Low-Poly Nature Kit](https://vimeo.com/1249552660?share=copy&fl=sv&fe=ci)
[Research Project 2, the final Game](https://vimeo.com/1255568173?share=copy&fl=sv&fe=ci).

**Other repos:**
[Research-Project-1-proposal](https://github.com/elisedumaine/Research-Project-1-proposal) (Houdini HDAs and build scripts) ·
[Research-Project-2-proposal](https://github.com/elisedumaine/Research-Project-2-proposal) (the game's proposal)

**Contents:**
[What I set out to do](#what-i-set-out-to-do) ·
[What I made](#what-i-made) ·
[How to run it](#how-to-run-it) ·
[What I learned](#what-i-learned) ·
[What doesn't work yet](#what-doesnt-work-yet) ·
[What I'd do next](#what-id-do-next) ·
[How it changed along the way](#how-it-changed-along-the-way) ·
[The Midterm tool in detail](#the-midterm-tool-in-detail) ·
[How it is built](#how-it-is-built) ·
[Assets and credit](#assets-and-credit)

---

## What I set out to do

Three steps, each one built on the last:

1. **Midterm, a tool I'd actually use**: blocking out a natural level by hand
   means placing ground, hills, paths, hundreds of trees, rocks and lights one
   by one, and doing it again for every new try. I wanted one panel, a seed and
   a few settings, and a **Build World** button that always gives back the same
   forest for the same seed.
2. **Research Project 1**: the forest used store-bought meshes. I wanted my
   own style: a Houdini kit of low-poly generators (trees, rocks, characters)
   that share one look and feed the World Builder.
3. **Research Project 2**: the forest was pretty but nothing happened in it. I
   wanted it to be alive: low-poly animals with needs (hunger, sleep, fear) that
   react to the sky and can be tamed, plus gathering, crafting, building and
   saving. And I wanted it to feel different from Minecraft: you don't mine the
   world, you make friends with it.

## What I made

### The game: A Living Forest

**How a game goes**

1. **Title screen** (Whispering Pines), the camera circling above the forest.
   **CONTINUE** wakes you where you stopped; **JOURNEYS** holds three saved games.
2. **Your character**: one of ten **Wanderers** (see below), with skin,
   floating hair and its colour, beard, top, bottom and shoes with their
   colours, or **Surprise me**.
3. **Your world**: season, weather, how round the world is, how dangerous the nights are.
4. **Waking up**: you fall asleep at sunset and wake up at dawn on the island.

**What there is to do**

- **The island** (`Lvl_EndlessForest`, `AForestEndlessWorld`): about 800 m
  across, made from a seed in 64 m squares around you while you walk. Deep
  forest, autumn wood, meadows, pines, rocky highlands and lake shores blend into
  each other; rivers and brooks run down the valleys, stone footpaths wind
  between the hills. The ground changes colour across the island (greens,
  heather, wildflowers in the meadows; autumn gold under the trees).
  **Wonders** hide in it: glowing pools, acid lakes, steaming hot springs.
  Across the lake, two rows of **low-poly mountains** close the horizon: low
  wooded hills in autumn colours in front, tall snowy peaks behind, bluer and
  paler with distance and lit by the sun's colour (dark blue at night).
- **The map**: **Tab** opens the map of the island, drawn from the land itself.
  A **mini-map** under the basket shows the land around you, north up, with
  your arrow, the campfires and the shrines you found. Five old **campfires**
  wait around the island: walk up to one and it lights for good, and from the
  map you can travel between lit ones.
- **The four gods of the forest**: Forest, Water, Fire and Air each have a
  gauge, drawn as four soft lights. Each has a **shrine** with a beam of light
  somewhere on the island, and **forest spirits** live around them. Offer them
  what they love (E) and your character casts a little spell. A happy god gives
  a gift: the Forest's spirits give twice as much food, the Water heals you
  slowly, the Fire sends an ember that lights the night around you, the Air
  makes you run faster. An abandoned god brings its **catastrophe**: the forest
  withers, a drought, a great blaze, a tempest with gusts that throw you about.
  A poetic line under the gauges says who is waiting and where.
- **Gather, craft, build**: wood, stone, berries, mushrooms, fibres, resin;
  pickable things glimmer so you can tell them from scenery. A workbench,
  tools (branch, spear, axe, torch), camp pieces, a house built piece by piece,
  and blocks on a 1 m grid. Tools sit in the palm and swing with the arm.
  A house with walls and a roof is "home": you can sleep there and the night
  creatures can't reach you.
- **Animals with a life**: deer, bunnies, foxes, boars and beavers get hungry,
  sleep, hide from the rain and are shy. Feed them to win their trust. Tame
  animals **help**: the bunny finds berries, the deer brings wood, the boar digs
  up mushrooms, the beaver gnaws planks, the fox growls when a creature comes.
  A roof or a shelter becomes someone's home, and residents leave gifts at dawn.
- **Nights**: red-eyed creatures hunt you; they never enter firelight. Themed
  nights (fog, **red moon**, silent night, storm), and the real calendar plays
  too (Halloween, the real full moon, Christmas). The night glows: swarms of
  fireflies flashing in waves, glowing moths, animals with a rim of light, and
  luminous mushrooms and flowers that open at dusk.
- **Hunger, light and cooking**: the campfire burns wood, lanterns burn resin;
  out of the light the dark creeps in. K by the fire cooks skewers, grilled
  mushrooms or soup, which feed far more than raw food.
- **A body that does what you do** (`UForestGestures`, Dec 14–15): the Wanderers
  walk, jog and sprint with Quaternius' *Universal Animation Library*
  retargeted onto them. They bend down to pick things up, cast a spell at a
  shrine, sit on a stump by a burning campfire if you stand still a moment, and
  **swim** in deep water. **Ctrl** walks slowly.
- **Tracks** (V), the **journal** (J), **fireflies and the shop** (U), **seasons**
  that turn every two days, events (lightning, earthquakes, shooting stars) and
  **music** that follows the forest.
- **The sky** (`AForestSky`): time passes (a day = 12 min), the weather changes
  by itself, and every sunrise and sunset gets its own mood (golden hour, blue
  hour, many colour moods), then a moon, the Milky Way, auroras and stars at night.
- **Journeys** (`ForestSaves`): three save slots, each with its day, hour,
  weather, season, place, camp, animals, gods and campfires. P → SAVE / JOURNEYS.
- **Movement**: a higher jump and a double jump, a lean into turns, and X climbs
  you out of a hollow you can't jump out of. You never wake up at the bottom of a hole.

**The Wanderers (characters)**

Ten stylized low-poly characters: five silhouettes (Wanderer, Pear, Pebble,
Twig, Bear) for a woman and a man. They are built in Houdini from Quaternius'
CC0 base characters and outfits by
`Low-Poly-Nature-Kit/scripts/build_character_q.py`: a very low-poly faceted
face, **hands floating a little off the wrists**, and **floating hair** made of
separate beads (locks, pigtails, ponytails, a crest). The silhouettes reshape
the flesh around each bone (a wide pear, a round pebble, a thin twig, big bear
arms). `Content/Python/lowpoly_character_q.py` bakes every piece onto Quinn's
skeleton with its own bone places, so every animation fits each body.

### The tools behind it

- **Interactive World Builder** (midterm): an Editor Utility Widget docked in
  the level editor. Four tabs of big icon tiles (World, Nature, Mood, Build), a
  seed, and **Build World** makes a playable forest: low-poly relief, paths with
  lanterns, woods and glades that follow simple ecology rules, season, palette,
  time of day and weather. Same seed, same world. Details in
  [The Midterm tool in detail](#the-midterm-tool-in-detail).
- **Low-Poly Nature Kit + Low-Poly Studio** (Research Project 1): Houdini HDAs
  sharing one style (`lpk_style`): trees with 10 species, rocks, "Low-Polify"
  for any imported model, a character generator. In Unreal, the **Low-Poly
  Studio** panel (`Content/Python/lowpoly_studio*.py`) has ◀ ▶ arrows, sliders
  and a live 3D preview; **Add to forest** bakes 6 variations into the World
  Builder's population. Houdini runs next to Unreal through a small local bridge.

## How to run it

### What you need

- **Windows** with **Unreal Engine 5.8** from the Epic Games Launcher.
- **Visual Studio 2022** with the **Game development with C++** workload: the
  game is C++ (`Source/ForestGame`) and Unreal compiles it the first time.
- About **10 GB** of free space once compiled.
- Houdini is **not** needed to play or to use the World Builder. It is only
  needed to design new trees/rocks in the Studio and for the World Builder's
  optional river.

### Play the game (from a fresh clone)

1. Clone the repository:

   ```powershell
   git clone https://github.com/elisedumaine/Midterm-a-tool-you-d-actually-use.git
   ```

2. Double-click `InteractiveWorldBuilder.uproject`. If Windows asks which
   Unreal version to use, choose **5.8**.
3. Unreal says the **ForestGame** module is missing or was built with another
   version and asks to rebuild it: click **Yes**. The first build and the
   shaders take several minutes.
4. The editor opens on the island level, `Lvl_EndlessForest`. Two panels open
   by themselves (World Builder and Low-Poly Studio); you can close them. The
   Studio may say *Houdini is closed*: that's normal without Houdini.
5. Click the green **Play** button, then click once in the game view.
   Choose English or Français, **PLAY**, make your Wanderer, choose your world,
   and wake up on the island. **Esc** stops Play.

For the full window, use the **⋮** next to Play → **Standalone Game**.

### Keys

| Key | |
| --- | --- |
| W A S D, mouse, Space | walk, look, jump (twice for a double jump) |
| Shift / Ctrl | run / walk slowly |
| E | pick up, feed, pet, open, offer to a god |
| F | a tame animal stays or follows |
| Q, left click | switch tool, use it |
| B / M | camp pieces / build the house |
| G / T | blocks / craft |
| K / C | cook at the campfire / eat |
| V | read the tracks |
| J, ← → | journal and its pages |
| Tab | map of the island |
| Z | sleep at home |
| X | climb out of a hollow |
| U | shop |
| P | pause, settings, save, journeys |
| H | hide the keys |

**Shortcuts for testing** (console, the ` key): `Forest.Dawn`,
`Forest.NightTheme RedMoon`, `Forest.Season Autumn`, `Forest.Gods`,
`Forest.Save`, `Forest.Journeys`, `Forest.Unstuck`, `Forest.Map`,
`Forest.GoToPlace`, `Forest.WhereAmI`, `Forest.AutoWalk 1` (walks by itself,
for videos), `Forest.Seed 1234` (another island on the next Play).

### Use the World Builder tool

1. In the Content Browser, open `Content/ThirdPerson/Lvl_ThirdPerson` (the
   midterm level), so the island stays untouched.
2. If the panel is not open: **Tools → Open Interactive World Builder**.
3. Pick a seed and settings, then **Build** tab → **Build World** (click once and
   wait for *World built and saved*).
4. Press **Play** to walk in it. Change the seed or anything else and build again.

### Use the Low-Poly Studio (needs Houdini 22)

Open Houdini with the bridge from the
[kit repo](https://github.com/elisedumaine/Research-Project-1-proposal), then
**Tools → Open Low-Poly Studio**: pick a design with the arrows and sliders,
**Add to forest**, then **Grow forest now**. Without Houdini the forest still
uses the meshes already baked.

## What I learned

- **C++ gameplay in Unreal**: actors, world subsystems, a game instance, a
  canvas HUD, save games, console commands. Most of the game is code, not
  Blueprints, so I could read and change it everywhere.
- **Procedural worlds**: seeds that make the same world every time, noise for
  terrain, streaming a world in squares around the player, ecology rules
  instead of random scatter.
- **Houdini**: VEX, HDAs, vertex-colour materials, a local bridge between
  Houdini and Unreal (my Education licence can't run Houdini in the background,
  so the Houdini Engine plugin was not an option).
- **Characters and animation**: skeletal meshes on a shared skeleton, IK Rigs
  and the retargeter, blend spaces and animation slots, and procedural
  animation for the animals (hop, bob, lean, breathing, startle).
- **Materials and light**: Material Parameter Collections (one value changes
  every material: snow, wet, wind), a sky that drives the sun, fog and colours.
- **Python editor tools**: dockable panels, presets, baking assets from code.
- **Scope**: a smaller island felt better than an endless one (less empty
  walking, more to find), and the gods appeared because playing showed that
  walking felt empty and food was hard to find.
- **Working with an AI agent**: I used one a lot. My job was to decide what to
  build, judge every change on screen in Play, and understand each part well
  enough to explain it. Debugging taught me the most: inside-out faces, a
  preview that crashed Unreal out of memory, a material whose colour was
  silently zero, characters stuck at the bottom of hollows.

## What doesn't work yet

- **No packaged build**: it runs from the editor (Play or Standalone Game).
- **Not every catastrophe was tested one by one**, and the animal sounds were
  never really listened to.
- A journey saved on the older, bigger island starts again at the camp.
- The faces are a bit pale.
- The new animations (Dec 14–15) were checked on the walk, pick-up and swim; sitting
  by the fire and the spell need more play time.
- Classmates can't use the **Low-Poly Studio** straight from GitHub: the kit
  uses paths on my computer. The game and the World Builder don't need it.
- The **World Builder** has only one biome (a forest); its placement is in
  Python, not a PCG graph; its river needs Houdini open; after editing its
  Python, Unreal must be fully restarted.

## What I'd do next

1. **A packaged build** that anyone can download and play.
2. **Balance and polish**: test every catastrophe and god, warmer faces, listen
   to every sound, a short tutorial for the first night.
3. **More life**: more species, animals that talk to each other (herds, a fox
   hunting bunnies), spirits with little quests.
4. **The kit for everyone**: relative paths and a setup script so classmates
   can use the Low-Poly Studio, and LODs for the trees.
5. **More biomes** for the World Builder (meadow, mountain, beach), painting
   zones in the viewport, and the placement rules moved to a PCG graph.

---

## How it changed along the way

**From the Research Project 2 proposal:**

- **No NavMesh**: the terrain is made at run time, so the animals steer by
  themselves (a line trace one stride ahead, a trace down to follow the ground).
- **Procedural animation on top of the kit's clips** for the animals.
- **Five species instead of three**.
- **A real island instead of the World Builder's level**: first an endless
  world, then (Dec 13) a smaller 800 m island with mountains on the horizon.
- **Gods and spirits** were not in the proposal: they replaced the villages I
  first planned.
- **The characters were redone three times**: rigid boxes (Research Project 1),
  soft silhouettes (v2), then the Wanderers (v3), because I wanted something
  stylized with one strange detail (the floating hands and hair). On Dec 14 they
  got a real animation library instead of the template's mannequin clips.

**From the Research Project 1 proposal:**

- I didn't use the Houdini Engine plugin but a small local bridge (Houdini stays
  open, Unreal sends it commands), because of my licence and to test vertex
  colours early.
- I dropped the mushroom/props tabs for a character tab.
- I added a living climate (weather, day and night) that wasn't planned.

**After the midterm peer run (A6)**, classmate Fiori couldn't open the level:
the repo then held a zip and the level was missing its World Partition files.
Now the repo holds the whole project (every level file, mesh, material,
Blueprint and C++ file): you clone and open the `.uproject`, nothing to extract.

**What is tested** (in Play, Nov 27 – Dec 15): the title and creation pages,
the nights, cooking, tracks, the journal, animals moving in, the red moon, the
island streaming around the player, the special places and their chests, the
gods' lights and shrines, saving and continuing a journey, the ten Wanderers
from every side, the ground colours, the mini-map, the mountains by day and by
night, tools held in the hand, and the new walk, pick-up and swim.

---

## The Midterm tool in detail

The Interactive World Builder is **not a standalone app**: it runs inside
Unreal Engine 5.8 as an **Editor Utility Widget**, a docked panel in the level
editor. It ends a chore: blocking out an early natural level by hand. Instead,
an artist can try ten forests in the time one used to take.

The panel has four tabs. Every choice is a large icon tile; there are no dropdowns.

- **World**: name, **Seed** (with **New** to pick a random one), season, color palette, world size, **Hills** (from flat to hilly), **Paths** (None, Trail, Network), and mountains around the world.
- **Nature**: **Vegetation** (how much grows), **Forest cover** (woods versus open glades), Compact / Balanced / Lush profiles, a build estimate (how many trees, shrubs, rocks, and plants will be placed), and **Wildlife**.
- **Mood**: **Time of day** (Golden hour, Sunset, Day, Blue hour), sun strength and warmth, sky and ground tint, **Haze**, **Sparkles**, **Weather** (Clear, Rain, Snow), and **Playable character**.
- **Build**: **Build World**, **New plants**, presets (**Save**, **Load**, **Reset**), and **Delete World**. The status line stays visible under every tab.

What the generator takes care of:

- **Seeded and repeatable.** Every random choice comes from the seed, so a seed is a world you can come back to.
- **Ground**: a low-poly relief with rolling ground, winding valleys, inner hills, and tall mountain ranges beyond the edge. Slopes steeper than 38° inside the playable area are softened so every valley stays walkable.
- **Paths**: winding stepping-stone footpaths lined with lanterns, going around the hills. Trees, rocks, and plants stay off them.
- **Ecology, not random scatter**: dense woods and open glades, young trees and shrubs on woodland edges, stumps, logs, and mushrooms under the trees, rocks in small clusters, and a carpet of grass and flowers so nothing looks bare. Ground cover uses instanced meshes, so thousands of tufts stay fast.
- **Season and color are separate.** The season picks the tree species and the sun angle. The palette (Soft Dusk, Emberwild, Candy Cloud, Neon Night, Coral Lagoon, Golden Hour, Frost Violet, or Natural) is chosen on its own and repaints the existing world, lights included, without rebuilding it.
- **Instant mood changes**: time of day, light, haze, sparkles, and weather relight the current world when you let go of a slider. Rain makes surfaces dark and shiny, Snow whitens every upward face, and Clear dries everything again.
- **New plants** regrows only the plant layer and keeps the ground, paths, weather, and lighting.
- **Safe cleanup**: everything the tool makes is tagged. Rebuilding or **Delete World** only removes the tool's own actors and brings back the template's sun, sky light, and player start.
- **Ready to play**: the ground, trees, rocks, stumps, and lanterns have collision, and an invisible wall keeps the player inside. **Build World** and **New plants** save the level.
- **Presets**: **Save** writes the current settings to `Saved/InteractiveWorldBuilderPreset.json`; **Load** brings them back.

### Optional: Houdini river

Not needed to run the tool. With Houdini open, every **Build World** also makes
a river that follows the new valleys, with side streams, cascades with spray
mist, foam, boulders, and wooden bridges where the paths cross. Unreal finds the
route and carves the bed; `Houdini/iwb_river.hda` turns it into the water mesh;
Unreal saves it as an ordinary static mesh, so Play never needs Houdini.

1. Install **Houdini 22.0** from [sidefx.com](https://www.sidefx.com/download/) (the free **Apprentice** licence is enough).
2. Open Houdini once and close it (this creates `Documents\houdini22.0`).
3. Double-click `Tools\houdini\install_houdini_bridge.bat`. It copies two small Python files into `Documents\houdini22.0\python3.13libs`, so Houdini starts a local bridge (127.0.0.1 only, with a secret token) every time it opens.
4. Open Houdini, leave it open, and click **Build World**. The status line says *River ready: … m of water, … cascades*.

The Houdini Engine plugin is **not** used (its bake step crashed the editor) and
is disabled in the `.uproject`, so the project opens on machines without Houdini.

---

## How it is built

| Part | File | Role |
| --- | --- | --- |
| World Builder | `Content/Python/interactive_world_builder.py` | The panel and the generator (`_build_world`), New plants, palettes, mood, presets, cleanup. |
| Startup | `Content/Python/init_unreal.py` | Adds the **Tools** menu entries and opens the panels when the project opens. |
| River | `Content/Python/iwb_river.py` | Optional river along the valleys, made by Houdini through the bridge. |
| Low-Poly Studio | `Content/Python/lowpoly_studio*.py` | The Research Project 1 panel: live Houdini preview, bake into the forest. |
| Characters | `Content/Python/lowpoly_character_q.py` | Bakes the Wanderers' pieces onto Quinn's skeleton. |
| Animations | `Content/Python/iwb_ual.py` | Imports the Universal Animation Library, retargets it onto Quinn, makes `BS_Wanderer` and `ABP_Wanderer`. |
| The island | `ForestEndlessWorld`, `ForestCorners`, `ForestHearth`, `ForestRescue` | The island in squares around you, wonders and special places, campfires and travel, getting out of hollows. |
| The sky | `ForestSky`, `ForestSeasons`, `ForestEvents` | Day and night, weather, sunsets, stars; seasons; lightning, earthquakes, shooting stars. |
| Gods | `ForestGods`, `ForestSpirit` | The four gauges, shrines, gifts and catastrophes; the spirits. |
| Life | `ForestAnimal`, `ForestBonds`, `ForestLife`, `ForestNight` | Animals and their needs, tame helpers and residents, hunger and light, night creatures. |
| Building | `ForestBlocks`, `ForestCharacterTools` | Blocks, camp and house, tools in the hand. |
| The player | `ForestGait`, `ForestGestures`, `ForestLook` | Walk and jump, pick-up/spell/sit/swim, the character's pieces. |
| Game start and saves | `ForestStartMenu`, `ForestCreator`, `ForestIntroDirector`, `ForestGameInstance`, `ForestSaves` | Title, creation pages, wake-up, journeys. |
| Menus and sound | `ForestHUD`, `ForestShop`, `ForestPauseMenu`, `ForestMusic`, `ForestAmbience` | HUD, map and mini-map, shop, pause menu, music and ambience. |
| Blueprints | `Content/WorldBuilder/Gameplay` | `BP_Deer`, `BP_Bunny`, `BP_Fox`, `BP_Boar`, `BP_Beaver`, ...: model, animations, size and speed of each animal. |
| Dev helpers | `Tools/ue.py`, `Tools/houdini.py`, `Tools/make_*.py` | Send Python to the open Unreal or Houdini from a terminal; draw the icons, sky and spirit textures. |

The C++ files are in `Source/ForestGame/Public` and `Source/ForestGame/Private`.

## Assets and credit

- Characters and animations: **Quaternius**, base characters and outfits and the
  [Universal Animation Library](https://quaternius.com/), [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/).
- Meshes: **Kenney Nature Kit**, **Kenney Fantasy Town Kit**, and **Kenney Cube Pets** (animated animals), all CC0 1.0, included in `Content/WorldBuilder/Imported`.
- Sounds, CC0, from OpenGameArt.org: [Forest Ambience](https://opengameart.org/node/23888), [Ambient Bird Sounds](https://opengameart.org/content/ambient-bird-sounds) by isaiah658, [Bird chirping sounds](https://opengameart.org/content/bird-chirping-sounds) by syncopika, [Crows singing](https://opengameart.org/content/crows-singing).
- Music, CC0, from OpenGameArt.org: Cathedral in the forest (congusbongus), Calm Track (pmiller), Beautiful Forest (nene), Insistent (yd), Tension (Komiku). Details in [Media/Music/CREDITS.md](Media/Music/CREDITS.md).
- The waterfall and river sounds are synthesised by `iwb_river.py` itself.
- Unreal Engine's Third Person template provides Quinn's skeleton and the movement.
- Trees, rocks and the Wanderers' shapes: my own Houdini kit (Research Project 1).

See [MIDTERM_PITCH.md](MIDTERM_PITCH.md) for the original midterm pitch.
