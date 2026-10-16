#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"

// Hymn titles from /hymnal/titles.txt: all of them alphabetically, or those
// matching a search (every query word inside the accent-folded title; titles
// starting with the query come first). Confirm opens the singing view.
class HymnListActivity final : public UiListActivity {
 public:
  explicit HymnListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string query = "");

  void onEnter() override;
  void onExit() override;

 private:
  struct Row {
    const char* folded;
    const char* title;
    uint16_t number;
  };

  int listCount() const override { return static_cast<int>(shown.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;
  static void provideRow(void* ctx, uint16_t index, freeink::ui::ListItem& item);

  bool loadTitles();
  void filter();

  const std::string query;
  std::string titlesText;  // file contents; rows point into it
  std::vector<Row> rows;
  std::vector<uint16_t> shown;  // indices into rows
  char headerBuf[96] = {};
  char rowBuf[128] = {};
};
