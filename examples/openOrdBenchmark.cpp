#include "graph/community/leiden.hpp"
#include "graph/community/types.hpp"
#include "graph/graph.hpp"
#include "graph/io/gexf_loader.hpp"
#include "graph/io/gexf_writer.hpp"
#include "layout/algorithms/open_ord.hpp"
#include "layout/components/position.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

using Clock = std::chrono::steady_clock;

static double ElapsedSeconds(Clock::time_point start) {
  return std::chrono::duration<double>(Clock::now() - start).count();
}

struct CommunityStats {
  std::vector<uint32_t> communityOf;
  std::vector<uint32_t> rawCommunityId;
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
  stats.rawCommunityId.resize(communities->Size());
  std::unordered_map<uint32_t, uint32_t> remap;
  for (uint32_t i = 0; i < communities->Size(); i++) {
    uint32_t raw = communities->Find(i)->community.Raw();
    stats.rawCommunityId[i] = raw;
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

static void ScaleEdgeCutting(AnnealingPhaseSet &phases, double factor) {
  for (AnnealingPhase &phase : phases)
    if (phase.edgeCuttingFraction > 0.0)
      phase.edgeCuttingFraction = std::min(phase.edgeCuttingFraction * factor, 1.0);
}

static void SetEdgeCutting(AnnealingPhaseSet &phases, double value) {
  for (AnnealingPhase &phase : phases)
    if (phase.edgeCuttingFraction > 0.0)
      phase.edgeCuttingFraction = value;
}

static void ReshapeExpansionHeavy(AnnealingPhaseSet &phases) {
  phases[0].durationFraction = 0.15;
  phases[1].durationFraction = 0.35;
  phases[2].durationFraction = 0.30;
  phases[3].durationFraction = 0.10;
  phases[4].durationFraction = 0.10;
}

static std::vector<NamedConfig> BuildConfigs(uint32_t totalIterations,
                                              uint32_t coarseningIterations) {
  std::vector<NamedConfig> configs;

  Config base;
  base.totalIterations = totalIterations;
  base.coarseningIterations = coarseningIterations;

  auto push = [&](const std::string &name, const std::string &desc, Config c) {
    configs.push_back({name, desc, c});
  };

  push("baseline", "Library defaults: minGraphSize=100, maxLevels=8", base);

  {
    Config c = base;
    c.totalIterations = totalIterations * 2;
    push("high_iterations", "totalIterations doubled vs baseline", c);
  }
  {
    Config c = base;
    c.totalIterations = std::max<uint32_t>(totalIterations / 3, 1);
    push("low_iterations", "totalIterations cut to 1/3 of baseline", c);
  }
  {
    Config c = base;
    c.coarseningIterations = coarseningIterations * 2;
    push("high_coarsening_iterations", "coarseningIterations doubled vs baseline", c);
  }
  {
    Config c = base;
    c.coarseningIterations = std::max<uint32_t>(coarseningIterations / 3, 1);
    push("low_coarsening_iterations", "coarseningIterations cut to 1/3 of baseline", c);
  }
  {
    Config c = base;
    c.minGraphSize = 20;
    c.maxLevels = 20;
    push("deep_multilevel", "minGraphSize=20, maxLevels=20: coarsen as far as possible", c);
  }
  {
    Config c = base;
    c.minGraphSize = 5000;
    c.maxLevels = 3;
    push("shallow_multilevel", "minGraphSize=5000, maxLevels=3: paper's small-dataset depth", c);
  }
  {
    Config c = base;
    c.minGraphSize = 100'000'000;
    push("single_level", "Coarsening disabled: plain Fruchterman-Reingold at full scale", c);
  }
  {
    Config c = base;
    SetEdgeCutting(c.defaultPhases, 1.0);
    SetEdgeCutting(c.refinementPhases, 1.0);
    SetEdgeCutting(c.finalPhases, 1.0);
    push("edge_cut_aggressive", "Every edge-cutting fraction forced to 1.0 (maximal cutting)", c);
  }
  {
    Config c = base;
    SetEdgeCutting(c.defaultPhases, 0.0);
    SetEdgeCutting(c.refinementPhases, 0.0);
    SetEdgeCutting(c.finalPhases, 0.0);
    push("edge_cut_none", "Every edge-cutting fraction forced to 0.0 (plain Fruchterman-Reingold)", c);
  }
  {
    Config c = base;
    ScaleEdgeCutting(c.defaultPhases, 0.5);
    ScaleEdgeCutting(c.refinementPhases, 0.5);
    ScaleEdgeCutting(c.finalPhases, 0.5);
    push("edge_cut_light", "Every edge-cutting fraction halved relative to defaults", c);
  }
  {
    Config c = base;
    c.densityConfig.weight = 8.0;
    push("density_weight_up", "densityConfig.weight 1.0 -> 8.0", c);
  }
  {
    Config c = base;
    c.densityConfig.weight = 0.2;
    push("density_weight_down", "densityConfig.weight 1.0 -> 0.2", c);
  }
  {
    Config c = base;
    c.densityConfig.cellSize = 5.0;
    push("density_cellsize_small", "densityConfig.cellSize 20.0 -> 5.0", c);
  }
  {
    Config c = base;
    c.densityConfig.cellSize = 80.0;
    push("density_cellsize_large", "densityConfig.cellSize 20.0 -> 80.0", c);
  }
  {
    Config c = base;
    c.densityConfig.resolution = 150;
    push("density_resolution_high", "densityConfig.resolution 50 -> 150", c);
  }
  {
    Config c = base;
    for (AnnealingPhase &phase : c.finalPhases)
      phase.damping *= 0.5;
    push("final_damping_soft", "finalPhases damping x0.5: let density compete more at the finest level", c);
  }
  {
    Config c = base;
    ReshapeExpansionHeavy(c.defaultPhases);
    ReshapeExpansionHeavy(c.finalPhases);
    push("expansion_heavy_schedule", "defaultPhases/finalPhases duration shifted toward expansion/cool-down", c);
  }
  {
    Config c = base;
    c.minGraphSize = 20;
    c.maxLevels = 20;
    SetEdgeCutting(c.defaultPhases, 1.0);
    SetEdgeCutting(c.refinementPhases, 1.0);
    SetEdgeCutting(c.finalPhases, 1.0);
    c.densityConfig.weight = 4.0;
    c.totalIterations = totalIterations * 2;
    push("best_guess_combo", "deep_multilevel + edge_cut_aggressive + density_weight_up + 2x iterations", c);
  }
  {
    Config c = base;
    c.totalIterations = totalIterations * 3;
    c.coarseningIterations = coarseningIterations * 2;
    push("high_quality_reference", "3x totalIterations, 2x coarseningIterations: paper-faithful reference", c);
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

static void WriteBestLayout(Graph &g, Config &config, const CommunityStats &communityStats,
                            const std::string &path) {
  OpenOrdLayoutAlgorithm<Graph> layout(g, &config);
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

  auto &dg = layout.Decorated();
  auto *communities = dg.SetNodePool<CommunityComponent>();
  for (uint32_t i = 0; i < communities->Size(); i++)
    communities->Find(i)->community = CommunityID(communityStats.rawCommunityId[i]);

  GexfWriter writer(*dg.graph);
  writer.WriteNodeComponent<PositionComponent>(dg);
  writer.WriteNodeComponent<CommunityComponent>(dg);
  writer.Save(path);
}

int main(int argc, char **argv) {
  std::string graphPath = argc > 1 ? argv[1] : "data/wikipedia_link_en_top100k.gexf";
  std::string outPath = argc > 2 ? argv[2] : "openord_benchmark_results.jsonl";
  uint32_t totalIterations = argc > 3 ? static_cast<uint32_t>(std::stoul(argv[3])) : 500;
  uint32_t coarseningIterations = argc > 4 ? static_cast<uint32_t>(std::stoul(argv[4])) : 50;
  std::string onlyConfig = argc > 5 ? argv[5] : "";
  std::string bestLayoutPath = argc > 6 ? argv[6] : "";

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

  double bestRatio = std::numeric_limits<double>::infinity();
  int bestIndex = -1;

  for (size_t i = 0; i < configs.size(); i++) {
    NamedConfig &nc = configs[i];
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

    if (metrics.ratio < bestRatio) {
      bestRatio = metrics.ratio;
      bestIndex = static_cast<int>(i);
    }

    out << "{"
        << "\"name\":\"" << nc.name << "\","
        << "\"description\":\"" << nc.description << "\","
        << "\"totalIterations\":" << nc.config.totalIterations << ","
        << "\"coarseningIterations\":" << nc.config.coarseningIterations << ","
        << "\"minGraphSize\":" << nc.config.minGraphSize << ","
        << "\"maxLevels\":" << nc.config.maxLevels << ","
        << "\"densityWeight\":" << nc.config.densityConfig.weight << ","
        << "\"densityCellSize\":" << nc.config.densityConfig.cellSize << ","
        << "\"densityResolution\":" << nc.config.densityConfig.resolution << ","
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

  if (!bestLayoutPath.empty() && bestIndex >= 0) {
    std::cerr << "re-running best config '" << configs[bestIndex].name
              << "' (wcss/tss=" << bestRatio << ") to write " << bestLayoutPath << " ...\n";
    Clock::time_point t3 = Clock::now();
    WriteBestLayout(g, configs[bestIndex].config, communityStats, bestLayoutPath);
    std::cerr << "wrote " << bestLayoutPath << " in " << ElapsedSeconds(t3) << "s\n";
  }

  return 0;
}
