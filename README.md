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