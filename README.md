# Game

# Team18 - Goofy Goobers
# One More Flower
- Jonathan Lee
- Ryan Wang
- Ryan Gao
- Jerry Fan
- Allan Tan

# Game Concept
This is a game 2D top-down fighting game, where the player needs to collects a flowers; on each level, there will be one flower placed somewhere on the map, the player
needs to explore their surroundings to find the flower and pick it up. Picking up the flower will open a portal to unlock the next level. Along the way, the player will 
run into different kinds of creatures that have different behaviours or attack patterns. The player starts out equiped with a short sword attack to defend themself.

# Settings
The game is set in a small forest area, surrounded by trees, bushes, and all kinds of other foliage. The forest is also home to many different kinds of creatures, hostile or friendly!

## Controls
- W / A / S / D - Move player
- Mouse - Aim
- Left Click - Attack
- E - Pick up flower
- R - Restart game
- F - Toggle FPS counter on screen
- Escape - Quit

## Milestone 2
### Milestone Engagement Criteria

### Milestone Required Elements
- Game AI: Decision trees were implemented for each enemy type to determine their behaviour. Node classes include ``Decision`` (decide which child node to go to), ``Action`` (do an action),
and ``Sequence`` (a sequence of decision subtrees and action nodes to execute), which each correspond to a step in a decision tree. With this framework, creating AI for mobs consists of simply
creating the specific actions and decisions to be processed, then piecing together the decision tree nodes together. 
A pathfinding sub-tree was implemented so that any enemy  that wanted to navigate towards a target could do so using the A* graph search algorithm, without causing duplication across different decision trees. Boars wander around until they see 
the player, at which point they will chase the player. If a mama boar exists, the boars will return to the mama boar if to heal if the boar is low on health. The mama boar will heal nearby boars
when she is idle. When she detects the player, she will call all boars to attack the player with her. The mama boar also has special attacks that depend on her range to the player, as well as
the attacks' cooldown. The hare will simply just dash around quickly.
- Mesh-based Collision:
- Tutorial:
- Animation:
- Assets: Assets have been provided for all obstacles, enemies, the player, the sword, and the flower, as well as forest foliage to decorate the environment.
- FPS Counter: FPS is shown on the top-right corner of the screen when toggled on using the F key. We calculate FPS by counting the number of frames rendered since we last updated the FPS counter, and divide that number 
by the time that has passed (at least half a second), then update the FPS counter.

### Milestone Creative Features
- [5]: Particles with instanced rendering (advanced) - Jonathan Lee: There are particle effects when hitting enemies, and when there are power ups applied to the player. 
In RenderSystem::drawParticles, we use glVertexAttribDivisor to advance the draw data per instance instead of per vertex. We use glDrawElementsInstanced to render the square template instances.size() times. 
- [15] Advanced decision-making (advanced) - Jerry Fan: Implemented an A* graph search algorithm to equip characters with pathfinding abilities for enemies chasing the 
player or boars returning to mama boar. Use beeline pathfinding if in line of sight.

### Milestone Screenshots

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