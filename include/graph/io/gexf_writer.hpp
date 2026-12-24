#pragma once

#include "concept/graphLike.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/io/gexf_encoders.hpp"
#include "graph/types.hpp"
#include <filesystem>
#include <ostream>
#include <pugixml.hpp>
#include <unordered_map>

class GexfWriter {
public:
  template <GraphLike G> explicit GexfWriter(const G &g);

  template <typename Component, GraphLike G>
  void WriteNodeComponent(DecoratedGraph<G> &dg);

  template <typename Component, GraphLike G>
  void WriteEdgeComponent(DecoratedGraph<G> &dg);

  template <typename Resource, GraphLike G>
  void WriteResource(DecoratedGraph<G> &dg);

  void Save(std::ostream &out) const;
  void Save(const std::filesystem::path &path) const;

private:
  pugi::xml_document m_doc;
  pugi::xml_node m_graphXml;
  std::unordered_map<uint32_t, pugi::xml_node> m_nodeXml;
  std::unordered_map<uint32_t, pugi::xml_node> m_edgeXml;
};

#include "graph/io/gexf_writer.tpp"
