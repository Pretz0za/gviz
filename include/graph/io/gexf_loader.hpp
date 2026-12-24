#pragma once

#include "graph/graph.hpp"
#include "graph/owned_decorated_graph.hpp"
#include <filesystem>
#include <istream>

// Streams the input rather than parsing it into one in-memory document, so
// peak memory stays bounded regardless of file size -- this requires `input`
// to support seekg()/tellg() (true for std::ifstream and std::istringstream,
// gexf_loader.cpp's only two callers), since node/edge decorations are
// applied in a second pass over the same bytes.
OwnedDecoratedGraph<Graph> LoadGexf(std::istream &input, uint8_t dimension = 2);
OwnedDecoratedGraph<Graph> LoadGexf(const std::filesystem::path &path,
                                    uint8_t dimension = 2);
