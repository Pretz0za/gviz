#include "catch_amalgamated.hpp"
#include "graph/community/types.hpp"
#include "graph/io/gexf_loader.hpp"
#include "layout/components/half_width.hpp"
#include "layout/components/position.hpp"
#include "layout/components/radius.hpp"
#include "render/components/color.hpp"
#include <sstream>

namespace {

constexpr const char *kBasicGexf = R"(<?xml version="1.0" encoding="UTF-8"?>
<gexf xmlns:viz="http://www.gexf.net/1.3/viz" version="1.3">
  <graph defaultedgetype="directed">
    <nodes>
      <node id="a" label="A">
        <viz:color r="10" g="20" b="30" a="0.5"/>
        <viz:size value="4.5"/>
        <viz:position x="1.0" y="2.0" z="3.0"/>
      </node>
      <node id="b" label="B"/>
    </nodes>
    <edges>
      <edge id="0" source="a" target="b" weight="2.5">
        <viz:color r="1" g="2" b="3" a="1.0"/>
        <viz:thickness value="4.0"/>
      </edge>
    </edges>
  </graph>
</gexf>
)";

} // namespace

TEST_CASE("LoadGexf builds the graph topology", "[graph][io][gexf]") {
  std::istringstream input(kBasicGexf);
  auto owned = LoadGexf(input);

  REQUIRE(owned.graph.Size() == 2);
  REQUIRE(owned.graph.EdgeCount() == 1);
  REQUIRE(owned.graph.IsDirected());
  REQUIRE(owned.graph.GetWeight(EdgeID(0)) == Catch::Approx(2.5));
}

TEST_CASE("LoadGexf applies node viz decorations", "[graph][io][gexf]") {
  std::istringstream input(kBasicGexf);
  auto owned = LoadGexf(input, 3);

  auto *colors = owned.decorated.nodeSpace.GetPool<ColorComponent>();
  REQUIRE(colors != nullptr);
  REQUIRE(colors->Find(0)->color == ((10u << 24) | (20u << 16) | (30u << 8) | 128u));

  auto *radii = owned.decorated.nodeSpace.GetPool<RadiusComponent>();
  REQUIRE(radii != nullptr);
  REQUIRE(radii->Find(0)->radius == Catch::Approx(4.5));

  auto *positions = owned.decorated.nodeSpace.GetPool<PositionComponent>();
  REQUIRE(positions != nullptr);
  REQUIRE(positions->Find(0)->pos[0] == Catch::Approx(1.0));
  REQUIRE(positions->Find(0)->pos[1] == Catch::Approx(2.0));
  REQUIRE(positions->Find(0)->pos[2] == Catch::Approx(3.0));
}

TEST_CASE("LoadGexf applies edge viz decorations", "[graph][io][gexf]") {
  std::istringstream input(kBasicGexf);
  auto owned = LoadGexf(input);

  auto *colors = owned.decorated.edgeSpace.GetPool<ColorComponent>();
  REQUIRE(colors != nullptr);
  REQUIRE(colors->Find(0)->color == ((1u << 24) | (2u << 16) | (3u << 8) | 255u));

  auto *halfWidths = owned.decorated.edgeSpace.GetPool<HalfWidthComponent>();
  REQUIRE(halfWidths != nullptr);
  REQUIRE(halfWidths->Find(0)->halfWidth == Catch::Approx(2.0));
}

TEST_CASE("LoadGexf applies node community decorations", "[graph][io][gexf]") {
  constexpr const char *kCommunityGexf = R"(<?xml version="1.0"?>
<gexf xmlns:gviz="http://gviz/1.0"><graph defaultedgetype="undirected">
  <nodes>
    <node id="a"><gviz:community id="5"/></node>
    <node id="b"/>
  </nodes>
  <edges><edge id="0" source="a" target="b"/></edges>
</graph></gexf>
)";
  std::istringstream input(kCommunityGexf);
  auto owned = LoadGexf(input);

  auto *communities = owned.decorated.nodeSpace.GetPool<CommunityComponent>();
  REQUIRE(communities != nullptr);
  REQUIRE(communities->Find(0)->community.Raw() == 5u);
  REQUIRE_FALSE(communities->Find(1)->community.IsValid());
}

TEST_CASE("LoadGexf leaves undecorated components absent", "[graph][io][gexf]") {
  constexpr const char *kPlain = R"(<?xml version="1.0"?>
<gexf><graph defaultedgetype="undirected">
  <nodes><node id="a"/><node id="b"/></nodes>
  <edges><edge id="0" source="a" target="b"/></edges>
</graph></gexf>
)";
  std::istringstream input(kPlain);
  auto owned = LoadGexf(input);

  REQUIRE_FALSE(owned.graph.IsDirected());
  REQUIRE(owned.decorated.nodeSpace.GetPool<ColorComponent>() == nullptr);
  REQUIRE(owned.decorated.nodeSpace.GetPool<PositionComponent>() == nullptr);
  REQUIRE(owned.decorated.nodeSpace.GetPool<RadiusComponent>() == nullptr);
  REQUIRE(owned.graph.GetWeight(EdgeID(0)) == Catch::Approx(1.0));
}
