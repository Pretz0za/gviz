#pragma once

#include "concept/graphLike.hpp"
#include "config/configuration.hpp"
#include "graph/community/aggregation.hpp"
#include "graph/community/local_moving.hpp"
#include "graph/community/refinement.hpp"
#include "graph/community/types.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/graph.hpp"
#include "graph/undirected_view.hpp"
#include <memory>
#include <random>
#include <vector>

// Implementation of the Leiden community-detection algorithm (Traag,
// Waltman & van Eck, "From Louvain to Leiden: guaranteeing well-connected
// communities", 2019): repeats local moving, (randomized,
// well-connectedness-constrained) refinement and aggregation per level
// until a level produces no further aggregation, then flattens the
// per-level aggregate chain back onto the original graph's nodes.
template <GraphLike G> class LeidenCommunityDetector {
public:
  using View = UndirectedView<G>;

  class Configuration : public IConfiguration {
  public:
    Configuration() = default;

    double gamma = 1.0;
    double theta = 0.01;
    QualityFunction qualityFunction = QualityFunction::CPM;
    uint32_t maxLevels = 50;
    uint32_t seed = 42;
    double convergenceTolerance = 1e-9;

    LocalMovingConfiguration localMoving;
    RefinementConfiguration refinement;

    Configuration WithGamma(double v) { gamma = v; return *this; }
    Configuration WithTheta(double v) { theta = v; return *this; }
    Configuration WithQualityFunction(QualityFunction v) { qualityFunction = v; return *this; }
    Configuration WithSeed(uint32_t v) { seed = v; return *this; }
    Configuration WithMaxLevels(uint32_t v) { maxLevels = v; return *this; }
    Configuration WithConvergenceTolerance(double v) { convergenceTolerance = v; return *this; }

    std::vector<ConfigField> Fields() override {
      return {
          {"Resolution (Gamma)", &gamma, ConfigFieldType::Double, 1e-4, 10.0},
          {"Refinement Randomness (Theta)", &theta, ConfigFieldType::Double, 1e-4, 10.0},
          {"Quality Function", &qualityFunction, ConfigFieldType::UInt8, 0.0, 1.0},
          {"Max Levels", &maxLevels, ConfigFieldType::UInt32, 1.0, 200.0},
          {"RNG Seed", &seed, ConfigFieldType::UInt32, 0.0, 2000000000.0},
          {"Convergence Tolerance", &convergenceTolerance, ConfigFieldType::Double, 1e-12, 1.0},
          {"Local Moving Max Iterations", &localMoving.maxIterations, ConfigFieldType::UInt32, 1.0, 1000.0},
      };
    }
  };

  LeidenCommunityDetector(G &graph, Configuration *config);

  // Runs every remaining level to completion.
  void Run();

  // Runs one more level (local moving + refinement + aggregation). A
  // caller stepping through this may inspect the flattened result only
  // once Done() is true -- intermediate levels operate on an internal
  // aggregate graph, not on Decorated().
  void Tick();

  bool Done() const { return m_done; }
  uint32_t LevelCount() const { return m_levelCount; }

  Configuration *Config() { return m_config; }
  DecoratedGraph<View> &Decorated() { return m_dg; }

private:
  Graph copyOriginalGraph() const;
  bool stepOneLevel();
  void finalize();

  Configuration *m_config;
  View m_view;
  DecoratedGraph<View> m_dg;
  std::mt19937 m_rng;

  std::unique_ptr<Graph> m_workingGraph;
  std::unique_ptr<DecoratedGraph<Graph>> m_workingDg;

  std::vector<std::vector<DenseNodeID>> m_levelMaps;
  std::vector<CommunityID> m_finalPartition;
  uint32_t m_levelCount = 0;
  bool m_done = false;
  bool m_hitMaxLevels = false;
};

#include "graph/community/leiden.tpp"
