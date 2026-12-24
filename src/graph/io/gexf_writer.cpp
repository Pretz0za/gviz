#include "graph/io/gexf_writer.hpp"

#include <fstream>

void GexfWriter::Save(std::ostream &out) const { m_doc.save(out, "  "); }

void GexfWriter::Save(const std::filesystem::path &path) const {
  std::ofstream file(path);
  Save(file);
}
