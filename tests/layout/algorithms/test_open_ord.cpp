// End-to-end characterization tests for OpenOrdLayoutAlgorithm, run against
// real network-science datasets (Zachary's Karate Club and Les Miserables --
// see tests/helpers/real_graphs.hpp) rather than synthetic fixtures, per the
// project's testing convention for this algorithm.

#include "catch_amalgamated.hpp"
#include "layout/algorithms/open_ord.hpp"
#include "layout/components/position.hpp"

#include "helpers/graph_helpers.hpp"
#include "helpers/real_graphs.hpp"

#include <array>
#include <cmath>
#include <random>
#include <set>

namespace {
Graph BuildKarateClub() {
  Graph g = test_helpers::MakeGraph(test_helpers::kKarateClubNodeCount);
  for (const auto &e : test_helpers::kKarateClubEdges)
    g.AddEdge(NodeID(e.u), NodeID(e.v));
  return g;
}

Graph BuildLesMiserables() {
  Graph g = test_helpers::MakeGraph(test_helpers::kLesMiserablesNodeCount);
  for (const auto &e : test_helpers::kLesMiserablesEdges)
    g.AddEdge(NodeID(e.u), NodeID(e.v), static_cast<float>(e.w));
  return g;
}

double Spread(const std::vector<std::array<double, 2>> &positions) {
  double minX = std::numeric_limits<double>::infinity();
  double minY = std::numeric_limits<double>::infinity();
  double maxX = -std::numeric_limits<double>::infinity();
  double maxY = -std::numeric_limits<double>::infinity();
  for (const auto &p : positions) {
    minX = std::fmin(minX, p[0]);
    maxX = std::fmax(maxX, p[0]);
    minY = std::fmin(minY, p[1]);
    maxY = std::fmax(maxY, p[1]);
  }
  double dx = maxX - minX, dy = maxY - minY;
  return std::sqrt(dx * dx + dy * dy);
}
} // namespace

TEST_CASE("Full single-level run over Zachary's Karate Club produces finite positions",
         "[layout][algorithms][open_ord]") {
  Graph g = BuildKarateClub();

  OpenOrdLayoutAlgorithm<Graph>::Configuration config;
  config.totalIterations = 80;
  config.minGraphSize = 1000; // keeps the graph at a single level
  OpenOrdLayoutAlgorithm<Graph> alg(g, &config);

  alg.RunCoarsening();
  REQUIRE(alg.LevelCount() == 1);

  alg.BeginLevel();
  REQUIRE(alg.CurrentLevel() == 0);

  while (!alg.LevelDone())
    alg.Tick();
  REQUIRE(alg.Done());

  auto &positions = alg.Decorated().nodeSpace.GetPool<PositionComponent>()->Data();
  REQUIRE(positions.Size() == test_helpers::kKarateClubNodeCount);
  for (const auto &p : positions) {
    REQUIRE(std::isfinite(p.pos[0]));
    REQUIRE(std::isfinite(p.pos[1]));
  }
}

TEST_CASE("Multilevel run over Les Miserables coarsens, un-coarsens, and "
         "produces finite positions",
         "[layout][algorithms][open_ord]") {
  Graph g = BuildLesMiserables();

  OpenOrdLayoutAlgorithm<Graph>::Configuration config;
  config.totalIterations = 80;
  config.coarseningIterations = 20;
  config.minGraphSize = 20;
  config.maxLevels = 4;
  OpenOrdLayoutAlgorithm<Graph> alg(g, &config);

  alg.RunCoarsening();
  REQUIRE(alg.LevelCount() > 1);

  alg.BeginLevel();
  int guard = 0;
  while (!alg.Done() && guard++ < 10000) {
    while (!alg.LevelDone() && guard++ < 10000)
      alg.Tick();
    if (!alg.AdvanceLevel())
      break;
  }
  REQUIRE(guard < 10000);
  REQUIRE(alg.Done());

  auto &positions = alg.Decorated().nodeSpace.GetPool<PositionComponent>()->Data();
  REQUIRE(positions.Size() == test_helpers::kLesMiserablesNodeCount);
  for (const auto &p : positions) {
    REQUIRE(std::isfinite(p.pos[0]));
    REQUIRE(std::isfinite(p.pos[1]));
  }
}

TEST_CASE("The coarsest level's annealing schedule visits all five phases",
         "[layout][algorithms][open_ord]") {
  Graph g = BuildLesMiserables();

  OpenOrdLayoutAlgorithm<Graph>::Configuration config;
  config.totalIterations = 100;
  config.coarseningIterations = 20;
  config.minGraphSize = 20;
  config.maxLevels = 4;
  OpenOrdLayoutAlgorithm<Graph> alg(g, &config);

  alg.RunCoarsening();
  REQUIRE(alg.LevelCount() > 1);

  alg.BeginLevel();
  REQUIRE(alg.CurrentLevel() == alg.LevelCount() - 1);

  std::set<uint8_t> visited;
  visited.insert(alg.CurrentPhaseIndex());
  while (!alg.LevelDone()) {
    alg.Tick();
    visited.insert(alg.CurrentPhaseIndex());
  }

  REQUIRE(visited == std::set<uint8_t>{0, 1, 2, 3, 4});
}

TEST_CASE("Connected, weighted node pairs end up closer on average than "
         "unconnected pairs",
         "[layout][algorithms][open_ord]") {
  Graph g = BuildLesMiserables();

  OpenOrdLayoutAlgorithm<Graph>::Configuration config;
  config.totalIterations = 150;
  config.minGraphSize = 1000;
  OpenOrdLayoutAlgorithm<Graph> alg(g, &config);

  alg.RunCoarsening();
  alg.BeginLevel();
  while (!alg.LevelDone())
    alg.Tick();

  auto &positions = alg.Decorated().nodeSpace.GetPool<PositionComponent>()->Data();

  double connectedTotal = 0.0;
  uint32_t connectedCount = 0;
  for (const auto &e : test_helpers::kLesMiserablesEdges) {
    double dx = positions[e.u].pos[0] - positions[e.v].pos[0];
    double dy = positions[e.u].pos[1] - positions[e.v].pos[1];
    connectedTotal += std::sqrt(dx * dx + dy * dy);
    connectedCount++;
  }
  double avgConnected = connectedTotal / connectedCount;

  std::mt19937 rng(42);
  std::uniform_int_distribution<uint32_t> dist(0, test_helpers::kLesMiserablesNodeCount - 1);
  double unconnectedTotal = 0.0;
  uint32_t unconnectedCount = 0;
  int guard = 0;
  while (unconnectedCount < connectedCount && guard++ < 20000) {
    uint32_t a = dist(rng), b = dist(rng);
    if (a == b)
      continue;
    bool isEdge = false;
    for (const auto &e : test_helpers::kLesMiserablesEdges) {
      if ((e.u == a && e.v == b) || (e.u == b && e.v == a)) {
        isEdge = true;
        break;
      }
    }
    if (isEdge)
      continue;
    double dx = positions[a].pos[0] - positions[b].pos[0];
    double dy = positions[a].pos[1] - positions[b].pos[1];
    unconnectedTotal += std::sqrt(dx * dx + dy * dy);
    unconnectedCount++;
  }
  REQUIRE(unconnectedCount == connectedCount);
  double avgUnconnected = unconnectedTotal / unconnectedCount;

  REQUIRE(avgConnected < avgUnconnected);
}

TEST_CASE("Edge-cutting fraction visibly changes the resulting layout's spread",
         "[layout][algorithms][open_ord]") {
  auto runWithCutting = [](double cut) {
    Graph g = BuildLesMiserables();
    OpenOrdLayoutAlgorithm<Graph>::Configuration config;
    config.totalIterations = 150;
    config.minGraphSize = 1000;
    // Tuned so density genuinely competes with this graph's attraction scale
    // (edge weights up to 31) instead of being swamped by it -- see
    // DensityGridSystem::Configuration's cellSize doc comment: the default
    // weight/cellSize are deliberately generic, not calibrated to any one
    // graph, exactly like the paper's own constants needed per-dataset
    // tuning. Damping is also scaled down: at the shipped default, the
    // Gauss-Seidel barrier-jump (section 3's "greedy" per-vertex update)
    // pulls so decisively toward each neighborhood's centroid that repeated
    // application collapses the whole layout onto its dominant eigenvector
    // -- a near-perfect line -- regardless of density weight; weaker damping
    // lets density actually compete often enough to keep both dimensions
    // alive.
    config.densityConfig.weight = 1e7;
    config.densityConfig.cellSize = 100.0;
    for (auto &phase : config.defaultPhases)
      phase.damping *= 0.01;
    config.defaultPhases[1].edgeCuttingFraction = cut;
    config.defaultPhases[2].edgeCuttingFraction = cut;
    OpenOrdLayoutAlgorithm<Graph> alg(g, &config);
    alg.RunCoarsening();
    alg.BeginLevel();
    while (!alg.LevelDone())
      alg.Tick();

    auto &positions = alg.Decorated().nodeSpace.GetPool<PositionComponent>()->Data();
    std::vector<std::array<double, 2>> copy;
    copy.reserve(positions.Size());
    for (const auto &p : positions)
      copy.push_back({p.pos[0], p.pos[1]});
    return copy;
  };

  std::vector<std::array<double, 2>> noCut = runWithCutting(0.0);
  std::vector<std::array<double, 2>> fullCut = runWithCutting(1.0);

  double noCutSpread = Spread(noCut);
  double fullCutSpread = Spread(fullCut);

  REQUIRE(noCutSpread > 0.0);
  REQUIRE(fullCutSpread > 0.0);

  double relDiff = std::fabs(fullCutSpread - noCutSpread) / noCutSpread;
  REQUIRE(relDiff > 0.05);
}

