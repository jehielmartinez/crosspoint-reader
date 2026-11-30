#include "HymnNumberActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "HymnSingActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr int DIGIT_FONT = NOTOSERIF_18_FONT_ID;
constexpr int DIGIT_PAD = 10;
constexpr int DIGIT_GAP = 12;
}  // namespace

void HymnNumberActivity::onEnter() {
  Activity::onEnter();
  setNumber(index.has(initialNumber) ? initialNumber : index.firstNumber());
  requestUpdate();
}

void HymnNumberActivity::setNumber(const int number) {
  digits[0] = (number / 100) % 10;
  digits[1] = (number / 10) % 10;
  digits[2] = number % 10;
  refreshPreview();
}

// Opened from here so Back from the hymn returns to this screen, showing the
// last hymn sung (the end card can move on to the next one).
void HymnNumberActivity::openHymn() {
  auto sing = makeUniqueNoThrow<HymnSingActivity>(renderer, mappedInput, value());
  if (!sing) {
    LOG_ERR("HYMN", "OOM: sing view");
    return;
  }
  startActivityForResult(std::move(sing), [this](const ActivityResult&) {
    const int last = hymnal::loadLastHymn();
    if (index.has(last)) setNumber(last);
  });
}

void HymnNumberActivity::refreshPreview() { index.readTitle(value(), preview, sizeof(preview)); }

void HymnNumberActivity::loop() {
  using Button = MappedInputManager::Button;
  if (mappedInput.wasReleased(Button::Back)) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
    finish();
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    if (index.has(value())) openHymn();
    return;
  }

  int step = 0;
  if (mappedInput.wasPressed(Button::Left)) {
    cursor = (cursor + DIGITS - 1) % DIGITS;
  } else if (mappedInput.wasPressed(Button::Right)) {
    cursor = (cursor + 1) % DIGITS;
  } else if (mappedInput.wasPressed(Button::Up)) {  // left side key
    step = -1;
  } else if (mappedInput.wasPressed(Button::Down)) {  // right side key
    step = 1;
  } else {
    return;
  }
  if (step != 0) {
    digits[cursor] = (digits[cursor] + 10 + step) % 10;
    refreshPreview();
  }
  requestUpdate();
}

void HymnNumberActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth();
  int top, right, bottom, left;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  GUI.drawHeader(renderer, Rect{left, top + metrics.topPadding, width - left - right, metrics.headerHeight},
                 tr(STR_HYMN_NUMBER));

  // Digits centered, the selected one in an inverted box.
  const int digitWidth = renderer.getTextWidth(DIGIT_FONT, "0", EpdFontFamily::BOLD) + 2 * DIGIT_PAD;
  const int boxHeight = renderer.getLineHeight(DIGIT_FONT) + DIGIT_PAD;
  const int totalWidth = DIGITS * digitWidth + (DIGITS - 1) * DIGIT_GAP;
  const int boxY = renderer.getScreenHeight() / 3;
  int x = (width - totalWidth) / 2;
  for (int i = 0; i < DIGITS; i++) {
    const char text[2] = {static_cast<char>('0' + digits[i]), '\0'};
    const bool selected = i == cursor;
    if (selected) {
      renderer.fillRect(x, boxY, digitWidth, boxHeight);
    } else {
      renderer.drawRect(x, boxY, digitWidth, boxHeight);
    }
    renderer.drawText(DIGIT_FONT, x + DIGIT_PAD, boxY + DIGIT_PAD / 2, text, !selected, EpdFontFamily::BOLD);
    x += digitWidth + DIGIT_GAP;
  }

  const int previewY = boxY + boxHeight + 2 * metrics.verticalSpacing;
  const char* shown = preview[0] ? preview : tr(STR_HYMN_NOT_FOUND);
  const int previewWidth = width - left - right - 2 * metrics.contentSidePadding;
  const std::string fitted = renderer.truncatedText(UI_12_FONT_ID, shown, previewWidth, EpdFontFamily::BOLD);
  renderer.drawCenteredText(UI_12_FONT_ID, previewY, fitted.c_str(), true, EpdFontFamily::BOLD);

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), preview[0] ? tr(STR_SELECT) : "", "<", ">");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  GUI.drawSideButtonHints(renderer, "-", "+");
  renderer.displayBuffer();
}
