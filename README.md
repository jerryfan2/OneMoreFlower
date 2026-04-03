# Game

# Team18 - Goofy Goobers
# One More Flower
- Jonathan Lee
- Ryan Wang
- Ryan Gao
- Jerry Fan
- Allan Tan

# Game Concept
This is a game 2D top-down fighting game, where the player needs to collect a flower that has been stolen by the demon boss. To face the demon boss, the player needs to
go on an adventure through different biomes, growing stronger as they progress. The player has lot's of options for upgrades and weapons.

# Settings
The game is set in a large map consisting of many different biomes, including a town, small forests, snowy landscapes, and firey caves. Each has unique terrain and monsters
the player will be able to interact with.
# How to Play
## Controls
- W / A / S / D - Move player
- Mouse - Aim
- Left Click - Swing Sword
- Right Mouse Hold/Release - Aim/Shoot Arrow
- Space - Roll
- F - Toggle FPS counter on screen
- P - Resume
- Q - Switch Secondary Weapon
- Escape - Pause/Quit
## Other Instructions
Killing monsters grants two types of loot, gold and silver. Silver is used for upgrading player stats and abilities, gold is used to upgrade weapons. The town will be where the player can upgrade themselves. Go to the dock to go on adventures in different biomes. Defeating the boss in a biome will unlock the next biome.

## Milestone 2
### Milestone Engagement Criteria
- Smooth combat: the player's sword attack swings in a cone in front of them, making hitting satisfying
- Enemy AI: Enemies have different behaviours and attack patterns, including complex decision trees of boars and mama boars, making them feel unique and interesting to fight against
- Powerups: The player can pick up drops from defeated boars and rabbits to gain temporary powerups, such as increased attack damage or movement speed, adding an extra layer of interaction and strategy to combat

### Milestone Required Elements
- Game AI: Decision trees were implemented for each enemy type to determine their behaviour. Node classes include ``Decision`` (decide which child node to go to), ``Action`` (do an action),
and ``Sequence`` (a sequence of decision subtrees and action nodes to execute), which each correspond to a step in a decision tree. With this framework, creating AI for mobs consists of simply
creating the specific actions and decisions to be processed, then piecing together the decision tree nodes together. 
A pathfinding sub-tree was implemented so that any enemy  that wanted to navigate towards a target could do so using the A* graph search algorithm, without causing duplication across different decision trees. Boars wander around until they see 
the player, at which point they will chase the player. If a mama boar exists, the boars will return to the mama boar if to heal if the boar is low on health. The mama boar will heal nearby boars
when she is idle. When she detects the player, she will call all boars to attack the player with her. The mama boar also has special attacks that depend on her range to the player, as well as
the attacks' cooldown. The hare will simply just dash around quickly.
- Mesh-based Collision:
The player entity has a CollisionMesh with a 10-sided convex polygon. When checking player-vs-enemy each frame, the polygon vertices are scaled by the player's collision box and offset to world space. SAT is then run between that polygon and the enemy's AABB, and if no separating axis exists across all polygon edge normals, a collision is registered and the combat and knockback logic triggers.
- Tutorial: A tutorial level that includes one boar. Instructions to learn the mechanics of the game are shown at the bottom of the screen, with controls being available to be shown by clicking "C."
Tutorial goals include WASD movement, swinging of the sword, attacking the boar, picking up its meat for a powerup, picking up the flower, and going to the exit portal.
- Animation: Sprite sheets are used. For each sprite, based on which part of the sprite sheet we want, we zoom in on that section of the sheet when rendering.
- Assets: Assets have been provided for all obstacles, enemies, the player, the sword, and the flower, as well as forest foliage to decorate the environment.
- FPS Counter: FPS is shown on the top-right corner of the screen when toggled on using the F key. We calculate FPS by counting the number of frames rendered since we last updated the FPS counter, and divide that number 
by the time that has passed (at least half a second), then update the FPS counter.

### Milestone Creative Features
- [5]: Particles with instanced rendering (advanced) - Jonathan Lee: There are particle effects when hitting enemies, and when there are power ups applied to the player. 
In RenderSystem::drawParticles, we use glVertexAttribDivisor to advance the draw data per instance instead of per vertex. We use glDrawElementsInstanced to render the square template instances.size() times. 
- [15] Advanced decision-making (advanced) - Jerry Fan: Implemented an A* graph search algorithm to equip characters with pathfinding abilities for enemies chasing the 
player or boars returning to mama boar. Use beeline pathfinding if in line of sight.

### Milestone Screenshots
![Milestone 2 Screenshot](doc/m2screenshot1.png)
A screenshot showing level 1 of the game, where the player is fighting a boar. The red particles on the player show the player's strength effect is active, which increases the player's attack damage.
In the distance, another boar, who is next to the level's flower, is also running towards the player. In the top left corner, the player's health bar is shown, as well as the current active effects.
Trees and rocks are scattered around the map as obstacles.

![Milestone 2 Screenshot 2](doc/m2screenshot2.png)
A screenshot showing level 3 of the game in debug mode. FPS has also been toggled, shown in the upper right corner. The camera isn't currently centred on the player, since the player is in the bottom-left corner
of the map, causing the camera to be clamped on the map. The player is being chased by a mama boar and other boars. The green lines show the collision boxes of each entity, the orange lines show the collision
boundaries for objects in the game, and the blue squares show the A* pathfinding path that is currently being followed.

## Milestone 3
### Milestone Engagement Criteria
- Combat Skill: A bow attack is also added to the player to add another dimension of combat; the player is also able to roll, incorporating dodging and manuevering into combat
- Player Progression: The player is able to upgrade its own stats by using skill points gained from leveling up; level up exp is gained by completing quests and killing monsters
- Monster Progression: Each biome is filled with different monsters with different attacks, many with complex decision tree AI that depend on game, player, and enemy state;
this makes interaction with different entities and biomes unique

### Milestone Required Elements
#### Realtime Performance
Tool used: macOS `sample` profiler and the in-game FPS counter.

The main bottleneck was text rendering. FPS dropped when text-heavy UI panels (challenge board, challenge log, upgrade menu) were open because every glyph had its own GL texture. Rendering each character required a separate `glBindTexture` + `glBufferSubData` + `glDrawArrays`. A 20-character string cost 60 GL calls, and with panels open we hit 1,200+ GL calls per frame just for text. `getTextWidth()` also re-walked every character of static strings every frame, and `update_hud_text()` rebuilt the entire HUD draw list every frame even when nothing changed.

Changes made:
1. Font texture atlas (render_system_init.cpp): packed all 128 ASCII glyphs into one atlas texture during `initFreeType` so we never switch textures between glyphs.
2. Batched text rendering (render_system.cpp): `renderText()` now builds all glyph quads into one vertex buffer and draws them in a single `glDrawArrays` call instead of one per character.
3. `getTextWidth()` caching (render_system.cpp): results are cached in a hash map so repeated calls for the same string skip the per-character loop.

This cut per-frame GL calls for text by ~95% when panels are open (from ~1,200 to ~20-30). FPS no longer drops when opening UI panels.

Known remaining issues:
- `update_hud_text()` still fully rebuilds every frame. A dirty flag could skip it when nothing changed.
- Filled rectangles and UI sprites still issue individual draw calls, though they're cheap compared to what text was.
- The text width cache is capped at 1024 entries and does a full clear when the limit is reached.

#### Memory Management
Tool used: macOS `leaks` command (built-in) and a manual code audit. `leaks` attaches to a running process and reports heap allocations that are not reachable.

We ran the game and sampled the process three times:
- ~5s after launch: 48,169 heap nodes, 12,252 KB heap, 320.9 MB footprint, 0 leaks.
- ~25s after launch: 50,369 heap nodes, 12,600 KB heap, 323.2 MB footprint (peak 327.9 MB), 0 leaks.
- ~55s after launch (after a level transition): 53,007 heap nodes, 13,071 KB heap, 321.6 MB footprint (peak 327.9 MB), 0 leaks.

Footprint dropped between the second and third samples even after a level reload, and heap only grew ~800 KB over 50 seconds. No memory hoarding.

Issues found and fixed:
1. Audio system overwrite leak (audio_system.cpp): `loadSoundAtPath` and `loadMusic` stored Mix_Chunk*/Mix_Music* in maps keyed by name. Loading the same name twice overwrote the old pointer without freeing it. Fix: check if the key exists and call Mix_FreeChunk/Mix_FreeMusic on the old value before inserting.
2. Shader error-path leak (render_system_init.cpp): in `loadEffectFromFile`, if the fragment shader failed to compile the vertex shader was never deleted, and if linking failed neither shader was deleted. Fix: added glDeleteShader on compile failure and glDetachShader + glDeleteShader + glDeleteProgram on link failure.
3. Tilemap texture leak at shutdown (world_system.cpp): `tilemap_system` is a global that gets destroyed after main() returns, but by then the GL context is already gone so its textures were never freed. Fix: added a `tilemap_system.clear()` call in WorldSystem's destructor before glfwDestroyWindow.

Known remaining issues:
- `ComponentContainer<Mesh*> meshPtrs` in registry.hpp stores raw pointers without owning them. Currently unused, but if populated, removed entries would leak.
- `AudioSystem::current_music` becomes a dangling pointer after cleanup() is called. Safe because nothing reads it after shutdown.

### Milestone Creative Features
- [16]: Swarm behaviour (advanced) - Allan Tan: Bat enemies coordinate as a swarm, alternating between circling, diving at the player, and retreating to avoid clumping.
- [19]: Reloadability (basic) - Allan Tan: Save data persists player progression and resume state so runs can be continued after restarting the game.
- [23]: Audio feedback (basic) - Ryan Wang: Sounds for player damage, boar damage and death, rolling, sword and bow attack, leveling up added; sounds both found online as well as recorded manually

### Milestone Screenshots
![Milestone 3 Screenshot 1](doc/m3screenshot1.png)
A screenshot showing the player fighting monsters in a snowy map. Frozen and unfrozen ponds are scattered around the map; frozen ponds cause the player's and enemies' movement to be slippery, while unfrozen ponds cannot be jumped into. 
The player is currently aiming the bow at the front boar. The small green particle beside the player indicates a period of time has passed since the player has taken damage and is now healing.
One of the boars is charging up a close ranged attack against the player, while the boar behind it is chasing the player. A snowball sails past the screen, fired by the snow golem on the far right side of the screen.
The player's healthbar is displayed in the topleft corner, while the player's exp bar and level are displayed on the bottom of the screen.

![Milestone 3 Screenshot 1](doc/m3screenshot2.png)
A screenshot showing the player fighting the demon boss in a fiery cave. Lava balls that rain down from the sky are summoned by the demon boss, who is standing in the bottom left corner of the screenl this is one of his special abilities.
Grey shadows on the ground show where lava balls are targeted to land, indicating to the player which spots to avoid. Red spots display where lava balls have already impacted. A smaller demon standing is front of the player, ready to attack.

## Milestone 4
### Milestone Engagement Criteria
#### Story Telling
Cut scenes and dialogues added for a more immersive and fun experience. Players feel like they are going on an adventure.
#### Player Progression
New weapons, enchantments, rings, scrolls and amulets were added. Almost infinite builds can be made to match each players play style.
### Milestone Required Elements
#### Memory Management
Tooling used in this pass: macOS `leaks`, code audit of ECS/resource lifecycles, VS Code Problems diagnostic.

Findings:
- ECS component vectors/maps were cleared on transitions, but capacity was retained at each container's historical peak. After long sessions with high-entity spikes, this can keep RSS elevated even after entities are destroyed.

Changes made:
1. Added container-level unused-capacity release support in ECS containers (`ComponentContainer::release_unused_memory`) so empty containers can shrink vectors and release hashmap buckets (`src/tinyECS/tiny_ecs.hpp`).
2. Added registry helper to apply this across all component stores
3. Called the release pass after world clears/transitions

Impact:
- Prevents long-session high-water memory retention in empty ECS component pools.
- Memory behavior is now bounded more tightly by active-entity counts after each map/screen reset rather than historical peak counts.


#### Realtime Performance
Tooling used in this pass: macOS `sample` profiler and render-path profiling by code-path inspection of per-frame hot loops and high-frequency OpenGL calls.

Findings:
1. `drawTileLayer()` iterated all map tiles every frame for each visible layer, including off-screen tiles.
2. `drawTile()` and `renderText()` performed repeated `glGetUniformLocation` / `glGetAttribLocation` lookups in hot render paths.

Changes made:
1. Added camera-view tile culling so tile rendering is restricted to the visible tile window (+1 tile padding) instead of whole-layer traversal (`src/render_system.hpp`, `src/render_system.cpp`).
2. Added shader-location caching in `drawTile()` and `renderText()` to avoid repeated GL location queries per draw.

Impact:
- Tile traversal complexity changed from O(layer_width × layer_height) per layer to O(visible_tiles) per layer.
- At `VIRTUAL_W=840`, `VIRTUAL_H=600`, and 16×16 tiles, visible work is approximately 54×40 = 2160 tiles per layer instead of full-map traversal.
- Removes a large number of repeated GL location queries from the per-frame path, reducing CPU overhead and helping reduce stutter risk on lower-end machines.

### Milestone Creative features
#### [27] Story Elements (basic) Ryan Wang
Dialogue is loaded from `assets/dialogue/scenes.json` and run by the `DialogueRunner`/`WorldSystem` state machine, where branching choice nodes change NPC responses and the final `kill_him`/`leave` choice selects different ending cutscenes.
#### [18] Cooperative Planning (advanced) Allan
Goal-Oriented Action Planning system implemented for snow golem minions, where each minion decides whether to guard an ice crystal, repair it, or attack the player. All minions in a squad coordinate, with ice crystal
health and player proximity determining which/how many snow golems should repair or attack.
### Milestone Screenshots
![Milestone 4 Branching dialogue](doc/dialogue.png)
Cutscenes for the storyline with branching dialogue.
![Milestone 4 Weapons and Enchantments](doc/weapons.png)
Numerous new weapons and enchantments available to choose from the new shops.
![Milestone 4 Snow Golem Boss](doc/snowgolems.png)
Fight scene of snow golem boss. Snow golem minions protect large ice crystals, which heal the boss. The player is slowed by the boss' chilling attack, while other nearby mobs also run to attack the player.

# Proposal
[Proposal](doc/proposal.pdf)

## Building and Running (macOS)

### Prerequisites
Install dependencies using Homebrew:
```bash
brew install glfw sdl2 sdl2_mixer glm cmake
```

### Build and Run
```bash

mkdir -p build && cd build
cmake ..
make
./one_more_flower
```
