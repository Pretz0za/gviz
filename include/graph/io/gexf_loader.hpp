#pragma once

#include "graph/graph.hpp"
#include "graph/owned_decorated_graph.hpp"
#include <filesystem>
#include <istream>

OwnedDecoratedGraph<Graph> LoadGexf(std::istream &input, uint8_t dimension = 2);
OwnedDecoratedGraph<Graph> LoadGexf(const std::filesystem::path &path,
                                    uint8_t dimension = 2);
