// graw2 - shader preparation before the first frame (see graw2_shader_prep.h).
//
// The port's shader store has two files per GPU path: 555307F0.xsh (guest shader microcode, each keyed
// by the XXH3 of its big-endian words) and 555307F0.<fbo|fsi>.vk.xpso (pipeline descriptions: shader
// hashes plus render states). At start the SDK builds every pipeline listed there. A new player's
// store is empty, so without this each shader and pipeline is built the first time a scene shows it.
//
// tools/make_shader_prep.py turns the stores of test and play sessions into graw2_shader_prep.inc: for
// each shader, where its microcode is in the game (a program image, or the campaign's loose shader file
// newYetiShadersX360.sdf) and the few words the game rewrites at run time (vertex fetch instructions,
// set from each mesh's vertex layout); and the pipeline descriptions. Here those shaders are rebuilt
// from the player's own game, each checked against its hash, and appended to the store with the
// pipelines that use them. No game data is in the .inc. Forza 3's forza3_shader_prep.cpp is the model.
//
// Both programs share the title ID and so the store. Each rebuilds what it can reach (its own image,
// the loose files) and adds the pipelines whose shaders are then all present.

#include "graw2_shader_prep.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <span>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/filesystem/vfs.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/system/xmemory.h>

#define XXH_INLINE_ALL
#include <xxhash.h>

REXCVAR_DEFINE_BOOL(graw2_prep_stencil_variants, true, "GRAW 2",
                    "Also prepare the other stencil settings of each recorded pipeline (which ones a "
                    "scene uses depends on play; tools/make_shader_prep.py)");
REXCVAR_DEFINE_BOOL(graw2_prepare_shaders, true, "GRAW 2",
                    "Build the game's shaders from its files before the first frame (no stutter "
                    "while each is first used). Off: each builds the first time a scene shows it")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DECLARE(bool, graw2_front_end_own_store);

REXCVAR_DEFINE_BOOL(graw2_prepare_all_shaders, false, "GRAW 2",
                    "With graw2_prepare_shaders: also add every other shader in the game's files (about "
                    "1,900 no recorded run used), for the SDK's vulkan_offline_pipelines. Off: only the "
                    "shaders recorded in play")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DEFINE_BOOL(graw2_prepare_created_shaders, false, "GRAW 2",
                    "Hand every shader the game creates (its HLSL-compiled ones included) to the GPU at "
                    "once (IGraphicsSystem::PrepareGuestShader), before its first draw; for the SDK's "
                    "vulkan_offline_pipelines. Off: each is prepared at its first draw")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

namespace graw2 {
namespace {

struct PrepSource {
  uint32_t kind;      // 0 program image, 1 loose game file
  uint32_t program;   // image: 0 front end, 1 YETI exe, 2 AI DLL
  uint32_t base;      // image: guest address of its first byte
  const char* path;   // loose file: game path
};
struct PrepShader {
  uint64_t hash;
  uint32_t type;  // 0 vertex, 1 pixel (the store's ShaderStoredHeader bit)
  uint32_t source;
  uint32_t byte_offset;
  uint32_t dword_count;
  uint32_t patch_first;
  uint32_t patch_count;
};
struct PrepPatch {
  uint32_t word;
  uint32_t value;
};

#include "graw2_shader_prep.inc"

constexpr size_t kPipelineRecordSize = 68;  // description hash + PipelineDescription
constexpr uint32_t kGenericRead = 0x80000000;
constexpr char kTitle[] = "555307F0";

// OnShaderCreated's state (set by PrepareShaders).
std::mutex g_created_mutex;
rex::system::IGraphicsSystem* g_graphics = nullptr;
std::set<uint64_t> g_created_sent;
std::chrono::steady_clock::time_point g_created_last;

bool ReadGameFile(rex::filesystem::VirtualFileSystem* vfs, const char* path,
                  std::vector<uint8_t>& out) {
  auto* entry = vfs->ResolvePath(path);
  rex::filesystem::File* file = nullptr;
  if (!entry || XFAILED(entry->Open(kGenericRead, &file)) || !file) return false;
  out.resize(entry->size());
  size_t got = 0;
  const bool ok = !XFAILED(file->ReadSync(std::span<uint8_t>(out), 0, &got)) && got == out.size();
  file->Destroy();
  return ok;
}

std::vector<uint8_t> ReadWholeFile(const std::filesystem::path& path) {
  std::vector<uint8_t> data;
  FILE* f = rex::filesystem::OpenFile(path, "rb");
  if (!f) return data;
  std::error_code ec;
  data.resize(size_t(std::filesystem::file_size(path, ec)));
  data.resize(fread(data.data(), 1, data.size(), f));
  fclose(f);
  return data;
}

// Opens a store file for appending. Its header must match `header` (a new file gets it); a truncated
// last record is cut off. `valid` gets the file's records (after the header).
FILE* OpenStoreForAppend(const std::filesystem::path& path, std::span<const uint8_t> header,
                         std::vector<uint8_t>& valid,
                         const std::function<size_t(std::span<const uint8_t>)>& record_size) {
  std::vector<uint8_t> data = ReadWholeFile(path);
  valid.clear();
  if (!data.empty()) {
    if (data.size() < header.size() ||
        std::memcmp(data.data(), header.data(), header.size()) != 0) {
      return nullptr;  // another storage version: the SDK starts it over, leave it to the SDK
    }
    size_t p = header.size();
    while (p < data.size()) {
      const size_t n = record_size(std::span<const uint8_t>(data).subspan(p));
      if (!n || p + n > data.size()) break;
      p += n;
    }
    valid.assign(data.begin() + header.size(), data.begin() + p);
    if (p != data.size()) {
      std::error_code ec;
      std::filesystem::resize_file(path, p, ec);
      if (ec) return nullptr;
    }
  }
  FILE* f = rex::filesystem::OpenFile(path, "ab");
  if (f && data.empty()) fwrite(header.data(), 1, header.size(), f);
  return f;
}

size_t ShaderRecordSize(std::span<const uint8_t> d) {
  if (d.size() < 12) return 0;
  uint32_t word;
  std::memcpy(&word, d.data() + 8, 4);
  return 12 + size_t(word & 0x7FFFFFFF) * 4;
}

}  // namespace

void PrepareShaders(rex::Runtime* runtime, Program program) {
  if (runtime) {
    std::lock_guard<std::mutex> lock(g_created_mutex);
    g_graphics = runtime->graphics_system();  // for OnShaderCreated, whatever happens below
  }
  if (!REXCVAR_GET(graw2_prepare_shaders) || !runtime || !runtime->file_system() ||
      runtime->cache_root().empty()) {
    return;
  }
  auto* vfs = runtime->file_system();
  const auto start = std::chrono::steady_clock::now();
  const auto dir = runtime->cache_root() / "shaders" / "shareable";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);

  std::vector<uint8_t> existing;
  FILE* xsh = OpenStoreForAppend(dir / (std::string(kTitle) + ".xsh"), kPrepXshHeader, existing,
                                 ShaderRecordSize);
  if (!xsh) {
    REXLOG_WARN("graw2: shader preparation skipped (the shader store can't be used)");
    return;
  }
  std::set<uint64_t> have;
  for (size_t p = 0; p < existing.size();) {
    uint64_t hash;
    std::memcpy(&hash, existing.data() + p, 8);
    have.insert(hash);
    p += ShaderRecordSize(std::span<const uint8_t>(existing).subspan(p));
  }

  // The images this program has in guest memory now (the AI DLL loads later, at run time).
  auto image_here = [program](uint32_t image) {
    return program == Program::kFrontEnd ? image == 0 : image == 1;
  };

  std::map<uint32_t, std::vector<const PrepShader*>> by_source;
  for (const PrepShader& s : kPrepShaders) {
    if (!have.count(s.hash)) by_source[s.source].push_back(&s);
  }
  if (REXCVAR_GET(graw2_prepare_all_shaders)) {
    for (size_t i = 0; i < kPrepFileShaderCount; ++i) {
      const PrepShader& s = kPrepFileShaders[i];
      if (!have.count(s.hash)) by_source[s.source].push_back(&s);
    }
  }
  size_t added_shaders = 0, failed_shaders = 0, other_program = 0, files_read = 0;
  std::vector<uint8_t> blob, ucode;
  for (const auto& [source_index, list] : by_source) {
    const PrepSource& source = kPrepSources[source_index];
    const uint8_t* base = nullptr;
    size_t size = 0;
    if (source.kind == 0) {
      if (!image_here(source.program)) {
        other_program += list.size();  // the other program adds these
        continue;
      }
      base = runtime->memory()->TranslateVirtual(source.base);
      size = SIZE_MAX;
    } else if (program == Program::kFrontEnd && REXCVAR_GET(graw2_front_end_own_store)) {
      // Loose files (YETI's shader file) are the campaign's; the front end's store holds only its own.
      other_program += list.size();
      continue;
    } else if (ReadGameFile(vfs, source.path, blob)) {
      base = blob.data();
      size = blob.size();
      ++files_read;
    }
    for (const PrepShader* s : list) {
      const size_t bytes = size_t(s->dword_count) * 4;
      if (!base || (size != SIZE_MAX && size_t(s->byte_offset) + bytes > size)) {
        ++failed_shaders;
        continue;
      }
      ucode.assign(base + s->byte_offset, base + s->byte_offset + bytes);
      for (uint32_t i = 0; i < s->patch_count; ++i) {
        const PrepPatch& patch = kPrepPatches[s->patch_first + i];
        if (patch.word >= s->dword_count) continue;
        uint8_t* w = ucode.data() + size_t(patch.word) * 4;
        w[0] = uint8_t(patch.value >> 24);
        w[1] = uint8_t(patch.value >> 16);
        w[2] = uint8_t(patch.value >> 8);
        w[3] = uint8_t(patch.value);
      }
      if (XXH3_64bits(ucode.data(), ucode.size()) != s->hash) {
        ++failed_shaders;  // another game version: this shader builds when first used
        continue;
      }
      const uint32_t word = s->dword_count | (s->type << 31);
      fwrite(&s->hash, 8, 1, xsh);
      fwrite(&word, 4, 1, xsh);
      fwrite(ucode.data(), 1, ucode.size(), xsh);
      have.insert(s->hash);
      ++added_shaders;
    }
  }
  fclose(xsh);

  // Pipelines whose shaders are all in the store now.
  size_t added_pipelines = 0;
  auto add_pipelines = [&](const char* kind, std::span<const uint8_t> header,
                           std::span<const uint8_t> records, size_t count) {
    if (!count) return;
    std::vector<uint8_t> present;
    FILE* f = OpenStoreForAppend(dir / (std::string(kTitle) + "." + kind + ".vk.xpso"), header,
                                 present, [](std::span<const uint8_t> d) {
                                   return d.size() >= kPipelineRecordSize ? kPipelineRecordSize
                                                                          : size_t(0);
                                 });
    if (!f) return;
    std::set<uint64_t> present_hashes;
    for (size_t p = 0; p + kPipelineRecordSize <= present.size(); p += kPipelineRecordSize) {
      uint64_t hash;
      std::memcpy(&hash, present.data() + p, 8);
      present_hashes.insert(hash);
    }
    for (size_t i = 0; i < count; ++i) {
      const uint8_t* r = records.data() + i * kPipelineRecordSize;
      uint64_t hash, vs, ps;
      std::memcpy(&hash, r, 8);
      std::memcpy(&vs, r + 8, 8);
      std::memcpy(&ps, r + 24, 8);
      if (present_hashes.count(hash) || !have.count(vs) || (ps && !have.count(ps))) continue;
      fwrite(r, 1, kPipelineRecordSize, f);
      ++added_pipelines;
    }
    fclose(f);
  };
  add_pipelines("fbo", kPrepXpsoHeaderFbo, kPrepPipelinesFbo, kPrepPipelineCountFbo);
  add_pipelines("fsi", kPrepXpsoHeaderFsi, kPrepPipelinesFsi, kPrepPipelineCountFsi);
  if (REXCVAR_GET(graw2_prep_stencil_variants)) {
    add_pipelines("fbo", kPrepXpsoHeaderFbo, kPrepPipelinesFboVariants, kPrepPipelineCountFboVariants);
  }

  const double ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  REXLOG_INFO("graw2: shader preparation: {} shaders and {} pipelines added from the game ({} files "
              "read, {} left for the other program, {} not matching this game version), {:.0f} ms",
              added_shaders, added_pipelines, files_read, other_program, failed_shaders, ms);
}

void OnShaderCreated(uint32_t type, const uint8_t* ucode, size_t size) {
  if (!REXCVAR_GET(graw2_prepare_created_shaders) || !size || size % 4) return;
  const uint64_t hash = XXH3_64bits(ucode, size);
  std::lock_guard<std::mutex> lock(g_created_mutex);
  if (!g_graphics || !g_created_sent.insert(hash).second) return;
  g_created_last = std::chrono::steady_clock::now();
  std::vector<uint32_t> words(size / 4);
  std::memcpy(words.data(), ucode, size);
  g_graphics->PrepareGuestShader(type, words.data(), uint32_t(size / 4));
}


size_t CreatedShaderCount() {
  std::lock_guard<std::mutex> lock(g_created_mutex);
  return g_created_sent.size();
}

double MsSinceLastCreatedShader() {
  std::lock_guard<std::mutex> lock(g_created_mutex);
  if (g_created_sent.empty()) return 0;
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_created_last).count();
}

}  // namespace graw2
