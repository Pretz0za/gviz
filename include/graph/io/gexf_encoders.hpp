#pragma once

#include "graph/community/types.hpp"
#include "graph/types.hpp"
#include "layout/components/half_width.hpp"
#include "layout/components/position.hpp"
#include "layout/components/radius.hpp"
#include "render/components/color.hpp"
#include <cstdint>
#include <pugixml.hpp>

template <typename Component> struct GexfNodeEncoder {
  static void Apply(pugi::xml_node &, const Component &, uint8_t) {}
};

template <typename Component> struct GexfEdgeEncoder {
  static void Apply(pugi::xml_node &, const Component &) {}
};

template <typename Resource> struct GexfResourceEncoder {
  static void Apply(pugi::xml_node &, const Resource &) {}
};

inline void GexfWriteVizColor(pugi::xml_node &xml, uint32_t color) {
  pugi::xml_node viz = xml.append_child("viz:color");
  viz.append_attribute("r") = (color >> 24) & 0xFFu;
  viz.append_attribute("g") = (color >> 16) & 0xFFu;
  viz.append_attribute("b") = (color >> 8) & 0xFFu;
  viz.append_attribute("a") = ((color & 0xFFu) / 255.0);
}

template <> struct GexfNodeEncoder<ColorComponent> {
  static void Apply(pugi::xml_node &nodeXml, const ColorComponent &c, uint8_t) {
    GexfWriteVizColor(nodeXml, c.color);
  }
};

template <> struct GexfEdgeEncoder<ColorComponent> {
  static void Apply(pugi::xml_node &edgeXml, const ColorComponent &c) {
    GexfWriteVizColor(edgeXml, c.color);
  }
};

template <> struct GexfNodeEncoder<RadiusComponent> {
  static void Apply(pugi::xml_node &nodeXml, const RadiusComponent &r, uint8_t) {
    nodeXml.append_child("viz:size").append_attribute("value") = r.radius;
  }
};

template <> struct GexfEdgeEncoder<HalfWidthComponent> {
  static void Apply(pugi::xml_node &edgeXml, const HalfWidthComponent &h) {
    edgeXml.append_child("viz:thickness").append_attribute("value") =
        h.halfWidth * 2.0;
  }
};

template <> struct GexfNodeEncoder<PositionComponent> {
  static void Apply(pugi::xml_node &nodeXml, const PositionComponent &p,
                     uint8_t dimension) {
    pugi::xml_node viz = nodeXml.append_child("viz:position");
    viz.append_attribute("x") = p.pos[0];
    if (dimension > 1)
      viz.append_attribute("y") = p.pos[1];
    if (dimension > 2)
      viz.append_attribute("z") = p.pos[2];
  }
};

template <> struct GexfNodeEncoder<CommunityComponent> {
  static void Apply(pugi::xml_node &nodeXml, const CommunityComponent &c,
                     uint8_t) {
    nodeXml.append_child("gviz:community").append_attribute("id") =
        c.community.Raw();
  }
};

template <> struct GexfResourceEncoder<CommunityDetectionResource> {
  static void Apply(pugi::xml_node &graphXml,
                     const CommunityDetectionResource &r) {
    pugi::xml_node xml = graphXml.append_child("gviz:communityDetection");
    xml.append_attribute("levelCount") = r.levelCount;
    xml.append_attribute("converged") = r.converged;
    xml.append_attribute("communityCount") = r.communityCount;
  }
};
