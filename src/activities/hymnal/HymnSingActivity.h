#pragma once

#include <string>
#include <vector>

#include "HymnalData.h"
#include "activities/Activity.h"

// Singing view: one stanza or chorus per screen, in singing order. The chorus
// is one Confirm press away; the end card shows the hymn's details and offers
// the next hymn.
class HymnSingActivity final : public Activity {
 public:
  explicit HymnSingActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, int number)
      : Activity("HymnSing", renderer, mappedInput), number(number) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct Line {
    std::string text;
    bool continuation;  // wrapped tail of the previous lyric line
  };

  struct BodyArea {
    int x;
    int y;
    int width;
    int height;
  };

  bool open(int hymnNumber);
  BodyArea bodyArea() const;
  int gutterWidth(int font) const;
  int wrapSection(int font, int width, const hymnal::Section& section, std::vector<Line>* out) const;
  void layout();
  int shownSection() const;
  int chorusForPosition() const;
  bool atEnd() const { return pos >= static_cast<int>(hymn.order.size()); }
  void goNext();
  void goPrevious();
  void drawHeader(int x, int y, int width) const;
  void drawSection(int x, int y) const;
  void drawEndCard(const BodyArea& body) const;

  hymnal::Index index;
  hymnal::Hymn hymn;
  std::vector<std::vector<Line>> laidOut;  // per section, wrapped for fontId
  int number;
  int nextNumber = 0;
  char nextTitle[96] = {};
  bool hasChorus = false;
  int overlayChorus = -1;  // section shown while chorusOverlay is on
  int stanzaCount = 0;
  int pos = 0;  // index into hymn.order; order.size() is the end card
  bool chorusOverlay = false;
  bool loaded = false;
  int fontId = 0;
  int lineHeight = 0;
  int flipsUntilHalfRefresh = 0;
  bool firstRender = true;
};
