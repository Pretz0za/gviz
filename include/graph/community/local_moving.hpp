#pragma once

#include "concept/graphLike.hpp"
#include "config/configuration.hpp"
#include "ecs/components.hpp"
#include "graph/community/types.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/types.hpp"
#include <random>
#include <vector>

class LocalMovingConfiguration : public IConfiguration {
public:
  LocalMovingConfiguration() = default;

  double gamma = 1.0;
  QualityFunction qualityFunction = QualityFunction::CPM;
  uint32_t maxIterations = 50;
  double minQualityGain = 1e-9;

  LocalMovingConfiguration WithGamma(double v) { gamma = v; return *this; }
  LocalMovingConfiguration WithQualityFunction(QualityFunction v) { qualityFunction = v; return *this; }
  LocalMovingConfiguration WithMaxIterations(uint32_t v) { maxIterations = v; return *this; }
  LocalMovingConfiguration WithMinQualityGain(double v) { minQualityGain = v; return *this; }

  std::vector<ConfigField> Fields() override {
    return {
        {"Resolution (Gamma)", &gamma, ConfigFieldType::Double, 1e-4, 10.0},
        {"Quality Function", &qualityFunction, ConfigFieldType::UInt8, 0.0, 1.0},
        {"Max Iterations", &maxIterations, ConfigFieldType::UInt32, 1.0, 1000.0},
        {"Convergence Tolerance", &minQualityGain, ConfigFieldType::Double, 1e-12, 1.0},
    };
  }
};

// The classic Louvain local-moving phase: nodes are visited off a
// requeue-on-change worklist and greedily moved into whichever neighboring
// community (including a brand-new singleton) most improves the configured
// quality function, until nothing improves or the iteration cap is hit.
// Reusable independently of refinement/aggregation -- this is the same core
// move Louvain itself uses.
template <GraphLike G> class LocalMovingSystem {
public:
  using Configuration = LocalMovingConfiguration;

  LocalMovingSystem(DecoratedGraph<G> &dg, Configuration *config);

  // Returns true if the phase converged (no further improving move found)
  // within the configured iteration cap, false if it was cut off early.
  bool Run(std::mt19937 &rng);

  Configuration *Config() { return m_config; }

private:
  double weightedDegree(DenseNodeID v) const;

  DecoratedGraph<G> *m_dg;
  Configuration *m_config;
  DenseComponentPool<CommunityComponent> *m_community;
  DenseComponentPool<NodeSizeComponent> *m_size;
};

#include "graph/community/local_moving.tpp"
