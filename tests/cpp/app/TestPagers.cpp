#include "TestPagers.hpp"

#include <pages/EpisodeGrid.hpp>
#include <theme/Metrics.hpp>
#include <widgets/RangePager.hpp>

#include <QtCore/QCoreApplication>
#include <QtCore/QPoint>
#include <QtCore/QRect>
#include <QtCore/QStringList>
#include <QtTest/QSignalSpy>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QWidget>

#include <algorithm>
#include <limits>

using mikai::app::RangePager;
using mikai::app::layoutEpisodeGrid;
using mikai::app::pageRangeLabel;

namespace {

// The paging arrows are theme-drawn icons now, so they carry no caption text to
// look for. They do carry a language-independent role property, and every other
// button on the pager is a range chip under one of the stylesheet's two object
// names. Selecting by those reads the pager's public contract, not the icon
// artwork, the label wording or the order the children happen to be created in.
QPushButton* arrowButton(const RangePager& pager, const char* role) {
  const QString wanted = QString::fromLatin1(role);
  for (QPushButton* button : pager.findChildren<QPushButton*>()) {
    if (button->property("pagerRole").toString() == wanted) {
      return button;
    }
  }
  return nullptr;
}

QList<QPushButton*> chips(const RangePager& pager) {
  QList<QPushButton*> found;
  for (QPushButton* button : pager.findChildren<QPushButton*>()) {
    const QString name = button->objectName();
    if (name == QStringLiteral("pagerChip") || name == QStringLiteral("pagerChipActive")) {
      found << button;
    }
  }
  // The window's order is its page order, which the chips state in pagerPage;
  // sorting on that keeps the helpers independent of child insertion order.
  std::sort(found.begin(), found.end(), [](const QPushButton* left, const QPushButton* right) {
    return left->property("pagerPage").toInt() < right->property("pagerPage").toInt();
  });
  return found;
}

QPushButton* chipAt(const RangePager& pager, int index) {
  const QList<QPushButton*> all = chips(pager);
  return index < all.size() ? all.at(index) : nullptr;
}

int chipCount(const RangePager& pager) { return static_cast<int>(chips(pager).size()); }

QStringList chipLabels(const RangePager& pager) {
  QStringList labels;
  for (const QPushButton* chip : chips(pager)) {
    labels << chip->text();
  }
  return labels;
}

}  // namespace

void TestPagers::searchRangeLabelCountsFiftyFivePerPage() {
  // The API serves at most 50 rows a page and strides pages at the size it
  // served, so the client asks for 50 and its ranges must follow that.
  QCOMPARE(mikai::app::theme::kSearchResultsPerPage, 50);
  QCOMPARE(pageRangeLabel(1, 50, 132), QStringLiteral("1 – 50"));
  QCOMPARE(pageRangeLabel(2, 50, 132), QStringLiteral("51 – 100"));
  QCOMPARE(pageRangeLabel(3, 50, 132), QStringLiteral("101 – 132"));
}

void TestPagers::searchRangeLabelClampsTheLastPageToTheTotal() {
  // 132 rows in pages of 50: the third page holds 32, not 50, and the chip must
  // say so rather than claim rows the list will not show.
  QCOMPARE(pageRangeLabel(3, 50, 132), QStringLiteral("101 – 132"));
  QCOMPARE(pageRangeLabel(2, 50, 100), QStringLiteral("51 – 100"));
  QCOMPARE(pageRangeLabel(1, 50, 50), QStringLiteral("1 – 50"));
}

void TestPagers::searchRangeLabelHandlesAnEmptyResultSet() {
  // An empty result set collapses to the single row the page would hold rather
  // than the "1 - 0" range a naive start/end computation prints.
  QCOMPARE(pageRangeLabel(1, 50, 0), QStringLiteral("1"));
  QCOMPARE(pageRangeLabel(1, 50, 1), QStringLiteral("1 – 1"));
}

void TestPagers::episodeRangeLabelCountsOneFortyPerPage() {
  // The episode grid holds EPISODES_PER_PAGE pills, so a 24-episode season is a
  // single page and the pager stays hidden.
  QCOMPARE(mikai::app::theme::kEpisodesPerPage, 140);
  QCOMPARE(pageRangeLabel(1, 140, 24), QStringLiteral("1 – 24"));
  QCOMPARE(pageRangeLabel(1, 140, 300), QStringLiteral("1 – 140"));
  QCOMPARE(pageRangeLabel(2, 140, 300), QStringLiteral("141 – 280"));
  QCOMPARE(pageRangeLabel(3, 140, 300), QStringLiteral("281 – 300"));
}

void TestPagers::pagerLabelsEachPageWithItsRange() {
  RangePager pager(mikai::app::theme::kSearchResultsPerPage);
  pager.setState(1, 3, 132);
  QCOMPARE(chipCount(pager), 3);
  QCOMPARE(chipLabels(pager), (QStringList{QStringLiteral("1 – 50"), QStringLiteral("51 – 100"),
                                          QStringLiteral("101 – 132")}));
  // A 132-title answer is three pages at the size the API serves, whatever the
  // server itself counted pages at.
  QCOMPARE(pager.pageSize(), mikai::app::theme::kSearchResultsPerPage);
}

void TestPagers::pagerUsesRealNumbersWhenGiven() {
  RangePager pager(140);
  // A later cour can start at 110; a chip reading "1 – 140" above a grid
  // starting at 110 is a lie about what is on screen.
  QStringList numbers;
  for (int i = 0; i < 280; ++i) {
    numbers << QString::number(110 + i);
  }
  pager.setState(1, 2, 280, numbers);
  QCOMPARE(chipLabels(pager), (QStringList{QStringLiteral("110 – 249"), QStringLiteral("250 – 389")}));
}

void TestPagers::pagerWindowScrollsWithTheCurrentPage() {
  RangePager pager(mikai::app::theme::kSearchResultsPerPage);
  // 4000 rows at 50 a page is 80 pages, so only a window of chips is shown and
  // it has to follow the current page with the active chip in the middle.
  pager.setState(40, 80, 4000);
  QCOMPARE(chipCount(pager), mikai::app::theme::kPagerChipWindow);
  QCOMPARE(mikai::app::theme::kPagerChipWindow, 7);
  const QStringList labels = chipLabels(pager);
  QCOMPARE(static_cast<int>(labels.size()), 7);
  QCOMPARE(labels.first(), QStringLiteral("1801 – 1850"));
  QCOMPARE(labels.last(), QStringLiteral("2101 – 2150"));
}

void TestPagers::pagerWindowClampsAtTheEnd() {
  RangePager pager(mikai::app::theme::kSearchResultsPerPage);
  // The last pages have no room to centre the active chip, so the window slides
  // back instead of running off the end of the page list.
  pager.setState(80, 80, 4000);
  QCOMPARE(chipCount(pager), 7);
  const QStringList labels = chipLabels(pager);
  QCOMPARE(labels.last(), QStringLiteral("3951 – 4000"));
}

void TestPagers::pagerWrapsRangeCaptionsInsteadOfWideningThePage() {
  // THE REGRESSION: the chip row used to be one unbreakable horizontal box, so
  // seven range captions made the pager demand 906px and, through the tab page
  // and the workspace, a 974px content column inside an 846px viewport. A pager
  // that cannot shrink pans the page sideways; one that shrinks by clipping
  // hides a page. The captions wrap inside their own row instead.
  RangePager pager(mikai::app::theme::kSearchResultsPerPage);
  pager.setState(40, 80, 4000);
  QCOMPARE(chipCount(pager), mikai::app::theme::kPagerChipWindow);
  const int naturalWidth = pager.sizeHint().width();
  const int narrowWidth = pager.minimumSizeHint().width() + 20;
  QVERIFY2(narrowWidth < naturalWidth,
           qPrintable(QStringLiteral("the pager cannot shrink below its natural width "
                                     "(%1px of %2px)")
                          .arg(narrowWidth)
                          .arg(naturalWidth)));

  pager.resize(narrowWidth, pager.heightForWidth(narrowWidth));
  pager.show();
  QCoreApplication::processEvents();

  // Nothing is hidden to make it fit: every chip is on screen, inside the pager.
  for (int index = 0; index < chipCount(pager); ++index) {
    QPushButton* chip = chipAt(pager, index);
    QVERIFY2(chip != nullptr && chip->isVisible(),
             qPrintable(QStringLiteral("range chip %1 is not visible").arg(index)));
    const QRect rect(chip->mapTo(&pager, QPoint(0, 0)), chip->size());
    QVERIFY2(pager.rect().contains(rect),
             qPrintable(QStringLiteral("range chip %1 is clipped at %2..%3 of %4px")
                            .arg(index)
                            .arg(rect.left())
                            .arg(rect.right())
                            .arg(pager.width())));
  }

  // The captions took a second row, and the pager asked for that extra height
  // instead of having it cut off.
  const int firstRow = chipAt(pager, 0)->mapTo(&pager, QPoint(0, 0)).y();
  const int lastRow = chipAt(pager, chipCount(pager) - 1)->mapTo(&pager, QPoint(0, 0)).y();
  QVERIFY2(lastRow > firstRow, "the range captions did not wrap at the narrow width");
  QVERIFY2(pager.heightForWidth(narrowWidth) > pager.sizeHint().height(),
           "a wrapped pager did not ask for the height of its second row");

  // Wrapping never costs a page: the last chip still requests its page.
  QSignalSpy requested(&pager, &RangePager::pageRequested);
  chipAt(pager, chipCount(pager) - 1)->click();
  QCOMPARE(requested.count(), 1);

  // And with room the same chips sit on one row again.
  pager.resize(naturalWidth + 40, pager.sizeHint().height());
  QCoreApplication::processEvents();
  QCOMPARE(chipAt(pager, chipCount(pager) - 1)->mapTo(&pager, QPoint(0, 0)).y(), firstRow);
}

void TestPagers::pagerEmitsTheRequestedPage() {
  RangePager pager(55);
  QSignalSpy spy(&pager, &RangePager::pageRequested);
  pager.setState(1, 3, 132);
  QPushButton* third = chipAt(pager, 2);
  QVERIFY(third);
  third->click();
  QCOMPARE(spy.count(), 1);
  QCOMPARE(spy.takeFirst().at(0).toInt(), 3);
}

void TestPagers::pagerArrowEnablesAtTheEdges() {
  RangePager pager(55);
  pager.setState(1, 3, 132);
  QPushButton* first = arrowButton(pager, "first");
  QPushButton* previous = arrowButton(pager, "previous");
  QPushButton* next = arrowButton(pager, "next");
  QPushButton* last = arrowButton(pager, "last");
  QVERIFY(first && previous && next && last);
  QVERIFY(!first->isEnabled());
  QVERIFY(!previous->isEnabled());
  QVERIFY(next->isEnabled());
  QVERIFY(last->isEnabled());

  pager.setState(3, 3, 132);
  QVERIFY(first->isEnabled());
  QVERIFY(previous->isEnabled());
  QVERIFY(!next->isEnabled());
  QVERIFY(!last->isEnabled());
}

// ── EpisodeGrid ─────────────────────────────────────────────────────────
//
// The bug these pin: reflowGrid used to open with `if (columns ==
// state.columns) return;` while renderTabPage had just emptied the layout and
// rebuilt the buttons. On any re-render at an unchanged width the guard fired,
// nothing was ever added back, and the grid went blank - the pill row vanished
// while the pager still advanced. The guard was reachable from two callers, only
// one of which had invalidated what it was guarding.
//
// These call the real layoutEpisodeGrid, so they go red if the "populate" step
// is ever made conditional again, however it comes to be spelled.

int rowOf(QGridLayout* grid, int index) {
  int row = -1, column = -1, rowSpan = -1, columnSpan = -1;
  grid->getItemPosition(index, &row, &column, &rowSpan, &columnSpan);
  return row;
}
int columnOf(QGridLayout* grid, int index) {
  int row = -1, column = -1, rowSpan = -1, columnSpan = -1;
  grid->getItemPosition(index, &row, &column, &rowSpan, &columnSpan);
  return column;
}

// A grid and `count` buttons, the way a tab builds one page of pills.
struct EpisodeGridFixture {
  QWidget host;
  QGridLayout* grid = nullptr;
  QVector<QWidget*> buttons;

  explicit EpisodeGridFixture(int count) : grid(new QGridLayout(&host)) {
    for (int i = 0; i < count; ++i) {
      auto* button = new QPushButton(QString::number(i + 1), &host);
      buttons.append(button);
    }
  }
};

void TestPagers::episodeGridLaysOutAPageOfButtons() {
  EpisodeGridFixture fixture(12);
  layoutEpisodeGrid(fixture.grid, fixture.buttons, 4);
  QCOMPARE(fixture.grid->count(), 12);
  // 4 per row means the twelfth pill sits on the third row, first column.
  QCOMPARE(rowOf(fixture.grid, 11), 2);
  QCOMPARE(columnOf(fixture.grid, 11), 3);
  // And the first row really is the first four, in order.
  QCOMPARE(rowOf(fixture.grid, 0), 0);
  QCOMPARE(columnOf(fixture.grid, 3), 3);
}

void TestPagers::episodeGridRerendersAtTheSameColumnCount() {
  // THE REGRESSION. Emptied and rebuilt at an unchanged width, the grid must
  // still end up holding the page. A guard that skips the work here is the
  // whole defect: before the fix this left count() at 0.
  EpisodeGridFixture fixture(12);
  layoutEpisodeGrid(fixture.grid, fixture.buttons, 4);
  QCOMPARE(fixture.grid->count(), 12);

  // What renderTabPage does between renders: drop the old pills, build new ones.
  while (QLayoutItem* stale = fixture.grid->takeAt(0)) {
    delete stale;
  }
  QCOMPARE(fixture.grid->count(), 0);
  QVector<QWidget*> fresh;
  for (QWidget* button : fixture.buttons) {
    fresh.append(new QPushButton(qobject_cast<QPushButton*>(button)->text(), &fixture.host));
  }

  // Same column count as last time. The populate must still happen.
  layoutEpisodeGrid(fixture.grid, fresh, 4);
  QCOMPARE(fixture.grid->count(), 12);
  QCOMPARE(rowOf(fixture.grid, 11), 2);
  // The pills on screen are this render's, not the ones it replaced.
  QCOMPARE(qobject_cast<QPushButton*>(fixture.grid->itemAt(0)->widget()), fresh.at(0));
  QCOMPARE(qobject_cast<QPushButton*>(fixture.grid->itemAt(11)->widget()), fresh.at(11));
}

void TestPagers::episodeGridSwapsTheVisiblePage() {
  // Paging hands the function a different slice of the same entry list. The
  // grid must show exactly that slice - not the union with the old page, which
  // is the other half of "a pill from the previous page must never still be a
  // click target".
  EpisodeGridFixture fixture(300);
  QVector<QWidget*> firstPage;
  for (int i = 0; i < 140; ++i) {
    firstPage.append(fixture.buttons.at(i));
  }
  layoutEpisodeGrid(fixture.grid, firstPage, 14);
  QCOMPARE(fixture.grid->count(), 140);

  QVector<QWidget*> secondPage;
  for (int i = 140; i < 280; ++i) {
    secondPage.append(fixture.buttons.at(i));
  }
  layoutEpisodeGrid(fixture.grid, secondPage, 14);
  QCOMPARE(fixture.grid->count(), 140);
  QCOMPARE(qobject_cast<QPushButton*>(fixture.grid->itemAt(0)->widget()), secondPage.at(0));
  QCOMPARE(qobject_cast<QPushButton*>(fixture.grid->itemAt(139)->widget()), secondPage.at(139));
  // A pill from the page that just left is gone from the layout.
  for (int i = 0; i < fixture.grid->count(); ++i) {
    QVERIFY(!firstPage.contains(fixture.grid->itemAt(i)->widget()));
  }
}

void TestPagers::episodeGridSurvivesANullPointerAndAZeroWidth() {
  // A grid that has not been sized yet computes a column count of 0, and a
  // page slice can contain a null button. Neither may divide by zero or leave
  // a half-built layout; the resolved column count clamps to 1.
  EpisodeGridFixture fixture(3);
  layoutEpisodeGrid(nullptr, fixture.buttons, 4);

  layoutEpisodeGrid(fixture.grid, fixture.buttons, 0);
  QCOMPARE(fixture.grid->count(), 3);
  for (int i = 0; i < 3; ++i) {
    QCOMPARE(columnOf(fixture.grid, i), 0);
  }

  QVector<QWidget*> withHole = {fixture.buttons.at(0), nullptr, fixture.buttons.at(2)};
  layoutEpisodeGrid(fixture.grid, withHole, 2);
  QCOMPARE(fixture.grid->count(), 2);
}

void TestPagers::maximumEpisodeRangeDoesNotOverflowItsLastPage() {
  const int total = std::numeric_limits<int>::max();
  const int size = mikai::app::theme::kEpisodesPerPage;
  const int pages = 1 + (total - 1) / size;
  const qint64 start = (static_cast<qint64>(pages) - 1) * size + 1;
  QCOMPARE(pageRangeLabel(pages, size, total),
           QStringLiteral("%1 – %2").arg(start).arg(total));
  RangePager pager(size);
  pager.setEpisodeMode();
  pager.setState(pages, pages, total);
  QCOMPARE(pager.pages(), pages);
  QVERIFY(chipCount(pager) <= 9);
  QVERIFY(chipLabels(pager).contains(QStringLiteral("%1 – %2").arg(start).arg(total)));
}
