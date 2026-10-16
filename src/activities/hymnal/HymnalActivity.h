#pragma once

#include "HymnalData.h"
#include "activities/UiListActivity.h"

// Hymnal entry screen: open by number, search by title, alphabetical index,
// and the last hymn opened.
class HymnalActivity final : public UiListActivity {
 public:
  explicit HymnalActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : UiListActivity("Hymnal", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;

 private:
  enum Row : int { BY_NUMBER, BY_TITLE, INDEX, LAST, ROW_COUNT };

  int listCount() const override { return loaded ? (lastNumber > 0 ? ROW_COUNT : ROW_COUNT - 1) : 0; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;

  void refreshLast();
  void openHymn(int number);
  void openNumberEntry();
  void openTitleSearch();
  void openList(std::string query);

  hymnal::Index index;
  bool loaded = false;
  int lastNumber = 0;
  char lastLabel[128] = {};
  freeink::ui::ListItem rowItems[ROW_COUNT]{};
};
