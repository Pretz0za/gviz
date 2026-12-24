#pragma once

#include "concept/graphLike.hpp"
#include "graph/decorated_graph.hpp"
#include <utility>

// DecoratedGraph<G> only ever holds a G* back to the graph it was Init'd
// against, so pairing an owned G with its DecoratedGraph<G> as two sibling
// members (rather than the DecoratedGraph itself owning the graph) is a
// repeated need. Moving a naive pair like that is unsafe -- the pointer
// inside `decorated` keeps pointing at the old `graph`'s address -- so this
// re-points it on move instead of banning moves outright.
template <GraphLike G> struct OwnedDecoratedGraph {
  G graph;
  DecoratedGraph<G> decorated;

  explicit OwnedDecoratedGraph(G &&g, uint8_t dimension = 2)
      : graph(std::move(g)) {
    decorated.dimension = dimension;
    decorated.Init(graph);
  }

  OwnedDecoratedGraph(OwnedDecoratedGraph &&other)
      : graph(std::move(other.graph)), decorated(std::move(other.decorated)) {
    decorated.graph = &graph;
  }

  OwnedDecoratedGraph(const OwnedDecoratedGraph &) = delete;
  OwnedDecoratedGraph &operator=(const OwnedDecoratedGraph &) = delete;
  OwnedDecoratedGraph &operator=(OwnedDecoratedGraph &&) = delete;
};
