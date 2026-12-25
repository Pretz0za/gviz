#pragma once

#include "concept/graphLike.hpp"
#include <cstdint>

struct GraphSummary {
  uint32_t nodeCount = 0;
  uint32_t edgeCount = 0;
  bool directed = false;

  uint32_t minDegree = 0;
  uint32_t maxDegree = 0;
  double avgDegree = 0.0;

  uint32_t isolatedNodeCount = 0;
  uint32_t componentCount = 0;
  double density = 0.0;
};

template <GraphLike G> GraphSummary Summarize(const G &g);

#include "graph/stats.tpp"
