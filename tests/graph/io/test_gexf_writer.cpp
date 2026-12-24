#include "catch_amalgamated.hpp"
#include "graph/community/types.hpp"
#include "graph/graph.hpp"
#include "graph/io/gexf_writer.hpp"
#include "layout/components/half_width.hpp"
#include "layout/components/position.hpp"
#include "layout/components/radius.hpp"
#include "render/components/color.hpp"
#include <sstream>

TEST_CASE("GexfWriter writes graph topology and weights", "[graph][io][gexf]") {
  Graph g(Flags<Graph::GraphFlags>{Graph::GraphFlags::Directed});
  NodeID a = g.AddNode();
  NodeID b = g.AddNode();
  g.AddEdge(a, b, 2.5f);

  GexfWriter writer(g);
  std::ostringstream out;
  writer.Save(out);

  pugi::xml_document doc;
  REQUIRE(doc.load_string(out.str().c_str()));

  pugi::xml_node graphXml = doc.child("gexf").child("graph");
  REQUIRE(std::string(graphXml.attribute("defaultedgetype").as_string()) == "directed");
  REQUIRE(std::distance(graphXml.child("nodes").children("node").begin(),
                       graphXml.child("nodes").children("node").end()) == 2);

  pugi::xml_node edgeXml = graphXml.child("edges").child("edge");
  REQUIRE(edgeXml.attribute("source").as_uint() == a.Raw());
  REQUIRE(edgeXml.attribute("target").as_uint() == b.Raw());
  REQUIRE(edgeXml.attribute("weight").as_double() == Catch::Approx(2.5));
}

TEST_CASE("GexfWriter writes node viz components", "[graph][io][gexf]") {
  Graph g;
  NodeID a = g.AddNode();
  DecoratedGraph<Graph> dg(g);
  dg.dimension = 3;

  auto *colors = dg.nodeSpace.SetPool<ColorComponent>();
  colors->Find(0)->color = (10u << 24) | (20u << 16) | (30u << 8) | 128u;

  auto *radii = dg.nodeSpace.SetPool<RadiusComponent>(MANUAL);
  radii->Find(0)->radius = 4.5;

  auto *positions = dg.nodeSpace.SetPool<PositionComponent>(3);
  positions->Find(0)->pos[0] = 1.0;
  positions->Find(0)->pos[1] = 2.0;
  positions->Find(0)->pos[2] = 3.0;

  GexfWriter writer(g);
  writer.WriteNodeComponent<ColorComponent>(dg);
  writer.WriteNodeComponent<RadiusComponent>(dg);
  writer.WriteNodeComponent<PositionComponent>(dg);

  std::ostringstream out;
  writer.Save(out);
  pugi::xml_document doc;
  REQUIRE(doc.load_string(out.str().c_str()));

  pugi::xml_node nodeXml = doc.child("gexf").child("graph").child("nodes").child("node");
  pugi::xml_node vizColor = nodeXml.child("viz:color");
  REQUIRE(vizColor.attribute("r").as_uint() == 10u);
  REQUIRE(vizColor.attribute("g").as_uint() == 20u);
  REQUIRE(vizColor.attribute("b").as_uint() == 30u);
  REQUIRE(vizColor.attribute("a").as_double() == Catch::Approx(128.0 / 255.0));

  REQUIRE(nodeXml.child("viz:size").attribute("value").as_double() == Catch::Approx(4.5));

  pugi::xml_node vizPos = nodeXml.child("viz:position");
  REQUIRE(vizPos.attribute("x").as_double() == Catch::Approx(1.0));
  REQUIRE(vizPos.attribute("y").as_double() == Catch::Approx(2.0));
  REQUIRE(vizPos.attribute("z").as_double() == Catch::Approx(3.0));
}

TEST_CASE("GexfWriter writes edge viz components", "[graph][io][gexf]") {
  Graph g;
  NodeID a = g.AddNode();
  NodeID b = g.AddNode();
  g.AddEdge(a, b);
  DecoratedGraph<Graph> dg(g);

  auto *colors = dg.edgeSpace.SetPool<ColorComponent>();
  colors->Find(0)->color = (1u << 24) | (2u << 16) | (3u << 8) | 255u;

  auto *halfWidths = dg.edgeSpace.SetPool<HalfWidthComponent>();
  halfWidths->Find(0)->halfWidth = 2.0;

  GexfWriter writer(g);
  writer.WriteEdgeComponent<ColorComponent>(dg);
  writer.WriteEdgeComponent<HalfWidthComponent>(dg);

  std::ostringstream out;
  writer.Save(out);
  pugi::xml_document doc;
  REQUIRE(doc.load_string(out.str().c_str()));

  pugi::xml_node edgeXml = doc.child("gexf").child("graph").child("edges").child("edge");
  pugi::xml_node vizColor = edgeXml.child("viz:color");
  REQUIRE(vizColor.attribute("r").as_uint() == 1u);
  REQUIRE(edgeXml.child("viz:thickness").attribute("value").as_double() == Catch::Approx(4.0));
}

TEST_CASE("GexfWriter skips components that were never set", "[graph][io][gexf]") {
  Graph g;
  g.AddNode();
  DecoratedGraph<Graph> dg(g);

  GexfWriter writer(g);
  writer.WriteNodeComponent<ColorComponent>(dg);
  writer.WriteNodeComponent<PositionComponent>(dg);

  std::ostringstream out;
  writer.Save(out);
  pugi::xml_document doc;
  REQUIRE(doc.load_string(out.str().c_str()));

  pugi::xml_node nodeXml = doc.child("gexf").child("graph").child("nodes").child("node");
  REQUIRE_FALSE(nodeXml.child("viz:color"));
  REQUIRE_FALSE(nodeXml.child("viz:position"));
}

TEST_CASE("GexfWriter writes resources at the graph level", "[graph][io][gexf]") {
  Graph g;
  g.AddNode();
  DecoratedGraph<Graph> dg(g);
  dg.SetResource<CommunityDetectionResource>(CommunityDetectionResource{3, true, 5});

  GexfWriter writer(g);
  writer.WriteResource<CommunityDetectionResource>(dg);

  std::ostringstream out;
  writer.Save(out);
  pugi::xml_document doc;
  REQUIRE(doc.load_string(out.str().c_str()));

  pugi::xml_node res = doc.child("gexf").child("graph").child("gviz:communityDetection");
  REQUIRE(res.attribute("levelCount").as_uint() == 3u);
  REQUIRE(res.attribute("converged").as_bool() == true);
  REQUIRE(res.attribute("communityCount").as_uint() == 5u);
}
