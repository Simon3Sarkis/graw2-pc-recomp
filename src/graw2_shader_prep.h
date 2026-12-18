// graw2 - shader preparation before the first frame (both programs; see graw2_shader_prep.cpp).

#pragma once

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

}  // namespace graw2
