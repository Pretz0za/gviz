#include "graph/community/leiden.hpp"
#include "graph/community/types.hpp"
#include "graph/graph.hpp"
#include "graph/io/gexf_loader.hpp"
#include "graph/io/gexf_writer.hpp"
#include "layout/algorithms/open_ord.hpp"
#include "layout/components/half_width.hpp"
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
  const char *path = argc > 1 ? argv[1] : "data/wikipedia_link_en_top100k.gexf";
  auto owned = LoadGexf(std::filesystem::path(path));
  Graph &g = owned.graph;

  LeidenCommunityDetector<Graph>::Configuration leidenConfig;
  // At gamma=0.05 (CPM's default-scale resolution) Leiden finds one
  // dominant community covering ~70% of the graph plus a scattering of
  // singletons -- technically correct (it's genuinely the best-connected
  // partition at that resolution) but it reads as "one blob" on screen.
  // A higher gamma trades some of that structural purity for a partition
  // that's actually legible as multiple clusters.
  leidenConfig.gamma = 0.3;
  leidenConfig.theta = 0.1;
  leidenConfig.seed = 7;
  LeidenCommunityDetector<Graph> leiden(g, &leidenConfig);
  leiden.Run();

  auto *communities = leiden.Decorated().nodeSpace.GetPool<CommunityComponent>();

  std::unordered_map<uint32_t, uint32_t> communityIndex;
  for (uint32_t i = 0; i < communities->Size(); i++) {
    uint32_t id = communities->Find(i)->community.Raw();
    communityIndex.try_emplace(id, static_cast<uint32_t>(communityIndex.size()));
  }

  OpenOrdLayoutAlgorithm<Graph>::Configuration layoutConfig;
  layoutConfig.totalIterations = 150;
  layoutConfig.minGraphSize = 1000;
  // The default density weight/cellSize are deliberately generic (see
  // DensityGridSystem::Configuration); Les Miserables' edge weights run up
  // to 31, so density needs to be tuned up to actually compete with
  // attraction at this graph's scale instead of being swamped by it. Damping
  // is scaled down too: at the shipped default, the Gauss-Seidel
  // barrier-jump pulls so decisively toward each neighborhood's centroid
  // that repeated application collapses the whole layout onto its dominant
  // eigenvector -- a near-perfect line -- regardless of density weight;
  // weaker damping lets density actually compete often enough to keep both
  // dimensions alive.
  layoutConfig.densityConfig.weight = 1e7;
  layoutConfig.densityConfig.cellSize = 100.0;
  for (AnnealingPhase &phase : layoutConfig.finalPhases)
    phase.damping *= 0.01;
  OpenOrdLayoutAlgorithm<Graph> layout(g, &layoutConfig);
  layout.RunCoarsening();
  layout.BeginLevel();

  // OpenOrdLayoutAlgorithm::BeginLevel() (called again by every AdvanceLevel())
  // replaces its internal level state wholesale, so any previously-obtained
  // Decorated() reference goes stale the moment the level changes -- holding
  // one across AdvanceLevel() calls is a use-after-free. Les Miserables never
  // triggers this (it's smaller than minGraphSize, so RunCoarsening() never
  // coarsens and AdvanceLevel() never actually swaps levels), but a graph
  // large enough to coarsen does. So: re-fetch Decorated() after every level
  // change instead of caching it, and redo the per-node decoration each time
  // too, since a fresh level's DecoratedGraph starts with none of it. Earlier
  // (coarsened) levels have fewer nodes than `communities` was sized for --
  // their node indices don't correspond to original-graph node indices --
  // so skip decorating until the level that matches communities' size, i.e.
  // the finest/original level, which is what Done() ends on anyway.
  auto applyDecorations = [&](auto &levelDg) {
    auto *colors = levelDg.nodeSpace.template SetPool<ColorComponent>();
    if (colors->Size() != communities->Size())
      return;
    for (uint32_t i = 0; i < colors->Size(); i++) {
      uint32_t id = communities->Find(i)->community.Raw();
      colors->Find(i)->color = CommunityColor(communityIndex[id]);
    }
    auto *radii = levelDg.nodeSpace.template SetPool<RadiusComponent>(MANUAL);
    for (uint32_t i = 0; i < radii->Size(); i++)
      radii->Find(i)->radius = 10.0;
  };
  applyDecorations(layout.Decorated());

  while (!layout.Done()) {
    if (layout.LevelDone()) {
      if (!layout.AdvanceLevel())
        break;
      applyDecorations(layout.Decorated());
    } else {
      layout.Tick();
    }
  }
  RescaleToCanvas(layout.Decorated().nodeSpace.GetPool<PositionComponent>(), 900.0);

  auto *finalCommunities = layout.Decorated().nodeSpace.SetPool<CommunityComponent>();
  for (uint32_t i = 0; i < finalCommunities->Size(); i++)
    finalCommunities->Find(i)->community = communities->Find(i)->community;

  GexfWriter writer(*layout.Decorated().graph);
  writer.WriteNodeComponent<PositionComponent>(layout.Decorated());
  writer.WriteNodeComponent<ColorComponent>(layout.Decorated());
  writer.WriteNodeComponent<RadiusComponent>(layout.Decorated());
  writer.WriteNodeComponent<CommunityComponent>(layout.Decorated());
  writer.WriteEdgeComponent<ColorComponent>(layout.Decorated());
  writer.WriteEdgeComponent<HalfWidthComponent>(layout.Decorated());
  writer.WriteResource<CommunityDetectionResource>(leiden.Decorated());
  writer.Save("renderDemo.gexf");

  Renderer renderer(1280, 720, "gviz renderDemo", layout.Decorated());
  renderer.SetEdgeColor(0.5f, 0.5f, 0.5f, 0.35f);

  auto *positions = layout.Decorated().nodeSpace.GetPool<PositionComponent>();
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
