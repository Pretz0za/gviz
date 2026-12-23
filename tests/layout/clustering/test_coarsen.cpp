// CoarsenGraph/ToPlainGraph (section 3.3): building the next-coarser graph
// from a cluster assignment, and copying an arbitrary GraphLike graph into a
// plain weighted Graph with matching dense ids.

#include "catch_amalgamated.hpp"
#include "layout/clustering/coarsen.hpp"

#include "helpers/graph_helpers.hpp"

using test_helpers::MakeGraph;

TEST_CASE("ToPlainGraph preserves node count, edge count and weights",
         "[layout][clustering][coarsen]") {
  Graph g = MakeGraph(4);
  g.AddEdge(NodeID(0), NodeID(1), 2.5f);
  g.AddEdge(NodeID(1), NodeID(2), 1.0f);

  Graph copy = ToPlainGraph(g);

  REQUIRE(copy.Size() == 4);
  REQUIRE(copy.EdgeCount() == 2);
  REQUIRE(copy.GetWeight(EdgeID(0)) == Catch::Approx(2.5));
}

TEST_CASE("CoarsenGraph merges clustered nodes and sums collapsed edge weights",
         "[layout][clustering][coarsen]") {
  // 0-1-2-3 path, cluster {0,1} -> 0 and {2,3} -> 1.
  Graph g = MakeGraph(4);
  g.AddEdge(NodeID(0), NodeID(1), 1.0f);
  g.AddEdge(NodeID(1), NodeID(2), 2.0f);
  g.AddEdge(NodeID(2), NodeID(3), 3.0f);

  std::vector<uint32_t> clusterOf = {0, 0, 1, 1};
  CoarsenResult result = CoarsenGraph(g, clusterOf, 2);

  REQUIRE(result.coarse.Size() == 2);
  REQUIRE(result.coarse.EdgeCount() == 1); // 0-1 and 2-3 collapse to self-loops, dropped
  REQUIRE(result.coarse.GetWeight(EdgeID(0)) == Catch::Approx(2.0)); // the 1-2 bridge
  REQUIRE(result.parentOf[0] == DenseNodeID(0));
  REQUIRE(result.parentOf[1] == DenseNodeID(0));
  REQUIRE(result.parentOf[2] == DenseNodeID(1));
  REQUIRE(result.parentOf[3] == DenseNodeID(1));
}

TEST_CASE("CoarsenGraph aggregates multiple fine edges onto the same coarse pair",
         "[layout][clustering][coarsen]") {
  // Two triangles sharing clustering: {0,1} -> 0, {2,3} -> 1, with two
  // cross edges that should sum into a single coarse edge.
  Graph g = MakeGraph(4);
  g.AddEdge(NodeID(0), NodeID(2), 1.0f);
  g.AddEdge(NodeID(1), NodeID(3), 4.0f);

  std::vector<uint32_t> clusterOf = {0, 0, 1, 1};
  CoarsenResult result = CoarsenGraph(g, clusterOf, 2);

  REQUIRE(result.coarse.EdgeCount() == 1);
  REQUIRE(result.coarse.GetWeight(EdgeID(0)) == Catch::Approx(5.0));
}
