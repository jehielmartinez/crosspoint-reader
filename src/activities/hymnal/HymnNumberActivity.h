#pragma once

#include "HymnalData.h"
#include "activities/Activity.h"

// Three-digit hymn number entry with a live title preview. Left/Right pick a
// digit, the side keys change it (left -, right +), Confirm opens the hymn.
class HymnNumberActivity final : public Activity {
 public:
  explicit HymnNumberActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const hymnal::Index& index,
                              int initialNumber)
      : Activity("HymnNumber", renderer, mappedInput), index(index), initialNumber(initialNumber) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr int DIGITS = 3;

  int value() const { return digits[0] * 100 + digits[1] * 10 + digits[2]; }
  void refreshPreview();
  void setNumber(int number);
  void openHymn();

  const hymnal::Index& index;
  const int initialNumber;
  int digits[DIGITS] = {0, 0, 1};
  int cursor = DIGITS - 1;
  char preview[96] = {};
};
