#pragma once

#include "concept/graphLike.hpp"
#include "config/configuration.hpp"
#include "ecs/components.hpp"
#include "graph/community/types.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/types.hpp"
#include <random>
#include <vector>

class RefinementConfiguration : public IConfiguration {
public:
  RefinementConfiguration() = default;

  double gamma = 1.0;
  double theta = 0.01;
  QualityFunction qualityFunction = QualityFunction::CPM;
  double minQualityGain = 1e-9;

  RefinementConfiguration WithGamma(double v) { gamma = v; return *this; }
  RefinementConfiguration WithTheta(double v) { theta = v; return *this; }
  RefinementConfiguration WithQualityFunction(QualityFunction v) { qualityFunction = v; return *this; }
  RefinementConfiguration WithMinQualityGain(double v) { minQualityGain = v; return *this; }

  std::vector<ConfigField> Fields() override {
    return {
        {"Resolution (Gamma)", &gamma, ConfigFieldType::Double, 1e-4, 10.0},
        {"Randomness (Theta)", &theta, ConfigFieldType::Double, 1e-4, 10.0},
        {"Quality Function", &qualityFunction, ConfigFieldType::UInt8, 0.0, 1.0},
        {"Convergence Tolerance", &minQualityGain, ConfigFieldType::Double, 1e-12, 1.0},
    };
  }
};

// Leiden's distinguishing phase: within each community found by local
// moving, start every node as its own singleton and only merge a node into
// a neighboring (sub-)community if both remain well-connected to the rest
// of the parent community, picking randomly among positive-gain eligible
// candidates (weighted by exp(gain/theta)) rather than greedily. This is
// what guarantees every refined community is internally well-connected.
template <GraphLike G> class RefinementSystem {
public:
  using Configuration = RefinementConfiguration;

  RefinementSystem(DecoratedGraph<G> &dg, Configuration *config);

  // Reads the current CommunityComponent assignment as the (local-moving)
  // constraint partition and overwrites it in place with the refined,
  // well-connected partition.
  void Run(std::mt19937 &rng);

  Configuration *Config() { return m_config; }

private:
  DecoratedGraph<G> *m_dg;
  Configuration *m_config;
  DenseComponentPool<CommunityComponent> *m_community;
  DenseComponentPool<NodeSizeComponent> *m_size;
};

#include "graph/community/refinement.tpp"
