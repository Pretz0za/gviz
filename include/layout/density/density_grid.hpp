#pragma once

#include "concept/graphLike.hpp"
#include "concurrency/thread_pool.hpp"
#include "config/configuration.hpp"
#include "graph/decorated_graph.hpp"
#include "layout/components/position.hpp"
#include <cstdint>
#include <vector>

// O(n) grid-based repulsive density term (Dxi in the paper, section 3): bins
// every node's current position into a resolution x resolution grid, then
// answers DensityAt(point) in O(1) from whichever cell that point falls in.
// Per axis, cell size tracks the layout's current extent (so the grid stays
// fine enough to discriminate crowding at whatever scale the layout
// currently occupies) but never shrinks below Configuration::cellSize, a
// fixed floor -- letting cell size shrink all the way to zero would make
// density scale-invariant under uniform contraction (every point keeps the
// same relative cell as the whole layout shrinks), removing the one force
// meant to resist collapse. Only the first two axes are binned -- OpenOrd
// draws in a plane (section 3: "OpenOrd draws G by attempting to solve... in
// two dimensions"), so higher dimensions aren't meaningful here.
template <GraphLike G> class DensityGridSystem {
public:
  class Configuration : public IConfiguration {
  public:
    Configuration() = default;

    uint32_t resolution = 50;
    // Floor under the adaptive per-axis cell size (see the class comment);
    // tune this relative to the annealing phases' temperature/attraction
    // scale -- it's the finest crowding distinction density can ever make.
    double cellSize = 20.0;
    double weight = 1.0;

    Configuration WithResolution(uint32_t v) { resolution = v; return *this; }
    Configuration WithCellSize(double v) { cellSize = v; return *this; }
    Configuration WithWeight(double v) { weight = v; return *this; }

    std::vector<ConfigField> Fields() override {
      return {
          {"Density Grid Resolution", &resolution, ConfigFieldType::UInt32, 2.0, 1024.0},
          {"Density Grid Minimum Cell Size", &cellSize, ConfigFieldType::Double, 1e-6, 100000.0},
          {"Density Grid Weight", &weight, ConfigFieldType::Double, 0.0, 1000.0},
      };
    }
  };

  DensityGridSystem(DecoratedGraph<G> &dg, Configuration *config);

  Configuration *Config() { return m_config; }

  // When pool is non-null, each worker bins its own assigned node range
  // into a private local histogram (no shared mutable state while workers
  // run), and the local histograms are merged into m_counts in one cheap
  // sequential pass afterward -- the grid is only resolution^2 cells, so
  // that merge is cheap even though it's single-threaded.
  void Rebuild(ThreadPool *pool = nullptr);
  double DensityAt(const double *point) const;

private:
  uint32_t cellIndex(double x, double y) const;

  Configuration *m_config;
  DenseComponentPool<PositionComponent> *m_positions;
  uint32_t m_resolution = 0;
  double m_minX = 0.0, m_minY = 0.0;
  double m_cellSizeX = 1.0, m_cellSizeY = 1.0;
  std::vector<uint32_t> m_counts;
};

#include "layout/density/density_grid.tpp"
