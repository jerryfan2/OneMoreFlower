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
# Create build directory and configure (from root)
mkdir -p build && cd build
cmake ..

# Build the project
make

# Run the game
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