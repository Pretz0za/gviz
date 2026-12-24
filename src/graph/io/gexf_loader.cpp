#include "graph/io/gexf_loader.hpp"

#include "graph/io/graph_builder.hpp"
#include "graph/types.hpp"
#include "layout/components/half_width.hpp"
#include "layout/components/position.hpp"
#include "layout/components/radius.hpp"
#include "render/components/color.hpp"
#include "gexf_decorators.hpp"
#include <fstream>
#include <pugixml.hpp>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

Flags<Graph::GraphFlags> GexfGraphFlags(const pugi::xml_node &graphXml) {
  std::string edgeType = graphXml.attribute("defaultedgetype").as_string("undirected");
  if (edgeType == "directed")
    return Flags<Graph::GraphFlags>{Graph::GraphFlags::Directed};
  return Flags<Graph::GraphFlags>{};
}

} // namespace

OwnedDecoratedGraph<Graph> LoadGexf(std::istream &input, uint8_t dimension) {
  pugi::xml_document doc;
  pugi::xml_parse_result parsed = doc.load(input);
  if (!parsed)
    throw std::runtime_error(std::string("failed to parse gexf: ") +
                             parsed.description());

  pugi::xml_node graphXml = doc.child("gexf").child("graph");
  if (!graphXml)
    throw std::runtime_error("gexf file has no <graph> element");

  GraphBuilder builder(GexfGraphFlags(graphXml));

  pugi::xml_node nodesXml = graphXml.child("nodes");
  for (pugi::xml_node nodeXml : nodesXml.children("node"))
    builder.AddNode(nodeXml.attribute("id").as_string());

  pugi::xml_node edgesXml = graphXml.child("edges");
  std::vector<EdgeID> edgeIds;
  for (pugi::xml_node edgeXml : edgesXml.children("edge")) {
    NodeID from = builder.AddNode(edgeXml.attribute("source").as_string());
    NodeID to = builder.AddNode(edgeXml.attribute("target").as_string());
    float weight = edgeXml.attribute("weight").as_float(1.0f);
    edgeIds.push_back(builder.AddEdge(from, to, weight));
  }

  auto owned = builder.Finish(dimension);

  for (pugi::xml_node nodeXml : nodesXml.children("node")) {
    NodeID id = builder.Find(nodeXml.attribute("id").as_string());
    ApplyGexfNodeDecorators<ColorComponent, RadiusComponent, PositionComponent>(
        nodeXml, id, owned.decorated);
  }

  size_t edgeIndex = 0;
  for (pugi::xml_node edgeXml : edgesXml.children("edge"))
    ApplyGexfEdgeDecorators<ColorComponent, HalfWidthComponent>(
        edgeXml, edgeIds[edgeIndex++], owned.decorated);

  return owned;
}

OwnedDecoratedGraph<Graph> LoadGexf(const std::filesystem::path &path,
                                    uint8_t dimension) {
  std::ifstream file(path);
  if (!file)
    throw std::runtime_error("failed to open gexf file: " + path.string());
  return LoadGexf(file, dimension);
}
