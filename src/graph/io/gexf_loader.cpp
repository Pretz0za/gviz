#include "graph/io/gexf_loader.hpp"

#include "gexf_arena.hpp"
#include "gexf_decorators.hpp"
#include "gexf_stream_scanner.hpp"
#include "graph/community/types.hpp"
#include "graph/io/graph_builder.hpp"
#include "graph/types.hpp"
#include "layout/components/half_width.hpp"
#include "layout/components/position.hpp"
#include "layout/components/radius.hpp"
#include "render/components/color.hpp"
#include <fstream>
#include <pugixml.hpp>
#include <stdexcept>
#include <string>

namespace {

// Comfortably larger than one pugixml page (32 KiB, see pugiconfig.hpp) plus
// one element's text, so a single <node>/<edge> fragment practically never
// spills into the malloc fallback in gexf_arena.
constexpr size_t kArenaCapacity = 1 << 18;

Flags<Graph::GraphFlags> GexfGraphFlags(const pugi::xml_node &graphXml) {
  std::string edgeType = graphXml.attribute("defaultedgetype").as_string("undirected");
  if (edgeType == "directed")
    return Flags<Graph::GraphFlags>{Graph::GraphFlags::Directed};
  return Flags<Graph::GraphFlags>{};
}

pugi::xml_node ParseFragment(pugi::xml_document &doc, const std::string &text) {
  pugi::xml_parse_result parsed = doc.load_string(text.c_str());
  if (!parsed)
    throw std::runtime_error(std::string("failed to parse gexf element: ") +
                             parsed.description());
  return doc.first_child();
}

} // namespace

OwnedDecoratedGraph<Graph> LoadGexf(std::istream &input, uint8_t dimension) {
  gexf_arena::Install(kArenaCapacity);

  std::streampos fileStart = input.tellg();

  GexfStreamScanner headerScanner(input);
  Flags<Graph::GraphFlags> graphFlags;
  {
    pugi::xml_document graphDoc;
    graphFlags = GexfGraphFlags(
        ParseFragment(graphDoc, headerScanner.NextStartTag("<graph")));
  }
  GraphBuilder builder(graphFlags);
  gexf_arena::Reset();

  headerScanner.SkipTo("<nodes>");
  while (auto frag = headerScanner.NextElement("<node", "</nodes>")) {
    pugi::xml_document doc;
    pugi::xml_node nodeXml = ParseFragment(doc, *frag);
    builder.AddNode(nodeXml.attribute("id").as_string());
    gexf_arena::Reset();
  }

  headerScanner.SkipTo("<edges>");
  while (auto frag = headerScanner.NextElement("<edge", "</edges>")) {
    pugi::xml_document doc;
    pugi::xml_node edgeXml = ParseFragment(doc, *frag);
    NodeID from = builder.AddNode(edgeXml.attribute("source").as_string());
    NodeID to = builder.AddNode(edgeXml.attribute("target").as_string());
    float weight = edgeXml.attribute("weight").as_float(1.0f);
    builder.AddEdge(from, to, weight);
    gexf_arena::Reset();
  }

  auto owned = builder.Finish(dimension);

  // builder.Find() above resolved ids against the graph built in the pass
  // just above, so a second pass over the same bytes is all this needs --
  // EdgeIDs are assigned in AddEdge() call order (Graph::MapToSparse is the
  // identity map), so re-deriving them by position below lines up with pass
  // one without having to keep a vector of them around.
  input.clear();
  input.seekg(fileStart);

  GexfStreamScanner bodyScanner(input);
  bodyScanner.NextStartTag("<graph");

  bodyScanner.SkipTo("<nodes>");
  while (auto frag = bodyScanner.NextElement("<node", "</nodes>")) {
    pugi::xml_document doc;
    pugi::xml_node nodeXml = ParseFragment(doc, *frag);
    NodeID id = builder.Find(nodeXml.attribute("id").as_string());
    ApplyGexfNodeDecorators<ColorComponent, RadiusComponent, PositionComponent,
                           CommunityComponent>(nodeXml, id, owned.decorated);
    gexf_arena::Reset();
  }

  bodyScanner.SkipTo("<edges>");
  uint32_t edgeIndex = 0;
  while (auto frag = bodyScanner.NextElement("<edge", "</edges>")) {
    pugi::xml_document doc;
    pugi::xml_node edgeXml = ParseFragment(doc, *frag);
    ApplyGexfEdgeDecorators<ColorComponent, HalfWidthComponent>(
        edgeXml, EdgeID(edgeIndex++), owned.decorated);
    gexf_arena::Reset();
  }

  return owned;
}

OwnedDecoratedGraph<Graph> LoadGexf(const std::filesystem::path &path,
                                    uint8_t dimension) {
  std::ifstream file(path);
  if (!file)
    throw std::runtime_error("failed to open gexf file: " + path.string());
  return LoadGexf(file, dimension);
}
