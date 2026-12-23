#pragma once

#include "ecs/components.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/graph.hpp"
#include "graph/types.hpp"
#include <utility>

struct ParentComponent : Component {
  DenseNodeID parent;
};

struct OpenOrdLevel {
  Graph graph;
  DecoratedGraph<Graph> decorated;

  explicit OpenOrdLevel(Graph &&g) : graph(std::move(g)) {}
};
