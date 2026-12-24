#pragma once

#include <istream>
#include <optional>
#include <string>

// Pulls one top-level XML element's full text out of a stream at a time
// (e.g. one <node>...</node> or one self-closed <edge .../>), tracking only
// enough state (quote status, matching close tag) to find that element's
// boundary -- not a general XML parser. Lets gexf_loader.cpp hand each
// element to pugixml individually instead of parsing the whole document
// into one tree, so peak memory is bounded by one element, not by file
// size. Assumes the well-formed, flat shape gviz's own writer produces:
// no same-named nesting inside <node>/<edge>, no CDATA.
class GexfStreamScanner {
public:
  explicit GexfStreamScanner(std::istream &stream) : m_stream(stream) {}

  // Discards everything up through and including the first occurrence of
  // `marker` (e.g. "<nodes>"). Throws if the stream ends first.
  void SkipTo(const std::string &marker);

  // Finds the next occurrence of `tagOpen` (e.g. "<graph"), returning just
  // its opening tag's text, self-closed if it wasn't already (so the
  // caller can parse it standalone without needing to also locate a
  // matching close tag).
  std::string NextStartTag(const std::string &tagOpen);

  // Returns the next element starting with `tagOpen` (e.g. "<node"), full
  // text including a matching close tag if it has one, or std::nullopt if
  // `sectionClose` (e.g. "</nodes>") is reached first.
  std::optional<std::string> NextElement(const std::string &tagOpen,
                                         const std::string &sectionClose);

private:
  bool Fill();
  size_t FindLiteral(const std::string &needle, size_t from);
  size_t FindUnquoted(char target, size_t from);
  void Consume(size_t n);

  std::istream &m_stream;
  std::string m_buffer;
  bool m_eof = false;
};
