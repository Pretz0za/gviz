#pragma once

#include "concept/graphLike.hpp"
#include "graph/components/degree.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/undirected_view.hpp"
#include "layout/annealing/schedule.hpp"
#include "layout/components/position.hpp"
#include "layout/components/radius.hpp"
#include "layout/density/density_grid.hpp"
#include "layout/physics/open_ord.hpp"
#include <memory>

// Owns everything OpenOrdLayoutAlgorithm needs to lay out a single level of
// the multilevel hierarchy: the decorated graph, its position pool, the
// density grid, the per-vertex physics system, and that level's own
// annealing schedule instance. One of these is constructed per level
// (coarsest down to the original graph) so each level gets an independent
// DecoratedGraph sized to that level's node count.
template <GraphLike GT> class OpenOrdLevelState {
public:
  using View = UndirectedView<GT>;

  OpenOrdLevelState(GT &graph, uint8_t dimension,
                    typename DensityGridSystem<View>::Configuration *densityConfig,
                    typename OpenOrdPhysicsSystem<GT>::Configuration *physicsConfig)
      : m_view(&graph), m_dg(m_view) {
    m_dg.dimension = dimension;
    m_positions = m_dg.template SetNodePool<PositionComponent>(dimension);

    // Size nodes by degree (Michaelis-Menten saturation, see
    // RadiusComponent) so OpenOrdPhysicsSystem's DistanceCalculationSystem
    // sees real, non-uniform node boundaries instead of defaulting to a
    // flat MANUAL radius for every node.
    auto *degree = m_dg.template SetNodePool<DegreeComponent>();
    for (uint32_t i = 0; i < graph.Size(); i++) {
      NodeID sparse = graph.MapToSparse(DenseNodeID{i});
      DegreeComponent *d = degree->Find(i);
      d->in = graph.InDegree(sparse);
      d->out = graph.OutDegree(sparse);
    }
    m_dg.template SetNodePool<RadiusComponent>(MICHEALIS_MENTEN, degree);

    m_density = std::make_unique<DensityGridSystem<View>>(m_dg, densityConfig);
    m_physics = std::make_unique<OpenOrdPhysicsSystem<GT>>(m_dg, m_density.get(), physicsConfig);
  }

  DecoratedGraph<View> &Decorated() { return m_dg; }
  DenseComponentPool<PositionComponent> *Positions() { return m_positions; }
  DensityGridSystem<View> *Density() { return m_density.get(); }
  OpenOrdPhysicsSystem<GT> *Physics() { return m_physics.get(); }
  AnnealingSchedule &Schedule() { return m_schedule; }

private:
  View m_view;
  DecoratedGraph<View> m_dg;
  DenseComponentPool<PositionComponent> *m_positions = nullptr;
  std::unique_ptr<DensityGridSystem<View>> m_density;
  std::unique_ptr<OpenOrdPhysicsSystem<GT>> m_physics;
  AnnealingSchedule m_schedule;
};
