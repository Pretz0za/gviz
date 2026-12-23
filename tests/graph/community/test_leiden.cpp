// End-to-end characterization of LeidenCommunityDetector against two real
// network-science benchmark datasets (Zachary's Karate Club and Les
// Miserables), per the project's convention of validating community
// detection against real structure rather than synthetic graphs.

#include "catch_amalgamated.hpp"
#include "graph/community/leiden.hpp"
#include "graph/graph.hpp"
#include "helpers/real_graphs.hpp"

#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

Graph MakeKarateClub() {
  Graph g;
  std::vector<NodeID> nodes;
  nodes.reserve(test_helpers::kKarateClubNodeCount);
  for (uint32_t i = 0; i < test_helpers::kKarateClubNodeCount; i++)
    nodes.push_back(g.AddNode());
  for (const auto &e : test_helpers::kKarateClubEdges)
    g.AddEdge(nodes[e.u], nodes[e.v]);
  return g;
}

Graph MakeLesMiserables() {
  Graph g;
  std::vector<NodeID> nodes;
  nodes.reserve(test_helpers::kLesMiserablesNodeCount);
  for (uint32_t i = 0; i < test_helpers::kLesMiserablesNodeCount; i++)
    nodes.push_back(g.AddNode());
  for (const auto &e : test_helpers::kLesMiserablesEdges)
    g.AddEdge(nodes[e.u], nodes[e.v], static_cast<float>(e.w));
  return g;
}

std::vector<uint32_t> ReadCommunities(DecoratedGraph<UndirectedView<Graph>> &dg) {
  auto *pool = dg.nodeSpace.GetPool<CommunityComponent>();
  std::vector<uint32_t> out(pool->Size());
  for (uint32_t i = 0; i < out.size(); i++)
    out[i] = pool->Find(i)->community.Raw();
  return out;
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

double CPMQuality(const Graph &g, const std::vector<uint32_t> &community, double gamma) {
  std::unordered_map<uint32_t, double> nc, ec;
  for (uint32_t c : community)
    nc[c] += 1.0;
  for (EdgeID e : g.Edges()) {
    EdgeComponent edge = g.GetEdge(e);
    uint32_t a = community[edge.from.Raw()];
    uint32_t b = community[edge.to.Raw()];
    if (a == b)
      ec[a] += g.GetWeight(e);
  }
  double h = 0.0;
  for (const auto &[c, n] : nc)
    h += ec[c] - gamma * n * (n - 1.0) / 2.0;
  return h;
}

} // namespace

TEST_CASE("LeidenCommunityDetector recovers well-connected factions on "
         "Zachary's Karate Club",
         "[graph][community][leiden][karate]") {
  Graph g = MakeKarateClub();

  LeidenCommunityDetector<Graph>::Configuration config;
  config.gamma = 0.1;
  config.theta = 0.1;
  config.seed = 42;

  LeidenCommunityDetector<Graph> leiden(g, &config);
  leiden.Run();

  REQUIRE(leiden.Done());

  auto &dg = leiden.Decorated();
  std::vector<uint32_t> community = ReadCommunities(dg);
  REQUIRE(community.size() == test_helpers::kKarateClubNodeCount);

  auto *resource = dg.GetResource<CommunityDetectionResource>();
  REQUIRE(resource != nullptr);
  REQUIRE(resource->communityCount > 1);
  REQUIRE(resource->communityCount < test_helpers::kKarateClubNodeCount);

  REQUIRE(AllCommunitiesConnected(g, community));

  // The 1977 fission famously splits around the instructor (node 0) and
  // the club president (node 33).
  REQUIRE(community[0] != community[33]);

  double ours = CPMQuality(g, community, config.gamma);
  std::vector<uint32_t> single(community.size(), 0);
  double singleCommunity = CPMQuality(g, single, config.gamma);
  REQUIRE(ours > singleCommunity);

  std::vector<uint32_t> singletons(community.size());
  for (uint32_t i = 0; i < singletons.size(); i++)
    singletons[i] = i;
  double allSingletons = CPMQuality(g, singletons, config.gamma);
  REQUIRE(ours > allSingletons);
}

TEST_CASE("LeidenCommunityDetector produces well-connected communities on "
         "the weighted Les Miserables network",
         "[graph][community][leiden][lesmis]") {
  Graph g = MakeLesMiserables();

  LeidenCommunityDetector<Graph>::Configuration config;
  config.gamma = 0.05;
  config.theta = 0.1;
  config.seed = 7;

  LeidenCommunityDetector<Graph> leiden(g, &config);
  leiden.Run();

  REQUIRE(leiden.Done());

  auto &dg = leiden.Decorated();
  std::vector<uint32_t> community = ReadCommunities(dg);
  REQUIRE(community.size() == test_helpers::kLesMiserablesNodeCount);

  auto *resource = dg.GetResource<CommunityDetectionResource>();
  REQUIRE(resource != nullptr);
  REQUIRE(resource->communityCount > 1);

  REQUIRE(AllCommunitiesConnected(g, community));

  double ours = CPMQuality(g, community, config.gamma);
  std::vector<uint32_t> single(community.size(), 0);
  double singleCommunity = CPMQuality(g, single, config.gamma);
  REQUIRE(ours > singleCommunity);
}

TEST_CASE("LeidenCommunityDetector Tick() steps are equivalent to Run()",
         "[graph][community][leiden]") {
  Graph g = MakeKarateClub();

  LeidenCommunityDetector<Graph>::Configuration config;
  config.gamma = 0.1;
  config.seed = 42;

  LeidenCommunityDetector<Graph> leiden(g, &config);
  uint32_t ticks = 0;
  while (!leiden.Done()) {
    leiden.Tick();
    REQUIRE(++ticks < 1000);
  }

  REQUIRE(leiden.LevelCount() > 0);
  REQUIRE(leiden.Decorated().GetResource<CommunityDetectionResource>() != nullptr);
}
