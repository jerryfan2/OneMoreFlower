# Team18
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

## Controls

- W / A / S / D - Move player
- Mouse - Aim
- Left Click - Attack
- E - Pick up flower
- R - Restart game
- F - Toggle FPS counter on screen
- Escape - Quit

### Milestone 2
## Advanced Feature
Particles with instanced rendering
There are particle effects when hitting enemies, and when there are power ups applied to the player. 
In RenderSystem::drawParticles, we use glVertexAttribDivisor to advance the draw data per instance instead of per vertex. We use glDrawElementsInstanced to render the square template instances.size() times. 
