// RefinementSystem is Leiden's distinguishing phase: given a (possibly
// internally-disconnected, as Louvain-style local moving can produce)
// coarse community, it must always emerge with a strictly well-connected
// sub-partition. Exercised here on a "dumbbell" -- two dense triangles
// joined by a single bridge edge, all pre-labeled as ONE community (as if
// local moving had lumped the whole thing together) -- across several
// seeds, checking every refined community is internally connected.

#include "catch_amalgamated.hpp"
#include "graph/community/refinement.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/graph.hpp"

#include <random>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

Graph MakeDumbbell() {
  Graph g;
  for (int i = 0; i < 6; i++)
    g.AddNode();
  g.AddEdge(NodeID(0), NodeID(1), 1.0f);
  g.AddEdge(NodeID(1), NodeID(2), 1.0f);
  g.AddEdge(NodeID(0), NodeID(2), 1.0f);
  g.AddEdge(NodeID(3), NodeID(4), 1.0f);
  g.AddEdge(NodeID(4), NodeID(5), 1.0f);
  g.AddEdge(NodeID(3), NodeID(5), 1.0f);
  g.AddEdge(NodeID(2), NodeID(3), 1.0f);
  return g;
}

bool AllCommunitiesConnected(const Graph &g, const std::vector<uint32_t> &community) {
  std::unordered_map<uint32_t, std::vector<uint32_t>> groups;
  for (uint32_t i = 0; i < community.size(); i++)
    groups[community[i]].push_back(i);

  for (const auto &[label, members] : groups) {
    if (members.size() <= 1)
      continue;
    std::unordered_set<uint32_t> memberSet(members.begin(), members.end());
    std::unordered_set<uint32_t> visited{members[0]};
    std::vector<uint32_t> stack{members[0]};
    while (!stack.empty()) {
      uint32_t v = stack.back();
      stack.pop_back();
      for (const AdjEntry &adj : g.OutNeighbors(NodeID(v))) {
        uint32_t o = adj.other.Raw();
        if (memberSet.count(o) && !visited.count(o)) {
          visited.insert(o);
          stack.push_back(o);
        }
      }
    }
    if (visited.size() != members.size())
      return false;
  }
  return true;
}

} // namespace

TEST_CASE("RefinementSystem always produces internally-connected communities",
         "[graph][community][refinement]") {
  for (uint32_t seed = 0; seed < 25; seed++) {
    Graph g = MakeDumbbell();
    DecoratedGraph<Graph> dg(g);

    auto *community = dg.nodeSpace.SetPool<CommunityComponent>();
    dg.nodeSpace.SetPool<NodeSizeComponent>();
    for (uint32_t i = 0; i < 6; i++)
      community->Find(i)->community = CommunityID(0);

    RefinementSystem<Graph>::Configuration config;
    config.gamma = 0.3;
    config.theta = 0.1;
    RefinementSystem<Graph> refinement(dg, &config);

    std::mt19937 rng(seed);
    refinement.Run(rng);

    std::vector<uint32_t> result(6);
    for (uint32_t i = 0; i < 6; i++)
      result[i] = community->Find(i)->community.Raw();

    INFO("seed = " << seed);
    REQUIRE(AllCommunitiesConnected(g, result));
  }
}

TEST_CASE("RefinementSystem never merges across a disconnected pair",
         "[graph][community][refinement]") {
  Graph g;
  for (int i = 0; i < 4; i++)
    g.AddNode();
  g.AddEdge(NodeID(0), NodeID(1), 1.0f);
  // nodes 2 and 3 have no edges at all, but are labeled with the same
  // coarse community as 0/1.
  DecoratedGraph<Graph> dg(g);
  auto *community = dg.nodeSpace.SetPool<CommunityComponent>();
  dg.nodeSpace.SetPool<NodeSizeComponent>();
  for (uint32_t i = 0; i < 4; i++)
    community->Find(i)->community = CommunityID(0);

  RefinementSystem<Graph>::Configuration config;
  RefinementSystem<Graph> refinement(dg, &config);
  std::mt19937 rng(3);
  refinement.Run(rng);

  REQUIRE(community->Find(2)->community.Raw() != community->Find(0)->community.Raw());
  REQUIRE(community->Find(3)->community.Raw() != community->Find(0)->community.Raw());
  REQUIRE(community->Find(2)->community.Raw() != community->Find(3)->community.Raw());
}
