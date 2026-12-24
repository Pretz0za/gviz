#include "graph/community/types.hpp"
#include "graph/io/gexf_loader.hpp"
#include "layout/components/position.hpp"
#include "layout/components/radius.hpp"
#include "render/components/color.hpp"
#include "render/renderer.hpp"
#include <cmath>
#include <cstdint>
#include <unordered_map>

static uint32_t PackColor(float r, float g, float b, float a) {
  auto c = [](float v) { return static_cast<uint32_t>(v * 255.0f) & 0xFFu; };
  return (c(r) << 24) | (c(g) << 16) | (c(b) << 8) | c(a);
}

static uint32_t CommunityColor(uint32_t index) {
  float hue = std::fmod(index * 137.508f, 360.0f);
  float s = 0.65f, v = 0.95f;
  float cc = v * s;
  float x = cc * (1.0f - std::fabs(std::fmod(hue / 60.0f, 2.0f) - 1.0f));
  float m = v - cc;
  float r, g, b;
  if (hue < 60) { r = cc; g = x; b = 0; }
  else if (hue < 120) { r = x; g = cc; b = 0; }
  else if (hue < 180) { r = 0; g = cc; b = x; }
  else if (hue < 240) { r = 0; g = x; b = cc; }
  else if (hue < 300) { r = x; g = 0; b = cc; }
  else { r = cc; g = 0; b = x; }
  return PackColor(r + m, g + m, b + m, 1.0f);
}

int main(int argc, char **argv) {
  const char *path = argc > 1 ? argv[1] : "renderDemo.gexf";
  auto owned = LoadGexf(std::filesystem::path(path));
  DecoratedGraph<Graph> &dg = owned.decorated;

  auto *communities = dg.nodeSpace.GetPool<CommunityComponent>();
  if (communities) {
    auto *colors = dg.nodeSpace.SetPool<ColorComponent>();
    std::unordered_map<uint32_t, uint32_t> communityIndex;
    for (uint32_t i = 0; i < colors->Size(); i++) {
      uint32_t id = communities->Find(i)->community.Raw();
      auto [it, inserted] =
          communityIndex.try_emplace(id, static_cast<uint32_t>(communityIndex.size()));
      colors->Find(i)->color = CommunityColor(it->second);
    }
  }

  Renderer renderer(1280, 720, "gviz gexfViewDemo", dg);
  renderer.SetEdgeColor(0.5f, 0.5f, 0.5f, 0.35f);

  renderer.Frame(dg);
  while (renderer.Frame()) {
  }

  return 0;
}
