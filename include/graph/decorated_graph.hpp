#pragma once

#include "concept/graphLike.hpp"
#include "ecs/index_space.hpp"
#include "ecs/resource.hpp"
#include "graph/types.hpp"
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <utility>

#ifdef GVIZ_DEBUG_CHARTS
#include "debug/chart_recorder.hpp"
#endif

template <GraphLike G> class DecoratedGraph {
public:
  DecoratedGraph() = default;
  explicit DecoratedGraph(G &g) { Init(g); }

  // Dense ids are assigned here in the same 0..count-1 order G already
  // defines via DenseNodeID/DenseEdgeID, so MapToDense/MapToSparse below can
  // proxy straight to `graph` instead of nodeSpace/edgeSpace tracking their
  // own (otherwise redundant) copy of that mapping.
  void Init(G &g) {
    graph = &g;
    for (uint32_t i = 0; i < g.Size(); i++)
      m_nodeSpace.Create();
    for (uint32_t i = 0; i < g.EdgeCount(); i++)
      m_edgeSpace.Create();
  }

  G *graph = nullptr;
  uint8_t dimension = 2;

  NodeID MapToSparse(DenseNodeID id) const { return graph->MapToSparse(id); }
  DenseNodeID MapToDense(NodeID id) const { return graph->MapToDense(id); }
  EdgeID MapToSparse(DenseEdgeID id) const { return graph->MapToSparse(id); }
  DenseEdgeID MapToDense(EdgeID id) const { return graph->MapToDense(id); }

  template <typename T> DenseComponentPool<T> *GetNodePool() const;
  template <typename T, typename... Args>
  DenseComponentPool<T> *SetNodePool(Args &&...args);
  template <typename T> DenseComponentPool<T> *GetEdgePool() const;
  template <typename T, typename... Args>
  DenseComponentPool<T> *SetEdgePool(Args &&...args);

  template <typename T, typename... Args> T &SetResource(Args &&...args);
  template <typename T> T *GetResource();
  template <typename T> bool HasResource() const;

#ifdef GVIZ_DEBUG_CHARTS
  // ChartRecorder charts whatever component type a caller later asks it to
  // (not known at this call site), so it needs the whole node IndexSpace
  // rather than one pool -- defined here, inside DecoratedGraph, so it can
  // reach m_nodeSpace directly instead of this becoming a second way to
  // leak it out.
  ChartRecorderResource &SetChartRecorder() {
    return SetResource<ChartRecorderResource>(m_nodeSpace);
  }
#endif

private:
  IndexSpace m_nodeSpace;
  IndexSpace m_edgeSpace;
  std::unordered_map<std::type_index, std::unique_ptr<IResourceHolder>>
      m_resources;
};

#include "graph/decorated_graph.tpp"
