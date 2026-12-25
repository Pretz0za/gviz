#pragma once

#include "concept/graphLike.hpp"
#include "graph/components/adjacency.hpp"
#include "graph/stats.hpp"
#include "graph/types.hpp"
#include <algorithm>
#include <limits>
#include <vector>

namespace detail {

template <GraphLike G>
void ForEachWeakNeighbor(const G &g, NodeID id, auto &&fn) {
  for (const AdjEntry &adj : g.OutNeighbors(id))
    fn(adj.other);
  if (g.IsDirected()) {
    for (const AdjEntry &adj : g.InNeighbors(id))
      fn(adj.other);
  }
}

template <GraphLike G> uint32_t CountComponents(const G &g) {
  DenseNodeSet visited(g.Size());
  uint32_t components = 0;
  std::vector<NodeID> stack;

  for (NodeID start : g.Nodes()) {
    if (visited.Test(g.MapToDense(start)))
      continue;

    ++components;
    visited.Set(g.MapToDense(start));
    stack.push_back(start);

    while (!stack.empty()) {
      NodeID node = stack.back();
      stack.pop_back();

      ForEachWeakNeighbor(g, node, [&](NodeID neighbor) {
        if (!visited.Test(g.MapToDense(neighbor))) {
          visited.Set(g.MapToDense(neighbor));
          stack.push_back(neighbor);
        }
      });
    }
  }

  return components;
}

} // namespace detail

template <GraphLike G> GraphSummary Summarize(const G &g) {
  GraphSummary summary;
  summary.nodeCount = g.Size();
  summary.edgeCount = g.EdgeCount();
  summary.directed = g.IsDirected();

  summary.minDegree = std::numeric_limits<uint32_t>::max();
  uint64_t degreeSum = 0;

  for (NodeID id : g.Nodes()) {
    uint32_t degree = g.Degree(id);
    summary.minDegree = std::min(summary.minDegree, degree);
    summary.maxDegree = std::max(summary.maxDegree, degree);
    degreeSum += degree;
    if (degree == 0) {
      ++summary.isolatedNodeCount;
    }
  }

  if (summary.nodeCount == 0) {
    summary.minDegree = 0;
  } else {
    summary.avgDegree =
        static_cast<double>(degreeSum) / static_cast<double>(summary.nodeCount);
  }

  if (summary.nodeCount >= 2) {
    double maxPossibleEdges =
        static_cast<double>(summary.nodeCount) * (summary.nodeCount - 1);
    double edgeFactor = summary.directed ? 1.0 : 2.0;
    summary.density =
        edgeFactor * static_cast<double>(summary.edgeCount) / maxPossibleEdges;
  }

  summary.componentCount = detail::CountComponents(g);

  return summary;
}
