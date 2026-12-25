#pragma once

#include "concept/graphLike.hpp"
#include "concurrency/thread_pool.hpp"
#include "config/configuration.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/undirected_view.hpp"
#include "layout/annealing/phase.hpp"
#include "layout/components/position.hpp"
#include "layout/components/radius.hpp"
#include "layout/density/density_grid.hpp"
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
    bool radiusAwareDistance = true;

    Configuration WithRandomSeed(uint32_t v) { randomSeed = v; return *this; }
    Configuration WithRadiusAwareDistance(bool v) { radiusAwareDistance = v; return *this; }

    std::vector<ConfigField> Fields() override {
      return {
          {"Random Seed", &randomSeed, ConfigFieldType::UInt32, 0.0, 1'000'000.0},
          {"Radius-Aware Distance", &radiusAwareDistance, ConfigFieldType::Bool, 0.0, 1.0},
      };
    }
  };

  OpenOrdPhysicsSystem(DecoratedGraph<View> &dg, DensityGridSystem<View> *density,
                       Configuration *config);

  Configuration *Config() { return m_config; }

  // snapshot, if non-null, is a flat (dimension-wide per node) read-only
  // buffer of every node's position as of the start of the current
  // iteration; when supplied, neighbor (and own) positions are read from it
  // instead of the live pool, so this call never reads a position another
  // worker has written this round -- see the call site in
  // OpenOrdLayoutAlgorithm::Tick() for why that distinction exists. The
  // write of this node's own result always targets the live pool.
  //
  // iterationIndex is only used alongside snapshot: the random-jump draw is
  // reseeded per call from (randomSeed, v, iterationIndex) rather than
  // advancing the single shared m_rng below, since multiple workers may
  // call this concurrently for different v and a shared generator would be
  // a data race. Keying the seed off known inputs instead of e.g. an
  // atomically-claimed counter keeps the result reproducible for a given
  // config regardless of thread count or scheduling.
  void UpdateNode(DenseNodeID v, const AnnealingPhase &phase, double maxPairwiseDistance,
                  const double *snapshot = nullptr, uint32_t iterationIndex = 0);

  // Bounding-box diagonal across current positions, used as a cheap O(n)
  // stand-in for the true O(n^2) greatest pairwise distance the paper's
  // edge-cutting threshold is defined against (section 3.1). When pool is
  // non-null, the O(n) reduction runs across the pool: each worker computes
  // a local min/max over its assigned node range, then the results are
  // combined -- the only shared state is the final combine, after every
  // worker has finished.
  double MaxPairwiseDistance(ThreadPool *pool = nullptr) const;

private:
  struct NeighborInfo {
    const double *pos;
    double weight;
    double dist;
  };

  double energy(const double *candidate, const std::vector<NeighborInfo> &active,
               const AnnealingPhase &phase) const;
  void randomJump(const double *origin, double temperature, double *out, std::mt19937 &rng);

  Configuration *m_config;
  View *m_view;
  DensityGridSystem<View> *m_density;
  DenseComponentPool<PositionComponent> *m_positions;
  DenseComponentPool<RadiusComponent> *m_radius;
  uint8_t m_dimension;
  // Only touched when snapshot is null (the serial path, preserved
  // byte-for-byte). The parallel path never reads or writes this -- see
  // UpdateNode's doc comment above.
  std::mt19937 m_rng;
};

#include "layout/physics/open_ord.tpp"
