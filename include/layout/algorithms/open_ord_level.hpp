#pragma once

#include "ecs/components.hpp"
#include "graph/graph.hpp"
#include "graph/owned_decorated_graph.hpp"
#include "graph/types.hpp"

struct ParentComponent : Component {
  DenseNodeID parent;
};

struct OpenOrdLevel : OwnedDecoratedGraph<Graph> {
  using OwnedDecoratedGraph<Graph>::OwnedDecoratedGraph;
};
