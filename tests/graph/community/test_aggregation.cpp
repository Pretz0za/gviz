// AggregationSystem contracts a graph by an explicit CommunityComponent
// partition. Verified here against a tiny, hand-checkable 4-node graph
// rather than a real dataset, per the project's test-fixture conventions.

#include "catch_amalgamated.hpp"
#include "graph/community/aggregation.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/graph.hpp"

#include <map>
#include <utility>

namespace {

struct FixedPartitionFixture {
  Graph graph;
  DecoratedGraph<Graph> dg;
  DenseComponentPool<CommunityComponent> *community;

  static Graph BuildGraph() {
    Graph g;
    NodeID n0 = g.AddNode();
    NodeID n1 = g.AddNode();
    NodeID n2 = g.AddNode();
    NodeID n3 = g.AddNode();

    g.AddEdge(n0, n1, 2.0f);
    g.AddEdge(n2, n3, 3.0f);
    g.AddEdge(n1, n2, 1.0f);
    g.AddEdge(n0, n3, 0.5f);
    return g;
  }

  FixedPartitionFixture() : graph(BuildGraph()), dg(graph) {
    community = dg.nodeSpace.SetPool<CommunityComponent>();
    dg.nodeSpace.SetPool<NodeSizeComponent>();

    community->Find(0)->community = CommunityID(100);
    community->Find(1)->community = CommunityID(100);
    community->Find(2)->community = CommunityID(200);
    community->Find(3)->community = CommunityID(200);
  }
};

} // namespace

TEST_CASE("AggregationSystem contracts nodes sharing a community into one "
         "aggregate node",
         "[graph][community][aggregation]") {
  FixedPartitionFixture fx;
  AggregationSystem<Graph> aggregation(fx.dg);
  auto result = aggregation.Build();

  REQUIRE(result.graph.Size() == 2);

  uint32_t a = result.nodeToAggregate[0].Raw();
  uint32_t b = result.nodeToAggregate[2].Raw();
  REQUIRE(result.nodeToAggregate[1].Raw() == a);
  REQUIRE(result.nodeToAggregate[3].Raw() == b);
  REQUIRE(a != b);

  REQUIRE(result.aggregateSizes[a] == Catch::Approx(2.0));
  REQUIRE(result.aggregateSizes[b] == Catch::Approx(2.0));

  double selfA = 0.0, selfB = 0.0, cross = 0.0;
  for (EdgeID e : result.graph.Edges()) {
    EdgeComponent ec = result.graph.GetEdge(e);
    uint32_t from = ec.from.Raw(), to = ec.to.Raw();
    double w = result.graph.GetWeight(e);
    if (from == to) {
      if (from == a)
        selfA += w;
      else
        selfB += w;
    } else {
      cross += w;
    }
  }

  REQUIRE(selfA == Catch::Approx(2.0));
  REQUIRE(selfB == Catch::Approx(3.0));
  REQUIRE(cross == Catch::Approx(1.5));
}

TEST_CASE("AggregationSystem produces no self-loop for a singleton community",
         "[graph][community][aggregation]") {
  Graph graph;
  NodeID n0 = graph.AddNode();
  NodeID n1 = graph.AddNode();
  graph.AddEdge(n0, n1, 5.0f);

  DecoratedGraph<Graph> dg(graph);
  auto *community = dg.nodeSpace.SetPool<CommunityComponent>();
  dg.nodeSpace.SetPool<NodeSizeComponent>();
  community->Find(0)->community = CommunityID(0);
  community->Find(1)->community = CommunityID(1);

  AggregationSystem<Graph> aggregation(dg);
  auto result = aggregation.Build();

  REQUIRE(result.graph.Size() == 2);
  for (EdgeID e : result.graph.Edges()) {
    EdgeComponent ec = result.graph.GetEdge(e);
    REQUIRE(ec.from != ec.to);
    REQUIRE(result.graph.GetWeight(e) == Catch::Approx(5.0));
  }
}
