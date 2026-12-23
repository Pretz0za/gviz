#include "graph/decorated_graph.hpp"
#include "graph/graph.hpp"
#include "layout/algorithms/reingold_tilford.hpp"
#include "render/renderer.hpp"
#include <cstdio>
#include <random>
#include <vector>

static Graph BuildRandomTree(size_t numVertices, unsigned int seed) {
  Graph g;
  std::mt19937 rng(seed);

  std::vector<NodeID> nodes;
  nodes.reserve(numVertices);
  nodes.push_back(g.AddNode());

  for (size_t i = 1; i < numVertices; i++) {
    std::uniform_int_distribution<size_t> dist(0, i - 1);
    NodeID parent = nodes[dist(rng)];
    NodeID child = g.AddNode();
    g.AddEdge(parent, child);
    nodes.push_back(child);
  }

  return g;
}

static Graph BuildAbandonedLMostReproTree() {
  Graph g;
  std::vector<NodeID> n;
  for (int i = 0; i < 20; i++) n.push_back(g.AddNode());

  int edges[][2] = {{0, 1},  {1, 2},  {2, 3},  {2, 4},   {4, 5},
                    {3, 6},  {4, 7},  {4, 8},  {6, 9},   {6, 10},
                    {10, 11}, {6, 12}, {6, 13}, {10, 14}, {8, 15},
                    {6, 16}, {12, 17}, {6, 18}, {12, 19}};
  for (auto &e : edges)
    g.AddEdge(n[e[0]], n[e[1]]);

  return g;
}

int main() {
  NodeID root{0};
  Graph g = BuildAbandonedLMostReproTree();

  ReingoldTilfordLayoutAlgorithm<Graph>::Configuration layoutConfig;
  ReingoldTilfordLayoutAlgorithm<Graph> layout(g, root, &layoutConfig);

  auto &dg = layout.Decorated();
  Renderer renderer(1280, 720, "gviz rtDemo", dg);
  renderer.SetLockToFit(true);
  renderer.SetNodeColor(0.95f, 0.55f, 0.15f, 1.0f);
  renderer.SetEdgeColor(0.3f, 0.55f, 0.85f, 0.55f);

#ifdef GVIZ_DEBUG_CHARTS
  renderer.DebugConfigs().Add("Reingold-Tilford", layoutConfig);
#endif

  printf("gviz rtDemo controls:\n");
  printf("  N - advance one step (PlaceNext)\n");
  printf("  A - place the rest of the tree instantly (PlaceAll)\n");

  while (renderer.Frame(dg)) {
    layout.Tick();

    if (renderer.KeyPressed('N'))
      layout.PlaceNext();

    if (renderer.KeyPressed('A'))
      layout.PlaceAll();
  }

  return 0;
}
