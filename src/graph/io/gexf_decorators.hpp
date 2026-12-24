#pragma once

#include "graph/community/types.hpp"
#include "graph/decorated_graph.hpp"
#include "graph/graph.hpp"
#include "graph/types.hpp"
#include "layout/components/half_width.hpp"
#include "layout/components/position.hpp"
#include "layout/components/radius.hpp"
#include "render/components/color.hpp"
#include <algorithm>
#include <cstdint>
#include <pugixml.hpp>

// A component type opts into gexf support by specializing GexfNodeDecorator
// and/or GexfEdgeDecorator<T>::Apply; the primary templates are a no-op, so
// a loader can unconditionally try every component it knows about and only
// the ones with a specialization actually do anything.

template <typename Component> struct GexfNodeDecorator {
  static void Apply(const pugi::xml_node &, NodeID, DecoratedGraph<Graph> &) {}
};

template <typename Component> struct GexfEdgeDecorator {
  static void Apply(const pugi::xml_node &, EdgeID, DecoratedGraph<Graph> &) {}
};

inline uint32_t GexfParseVizColor(const pugi::xml_node &viz) {
  uint32_t r = viz.attribute("r").as_uint(255);
  uint32_t g = viz.attribute("g").as_uint(255);
  uint32_t b = viz.attribute("b").as_uint(255);
  double a = std::clamp(viz.attribute("a").as_double(1.0), 0.0, 1.0);
  return (r << 24) | (g << 16) | (b << 8) |
         static_cast<uint32_t>(a * 255.0 + 0.5);
}

template <> struct GexfNodeDecorator<ColorComponent> {
  static void Apply(const pugi::xml_node &nodeXml, NodeID id,
                     DecoratedGraph<Graph> &dg) {
    pugi::xml_node viz = nodeXml.child("viz:color");
    if (!viz)
      return;
    auto *pool = dg.nodeSpace.GetPool<ColorComponent>();
    if (!pool)
      pool = dg.nodeSpace.SetPool<ColorComponent>();
    pool->Find(id.Raw())->color = GexfParseVizColor(viz);
  }
};

template <> struct GexfEdgeDecorator<ColorComponent> {
  static void Apply(const pugi::xml_node &edgeXml, EdgeID id,
                     DecoratedGraph<Graph> &dg) {
    pugi::xml_node viz = edgeXml.child("viz:color");
    if (!viz)
      return;
    auto *pool = dg.edgeSpace.GetPool<ColorComponent>();
    if (!pool)
      pool = dg.edgeSpace.SetPool<ColorComponent>();
    pool->Find(id.Raw())->color = GexfParseVizColor(viz);
  }
};

template <> struct GexfNodeDecorator<RadiusComponent> {
  static void Apply(const pugi::xml_node &nodeXml, NodeID id,
                     DecoratedGraph<Graph> &dg) {
    pugi::xml_node viz = nodeXml.child("viz:size");
    if (!viz)
      return;
    auto *pool = dg.nodeSpace.GetPool<RadiusComponent>();
    if (!pool)
      pool = dg.nodeSpace.SetPool<RadiusComponent>();
    pool->Find(id.Raw())->radius = viz.attribute("value").as_double(DEFAULT_RADIUS);
  }
};

template <> struct GexfEdgeDecorator<HalfWidthComponent> {
  static void Apply(const pugi::xml_node &edgeXml, EdgeID id,
                     DecoratedGraph<Graph> &dg) {
    pugi::xml_node viz = edgeXml.child("viz:thickness");
    if (!viz)
      return;
    auto *pool = dg.edgeSpace.GetPool<HalfWidthComponent>();
    if (!pool)
      pool = dg.edgeSpace.SetPool<HalfWidthComponent>();
    double thickness = viz.attribute("value").as_double(2.0 * DEFAULT_HALF_WIDTH);
    pool->Find(id.Raw())->halfWidth = thickness / 2.0;
  }
};

template <> struct GexfNodeDecorator<PositionComponent> {
  static void Apply(const pugi::xml_node &nodeXml, NodeID id,
                     DecoratedGraph<Graph> &dg) {
    pugi::xml_node viz = nodeXml.child("viz:position");
    if (!viz)
      return;
    auto *pool = dg.nodeSpace.GetPool<PositionComponent>();
    if (!pool)
      pool = dg.nodeSpace.SetPool<PositionComponent>(dg.dimension);
    auto *pos = pool->Find(id.Raw());
    pos->pos[0] = viz.attribute("x").as_double(0.0);
    if (dg.dimension > 1)
      pos->pos[1] = viz.attribute("y").as_double(0.0);
    if (dg.dimension > 2)
      pos->pos[2] = viz.attribute("z").as_double(0.0);
  }
};

template <> struct GexfNodeDecorator<CommunityComponent> {
  static void Apply(const pugi::xml_node &nodeXml, NodeID id,
                     DecoratedGraph<Graph> &dg) {
    pugi::xml_node community = nodeXml.child("gviz:community");
    if (!community)
      return;
    auto *pool = dg.nodeSpace.GetPool<CommunityComponent>();
    if (!pool)
      pool = dg.nodeSpace.SetPool<CommunityComponent>();
    pool->Find(id.Raw())->community =
        CommunityID(community.attribute("id").as_uint());
  }
};

template <typename... Components>
void ApplyGexfNodeDecorators(const pugi::xml_node &nodeXml, NodeID id,
                             DecoratedGraph<Graph> &dg) {
  (GexfNodeDecorator<Components>::Apply(nodeXml, id, dg), ...);
}

template <typename... Components>
void ApplyGexfEdgeDecorators(const pugi::xml_node &edgeXml, EdgeID id,
                             DecoratedGraph<Graph> &dg) {
  (GexfEdgeDecorator<Components>::Apply(edgeXml, id, dg), ...);
}
