#pragma once

#include "ds/flags.hpp"
#include "graph/graph.hpp"
#include "graph/owned_decorated_graph.hpp"
#include "graph/types.hpp"
#include <string>
#include <unordered_map>

// Shared by any loader that reads a text format where nodes carry their own
// external string ids (gexf, graphml, dot, csv edge lists, ...): maps those
// ids to dense NodeIDs as they're first seen, then hands back an
// OwnedDecoratedGraph<Graph> sized to whatever got built.
class GraphBuilder {
public:
  explicit GraphBuilder(Flags<Graph::GraphFlags> flags = {}) : m_graph(flags) {}

  NodeID AddNode(const std::string &externalId) {
    auto [it, inserted] = m_idToNode.try_emplace(externalId, NodeID{});
    if (inserted)
      it->second = m_graph.AddNode();
    return it->second;
  }

  NodeID Find(const std::string &externalId) const {
    auto it = m_idToNode.find(externalId);
    return it == m_idToNode.end() ? NodeID{} : it->second;
  }

  EdgeID AddEdge(NodeID from, NodeID to, float weight = 1.0f) {
    return m_graph.AddEdge(from, to, weight);
  }

  OwnedDecoratedGraph<Graph> Finish(uint8_t dimension = 2) {
    return OwnedDecoratedGraph<Graph>(std::move(m_graph), dimension);
  }

private:
  Graph m_graph;
  std::unordered_map<std::string, NodeID> m_idToNode;
};
