#pragma once

#include <utility>

#include <backend/Errors.hpp>
#include <backend/Models.hpp>
#include <native/bundle/NativeRuntimeSelection.hpp>

#include <state/FavouriteTeams.hpp>
#include <state/WatchHistory.hpp>
#include <support/PlaybackLink.hpp>

#include <QHash>
#include <QMap>
#include <QPair>
#include <QPoint>
#include <QPointer>
#include <QPixmap>
#include <QSet>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <player/shell/ProcessingSettingsIntent.hpp>
#include <QWidget>

#include <functional>
#include <memory>
#include <vector>

class QBoxLayout;
class QButtonGroup;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QPixmap;
class QPushButton;
class QResizeEvent;
class QScrollArea;
class QTabBar;
class QTabWidget;
class QTimer;
class QVBoxLayout;

namespace mikai::backend {
class MikaiClient;
}

namespace mplayer {
namespace shell {
class PlayerHost;
}  // namespace shell
namespace quick {
class PlayerController;
}  // namespace quick
}  // namespace mplayer

namespace mplayer {
namespace native {
// Forward-declared: TitlePage only passes a RuntimeSelection by const
// reference; the include lives in TitlePage.cpp.
struct RuntimeSelection;
}  // namespace native
}  // namespace mplayer

namespace mikai::app {

class CoverLabel;
class CoverViewer;
class FailureView;
class PosterBackdrop;
class QualityCache;
class RangePager;
class RateLimitLabel;
class Runner;

/// One title, laid out as the editorial detail page: a sticky header, one
/// scrolling body with a responsive poster/title hero, the release/provider
/// playback workspace, and related/recommended discovery beneath it. The
/// metadata sheet is a dismissible layer over the page, not a second window.
///
/// Quality extraction happens once per episode, only when that episode is
/// opened. The result is cached per embed URL and persisted, so replaying an
/// episode reuses the store instead of re-extracting. The player is driven
/// in-process through `mplayer::quick::PlayerController`.
class TitlePage : public QWidget {
    Q_OBJECT

public:
    /// `detailHint` is an already-fetched AnimeDetail for `ref` (e.g. from
    /// SearchPage's card detail cache). When its ref matches, the redundant
    /// getAnime call is skipped and the player payload is fetched alone.
    TitlePage(Runner& runner, backend::MikaiClient& client, QualityCache& qualityCache,
              const QString& ref, const QString& posterHint = {},
              const backend::AnimeDetail& detailHint = {}, QWidget* parent = nullptr,
              std::optional<PlaybackLink> pendingLink = std::nullopt);
    ~TitlePage() override;

    /// Live episode records retained by visible tabs, players and pending work.
    /// The count excludes expired weak diagnostics and is useful for bounded-
    /// memory probes without exposing or extending any record's lifetime.
    qsizetype liveEpisodeEntryCount() const;

    void setPendingPlaybackLink(const PlaybackLink& link);

    /// Save the quality cache and close every open player. False when a player
    /// refused its close because native work is still stopping: nothing is
    /// forgotten or deleted and the page stays usable for a retry. Safe to call
    /// twice. `forced` is the destructor path, where destruction cannot be
    /// refused; it still takes every player through its own acknowledged close,
    /// so each core dies before its controller releases it.
    bool shutdown(bool forced = false);
    void escapePage();
    void refreshSharedWatchHistory();
    void refreshSharedFavouriteTeams();

Q_SIGNALS:
    void playbackLinkRequested(const QString& url);
    void backRequested();
    void homeRequested();
    void settingsRequested();
    void genreRequested(const QString& genre);
    void catalogueRequested(const backend::AnimeQuery& query);
    /// The quota chip was activated: open Settings on its Access page.
    void accessSettingsRequested();
    /// One of this page's open players raised a processing-failure remedy that needs the
    /// application's Settings surface. `player` is the controller that raised it, and
    /// the owner answers only while that controller still owns a stream: the page never
    /// keeps it alive and never reads anything off it itself. Nothing here re-extracts a
    /// URL or re-probes a quality.
    void playerProcessingSettingsRequested(mplayer::quick::PlayerController* player,
                                          mplayer::shell::ProcessingSettingsIntent intent);
    /// One episode player needs the AnimeJaNai component setup surface.
    void playerComponentSetupRequested();
    void relatedOpenRequested(const QString& ref, const QString& poster);
    void recentTitleLoaded(const QString& ref, const QString& title, const QString& poster);
    void teamRequested(const QString& ref);

private:
    struct EpisodeEntry {
        QString number;
        QString embedUrl;
        QString label;
        QString kind;
        QPointer<QPushButton> button;
        QPointer<QWidget> watchedMark;
        QPointer<QLabel> typeBadge;
        int stateIndex = -1;
        bool unavailable = false;
        bool paintedCurrent = false;
        bool paintedWatched = false;
    };

    using EpisodeEntryPtr = std::shared_ptr<EpisodeEntry>;

    /// One release tab: its source episodes, visible slots and the pager.
    ///
    /// Shared handles belong to the consumers that can use a record: the tab,
    /// live player, queued extraction callback, or deferred button. Replacing a
    /// tab releases its ownership without invalidating those other consumers.
    struct TabState {
        QString provider;
        QVector<EpisodeEntryPtr> entries;
        /// Only actual numbered sources are indexed. Missing rows are implicit
        /// until their bounded visible range is rendered.
        QMap<int, EpisodeEntryPtr> numberedEntries;
        int numberedTotal = 0;
        int page = 0;
        int pageSize = 0;
        int subpage = 0;
        bool showFullRange = false;
        QString typeFilter;
        QButtonGroup* filterGroup = nullptr;
        QVector<EpisodeEntryPtr> displayed;
        QWidget* subpageHost = nullptr;
        QHBoxLayout* subpageLayout = nullptr;
        QWidget* grid = nullptr;
        QGridLayout* gridLayout = nullptr;
        RangePager* pager = nullptr;
        int columns = 0;
        int rows = 0;
        /// False until the tab's first page is built. A release has one tab per
        /// provider and only one is ever on screen, so the rest stay unbuilt
        /// until they are first shown.
        bool rendered = false;
    };

    /// The `PlayerHost` bridge answering the controller's intent signals.
    /// Declared before PlayerSession: the session owns its host bridge.
    class Host;

    /// One open player window and the episode it is currently on.
    ///
    /// Defined here (not in TitlePagePlayerSession.cpp) because sessions_ owns
    /// them through std::unique_ptr: ~TitlePage destroys the vector in
    /// TitlePage.cpp, so the type must be complete there. The destructor is
    /// declared here and defined out of line where Host is complete, so the
    /// host bridge is destroyed with its session and no manual delete remains.
    struct PlayerSession {
        ~PlayerSession();
        std::unique_ptr<Host> host;
        QPointer<mplayer::quick::PlayerController> controller;
        /// The episode the player is on right now, for stream recovery. A dub/sub
        /// switch replaces it, so recovery must not rewind to the opening episode.
        EpisodeEntryPtr entry = nullptr;
        /// True from the moment this player asks for a runtime until the wait has
        /// been answered, so a second request from the same controller joins the one
        /// wait instead of starting another resolution.
        bool runtimePending = false;
        /// The resolution this session started, valid only while it is still
        /// waiting. Released on the terminal answer, on disposal and on a superseded
        /// completion, so a closed player cannot keep the one process resolution -
        /// and cannot clear the resolution its replacement is running either.
        mplayer::native::ResolutionLease runtimeResolution;
        bool runtimeResolutionHeld = false;
        int runtimeSequence = 0;
        int sourceSequence = 0;
        QVector<QVariantMap> playlist;
        /// Stable identity, handed out once at creation and never reused, so a
        /// queued signal or worker reply looks the session up by id instead of
        /// holding a pointer that may already be freed (and its address reused).
        quint64 id = 0;
    };

    /// What a two-task title load has collected so far. Shared by both halves
    /// and read only on the GUI thread, so it needs no lock.
    struct LoadState {
        backend::AnimeDetail detail;
        backend::PlayerResult player;
        QString error;
        bool hasDetail = false;
        bool hasPlayer = false;
    };

    /// What the page's own status line currently stands for. The line is
    /// restated from this after a language switch instead of keeping translated
    /// text that would then be stale.
    enum class BaseStatus { Empty, Loading, Licensed, NoReleases, NoSources, SharedReleaseUnavailable, Raw };

    /// What the cover is showing, so a switch can re-word the fallback without
    /// touching a pixmap that has already landed.
    enum class CoverState { Loading, Missing, Ready };

    void buildUi();
    void buildHeader();
    void buildBody();
    void buildHero();
    void buildEpisodeWorkspace();
    void buildDiscovery();
    void buildDetailsSheet();
    /// Applies the one responsive decision the page has: the compact hero below
    /// `kTitleCompactBreakpoint`, and with it the poster size, the hero axis and
    /// the page inset. Nothing here rebuilds content or refetches anything.
    void applyResponsiveLayout();
    /// Sizes the overview's scroll widget from the column's preferred height at
    /// the current width, so no child's minimum can become scrollable emptiness.
    void reflowOverviewHeight();
    /// A coalesced reflow for changes that land after the layout pass that
    /// caused them (a wrap, an expanded synopsis, a shown watch panel).
    void scheduleOverviewReflow();
    /// Places the fixed details layer and its right-hand sheet over the page.
    void updateDetailsGeometry();
    /// Sizes and lowers the cached composite behind the hero's actual bounds.
    void updateBackdrop();
    /// Re-resolves the title page's scoped QSS after the `compact` property
    /// changed. Only property selectors need this; no widget is rebuilt.
    void repolishTitleSubtree();
    void load();
    /// Hand the page its title once both halves of a two-task load have landed.
    void joinLoad(const std::shared_ptr<LoadState>& state);
    void onLoaded(const backend::AnimeDetail& detail, const backend::PlayerResult& player);
    void onError(const backend::Failure& failure);

    void populateDetail(const backend::AnimeDetail& detail);
    void populateRelated(const backend::AnimeDetail& detail);
    void loadRecommendations(const backend::AnimeDetail& detail);
    /// `headingKey` is a semantic key ("related", "similar", "recommendation"),
    /// not a word: the heading is worded from it and re-worded from it after a
    /// language switch.
    QWidget* buildRelatedCarousel(
        const QString& headingKey,
        const QVector<std::pair<QString, backend::AnimeSummary>>& entries);
    /// Paints every related poster from the pixels already decoded, and asks
    /// again for the ones whose pixels were decoded for another screen.
    void refreshRelatedPosters();
    /// Asks for one related poster at the ratio its label draws on now.
    void requestRelatedPoster(int index);
    /// Repaints one related poster from its decoded pixels into the corner
    /// radius its surface declares. Never decodes.
    void paintRelatedPoster(int index);
    /// `fromUser` is false when data landing expands the block itself. Only a
    /// toggle the reader pressed scrolls the overview: the recommendations
    /// carousel arriving is not a request to be scrolled away from whatever
    /// they are reading.
    void setRelatedExpanded(bool expanded, bool fromUser = true);
    void toggleDescription();
    QString descriptionPreview() const;
    void refreshDescriptionPreview();
    void scrollToEpisodes();
    void toggleMetadata(bool expanded);
    /// Opens or dismisses the metadata sheet without touching data. The
    /// disclosure button is kept in step when the sheet is dismissed from
    /// anywhere else (scrim, close, Escape).
    void setDetailsOpen(bool open);
    EpisodeEntryPtr makeEpisodeEntry();
    int episodeCount(const TabState& state) const;
    int episodeIndex(const TabState& state, const QString& number) const;
    QString episodeNumberAt(const TabState& state, int index) const;
    EpisodeEntryPtr episodeAt(TabState& state, int stateIndex, int index);
    void selectWatchEntry(EpisodeEntryPtr entry);
    EpisodeEntryPtr firstUsableEntry(int stateIndex) const;
    EpisodeEntryPtr entryForNumber(int stateIndex, const QString& number) const;
    bool entryIsPlayable(const EpisodeEntryPtr entry) const;
    EpisodeEntryPtr preferredEntry(int stateIndex) const;
    void applyEpisodeState(EpisodeEntryPtr entry);
    void refreshEpisodeStates();
    void noteEpisodeStarted(const QString& number);
    void setEpisodeWatched(const QString& number, bool watched);
    /// Stores how far an episode has been watched and marks it watched when it
    /// reaches the end.
    void noteEpisodeProgress(const QString& number, double position, double duration);
    void updateWatchPanel();
    void updateEpisodeLegend();
    /// Real episode count of the active release, restated after a language
    /// switch and after a release change.
    void updateEpisodeSummary();
    QString episodeType(const EpisodeEntryPtr entry) const;
    QString episodeTypeCaption(const QString& type) const;
    void updateLicenseInfo(const backend::PlayerResult& player);

    static QString scoresText(const backend::AnimeDetail& detail);
    /// The caption of one episode from its identifier: a bare number is worded
    /// by the app ("Episode 3", re-worded on a language switch), while an
    /// identifier that already names the episode ("OVA 2") stands as it is.
    static QString episodeCaption(const QString& number);
    QString releaseChipLabel(const backend::Release& release) const;
    void addFavouriteTeamActions(QMenu& menu, const backend::Release& release, const QString& provider);
    const backend::Team* matchingFavouriteTeam(const backend::Release& release,
                                              const std::optional<FavouriteTeam>& favourite) const;
    QString releaseChipToolTip(const backend::Release& release) const;
    void rebuildReleaseChips();
    void setReleaseChipText(QPushButton* chip, const QString& text);
    /// Release chips carry no inline team links; the row stays one chip per
    /// release and each team's browse command lives on this menu.
    void releaseContextMenu(QPushButton* chip, const QPoint& globalPos);
    /// Track-picker label: the team only, no kind and no episode count.
    QString releaseTrackLabel(const backend::Release& release) const;

    void fillEpisodes(int index);
    void fitEpisodeSection();
    /// Queue one fit pass for the end of the current event batch.
    void scheduleFit();
    void renderTabPage(int stateIndex);
    void goToEpisodePage(int stateIndex, int page);
    /// Creates the pill for `entry` and points `entry->button` at it.
    QPushButton* buildEpisodeButton(EpisodeEntryPtr entry, QWidget* grid);
    void reflowGrid(int stateIndex);
    /// Width the episode grid really has: the scroll viewport minus the column
    /// and workspace insets. Never derived from the grid's own width, which a
    /// wider layout leaves stale.
    int availableEpisodeWidth() const;

    void playEpisode(EpisodeEntryPtr entry);
    bool confirmExplicitPlayback();
    void ensureQualities(EpisodeEntryPtr entry,
                         const std::function<void(EpisodeEntryPtr, const QMap<int, QString>&)>& callback,
                         const std::function<void(const backend::Failure&)>& failure = {});
    void finishFetch(const QString& embed, const QMap<int, QString>& qualities,
                     const backend::Failure& failure);
    void markNoSource(EpisodeEntryPtr entry);

    void episodeContextMenu(EpisodeEntryPtr entry, const QPoint& globalPos);
    void copyEpisode(EpisodeEntryPtr entry);
    /// Copies a direct stream link of a known height and says so in the status
    /// line, so a quality row behaves like the rest of the page.
    void copyStreamUrl(const QString& url, int height);
    void openExternalPlayer(EpisodeEntryPtr entry);
    void openExternalStream(EpisodeEntryPtr entry, const QMap<int, QString>& qualities);
    void openEmbedInBrowser(EpisodeEntryPtr entry);
    void probeReleaseQualities();
    /// How a provider ranks for this title right now: the viewer's explicit tab
    /// choice wins outright, and only a page without one re-applies the
    /// configured preference, so a programmatic path does not overrule a click.
    int sessionProviderRank(const QString& provider) const;
    QString firstEmbed(const backend::Release& release) const;
    void applyReleaseQuality(int index, const QMap<int, QString>& qualities, int seq);

    void refreshReleaseChipSizing();

    QVector<QVariantMap> episodeVariants(const QString& number) const;
    QVector<QVariantMap> tabPlaylist(int stateIndex, const QString& number, int* currentIndex);

    void openPlayer(EpisodeEntryPtr entry, const QMap<int, QString>& qualities);
    /// False when the session's player refused its close because native work is
    /// still stopping: the session stays registered so the removal can be
    /// retried, and nothing of it is deleted or forgotten.
    bool closeSession(quint64 sessionId);
    /// Disposes the session named by `sessionId`, or nothing when it is
    /// already gone. Takes the stable id, never a pointer: the session may
    /// have been disposed while a close was spinning the event loop.
    void disposeSession(quint64 sessionId, bool forced);
    /// The registered session with this id, or nullptr when it was disposed.
    /// Every queued signal and worker reply resolves through here at fire time.
    PlayerSession* sessionById(quint64 id);
    /// True only while `session` is still registered. The pointer must be
    /// readable at entry (a host owned by the session, or a lookup that just
    /// succeeded); a pointer freed since it was captured fails the check
    /// instead of being trusted.
    bool isLiveSession(PlayerSession* session);
    void requestRuntime(PlayerSession* session);
    /// Runs the resolution this session answered by starting, and reports its
    /// terminal state to the same session: play, or name the reason.
    void runSessionRuntimeResolution(PlayerSession* session);
    /// Subscribes the session to the resolution the app is already running. The
    /// subscription is registered against the page, so a page that goes away
    /// discards its waiters instead of touching players that are gone.
    void answerSessionWhenSettled(PlayerSession* session);
    /// Answers one session's runtime wait once the resolution has published its
    /// terminal state: the session's own source opens, or the named reason is
    /// shown. Runs at most once per wait.
    void answerSessionResolved(PlayerSession* session,
                               const mplayer::native::RuntimeSelection& selection,
                               const QString& reason = {});
    /// Releases the resolution a session holds, on its terminal answer, on its
    /// disposal and on a superseded completion. A stale release is a no-op, so it
    /// can never clear the resolution a newer owner is running.
    void releaseSessionResolution(PlayerSession* session);
    void requestSkipSegments(PlayerSession* session);
    void recoverStream(PlayerSession* session);
    void switchPlayerVariant(PlayerSession* session, const QString& embed, const QString& label);
    void probeTrackQuality(PlayerSession* session, const QString& embed);
    void playEpisodeFrom(PlayerSession* session, const QVariantMap& item, int index);

    /// Paints the cover and its details thumbnail from `coverPixmap_`. The
    /// rounded copies are produced once per size, never per paint.
    void applyCoverPixmap();
    void loadCover(const QString& url, bool allowHint);
    void onCoverFailed(const QString& url, bool allowHint, const QString& reason);
    void coverContextMenu(const QPoint& globalPos);
    void copyCoverUrl();
    void saveCover();
    void openCoverViewer();

    /// Raw, untranslated status line: the failure line the backend produced.
    void setStatus(const QString& text);
    /// The status line for a state the app words itself, kept as a state so a
    /// language switch restates it.
    void setStatusKind(BaseStatus kind);
    QString baseStatusText(BaseStatus kind) const;
    QString relatedHeadingText(const QString& key) const;
    /// Re-words the cover's loading/missing fallback; a landed pixmap is left.
    void applyCoverFallback();
    void flashStatus(const QString& text, bool failure = false);

    /// Restates every static caption in place after a LanguageChange. The loaded
    /// title, the release/episode selection, the expansion toggles, the scroll
    /// position, the open players and every task in flight are left exactly as
    /// they were: nothing is reloaded, refetched or rebuilt from data.
    /// Re-measures every action group from the captions and fonts live now.
    void refreshActionWidths();
    void retranslateUi();
    /// Facts, scores, details rows and links, rebuilt from the retained detail.
    void refreshDetailTexts();
    void refreshLinkTexts();
    /// Carousel headings, pager tooltips, relation captions and poster
    /// fallbacks, keeping every painted poster and the carousels themselves.
    void refreshRelatedTexts();
    /// Release kind labels and chips, keeping the selection and any quality
    /// suffix a probe already appended.
    void refreshReleaseTexts();
    /// Provider tab names and every episode pill's label and tooltip.
    void refreshEpisodeTexts();

protected:
    bool event(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

    Runner& runner_;
    backend::MikaiClient& client_;
    QualityCache& qualityCache_;
    QString ref_;
    QString favouriteRef_;
    QString posterHint_;
    bool closed_ = false;

    QVector<backend::Release> releases_;
    WatchHistory watchHistory_;
    FavouriteTeams favouriteTeams_;
    std::optional<PlaybackLink> pendingPlaybackLink_;
    QString resolvedOpeningEpisode_;
    QString resolvedOpeningTimeEpisode_;
    std::optional<int> resolvedOpeningTimeSec_;
    QVector<TabState> tabStates_;
    // Weak diagnostic/translation index; never owns an episode. Amortized
    // pruning bounds expired control blocks across long browsing sessions.
    std::vector<std::weak_ptr<EpisodeEntry>> entryRegistry_;
    std::size_t nextEntryRegistryPrune_ = 64;

    QWidget* header_ = nullptr;
    QWidget* headerRow_ = nullptr;
    /// The header's outer row and its inset controls: the outer side margins are
    /// what centre the capped row, so they are re-applied on a width change.
    QHBoxLayout* headerOuterLayout_ = nullptr;
    QHBoxLayout* headerRowLayout_ = nullptr;
    /// The scroll content and its one column. `body_` is capped at the content
    /// width and centred by the scroll area; `column_` fills it.
    QWidget* body_ = nullptr;
    QWidget* column_ = nullptr;
    bool adultConfirmed_ = false;
    QVBoxLayout* columnLayout_ = nullptr;
    QWidget* hero_ = nullptr;
    QBoxLayout* heroLayout_ = nullptr;
    QWidget* heroActionContextHost_ = nullptr;
    QWidget* heroPosterHost_ = nullptr;
    QLabel* studio_ = nullptr;
    /// Poster-derived atmosphere behind the hero. Custom-painted from a cached
    /// downscale, so no paint path blurs or rescales the real cover.
    PosterBackdrop* backdrop_ = nullptr;
    QWidget* disclosureRow_ = nullptr;
    /// Metadata sheet: the full-page layer, its dimming scrim, the right-hand
    /// panel and the scrolling content widget the facts grid is built into.
    QWidget* detailsOverlay_ = nullptr;
    QPushButton* detailsScrim_ = nullptr;
    QWidget* detailsPanel_ = nullptr;
    QWidget* detailsHeaderHost_ = nullptr;
    QLabel* detailsHeading_ = nullptr;
    QPushButton* detailsClose_ = nullptr;
    QScrollArea* detailsScroll_ = nullptr;
    QLabel* detailsThumb_ = nullptr;
    QLabel* detailsTitle_ = nullptr;
    QLabel* detailsOriginal_ = nullptr;
    QLabel* detailsScore_ = nullptr;
    QWidget* detailsFactsHost_ = nullptr;
    QVBoxLayout* detailsFactsLayout_ = nullptr;
    bool detailsOpen_ = false;

    /// Episode section: its full-width header, the real watch panel for the
    /// active provider, and the provider tabs holding the pill grids.
    QWidget* episodesHost_ = nullptr;
    QWidget* playbackControls_ = nullptr;
    QWidget* episodeHeaderHost_ = nullptr;
    QLabel* episodeCount_ = nullptr;
    QLabel* episodeAvailability_ = nullptr;
    QLabel* episodeStatus_ = nullptr;
    QLabel* nextAiring_ = nullptr;
    QLabel* licenseInfo_ = nullptr;
    backend::PlayerResult player_;
    QWidget* watchPanel_ = nullptr;
    QBoxLayout* watchLayout_ = nullptr;
    QLabel* watchEpisode_ = nullptr;
    QLabel* watchMeta_ = nullptr;
    QWidget* watchProgress_ = nullptr;
    QPushButton* watchButton_ = nullptr;
    /// Hero-level shortcut to the selected episode's existing watch action.
    QPushButton* heroWatchButton_ = nullptr;
    /// The manual mark: checked while the selected episode is watched.
    QPushButton* watchWatchedButton_ = nullptr;
    EpisodeEntryPtr watchEntry_ = nullptr;
    /// The three-item legend under the provider tabs, and its captions.
    QWidget* episodeLegend_ = nullptr;
    QLabel* legendCurrent_ = nullptr;
    QLabel* legendWatched_ = nullptr;
    QLabel* legendUnavailable_ = nullptr;

    bool compact_ = false;
    bool narrow_ = false;
    /// Guards `applyResponsiveLayout` against re-entering itself through the
    /// layout invalidation its own margin/axis changes post.
    bool applyingLayout_ = false;
    bool overviewReflowPending_ = false;
    QSize coverAppliedSize_;
    /// The device ratio the cover frame was painted at; a screen change
    /// repaints it just like a size change does.
    qreal coverAppliedDpr_ = 0.0;

    CoverLabel* cover_ = nullptr;
    QLabel* heading_ = nullptr;
    QLabel* subtitle_ = nullptr;
    /// The page's own failure surface: a title that could not be loaded says so
    /// where the title would have been, with the code and a retry, instead of
    /// leaving the cover on its loading text.
    FailureView* failure_ = nullptr;
    QLabel* facts_ = nullptr;
    QLabel* scores_ = nullptr;
    QLabel* description_ = nullptr;
    int descriptionPreviewWidth_ = -1;
    QPushButton* descriptionButton_ = nullptr;
    QPushButton* metaButton_ = nullptr;
    QPushButton* relatedButton_ = nullptr;
    QWidget* discoveryHost_ = nullptr;
    QLabel* discoveryHeading_ = nullptr;
    /// The scrolling sheet content widget; `titleDetails` carries its name.
    QWidget* metaHost_ = nullptr;
    QWidget* links_ = nullptr;
    QWidget* relatedHost_ = nullptr;
    QVBoxLayout* relatedLayout_ = nullptr;
    QTabWidget* tabs_ = nullptr;
    QTabBar* providerBar_ = nullptr;
    QWidget* releaseChipsHost_ = nullptr;
    QLabel* releaseSelectorHeading_ = nullptr;
    QLabel* providerSelectorHeading_ = nullptr;
    QVBoxLayout* releaseRowsLayout_ = nullptr;
    QButtonGroup* releaseGroup_ = nullptr;
    QVector<QPushButton*> releaseChips_;
    /// The row's kind captions, keyed by the raw kind, so a switch re-words
    /// them without rebuilding the rows.
    QVector<QPair<QString, QPointer<QLabel>>> releaseKindLabels_;
    QPushButton* backButton_ = nullptr;
    QPushButton* homeButton_ = nullptr;
    QPushButton* settingsButton_ = nullptr;
    QLabel* episodesHeading_ = nullptr;
    QLabel* headerTitle_ = nullptr;
    QPushButton* headerWatchButton_ = nullptr;
    QLabel* status_ = nullptr;
    QScrollArea* overviewScroll_ = nullptr;
    RateLimitLabel* rateLabel_ = nullptr;
    /// One coalescing timer behind fitEpisodeSection: a title load queues a fit
    /// per tab, and each fit resizes each grid, which queues another fit.
    QTimer* fitTimer_ = nullptr;
    /// The height the last fit settled on, so a repeat of the same layout does
    /// not re-measure and re-set it.
    int fittedHeight_ = 0;

    QPixmap coverPixmap_;
    QString coverUrl_;
    CoverState coverState_ = CoverState::Loading;
    /// The already-fetched detail for ref_, if the caller had one. When it is
    /// set, load() skips the redundant getAnime call.
    backend::AnimeDetail detailHint_;
    bool hasDetailHint_ = false;
    /// The detail the page painted from, retained so a language switch can
    /// re-word its captions without asking the backend for it again.
    backend::AnimeDetail detail_;
    bool hasDetail_ = false;
    /// Whether the page is currently showing a failure, so a language switch
    /// re-words only that failure's context clause (the widget re-words the
    /// rest itself) and never re-shows or re-classifies it.
    bool hasFailure_ = false;
    CoverViewer* coverViewer_ = nullptr;
    /// The description as the backend sent it; the shown text is derived from
    /// it, including the missing-description fallback.
    QString rawDescription_;
    QString fullDescription_;
    bool descriptionExpanded_ = false;
    QString baseStatus_;
    BaseStatus statusKind_ = BaseStatus::Empty;

    int releaseProbeSeq_ = 0;
    int activeRelease_ = -1;
    QMap<int, int> releaseQuality_;
    QSet<int> releaseProbed_;
    /// The provider tab the viewer picked while this title is open, so switching
    /// to another release rebuilds the tabs without dropping the choice. Empty
    /// until a real tab change; cleared when a different title loads.
    QString chosenProvider_;

    /// Owned sessions: erasing the unique_ptr destroys the session and its
    /// host bridge. The controller is a QObject child of the page and is weakly
    /// held here; all callbacks re-resolve the session by id before using it.
    std::vector<std::unique_ptr<PlayerSession>> sessions_;
    /// Next stable session id; never reused, so a disposed id can never name
    /// a replacement session.
    QHash<QString, quint64> episodeProgressOwners_;
    quint64 nextSessionId_ = 1;
    QMap<QString, QVector<EpisodeEntryPtr>> fetchWaiters_;
    struct TrackWaiter {
        quint64 sessionId = 0;
        int sourceSequence = 0;
        EpisodeEntryPtr entry = nullptr;
        QString sourceEmbed;
    };
    QMap<QString, QVector<TrackWaiter>> trackWaiters_;
    QSet<QString> trackProbesInFlight_;
    /// The caller waiting on an in-flight extraction, kept per episode because
    /// the same embed can be awaited by a pill and by an open player at once.
    struct QualityCompletion {
        std::function<void(EpisodeEntryPtr, const QMap<int, QString>&)> success;
        std::function<void(const backend::Failure&)> failure;
    };
    QMap<EpisodeEntryPtr, QVector<QualityCompletion>> entryCallbacks_;

    /// What each related carousel registered when it was built, so a language
    /// switch re-words the captions in place. Rebuilding the carousels instead
    /// would drop every poster already fetched and restart their downloads, so
    /// the headings, pager tooltips, relation captions and still-empty poster
    /// fallbacks are kept here. Loaded source pixmaps are retained so appearance
    /// changes can repaint the related artwork without another download.
    QVector<QPair<QString, QPointer<QLabel>>> relatedHeadings_;
    QVector<QPair<QPointer<QPushButton>, QPointer<QPushButton>>> relatedPagerButtons_;
    QVector<QPair<QString, QPointer<QLabel>>> relatedKindLabels_;
    QVector<QPointer<QLabel>> relatedPosterLabels_;
    /// One poster of a related carousel: the URL it waits for, the pixels last
    /// decoded for it and the ratio those pixels were decoded at. The ratio is
    /// the point: a raster is never re-tagged onto another screen, and a slot
    /// whose pixels are stale is asked for again at the ratio it now draws at.
    struct RelatedPoster {
        QPointer<QLabel> label;
        QString url;
        QPixmap pixmap;
        qreal decodedDpr = 0.0;
        /// True while a decode for the label's current ratio is on its way, so
        /// a second ratio event does not queue the same request twice.
        bool pending = false;
    };
    QVector<RelatedPoster> relatedPosters_;
};

}  // namespace mikai::app
