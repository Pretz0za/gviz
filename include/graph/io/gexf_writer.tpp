#pragma once

#include "graph/io/gexf_writer.hpp"

template <GraphLike G> GexfWriter::GexfWriter(const G &g) {
  pugi::xml_node gexfXml = m_doc.append_child("gexf");
  gexfXml.append_attribute("xmlns:viz") = "http://www.gexf.net/1.2draft/viz";
  gexfXml.append_attribute("xmlns:gviz") = "http://gviz/1.0";
  m_graphXml = gexfXml.append_child("graph");
  m_graphXml.append_attribute("defaultedgetype") =
      g.IsDirected() ? "directed" : "undirected";

  pugi::xml_node nodesXml = m_graphXml.append_child("nodes");
  for (NodeID id : g.Nodes()) {
    pugi::xml_node nodeXml = nodesXml.append_child("node");
    nodeXml.append_attribute("id") = id.Raw();
    m_nodeXml.emplace(g.MapToDense(id).Raw(), nodeXml);
  }

  pugi::xml_node edgesXml = m_graphXml.append_child("edges");
  for (EdgeID id : g.Edges()) {
    EdgeComponent e = g.GetEdge(id);
    pugi::xml_node edgeXml = edgesXml.append_child("edge");
    edgeXml.append_attribute("id") = id.Raw();
    edgeXml.append_attribute("source") = e.from.Raw();
    edgeXml.append_attribute("target") = e.to.Raw();
    edgeXml.append_attribute("weight") = g.GetWeight(id);
    m_edgeXml.emplace(g.MapToDense(id).Raw(), edgeXml);
  }
}

template <typename Component, GraphLike G>
void GexfWriter::WriteNodeComponent(DecoratedGraph<G> &dg) {
  auto *pool = dg.nodeSpace.template GetPool<Component>();
  if (!pool)
    return;
  for (auto &[dense, nodeXml] : m_nodeXml) {
    if (dense >= pool->Size())
      continue;
    GexfNodeEncoder<Component>::Apply(nodeXml, *pool->Find(dense),
                                      dg.dimension);
  }
}

template <typename Component, GraphLike G>
void GexfWriter::WriteEdgeComponent(DecoratedGraph<G> &dg) {
  auto *pool = dg.edgeSpace.template GetPool<Component>();
  if (!pool)
    return;
  for (auto &[dense, edgeXml] : m_edgeXml) {
    if (dense >= pool->Size())
      continue;
    GexfEdgeEncoder<Component>::Apply(edgeXml, *pool->Find(dense));
  }
}

template <typename Resource, GraphLike G>
void GexfWriter::WriteResource(DecoratedGraph<G> &dg) {
  Resource *resource = dg.template GetResource<Resource>();
  if (!resource)
    return;
  GexfResourceEncoder<Resource>::Apply(m_graphXml, *resource);
}
