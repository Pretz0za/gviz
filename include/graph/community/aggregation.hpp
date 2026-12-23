#pragma once

#include "concept/graphLike.hpp"
#include "ecs/components.hpp"
#include "graph/community/types.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/graph.hpp"
#include "graph/types.hpp"
#include <vector>

// Builds the coarsened graph induced by the current CommunityComponent
// partition: each distinct community becomes one aggregate node, edge
// weights between aggregate nodes are the sum of original inter-community
// edge weights, and intra-community weight accumulates on a self-loop
// (used by the quality function at the next level, not meant to be drawn).
template <GraphLike G> class AggregationSystem {
public:
  struct Result {
    Graph graph;
    std::vector<DenseNodeID> nodeToAggregate;
    std::vector<double> aggregateSizes;
  };

  explicit AggregationSystem(DecoratedGraph<G> &dg);

  Result Build();

private:
  DecoratedGraph<G> *m_dg;
};

#include "graph/community/aggregation.tpp"
