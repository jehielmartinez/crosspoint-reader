#include "HymnalData.h"

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace hymnal {
namespace {
constexpr const char* LAST_HYMN_PATH = "/.crosspoint/hymnal.txt";
constexpr uint16_t INDEX_VERSION = 1;
constexpr size_t HEADER_BYTES = 8;
constexpr size_t ENTRY_BYTES = 10;
constexpr uint32_t MAX_RECORD_BYTES = 16 * 1024;

uint16_t readU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t readU32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

// Second byte of a two-byte UTF-8 sequence starting with 0xC3 (U+00C0-U+00FF).
char foldLatin1(const uint8_t second) {
  const uint8_t cp = static_cast<uint8_t>(second + 0x40);  // 0xC0-0xFF
  const uint8_t lower = (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) ? static_cast<uint8_t>(cp + 0x20) : cp;
  if (lower >= 0xE0 && lower <= 0xE5) return 'a';
  if (lower == 0xE7) return 'c';
  if (lower >= 0xE8 && lower <= 0xEB) return 'e';
  if (lower >= 0xEC && lower <= 0xEF) return 'i';
  if (lower == 0xF1) return 'n';
  if (lower >= 0xF2 && lower <= 0xF6) return 'o';
  if (lower >= 0xF9 && lower <= 0xFC) return 'u';
  if (lower == 0xFD || lower == 0xFF) return 'y';
  return ' ';
}
}  // namespace

bool Index::load() {
  entries.clear();
  HalFile file;
  if (!Storage.openFileForRead("HYMN", INDEX_PATH, file)) return false;

  uint8_t header[HEADER_BYTES];
  if (file.read(header, sizeof(header)) != static_cast<int>(sizeof(header)) || memcmp(header, "HYMI", 4) != 0 ||
      readU16(header + 4) != INDEX_VERSION) {
    LOG_ERR("HYMN", "Bad index header in %s", INDEX_PATH);
    return false;
  }

  const uint16_t count = readU16(header + 6);
  entries.reserve(count);
  uint8_t raw[ENTRY_BYTES];
  for (uint16_t i = 0; i < count; i++) {
    if (file.read(raw, sizeof(raw)) != static_cast<int>(sizeof(raw))) {
      LOG_ERR("HYMN", "Index truncated at entry %u", i);
      entries.clear();
      return false;
    }
    entries.push_back({readU16(raw), readU32(raw + 2), readU32(raw + 6)});
  }
  LOG_INF("HYMN", "Index: %u hymns (%d-%d)", count, firstNumber(), lastNumber());
  return !entries.empty();
}

const Index::Entry* Index::find(const int number) const {
  const auto it = std::lower_bound(entries.begin(), entries.end(), number,
                                   [](const Entry& entry, const int n) { return entry.number < n; });
  return (it != entries.end() && it->number == number) ? &*it : nullptr;
}

bool Index::loadHymn(const int number, Hymn& out) const {
  const Entry* entry = find(number);
  if (!entry || entry->length == 0 || entry->length > MAX_RECORD_BYTES) return false;

  HalFile file;
  if (!Storage.openFileForRead("HYMN", DATA_PATH, file) || !file.seek(entry->offset)) return false;
  std::string text(entry->length, '\0');
  if (file.read(text.data(), entry->length) != static_cast<int>(entry->length)) {
    LOG_ERR("HYMN", "Short read for hymn %d", number);
    return false;
  }
  return parseHymn(text, out);
}

void Index::readTitle(const int number, char* buffer, const size_t size) const {
  if (size == 0) return;
  buffer[0] = '\0';
  const Entry* entry = find(number);
  HalFile file;
  if (!entry || !Storage.openFileForRead("HYMN", DATA_PATH, file) || !file.seek(entry->offset)) return;

  // First line is "H|<number>|<title>".
  char line[160];
  const size_t want = std::min<size_t>(sizeof(line) - 1, entry->length);
  const int got = file.read(line, want);
  if (got <= 0) return;
  line[got] = '\0';
  char* newline = strchr(line, '\n');
  if (newline) *newline = '\0';
  const char* title = strchr(line + 2, '|');
  if (strncmp(line, "H|", 2) != 0 || !title) return;
  snprintf(buffer, size, "%s", title + 1);
}

bool readFile(const char* path, const size_t cap, std::string& out) {
  HalFile file;
  if (!Storage.openFileForRead("HYMN", path, file)) return false;
  const size_t size = file.fileSize();
  if (size == 0 || size > cap) {
    LOG_ERR("HYMN", "%s: unexpected size %u", path, static_cast<unsigned>(size));
    return false;
  }
  out.assign(size, '\0');
  return file.read(out.data(), size) == static_cast<int>(size);
}

bool parseHymn(const std::string& text, Hymn& out) {
  out = Hymn{};
  std::string orderSpec;
  Section* current = nullptr;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(start, end - start);
    start = end + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();

    if (line.rfind("H|", 0) == 0) {
      const size_t bar = line.find('|', 2);
      out.number = atoi(line.c_str() + 2);
      out.title = bar == std::string::npos ? "" : line.substr(bar + 1);
    } else if (line.rfind("O|", 0) == 0) {
      orderSpec = line.substr(2);
    } else if (line.rfind("I|", 0) == 0) {
      const size_t bar = line.find('|', 2);
      if (bar != std::string::npos) out.info.emplace_back(line.substr(2, bar - 2), line.substr(bar + 1));
    } else if (line.rfind("S|", 0) == 0) {
      const size_t bar = line.find('|', 2);
      out.sections.emplace_back();
      current = &out.sections.back();
      current->id = line.substr(2, bar == std::string::npos ? std::string::npos : bar - 2);
      current->chorus = bar != std::string::npos && line.compare(bar + 1, std::string::npos, "chorus") == 0;
    } else if (current && !line.empty()) {
      current->lyrics.push_back(std::move(line));
    }
  }
  if (out.sections.empty()) return false;

  size_t tokenStart = 0;
  while (tokenStart < orderSpec.size()) {
    size_t tokenEnd = orderSpec.find(' ', tokenStart);
    if (tokenEnd == std::string::npos) tokenEnd = orderSpec.size();
    for (size_t i = 0; i < out.sections.size(); i++) {
      if (out.sections[i].id.compare(0, std::string::npos, orderSpec, tokenStart, tokenEnd - tokenStart) == 0) {
        out.order.push_back(static_cast<uint8_t>(i));
        break;
      }
    }
    tokenStart = tokenEnd + 1;
  }
  if (out.order.empty()) {
    for (size_t i = 0; i < out.sections.size(); i++) out.order.push_back(static_cast<uint8_t>(i));
  }
  return true;
}

void fold(const char* utf8, std::string& out) {
  out.clear();
  const auto* p = reinterpret_cast<const uint8_t*>(utf8);
  bool pendingSpace = false;
  while (*p) {
    char c = ' ';
    if (*p < 0x80) {
      c = static_cast<char>(isalnum(*p) ? tolower(*p) : ' ');
      p++;
    } else if (*p == 0xC3 && p[1]) {
      c = foldLatin1(p[1]);
      p += 2;
    } else {
      p++;
      while ((*p & 0xC0) == 0x80) p++;  // skip the rest of other characters
    }
    if (c == ' ') {
      pendingSpace = !out.empty();
      continue;
    }
    if (pendingSpace) out.push_back(' ');
    pendingSpace = false;
    out.push_back(c);
  }
}

int loadLastHymn() {
  char buffer[12] = {};
  if (Storage.readFileToBuffer(LAST_HYMN_PATH, buffer, sizeof(buffer)) == 0) return 0;
  return atoi(buffer);
}

void saveLastHymn(const int number) {
  char buffer[12];
  snprintf(buffer, sizeof(buffer), "%d", number);
  Storage.writeFile(LAST_HYMN_PATH, String(buffer));
}

}  // namespace hymnal
