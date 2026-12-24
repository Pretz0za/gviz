#pragma once

#include "concept/graphLike.hpp"
#include "config/configuration.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/undirected_view.hpp"
#include "layout/annealing/phase.hpp"
#include "layout/components/position.hpp"
#include "layout/density/density_grid.hpp"
#include "layout/helpers/distance.hpp"
#include <cstdint>
#include <random>
#include <vector>

// OpenOrd's per-vertex greedy update (section 3): computes a random-jump
// candidate (magnitude from the phase's temperature) and a barrier-jump
// candidate (the damping-scaled step toward the weighted centroid of active
// neighbors), then commits whichever candidate has the lower local energy
// (attraction-weighted sum of w_ij * dist^2 to active neighbors, plus the
// density grid's repulsive term). This isn't a ForceModel: it writes the
// chosen position directly rather than accumulating a displacement.
template <GraphLike G> class OpenOrdPhysicsSystem {
public:
  using View = UndirectedView<G>;

  class Configuration : public IConfiguration {
  public:
    Configuration() = default;

    uint32_t randomSeed = 1;

    Configuration WithRandomSeed(uint32_t v) { randomSeed = v; return *this; }

    std::vector<ConfigField> Fields() override {
      return {
          {"Random Seed", &randomSeed, ConfigFieldType::UInt32, 0.0, 1'000'000.0},
      };
    }
  };

  OpenOrdPhysicsSystem(DecoratedGraph<View> &dg, DensityGridSystem<View> *density,
                       Configuration *config);

  Configuration *Config() { return m_config; }

  void UpdateNode(DenseNodeID v, const AnnealingPhase &phase, double maxPairwiseDistance);

  // Bounding-box diagonal across current positions, used as a cheap O(n)
  // stand-in for the true O(n^2) greatest pairwise distance the paper's
  // edge-cutting threshold is defined against (section 3.1).
  double MaxPairwiseDistance() const;

private:
  struct NeighborInfo {
    const double *pos;
    double weight;
    double dist;
  };

  double energy(const double *candidate, const std::vector<NeighborInfo> &active,
               const AnnealingPhase &phase) const;
  void randomJump(const double *origin, double temperature, double *out);

  Configuration *m_config;
  View *m_view;
  DensityGridSystem<View> *m_density;
  DenseComponentPool<PositionComponent> *m_positions;
  DistanceCalculationSystem<View> m_distanceCalc;
  uint8_t m_dimension;
  std::mt19937 m_rng;
};

#include "layout/physics/open_ord.tpp"
