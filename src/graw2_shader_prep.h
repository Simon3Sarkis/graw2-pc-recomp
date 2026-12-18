// graw2 - shader preparation before the first frame (both programs; see graw2_shader_prep.cpp).

#pragma once

#include <cstddef>
#include <cstdint>

namespace rex {
class Runtime;
}

namespace graw2 {

// Which program is running: its own image(s) are in guest memory.
enum class Program { kFrontEnd, kCampaign };

// Adds every shader and pipeline of the recipe that can be rebuilt from the player's game files (and
// this program's image) to the shader store, before the SDK builds the stored pipelines. Call from
// OnPreLaunchModule (the image is loaded, no frame drawn yet).
void PrepareShaders(rex::Runtime* runtime, Program program);

// A shader the game has just created (type 0 vertex, 1 pixel; microcode as in guest memory): with
// graw2_prepare_created_shaders, handed to the GPU at once (each once), before any draw uses it.
// Called by the hooks on D3D's shader creation in each program.
void OnShaderCreated(uint32_t type, const uint8_t* ucode, size_t size);

// Shaders the game made while running (distinct), and milliseconds since the last one (0 if none yet).
size_t CreatedShaderCount();
double MsSinceLastCreatedShader();

}  // namespace graw2
