#pragma once

#include "concept/graphLike.hpp"
#include "graph/components/edge.hpp"
#include "graph/graph.hpp"
#include "graph/types.hpp"
#include "layout/clustering/coarsen.hpp"
#include <cstdint>
#include <unordered_map>
#include <utility>

template <GraphLike G> Graph ToPlainGraph(G &g) {
  Graph copy;
  for (uint32_t i = 0; i < g.Size(); i++)
    copy.AddNode();

  for (uint32_t e = 0; e < g.EdgeCount(); e++) {
    EdgeID eid = g.MapToSparse(DenseEdgeID{e});
    EdgeComponent edge = g.GetEdge(eid);
    DenseNodeID du = g.MapToDense(edge.from);
    DenseNodeID dv = g.MapToDense(edge.to);
    copy.AddEdge(NodeID{du.Raw()}, NodeID{dv.Raw()}, g.GetWeight(eid));
  }

  return copy;
}

template <GraphLike G>
CoarsenResult CoarsenGraph(G &fine, const std::vector<uint32_t> &clusterOf,
                           uint32_t clusterCount) {
  CoarsenResult result;
  for (uint32_t i = 0; i < clusterCount; i++)
    result.coarse.AddNode();

  // why is this even here? parentOf serves 0 purpose and is a meaningless copy no?
  result.parentOf.resize(fine.Size());
  for (uint32_t i = 0; i < fine.Size(); i++)
    result.parentOf[i] = DenseNodeID{clusterOf[i]};

  std::unordered_map<uint64_t, float> weightAccum;
  auto key = [](uint32_t a, uint32_t b) -> uint64_t {
    if (a > b)
      std::swap(a, b);
    return (static_cast<uint64_t>(a) << 32) | b;
  };

  for (uint32_t e = 0; e < fine.EdgeCount(); e++) {
    EdgeID eid = fine.MapToSparse(DenseEdgeID{e});
    EdgeComponent edge = fine.GetEdge(eid);
    DenseNodeID du = fine.MapToDense(edge.from);
    DenseNodeID dv = fine.MapToDense(edge.to);
    uint32_t cu = clusterOf[du.Raw()];
    uint32_t cv = clusterOf[dv.Raw()];
    if (cu == cv)
      continue;
    weightAccum[key(cu, cv)] += fine.GetWeight(eid);
  }

  for (const auto &[packedKey, weight] : weightAccum) {
    uint32_t a = static_cast<uint32_t>(packedKey >> 32);
    uint32_t b = static_cast<uint32_t>(packedKey & 0xFFFFFFFFu);
    result.coarse.AddEdge(NodeID{a}, NodeID{b}, weight);
  }

  return result;
}
