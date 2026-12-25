#include "graph/community/leiden.hpp"
#include "graph/community/types.hpp"
#include "graph/graph.hpp"
#include "graph/io/gexf_loader.hpp"
#include "graph/io/gexf_writer.hpp"
#include "layout/algorithms/open_ord.hpp"
#include "layout/components/position.hpp"
#include "layout/components/radius.hpp"
#include "render/components/color.hpp"
#include "render/renderer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <vector>

static uint32_t PackColor(float r, float g, float b, float a) {
  auto c = [](float v) { return static_cast<uint32_t>(v * 255.0f) & 0xFFu; };
  return (c(r) << 24) | (c(g) << 16) | (c(b) << 8) | c(a);
}

// Golden-angle hue stepping: successive communities land far apart on the
// hue wheel regardless of how many communities there turn out to be.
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

// OpenOrd's native coordinate scale is whatever the annealing schedule's
// temperature/density balance happens to settle at, not a fixed unit -- so
// the final positions are re-centered and rescaled to a fixed canvas here,
// purely for rendering. Done after the algorithm has fully converged, so it
// never feeds back into the physics.
static void RescaleToCanvas(DenseComponentPool<PositionComponent> *positions,
                            double targetSpan) {
  double minX = std::numeric_limits<double>::infinity(), maxX = -minX;
  double minY = std::numeric_limits<double>::infinity(), maxY = -minY;
  for (const auto &p : positions->Data()) {
    minX = std::fmin(minX, p.pos[0]);
    maxX = std::fmax(maxX, p.pos[0]);
    minY = std::fmin(minY, p.pos[1]);
    maxY = std::fmax(maxY, p.pos[1]);
  }
  double spanX = std::fmax(maxX - minX, 1e-9);
  double spanY = std::fmax(maxY - minY, 1e-9);
  double scaleX = targetSpan / spanX;
  double scaleY = targetSpan / spanY;
  double centerX = (minX + maxX) / 2.0, centerY = (minY + maxY) / 2.0;
  for (auto &p : positions->Data()) {
    p.pos[0] = (p.pos[0] - centerX) * scaleX;
    p.pos[1] = (p.pos[1] - centerY) * scaleY;
  }
}

int main(int argc, char **argv) {
  const char *path = argc > 1 ? argv[1] : "data/data.gexf";
  auto owned = LoadGexf(std::filesystem::path(path));
  Graph &g = owned.graph;

  // Run OpenOrd to completion first. AdvanceLevel() replaces the internal
  // level state wholesale, so Decorated() must be re-fetched each time
  // rather than cached -- but since nothing needs to be decorated mid-layout
  // anymore (coloring happens once below, after both algorithms are done),
  // there's nothing to re-apply across level changes.
  OpenOrdLayoutAlgorithm<Graph>::Configuration layoutConfig;
  layoutConfig.totalIterations = 2000;
  layoutConfig.minGraphSize = 1000;
  layoutConfig.densityConfig.weight = 1e7;
  layoutConfig.densityConfig.cellSize = 100.0;
  for (AnnealingPhase &phase : layoutConfig.finalPhases)
    phase.damping *= 0.01;
  OpenOrdLayoutAlgorithm<Graph> layout(g, &layoutConfig);
  layout.RunCoarsening();
  layout.BeginLevel();

  while (!layout.Done()) {
    if (layout.LevelDone()) {
      if (!layout.AdvanceLevel())
        break;
    } else {
      layout.Tick();
    }
  }
  RescaleToCanvas(layout.Decorated().GetNodePool<PositionComponent>(), 900.0);

  // Leiden runs on the fully laid-out graph.
  LeidenCommunityDetector<Graph>::Configuration leidenConfig;
  LeidenCommunityDetector<Graph> leiden(g, &leidenConfig);
  leiden.Run();
  auto *communities = leiden.Decorated().GetNodePool<CommunityComponent>();

  auto *finalCommunities = layout.Decorated().SetNodePool<CommunityComponent>();
  for (uint32_t i = 0; i < finalCommunities->Size(); i++)
    finalCommunities->Find(i)->community = communities->Find(i)->community;

  GexfWriter writer(*layout.Decorated().graph);
  writer.WriteNodeComponent<PositionComponent>(layout.Decorated());
  writer.WriteNodeComponent<CommunityComponent>(layout.Decorated());
  writer.Save("renderDemo.gexf");

  // Color coding below is only for the on-screen render, not written to file.
  std::unordered_map<uint32_t, uint32_t> communityIndex;
  for (uint32_t i = 0; i < communities->Size(); i++) {
    uint32_t id = communities->Find(i)->community.Raw();
    communityIndex.try_emplace(id, static_cast<uint32_t>(communityIndex.size()));
  }
  auto *colors = layout.Decorated().SetNodePool<ColorComponent>();
  for (uint32_t i = 0; i < colors->Size(); i++) {
    uint32_t id = communities->Find(i)->community.Raw();
    colors->Find(i)->color = CommunityColor(communityIndex[id]);
  }
  auto *radii = layout.Decorated().SetNodePool<RadiusComponent>(MANUAL);
  for (uint32_t i = 0; i < radii->Size(); i++)
    radii->Find(i)->radius = 10.0;

  Renderer renderer(1280, 720, "gviz renderDemo", layout.Decorated());
  renderer.SetEdgeColor(0.5f, 0.5f, 0.5f, 0.35f);

  auto *positions = layout.Decorated().GetNodePool<PositionComponent>();
  double centerX = 0.0, centerY = 0.0;
  for (const auto &p : positions->Data()) {
    centerX += p.pos[0];
    centerY += p.pos[1];
  }
  size_t nodeCount = positions->Size();
  centerX /= nodeCount;
  centerY /= nodeCount;

  std::vector<double> distances;
  distances.reserve(nodeCount);
  for (const auto &p : positions->Data())
    distances.push_back(std::hypot(p.pos[0] - centerX, p.pos[1] - centerY));
  std::sort(distances.begin(), distances.end());
  double radius = std::max(distances[static_cast<size_t>(0.9 * (nodeCount - 1))], 1e-3);

  renderer.FitToBounds(static_cast<float>(centerX - radius),
                       static_cast<float>(centerY - radius),
                       static_cast<float>(centerX + radius),
                       static_cast<float>(centerY + radius));
  renderer.RequestScreenshot("renderDemo.bmp");
  renderer.Frame(layout.Decorated());

  return 0;
}
