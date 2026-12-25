#pragma once

#include "concept/graphLike.hpp"
#include "concurrency/thread_pool.hpp"
#include "config/configuration.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/graph.hpp"
#include "graph/undirected_view.hpp"
#include "layout/algorithms/open_ord_level.hpp"
#include "layout/algorithms/open_ord_level_state.hpp"
#include "layout/annealing/phase.hpp"
#include "layout/annealing/schedule.hpp"
#include "layout/clustering/average_link.hpp"
#include "layout/clustering/coarsen.hpp"
#include "layout/density/density_grid.hpp"
#include "layout/physics/open_ord.hpp"
#include <cstdint>
#include <memory>
#include <vector>

// Implementation of OpenOrd (Martin, Brown, Klavans, Boyack), a multilevel
// force-directed layout for large graphs: coarsen the input graph via
// average-link clustering (section 3.3/3.4) down to a small graph, lay that
// out with the full five-phase simulated-annealing schedule (section 3),
// then un-coarsen level by level, seeding each child's start position from
// its parent's final position and re-running a (lighter) annealing pass.
//
// Internally every level after ingestion is a plain Graph: coarsening
// always produces fresh Graph instances, so rather than keeping the
// original graph type G plumbed through every level, the constructor
// copies the input into an internal Graph once via UndirectedView<G> and
// the whole multilevel pipeline (including level 0, the original graph)
// operates uniformly on Graph from there on. Final positions are reachable
// through Decorated() once Done() is true.
template <GraphLike G> class OpenOrdLayoutAlgorithm {
public:
  using View = UndirectedView<G>;

  class Configuration : public IConfiguration {
  public:
    Configuration() = default;

    uint8_t dimension = 2;
    uint32_t totalIterations = 500;
    uint32_t coarseningIterations = 50;
    uint32_t minGraphSize = 100;
    uint32_t maxLevels = 8;
    // 0 means "use ThreadPool::DefaultThreadCount()" (hardware_concurrency).
    uint32_t threadCount = 0;
    bool setupRadiusPool = true;

    AnnealingPhaseSet defaultPhases = DefaultAnnealingPhases();
    AnnealingPhaseSet refinementPhases = DefaultRefinementPhases();
    AnnealingPhaseSet finalPhases = DefaultFinalLevelPhases();

    typename DensityGridSystem<UndirectedView<Graph>>::Configuration densityConfig;
    typename OpenOrdPhysicsSystem<Graph>::Configuration physicsConfig;
    AverageLinkClustering::Configuration clusteringConfig;

    Configuration WithTotalIterations(uint32_t v) { totalIterations = v; return *this; }
    Configuration WithCoarseningIterations(uint32_t v) { coarseningIterations = v; return *this; }
    Configuration WithMinGraphSize(uint32_t v) { minGraphSize = v; return *this; }
    Configuration WithMaxLevels(uint32_t v) { maxLevels = v; return *this; }
    Configuration WithThreadCount(uint32_t v) { threadCount = v; return *this; }
    Configuration WithSetupRadiusPool(bool v) { setupRadiusPool = v; return *this; }

    std::vector<ConfigField> Fields() override {
      std::vector<ConfigField> fields = {
          {"Total Iterations", &totalIterations, ConfigFieldType::UInt32, 1.0, 1'000'000.0},
          {"Coarsening Iterations", &coarseningIterations, ConfigFieldType::UInt32, 1.0, 100'000.0},
          {"Min Graph Size", &minGraphSize, ConfigFieldType::UInt32, 1.0, 1'000'000.0},
          {"Max Levels", &maxLevels, ConfigFieldType::UInt32, 0.0, 64.0},
          {"Thread Count", &threadCount, ConfigFieldType::UInt32, 0.0, 256.0},
          {"Setup Radius Pool", &setupRadiusPool, ConfigFieldType::Bool, 0.0, 1.0},
      };
      AppendAnnealingPhaseFields(fields, "Coarsest Level", defaultPhases);
      AppendAnnealingPhaseFields(fields, "Refinement Level", refinementPhases);
      AppendAnnealingPhaseFields(fields, "Final Level", finalPhases);
      return fields;
    }
  };

  OpenOrdLayoutAlgorithm(G &graph, Configuration *config);

  Configuration *Config() { return m_config; }
  DecoratedGraph<UndirectedView<Graph>> &Decorated() { return m_state->Decorated(); }

  void RunCoarsening();
  void BeginLevel();
  bool AdvanceLevel();
  void Tick();

  bool LevelDone() const;
  bool Done() const;

  uint32_t CurrentLevel() const { return m_currentLevel; }
  uint32_t LevelCount() const { return m_levelCount; }
  uint8_t CurrentPhaseIndex() const;
  uint32_t IterationsElapsed() const;

private:
  const AnnealingPhaseSet &selectPhases(uint32_t level) const;
  std::vector<double> runClusteringLayout(Graph &g);
  std::vector<ClusterCandidateEdge> buildCandidateEdges(Graph &g,
                                                        const std::vector<double> &positions) const;

  // One Jacobi round for state's current node set: rebuilds the density
  // grid and the max-pairwise-distance bound (both already once-per-
  // iteration, so they compose cleanly with a snapshot), takes a read-only
  // snapshot of the live position buffer, then updates every node in
  // parallel against that frozen snapshot.
  void parallelTick(OpenOrdLevelState<Graph> &state, const AnnealingPhase &phase);

  Configuration *m_config;
  uint8_t m_dimension;
  G *m_graph;

  std::vector<std::unique_ptr<OpenOrdLevel>> m_levels;
  uint32_t m_levelCount = 0;
  uint32_t m_currentLevel = 0;
  std::unique_ptr<OpenOrdLevelState<Graph>> m_state;

  // Constructed once and reused for this algorithm's whole lifetime --
  // including across level changes (RunCoarsening/BeginLevel/AdvanceLevel),
  // which only ever replace m_state, never m_pool.
  ThreadPool m_pool;
};

#include "layout/algorithms/open_ord.tpp"
