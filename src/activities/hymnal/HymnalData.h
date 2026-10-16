#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// SD-card hymnal written by tools/hymns/build.py:
//   /himnario/hymns.idx   "HYMI" u16 version u16 count, then {u16 number, u32 offset, u32 length}
//   /himnario/hymns.dat   text records (H|, O|, I|, S| lines) at those offsets
//   /himnario/titles.txt  "<folded title>|<number>|<title>" per line, sorted by folded title
namespace hymnal {

constexpr const char* INDEX_PATH = "/himnario/hymns.idx";
constexpr const char* DATA_PATH = "/himnario/hymns.dat";
constexpr const char* TITLES_PATH = "/himnario/titles.txt";

struct Section {
  std::string id;
  bool chorus = false;
  std::vector<std::string> lyrics;
};

struct Hymn {
  int number = 0;
  std::string title;
  std::vector<Section> sections;
  std::vector<uint8_t> order;  // indices into sections, in singing order
  std::vector<std::pair<std::string, std::string>> info;  // field, value
};

class Index {
 public:
  bool load();
  bool empty() const { return entries.empty(); }
  int firstNumber() const { return entries.empty() ? 0 : entries.front().number; }
  int lastNumber() const { return entries.empty() ? 0 : entries.back().number; }
  bool has(int number) const { return find(number) != nullptr; }
  bool loadHymn(int number, Hymn& out) const;
  // Title only (reads the record's first line). Empty buffer when unknown.
  void readTitle(int number, char* buffer, size_t size) const;

 private:
  struct Entry {
    uint16_t number;
    uint32_t offset;
    uint32_t length;
  };
  const Entry* find(int number) const;
  std::vector<Entry> entries;
};

bool parseHymn(const std::string& text, Hymn& out);

// Whole small file into out; false when missing, empty or above cap.
bool readFile(const char* path, size_t cap, std::string& out);

// Lowercase ASCII without accents (ñ -> n), punctuation as single spaces.
// Matches fold() in tools/hymns/build.py for the Spanish range.
void fold(const char* utf8, std::string& out);

int loadLastHymn();
void saveLastHymn(int number);

}  // namespace hymnal
