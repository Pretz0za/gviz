#include "gexf_stream_scanner.hpp"

#include <stdexcept>
#include <string_view>

bool GexfStreamScanner::Fill() {
  if (m_eof)
    return false;
  constexpr std::streamsize kChunkSize = 1 << 16;
  char chunk[kChunkSize];
  m_stream.read(chunk, kChunkSize);
  std::streamsize got = m_stream.gcount();
  if (got > 0)
    m_buffer.append(chunk, static_cast<size_t>(got));
  if (got < kChunkSize)
    m_eof = true;
  return got > 0;
}

size_t GexfStreamScanner::FindLiteral(const std::string &needle, size_t from) {
  while (true) {
    size_t pos = m_buffer.find(needle, from);
    if (pos != std::string::npos)
      return pos;
    if (!Fill())
      throw std::runtime_error("malformed gexf: expected \"" + needle + "\"");
  }
}

size_t GexfStreamScanner::FindUnquoted(char target, size_t from) {
  size_t i = from;
  char quote = '\0';
  while (true) {
    while (i < m_buffer.size()) {
      char c = m_buffer[i];
      if (quote != '\0') {
        if (c == quote)
          quote = '\0';
      } else if (c == '"' || c == '\'') {
        quote = c;
      } else if (c == target) {
        return i;
      }
      i++;
    }
    if (!Fill())
      throw std::runtime_error("malformed gexf: unexpected end of input");
  }
}

void GexfStreamScanner::Consume(size_t n) { m_buffer.erase(0, n); }

void GexfStreamScanner::SkipTo(const std::string &marker) {
  size_t pos = FindLiteral(marker, 0);
  Consume(pos + marker.size());
}

std::string GexfStreamScanner::NextStartTag(const std::string &tagOpen) {
  size_t pos = FindLiteral(tagOpen, 0);
  size_t tagEnd = FindUnquoted('>', pos + tagOpen.size());
  bool selfClosed = m_buffer[tagEnd - 1] == '/';
  std::string tag = m_buffer.substr(pos, tagEnd - pos + 1);
  if (!selfClosed)
    tag.insert(tag.size() - 1, " /");
  Consume(tagEnd + 1);
  return tag;
}

std::optional<std::string>
GexfStreamScanner::NextElement(const std::string &tagOpen,
                               const std::string &sectionClose) {
  while (true) {
    size_t openPos = m_buffer.find(tagOpen);
    bool haveOpen = openPos != std::string::npos;

    // closePos only changes the outcome below when it is < openPos, so once
    // tagOpen is found there is no need to scan the (potentially huge) rest
    // of the buffer for sectionClose -- bound the search to the prefix
    // before openPos, which any match affecting the outcome must start in.
    size_t closePos = haveOpen
        ? std::string_view(m_buffer).substr(0, openPos + sectionClose.size() - 1).find(sectionClose)
        : m_buffer.find(sectionClose);
    bool haveClose = closePos != std::string::npos;

    if (haveClose && (!haveOpen || closePos < openPos)) {
      Consume(closePos + sectionClose.size());
      return std::nullopt;
    }

    if (haveOpen) {
      size_t tagEnd = FindUnquoted('>', openPos + tagOpen.size());
      size_t elementEnd;
      if (m_buffer[tagEnd - 1] == '/') {
        elementEnd = tagEnd + 1;
      } else {
        std::string closeTag = "</" + tagOpen.substr(1) + ">";
        size_t closeTagPos = FindLiteral(closeTag, tagEnd + 1);
        elementEnd = closeTagPos + closeTag.size();
      }
      std::string element = m_buffer.substr(openPos, elementEnd - openPos);
      Consume(elementEnd);
      return element;
    }

    if (!Fill())
      throw std::runtime_error("malformed gexf: unexpected end of input");
  }
}
