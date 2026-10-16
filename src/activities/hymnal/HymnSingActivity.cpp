#include "HymnSingActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/ButtonNavigator.h"

namespace {
constexpr float LYRIC_LINE_SPACING = 1.25f;
// Largest first: the first size at which every section fits wins. 16pt cap:
// 18pt filled the screen even for short hymns.
constexpr int LYRIC_FONTS[] = {NOTOSERIF_16_FONT_ID, NOTOSERIF_14_FONT_ID, NOTOSERIF_12_FONT_ID};
constexpr int CHIP_PAD_X = 6;
constexpr int CHIP_GAP = 4;
constexpr int HEADER_ROW_GAP = 6;

struct InfoLabel {
  const char* field;
  StrId label;
};
constexpr InfoLabel INFO_LABELS[] = {
    {"author", StrId::STR_HYMN_INFO_AUTHOR}, {"music", StrId::STR_HYMN_INFO_MUSIC},
    {"translator", StrId::STR_HYMN_INFO_TRANSLATOR}, {"key", StrId::STR_HYMN_INFO_KEY},
    {"theme", StrId::STR_HYMN_INFO_THEME}, {"verses", StrId::STR_HYMN_INFO_VERSES},
};

EpdFontFamily::Style lyricStyle(const bool chorus) { return chorus ? EpdFontFamily::ITALIC : EpdFontFamily::REGULAR; }
}  // namespace

void HymnSingActivity::onEnter() {
  Activity::onEnter();
  loaded = index.load() && open(number);
  requestUpdate();
}

void HymnSingActivity::onExit() {
  hymn = hymnal::Hymn{};
  laidOut.clear();
  laidOut.shrink_to_fit();
  index = hymnal::Index{};
  Activity::onExit();
}

bool HymnSingActivity::open(const int hymnNumber) {
  hymnal::Hymn next;
  if (!index.loadHymn(hymnNumber, next)) {
    LOG_ERR("HYMN", "Cannot load hymn %d", hymnNumber);
    return false;
  }
  hymn = std::move(next);
  number = hymnNumber;
  pos = 0;
  chorusOverlay = false;
  hasChorus = false;
  stanzaCount = 0;
  for (size_t i = 0; i < hymn.sections.size(); i++) {
    if (hymn.sections[i].chorus) hasChorus = true;
    if (!hymn.sections[i].chorus) stanzaCount++;
  }

  nextNumber = 0;
  nextTitle[0] = '\0';
  for (int candidate = number + 1; candidate <= index.lastNumber(); candidate++) {
    if (index.has(candidate)) {
      nextNumber = candidate;
      index.readTitle(candidate, nextTitle, sizeof(nextTitle));
      break;
    }
  }

  layout();
  hymnal::saveLastHymn(number);
  firstRender = true;
  return true;
}

HymnSingActivity::BodyArea HymnSingActivity::bodyArea() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  int top, right, bottom, left;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  const int headerHeight =
      renderer.getLineHeight(UI_12_FONT_ID) + HEADER_ROW_GAP + renderer.getLineHeight(UI_10_FONT_ID) + 2 * HEADER_ROW_GAP;
  const int x = left + metrics.contentSidePadding;
  const int y = top + metrics.topPadding + headerHeight + metrics.verticalSpacing;
  const int bottomArea = std::max(bottom, metrics.buttonHintsHeight) + metrics.verticalSpacing;
  return {x, y, renderer.getScreenWidth() - left - right - 2 * metrics.contentSidePadding,
          renderer.getScreenHeight() - y - bottomArea};
}

int HymnSingActivity::gutterWidth(const int font) const {
  return renderer.getTextWidth(font, "00", EpdFontFamily::BOLD) + renderer.getSpaceWidth(font);
}

// Greedy word wrap of each lyric line; wrapped tails get a hanging indent so
// they read as part of the line above. Returns the screen line count.
int HymnSingActivity::wrapSection(const int font, const int width, const hymnal::Section& section,
                                  std::vector<Line>* out) const {
  const auto style = lyricStyle(section.chorus);
  const int textWidth = width - gutterWidth(font);
  const int indent = 2 * renderer.getSpaceWidth(font, style);
  int count = 0;

  for (const auto& lyric : section.lyrics) {
    std::string pending;
    bool continuation = false;
    size_t wordStart = 0;
    while (wordStart <= lyric.size()) {
      size_t wordEnd = lyric.find(' ', wordStart);
      if (wordEnd == std::string::npos) wordEnd = lyric.size();
      std::string word = lyric.substr(wordStart, wordEnd - wordStart);
      wordStart = wordEnd + 1;
      if (word.empty()) continue;

      std::string candidate = pending.empty() ? word : pending + " " + word;
      const int available = textWidth - (continuation ? indent : 0);
      if (pending.empty() || renderer.getTextAdvanceX(font, candidate.c_str(), style) <= available) {
        pending = std::move(candidate);
        continue;
      }
      if (out) out->push_back({std::move(pending), continuation});
      count++;
      continuation = true;
      pending = std::move(word);
    }
    if (!pending.empty()) {
      if (out) out->push_back({std::move(pending), continuation});
      count++;
    }
  }
  return count;
}

void HymnSingActivity::layout() {
  const BodyArea body = bodyArea();
  fontId = LYRIC_FONTS[std::size(LYRIC_FONTS) - 1];
  for (const int font : LYRIC_FONTS) {
    const int maxLines = body.height / renderer.getLineHeight(font, LYRIC_LINE_SPACING);
    const bool fits = std::all_of(hymn.sections.begin(), hymn.sections.end(), [&](const hymnal::Section& section) {
      return wrapSection(font, body.width, section, nullptr) <= maxLines;
    });
    if (fits) {
      fontId = font;
      break;
    }
  }
  lineHeight = renderer.getLineHeight(fontId, LYRIC_LINE_SPACING);
  laidOut.assign(hymn.sections.size(), {});
  for (size_t i = 0; i < hymn.sections.size(); i++) {
    wrapSection(fontId, body.width, hymn.sections[i], &laidOut[i]);
    if (static_cast<int>(laidOut[i].size()) * lineHeight > body.height) {
      LOG_ERR("HYMN", "Hymn %d section %s does not fit even at the smallest size", number,
              hymn.sections[i].id.c_str());
    }
  }
}

int HymnSingActivity::shownSection() const { return chorusOverlay ? overlayChorus : hymn.order[pos]; }

// Hymns can have a different chorus per stanza: use the next chorus in
// singing order, or the last one already passed.
int HymnSingActivity::chorusForPosition() const {
  const int count = static_cast<int>(hymn.order.size());
  for (int i = pos; i < count; i++) {
    if (hymn.sections[hymn.order[i]].chorus) return hymn.order[i];
  }
  for (int i = std::min(pos, count) - 1; i >= 0; i--) {
    if (hymn.sections[hymn.order[i]].chorus) return hymn.order[i];
  }
  return -1;
}

void HymnSingActivity::goNext() {
  if (chorusOverlay) {
    // Leaving the chorus moves on; skip a printed chorus that was just sung.
    chorusOverlay = false;
    pos++;
    if (!atEnd() && hymn.order[pos] == overlayChorus) pos++;
  } else if (!atEnd()) {
    pos++;
  } else {
    return;
  }
  pos = std::min(pos, static_cast<int>(hymn.order.size()));
  requestUpdate();
}

void HymnSingActivity::goPrevious() {
  if (chorusOverlay) {
    chorusOverlay = false;
  } else if (pos > 0) {
    pos--;
  } else {
    return;
  }
  requestUpdate();
}

void HymnSingActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  if (!loaded) return;

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (atEnd()) {
      // Changing hymn is deliberate: only Confirm on the end card does it.
      if (nextNumber > 0) {
        bool opened;
        {
          RenderLock lock(*this);  // replaces the hymn the render task draws
          opened = open(nextNumber);
        }
        if (opened) requestUpdate();
      }
    } else if (chorusOverlay) {
      chorusOverlay = false;
      requestUpdate();
    } else if (hasChorus && !hymn.sections[hymn.order[pos]].chorus) {
      overlayChorus = chorusForPosition();
      chorusOverlay = overlayChorus >= 0;
      requestUpdate();
    }
    return;
  }

  ButtonNavigator::onNextPress([this] { goNext(); });
  ButtonNavigator::onPreviousPress([this] { goPrevious(); });
}

void HymnSingActivity::drawHeader(const int x, const int y, const int width) const {
  char position[24];
  if (atEnd()) {
    snprintf(position, sizeof(position), "%s", tr(STR_HYMN_END));
  } else if (hymn.sections[shownSection()].chorus) {
    snprintf(position, sizeof(position), "%s", tr(STR_CHORUS));
  } else {
    snprintf(position, sizeof(position), "%s/%d", hymn.sections[shownSection()].id.c_str(), stanzaCount);
  }
  const int positionWidth = renderer.getTextWidth(UI_12_FONT_ID, position, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, x + width - positionWidth, y, position, true, EpdFontFamily::BOLD);

  char heading[160];
  snprintf(heading, sizeof(heading), "%03d  %s", number, hymn.title.c_str());
  const std::string fitted = renderer.truncatedText(UI_12_FONT_ID, heading, width - positionWidth - CHIP_GAP * 4,
                                                    EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, x, y, fitted.c_str(), true, EpdFontFamily::BOLD);

  // Section map: every stanza and the chorus once; the shown one is inverted.
  const int chipY = y + renderer.getLineHeight(UI_12_FONT_ID) + HEADER_ROW_GAP;
  const int chipHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int current = atEnd() ? -1 : shownSection();
  int chipX = x;
  for (size_t i = 0; i < hymn.sections.size(); i++) {
    const char* label = hymn.sections[i].id.c_str();
    const int chipWidth = renderer.getTextWidth(UI_10_FONT_ID, label) + 2 * CHIP_PAD_X;
    const bool selected = static_cast<int>(i) == current;
    if (selected) {
      renderer.fillRect(chipX, chipY, chipWidth, chipHeight);
    } else {
      renderer.drawRect(chipX, chipY, chipWidth, chipHeight);
    }
    renderer.drawText(UI_10_FONT_ID, chipX + CHIP_PAD_X, chipY, label, !selected);
    chipX += chipWidth + CHIP_GAP;
  }

  const int ruleY = chipY + chipHeight + HEADER_ROW_GAP;
  renderer.drawLine(x, ruleY, x + width, ruleY);
}

void HymnSingActivity::drawSection(const int x, const int y) const {
  const int index = shownSection();
  const hymnal::Section& section = hymn.sections[index];
  const auto style = lyricStyle(section.chorus);
  const int indent = 2 * renderer.getSpaceWidth(fontId, style);
  const int textX = x + gutterWidth(fontId);
  renderer.drawText(fontId, x, y, section.chorus ? "C" : section.id.c_str(), true, EpdFontFamily::BOLD);
  const auto& lines = laidOut[index];
  for (size_t i = 0; i < lines.size(); i++) {
    renderer.drawText(fontId, textX + (lines[i].continuation ? indent : 0), y + static_cast<int>(i) * lineHeight,
                      lines[i].text.c_str(), true, style);
  }
}

void HymnSingActivity::drawEndCard(const BodyArea& body) const {
  const int smallLine = renderer.getLineHeight(UI_10_FONT_ID, 1.2f);
  int y = body.y;
  for (const auto& [field, value] : hymn.info) {
    const auto* label = std::find_if(std::begin(INFO_LABELS), std::end(INFO_LABELS),
                                     [&](const InfoLabel& l) { return field == l.field; });
    if (label == std::end(INFO_LABELS)) continue;
    char row[200];
    snprintf(row, sizeof(row), "%s: %s", I18N.get(label->label), value.c_str());
    for (const auto& wrapped : renderer.wrappedText(UI_10_FONT_ID, row, body.width, 2)) {
      renderer.drawText(UI_10_FONT_ID, body.x, y, wrapped.c_str());
      y += smallLine;
    }
  }

  if (nextNumber > 0) {
    y = std::max(y + smallLine, body.y + body.height / 2);
    renderer.drawText(UI_12_FONT_ID, body.x, y, tr(STR_HYMN_NEXT), true, EpdFontFamily::BOLD);
    char next[128];
    snprintf(next, sizeof(next), "%03d  %s", nextNumber, nextTitle);
    const std::string fitted = renderer.truncatedText(UI_12_FONT_ID, next, body.width);
    renderer.drawText(UI_12_FONT_ID, body.x, y + renderer.getLineHeight(UI_12_FONT_ID, 1.3f), fitted.c_str());
  }
}

void HymnSingActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const BodyArea body = bodyArea();

  if (!loaded) {
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() / 2, tr(STR_HYMNAL_NO_DATA));
  } else {
    int top, right, bottom, left;
    renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
    drawHeader(body.x, top + metrics.topPadding, body.width);
    if (atEnd()) {
      drawEndCard(body);
    } else {
      auto scope = renderer.getFontCacheManager()->createPrewarmScope();
      drawSection(body.x, body.y);  // scan pass: records codepoints only
      scope.endScanAndPrewarm();
      drawSection(body.x, body.y);
    }
  }

  const char* confirmLabel = "";
  if (loaded && atEnd() && nextNumber > 0) {
    confirmLabel = tr(STR_HYMN_NEXT);
  } else if (loaded && !atEnd() && hasChorus) {
    confirmLabel = tr(STR_CHORUS);
  }
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), confirmLabel, loaded && (pos > 0 || chorusOverlay) ? "<" : "",
                                            loaded && !atEnd() ? ">" : "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  // Clean paint on open, then fast flips with a periodic half refresh against ghosting.
  if (firstRender || flipsUntilHalfRefresh <= 1) {
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    flipsUntilHalfRefresh = SETTINGS.getRefreshFrequency();
    firstRender = false;
  } else {
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    flipsUntilHalfRefresh--;
  }
}
