# Game

# Team18 - Goofy Goobers
# One More Flower
- Jonathan Lee
- Ryan Wang
- Ryan Gao
- Jerry Fan
- Allan Tan

# Game Concept
This is a game mostly inspired by Loophole Pie, which itself is inspired by the Untitlted Goose Game. In Loophole Pie, each day, the player tries to steal a pie from their neighbour.
After a player has stolen the pie, the neighbour will add rules to prevent the player from stealing the pie again using the same strategy, so the player must continuously find clever loopholes to 
steal the pie (hence the name). For our game, there will be multiple flowers scattered around the map that may require that the player must collect. The player will have to find clever ways to
collect flowers by exploring the map, using interactable objects, and interactnig with NPCs. Once the f=player has engouh flowers, the game ends.

# Setting
The game will be set in a small neighbourhood with houses of different types, each having its own layouts and interactable objects. There will be a pond/river, gardens, and other features that the player can
explore. The map is surrounded by a thick trees that prevent the player from wandering infinitely around the map.

# Controls
- WASD to move the player, space bar to jump, left mouse click to pick up item, left mouse click to to use item while holding it, Q to drop item, hold down left mouse click to throw item.

# Milestone 1
### Milestone Goals:
- Move around map
- Collision detection (can't phase through objects)
- Pickup and drop items
- Swing axe
- Jumping

### Milestone Required Elements:
- Textured Geometry: All objects in the game are textured with 3D meshes and textures (e.g. trees, houses, flowers, etc.)
- 3D Transformations: 3D rendering requires transformations to convert objects from local space to world space and to camera space. The camera is slightly skewed on the Y-axis to give a more isometric
view of the world
- Key-frame/State Interpolation: At the start of the game, the game camera will have a zoomed-out view of the world, and will slowly zoom in to the player as the game starts. This requires interpolation
between the initial camera position and the final camera position (meaning the camera matrix needs to be linearly interpolated)

### Milestone Creative Features
- [1] Rending Effects (basic) - Ryan Wang: Use custom shader to implement 3D meshes and textures, and to implement basic lighting effects (Ambient and Diffuse lighting)
- [6] 3D Lighting/Graphics (advanced) - Ryan Wang: The game world is rendered in 3D, with textured meshes for all objects. All objects use matrix transformations to map to world space, camera space, and the screen.
The camera is positioned slightly isometrically, and dynamic lighting is used to give objects more of a 3D lookk (using Ambient and Diffuse lighting
- [26] 	Numerous sophisticated integrated assets (advanced) - Ryan Wang: The entire map with all objects is created in Blender. Blender outputs a glb file, which we parse to get the meshes, textures, and 
transformation data for all objects in the world. This allows us to add and orient objects and the map
- [22] Mouse Gestures (basic) - Jonathan Lee, Allan Tan: Hover and left mouse click an interactable object to pick it up
- [21] Camera controls (basic) - Ryan Wang: The camera is fixed to the player from an isometric position and follows the player as they move around the map by adjusting the camera matrix transformation
- [8] Basic Physics (basic) - Jerry Fan, Ryan Wang, Allan Tan: Movable objects cannot walk through other objects, implemented using AABB collision detection obtained from the mesh data. 
The player can jump, requiring basic gravity.

### Milestone Screenshots:
![Milestone 1 Basic Map](Milestone1Map.png)
This screenshot shows the player cube in the middle of a house's backyard, surrounded by trees, fences, and the house, which all have proper collision detection. The flower that the player is trying to
obtain is next to the player, which the player can pick up by left-clicking.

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
./tower_defense
```