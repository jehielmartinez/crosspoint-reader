#include "HymnalActivity.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "HymnListActivity.h"
#include "HymnNumberActivity.h"
#include "HymnSingActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

void HymnalActivity::onEnter() {
  loaded = index.load();
  rowItems[BY_NUMBER].label = tr(STR_HYMN_BY_NUMBER);
  rowItems[BY_TITLE].label = tr(STR_HYMN_BY_TITLE);
  rowItems[INDEX].label = tr(STR_HYMN_INDEX);
  for (int i = 0; i < ROW_COUNT; i++) rowItems[i].actionValue = static_cast<int16_t>(i);
  refreshLast();
  UiListActivity::onEnter();
}

void HymnalActivity::onExit() {
  index = hymnal::Index{};
  UiListActivity::onExit();
}

void HymnalActivity::refreshLast() {
  lastNumber = 0;
  const int saved = hymnal::loadLastHymn();
  if (!loaded || !index.has(saved)) return;
  char title[96];
  index.readTitle(saved, title, sizeof(title));
  snprintf(lastLabel, sizeof(lastLabel), "%s: %03d  %s", tr(STR_HYMN_LAST), saved, title);
  rowItems[LAST].label = lastLabel;
  lastNumber = saved;
}

const char* HymnalActivity::headerTitle() const { return loaded ? tr(STR_HYMNAL) : tr(STR_HYMNAL_NO_DATA); }

void HymnalActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rowItems;
  props.count = static_cast<uint16_t>(listCount());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}

void HymnalActivity::activateIndex(const int index) {
  app.clearTapFlash();
  switch (index) {
    case BY_NUMBER:
      openNumberEntry();
      break;
    case BY_TITLE:
      openTitleSearch();
      break;
    case INDEX:
      openList("");
      break;
    case LAST:
      openHymn(lastNumber);
      break;
    default:
      break;
  }
}

void HymnalActivity::openHymn(const int number) {
  auto sing = makeUniqueNoThrow<HymnSingActivity>(renderer, mappedInput, number);
  if (!sing) {
    LOG_ERR("HYMN", "OOM: sing view");
    return;
  }
  startActivityForResult(std::move(sing), [this](const ActivityResult&) {
    RenderLock lock(*this);  // rowItems point at lastLabel
    refreshLast();
  });
}

void HymnalActivity::openNumberEntry() {
  auto entry = makeUniqueNoThrow<HymnNumberActivity>(renderer, mappedInput, index,
                                                     lastNumber > 0 ? lastNumber : index.firstNumber());
  if (!entry) {
    LOG_ERR("HYMN", "OOM: number entry");
    return;
  }
  startActivityForResult(std::move(entry), [this](const ActivityResult& result) {
    if (!result.isCancelled) openHymn(static_cast<int>(std::get<IntervalResult>(result.data).value));
  });
}

void HymnalActivity::openTitleSearch() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_HYMN_BY_TITLE));
  if (!keyboard) {
    LOG_ERR("HYMN", "OOM: search keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) openList(std::get<KeyboardResult>(result.data).text);
  });
}

void HymnalActivity::openList(std::string query) {
  auto list = makeUniqueNoThrow<HymnListActivity>(renderer, mappedInput, std::move(query));
  if (!list) {
    LOG_ERR("HYMN", "OOM: hymn list");
    return;
  }
  startActivityForResult(std::move(list), [this](const ActivityResult&) {
    RenderLock lock(*this);  // rowItems point at lastLabel
    refreshLast();
  });
}
