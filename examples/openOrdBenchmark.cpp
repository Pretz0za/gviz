#include "graph/community/leiden.hpp"
#include "graph/community/types.hpp"
#include "graph/graph.hpp"
#include "graph/io/gexf_loader.hpp"
#include "layout/algorithms/open_ord.hpp"
#include "layout/components/position.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

using Clock = std::chrono::steady_clock;

static double ElapsedSeconds(Clock::time_point start) {
  return std::chrono::duration<double>(Clock::now() - start).count();
}

struct CommunityStats {
  std::vector<uint32_t> communityOf;
  uint32_t communityCount = 0;
};

static CommunityStats RunLeiden(Graph &g, double gamma, double theta, uint32_t seed) {
  LeidenCommunityDetector<Graph>::Configuration config;
  config.gamma = gamma;
  config.theta = theta;
  config.seed = seed;
  LeidenCommunityDetector<Graph> leiden(g, &config);
  leiden.Run();

  auto *communities = leiden.Decorated().GetNodePool<CommunityComponent>();
  CommunityStats stats;
  stats.communityOf.resize(communities->Size());
  std::unordered_map<uint32_t, uint32_t> remap;
  for (uint32_t i = 0; i < communities->Size(); i++) {
    uint32_t raw = communities->Find(i)->community.Raw();
    auto it = remap.try_emplace(raw, static_cast<uint32_t>(remap.size())).first;
    stats.communityOf[i] = it->second;
  }
  stats.communityCount = static_cast<uint32_t>(remap.size());
  return stats;
}

struct LayoutMetrics {
  double wcss = 0.0;
  double tss = 0.0;
  double ratio = 0.0;
  double spanX = 0.0;
  double spanY = 0.0;
};

static LayoutMetrics ComputeMetrics(const std::vector<std::array<double, 2>> &positions,
                                    const std::vector<uint32_t> &communityOf,
                                    uint32_t communityCount) {
  size_t n = positions.size();
  double minX = positions[0][0], maxX = positions[0][0];
  double minY = positions[0][1], maxY = positions[0][1];
  double gx = 0.0, gy = 0.0;
  for (const auto &p : positions) {
    gx += p[0];
    gy += p[1];
    minX = std::fmin(minX, p[0]);
    maxX = std::fmax(maxX, p[0]);
    minY = std::fmin(minY, p[1]);
    maxY = std::fmax(maxY, p[1]);
  }
  gx /= static_cast<double>(n);
  gy /= static_cast<double>(n);

  std::vector<double> cx(communityCount, 0.0), cy(communityCount, 0.0);
  std::vector<uint32_t> cnt(communityCount, 0);
  for (size_t i = 0; i < n; i++) {
    uint32_t c = communityOf[i];
    cx[c] += positions[i][0];
    cy[c] += positions[i][1];
    cnt[c]++;
  }
  for (uint32_t c = 0; c < communityCount; c++) {
    if (cnt[c] > 0) {
      cx[c] /= cnt[c];
      cy[c] /= cnt[c];
    }
  }

  double wcss = 0.0, tss = 0.0;
  for (size_t i = 0; i < n; i++) {
    uint32_t c = communityOf[i];
    double dx = positions[i][0] - cx[c];
    double dy = positions[i][1] - cy[c];
    wcss += dx * dx + dy * dy;
    double gdx = positions[i][0] - gx;
    double gdy = positions[i][1] - gy;
    tss += gdx * gdx + gdy * gdy;
  }

  LayoutMetrics m;
  m.wcss = wcss / static_cast<double>(n);
  m.tss = tss / static_cast<double>(n);
  m.ratio = tss > 0.0 ? wcss / tss : 0.0;
  m.spanX = maxX - minX;
  m.spanY = maxY - minY;
  return m;
}

using Config = OpenOrdLayoutAlgorithm<Graph>::Configuration;

struct NamedConfig {
  std::string name;
  std::string description;
  Config config;
};

static void ScaleEdgeCutting(AnnealingPhaseSet &phases, double value) {
  for (AnnealingPhase &phase : phases)
    if (phase.edgeCuttingFraction > 0.0)
      phase.edgeCuttingFraction = value;
}

static std::vector<NamedConfig> BuildConfigs(uint32_t totalIterations,
                                              uint32_t coarseningIterations) {
  std::vector<NamedConfig> configs;

  {
    Config c;
    c.totalIterations = totalIterations;
    c.coarseningIterations = coarseningIterations;
    configs.push_back({"baseline", "Library defaults: minGraphSize=100, maxLevels=8", c});
  }
  {
    Config c;
    c.totalIterations = totalIterations;
    c.coarseningIterations = coarseningIterations;
    c.minGraphSize = 100'000'000;
    configs.push_back({"single_level", "Coarsening disabled: plain Fruchterman-Reingold at full scale", c});
  }
  {
    Config c;
    c.totalIterations = totalIterations;
    c.coarseningIterations = coarseningIterations;
    c.minGraphSize = 50;
    c.maxLevels = 12;
    configs.push_back({"deep_multilevel", "minGraphSize=50, maxLevels=12: coarsen as far as possible", c});
  }
  {
    Config c;
    c.totalIterations = totalIterations;
    c.coarseningIterations = coarseningIterations;
    c.minGraphSize = 1000;
    c.maxLevels = 3;
    configs.push_back({"shallow_multilevel", "minGraphSize=1000, maxLevels=3: paper's small-dataset depth", c});
  }
  {
    Config c;
    c.totalIterations = totalIterations;
    c.coarseningIterations = coarseningIterations;
    c.densityConfig.weight = 1e7;
    c.densityConfig.cellSize = 100.0;
    for (AnnealingPhase &phase : c.finalPhases)
      phase.damping *= 0.01;
    configs.push_back({"tuned_density", "densityConfig.weight=1e7, cellSize=100, finalPhases damping x0.01", c});
  }
  {
    Config c;
    c.totalIterations = totalIterations;
    c.coarseningIterations = coarseningIterations;
    ScaleEdgeCutting(c.defaultPhases, 1.0);
    ScaleEdgeCutting(c.refinementPhases, 1.0);
    ScaleEdgeCutting(c.finalPhases, 1.0);
    configs.push_back({"aggressive_cutting", "Every edge-cutting fraction forced to 1.0 (maximal cutting)", c});
  }
  {
    Config c;
    c.totalIterations = totalIterations;
    c.coarseningIterations = coarseningIterations;
    ScaleEdgeCutting(c.defaultPhases, 0.0);
    ScaleEdgeCutting(c.refinementPhases, 0.0);
    ScaleEdgeCutting(c.finalPhases, 0.0);
    configs.push_back({"no_cutting", "Every edge-cutting fraction forced to 0.0 (plain Fruchterman-Reingold)", c});
  }
  {
    Config c;
    c.totalIterations = totalIterations * 2;
    c.coarseningIterations = coarseningIterations;
    configs.push_back({"high_iterations", "totalIterations doubled vs baseline", c});
  }
  {
    Config c;
    c.totalIterations = totalIterations / 3 == 0 ? 1 : totalIterations / 3;
    c.coarseningIterations = coarseningIterations;
    configs.push_back({"low_iterations", "totalIterations cut to 1/3 of baseline", c});
  }

  return configs;
}

static std::vector<std::array<double, 2>> RunOpenOrd(Graph &g, Config &config,
                                                      uint32_t &outLevelCount,
                                                      uint32_t &outTotalTicks) {
  OpenOrdLayoutAlgorithm<Graph> layout(g, &config);
  layout.RunCoarsening();
  outLevelCount = layout.LevelCount();

  layout.BeginLevel();
  uint32_t ticks = 0;
  while (!layout.Done()) {
    if (layout.LevelDone()) {
      if (!layout.AdvanceLevel())
        break;
    } else {
      layout.Tick();
      ticks++;
    }
  }
  outTotalTicks = ticks;

  auto &positions = layout.Decorated().GetNodePool<PositionComponent>()->Data();
  std::vector<std::array<double, 2>> result;
  result.reserve(positions.Size());
  for (const auto &p : positions)
    result.push_back({p.pos[0], p.pos[1]});
  return result;
}

int main(int argc, char **argv) {
  std::string graphPath = argc > 1 ? argv[1] : "data/wikipedia_link_en_top100k.gexf";
  std::string outPath = argc > 2 ? argv[2] : "openord_benchmark_results.jsonl";
  uint32_t totalIterations = argc > 3 ? static_cast<uint32_t>(std::stoul(argv[3])) : 500;
  uint32_t coarseningIterations = argc > 4 ? static_cast<uint32_t>(std::stoul(argv[4])) : 50;
  std::string onlyConfig = argc > 5 ? argv[5] : "";

  std::cerr << "loading " << graphPath << " ...\n";
  Clock::time_point t0 = Clock::now();
  auto owned = LoadGexf(std::filesystem::path(graphPath));
  Graph &g = owned.graph;
  std::cerr << "loaded " << g.Size() << " nodes, " << g.EdgeCount()
            << " edges in " << ElapsedSeconds(t0) << "s\n";

  std::cerr << "running leiden community detection ...\n";
  Clock::time_point t1 = Clock::now();
  CommunityStats communityStats = RunLeiden(g, 0.3, 0.1, 7);
  double leidenSeconds = ElapsedSeconds(t1);
  std::cerr << "leiden done: " << communityStats.communityCount
            << " communities in " << leidenSeconds << "s\n";

  std::ofstream out(outPath, std::ios::app);
  if (!out) {
    std::cerr << "failed to open output file: " << outPath << "\n";
    return 1;
  }

  std::vector<NamedConfig> configs = BuildConfigs(totalIterations, coarseningIterations);

  for (NamedConfig &nc : configs) {
    if (!onlyConfig.empty() && nc.name != onlyConfig)
      continue;

    std::cerr << "running config '" << nc.name << "' ...\n";
    Clock::time_point t2 = Clock::now();
    uint32_t levelCount = 0, totalTicks = 0;
    std::vector<std::array<double, 2>> positions =
        RunOpenOrd(g, nc.config, levelCount, totalTicks);
    double seconds = ElapsedSeconds(t2);

    LayoutMetrics metrics =
        ComputeMetrics(positions, communityStats.communityOf, communityStats.communityCount);

    std::cerr << "  done in " << seconds << "s, levels=" << levelCount
              << ", wcss/tss=" << metrics.ratio << "\n";

    out << "{"
        << "\"name\":\"" << nc.name << "\","
        << "\"description\":\"" << nc.description << "\","
        << "\"totalIterations\":" << nc.config.totalIterations << ","
        << "\"coarseningIterations\":" << nc.config.coarseningIterations << ","
        << "\"minGraphSize\":" << nc.config.minGraphSize << ","
        << "\"maxLevels\":" << nc.config.maxLevels << ","
        << "\"densityWeight\":" << nc.config.densityConfig.weight << ","
        << "\"densityCellSize\":" << nc.config.densityConfig.cellSize << ","
        << "\"nodeCount\":" << g.Size() << ","
        << "\"edgeCount\":" << g.EdgeCount() << ","
        << "\"communityCount\":" << communityStats.communityCount << ","
        << "\"levelCount\":" << levelCount << ","
        << "\"totalTicks\":" << totalTicks << ","
        << "\"seconds\":" << seconds << ","
        << "\"wcss\":" << metrics.wcss << ","
        << "\"tss\":" << metrics.tss << ","
        << "\"wcssOverTss\":" << metrics.ratio << ","
        << "\"spanX\":" << metrics.spanX << ","
        << "\"spanY\":" << metrics.spanY
        << "}\n";
    out.flush();
  }

  std::cerr << "all configs done, results appended to " << outPath << "\n";
  return 0;
}
