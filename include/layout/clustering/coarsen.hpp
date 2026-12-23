#pragma once

#include "concept/graphLike.hpp"
#include "graph/graph.hpp"
#include "graph/types.hpp"
#include <cstdint>
#include <vector>

// Result of merging a fine graph's nodes into clusters (section 3.3/3.4):
// coarse has one node per cluster with edge weights summed across every
// collapsed fine edge, parentOf maps each fine dense node id to the coarse
// dense node id its cluster became -- used to seed child positions from the
// parent's drawing when un-coarsening.
struct CoarsenResult {
  Graph coarse;
  std::vector<DenseNodeID> parentOf;
};

template <GraphLike G>
CoarsenResult CoarsenGraph(G &fine, const std::vector<uint32_t> &clusterOf,
                           uint32_t clusterCount);

// Copies any GraphLike graph into a plain undirected, weighted Graph with
// the same dense node/edge numbering, so the rest of the multilevel
// pipeline can operate uniformly on Graph regardless of the caller's own
// graph type.
template <GraphLike G> Graph ToPlainGraph(G &g);

#include "layout/clustering/coarsen.tpp"
