// LocalMovingSystem is the reusable Louvain-style greedy move phase.
// Narrow unit test on a small hand-built graph: two obviously-separate
// triangles joined by a single weak edge should end up as two communities.

#include "catch_amalgamated.hpp"
#include "graph/community/local_moving.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/graph.hpp"

#include <random>

namespace {

Graph MakeTwoTriangles() {
  Graph g;
  for (int i = 0; i < 6; i++)
    g.AddNode();
  g.AddEdge(NodeID(0), NodeID(1), 1.0f);
  g.AddEdge(NodeID(1), NodeID(2), 1.0f);
  g.AddEdge(NodeID(0), NodeID(2), 1.0f);
  g.AddEdge(NodeID(3), NodeID(4), 1.0f);
  g.AddEdge(NodeID(4), NodeID(5), 1.0f);
  g.AddEdge(NodeID(3), NodeID(5), 1.0f);
  g.AddEdge(NodeID(2), NodeID(3), 0.05f);
  return g;
}

} // namespace

TEST_CASE("LocalMovingSystem separates two triangles joined by one weak edge",
         "[graph][community][local_moving]") {
  Graph g = MakeTwoTriangles();
  DecoratedGraph<Graph> dg(g);

  auto *community = dg.nodeSpace.SetPool<CommunityComponent>();
  dg.nodeSpace.SetPool<NodeSizeComponent>();
  for (uint32_t i = 0; i < 6; i++)
    community->Find(i)->community = CommunityID(i);

  LocalMovingSystem<Graph>::Configuration config;
  config.gamma = 0.5;
  LocalMovingSystem<Graph> localMoving(dg, &config);

  std::mt19937 rng(7);
  localMoving.Run(rng);

  uint32_t c0 = community->Find(0)->community.Raw();
  uint32_t c1 = community->Find(1)->community.Raw();
  uint32_t c2 = community->Find(2)->community.Raw();
  uint32_t c3 = community->Find(3)->community.Raw();
  uint32_t c4 = community->Find(4)->community.Raw();
  uint32_t c5 = community->Find(5)->community.Raw();

  REQUIRE(c0 == c1);
  REQUIRE(c1 == c2);
  REQUIRE(c3 == c4);
  REQUIRE(c4 == c5);
  REQUIRE(c0 != c3);
}

TEST_CASE("LocalMovingSystem leaves an isolated node as its own community",
         "[graph][community][local_moving]") {
  Graph g = MakeTwoTriangles();
  g.AddNode(); // node 6, no edges

  DecoratedGraph<Graph> dg(g);
  auto *community = dg.nodeSpace.SetPool<CommunityComponent>();
  dg.nodeSpace.SetPool<NodeSizeComponent>();
  for (uint32_t i = 0; i < 7; i++)
    community->Find(i)->community = CommunityID(i);

  LocalMovingSystem<Graph>::Configuration config;
  LocalMovingSystem<Graph> localMoving(dg, &config);
  std::mt19937 rng(11);
  localMoving.Run(rng);

  for (uint32_t i = 0; i < 6; i++)
    REQUIRE(community->Find(i)->community.Raw() != community->Find(6)->community.Raw());
}
