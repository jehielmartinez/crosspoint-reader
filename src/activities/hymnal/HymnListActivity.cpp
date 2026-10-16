#include "HymnListActivity.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "HymnSingActivity.h"
#include "HymnalData.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {
constexpr size_t TITLES_MAX_BYTES = 64 * 1024;
}  // namespace

HymnListActivity::HymnListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string query)
    : UiListActivity("HymnList", renderer, mappedInput), query(std::move(query)) {}

void HymnListActivity::onEnter() {
  if (loadTitles()) filter();
  if (query.empty()) {
    snprintf(headerBuf, sizeof(headerBuf), "%s", tr(STR_HYMN_INDEX));
  } else if (shown.empty()) {
    snprintf(headerBuf, sizeof(headerBuf), "%s", tr(STR_HYMN_NO_RESULTS));
  } else {
    snprintf(headerBuf, sizeof(headerBuf), "\"%s\" (%u)", query.c_str(), static_cast<unsigned>(shown.size()));
  }
  UiListActivity::onEnter();
}

void HymnListActivity::onExit() {
  shown.clear();
  shown.shrink_to_fit();
  rows.clear();
  rows.shrink_to_fit();
  titlesText.clear();
  titlesText.shrink_to_fit();
  UiListActivity::onExit();
}

// Splits each "<folded>|<number>|<title>" line in place: the separators and
// newlines become NULs so rows can point straight into titlesText.
bool HymnListActivity::loadTitles() {
  if (!hymnal::readFile(hymnal::TITLES_PATH, TITLES_MAX_BYTES, titlesText)) {
    LOG_ERR("HYMN", "Cannot read %s", hymnal::TITLES_PATH);
    return false;
  }
  const size_t lineCount = std::count(titlesText.begin(), titlesText.end(), '\n') + 1;
  rows.reserve(lineCount);
  char* p = titlesText.data();
  char* const end = p + titlesText.size();
  while (p < end) {
    char* lineEnd = static_cast<char*>(memchr(p, '\n', end - p));
    if (!lineEnd) lineEnd = end;
    *lineEnd = '\0';
    char* bar1 = strchr(p, '|');
    char* bar2 = bar1 ? strchr(bar1 + 1, '|') : nullptr;
    if (bar2) {
      *bar1 = '\0';
      *bar2 = '\0';
      rows.push_back({p, bar2 + 1, static_cast<uint16_t>(atoi(bar1 + 1))});
    }
    p = lineEnd + 1;
  }
  return !rows.empty();
}

void HymnListActivity::filter() {
  shown.clear();
  std::string folded;
  hymnal::fold(query.c_str(), folded);
  if (folded.empty()) {
    shown.reserve(rows.size());
    for (size_t i = 0; i < rows.size(); i++) shown.push_back(static_cast<uint16_t>(i));
    return;
  }

  std::vector<std::string> words;
  size_t start = 0;
  while (start < folded.size()) {
    size_t end = folded.find(' ', start);
    if (end == std::string::npos) end = folded.size();
    words.push_back(folded.substr(start, end - start));
    start = end + 1;
  }

  for (size_t i = 0; i < rows.size(); i++) {
    const char* title = rows[i].folded;
    const bool all = std::all_of(words.begin(), words.end(),
                                 [title](const std::string& word) { return strstr(title, word.c_str()) != nullptr; });
    if (all) shown.push_back(static_cast<uint16_t>(i));
  }
  // Titles that start with the query first; both groups stay alphabetical.
  std::stable_partition(shown.begin(), shown.end(), [&](const uint16_t i) {
    return strncmp(rows[i].folded, folded.c_str(), folded.size()) == 0;
  });
}

const char* HymnListActivity::headerTitle() const { return headerBuf; }

void HymnListActivity::provideRow(void* ctx, const uint16_t index, fui::ListItem& item) {
  auto* self = static_cast<HymnListActivity*>(ctx);
  if (index >= self->shown.size()) return;
  const Row& row = self->rows[self->shown[index]];
  snprintf(self->rowBuf, sizeof(self->rowBuf), "%03u  %s", row.number, row.title);
  item.label = self->rowBuf;
  item.actionValue = static_cast<int16_t>(index);
}

void HymnListActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.rowProvider = &HymnListActivity::provideRow;
  props.rowProviderCtx = this;
  props.count = static_cast<uint16_t>(shown.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  fui::TextStyle label = screen.theme().smallText;
  label.maxLines = 2;
  props.labelText = label;
  syncListViewport(screen, props);
  screen.list(props);
}

void HymnListActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(shown.size())) return;
  app.clearTapFlash();
  auto sing = makeUniqueNoThrow<HymnSingActivity>(renderer, mappedInput, rows[shown[index]].number);
  if (!sing) {
    LOG_ERR("HYMN", "OOM: sing view");
    return;
  }
  startActivityForResult(std::move(sing), [](const ActivityResult&) {});
}
