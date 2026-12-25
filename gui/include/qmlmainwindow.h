#pragma once

#include "uprightpicture.h"
#include "streamsession.h"
#include "settings.h"

#include <QElapsedTimer>
#include <QMutex>
#include <QRectF>
#include <QAtomicInteger>
#include <QWindow>
#include <QQuickWindow>
#include <QPointF>
#include <QPointer>
#include <QSGTextureProvider>
#include <QLoggingCategory>
#include <deque>
#include <vector>
#include <atomic>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext_vulkan.h>
#include <libplacebo/opengl.h>
#include <libplacebo/options.h>
#include <libplacebo/vulkan.h>
#include <libplacebo/renderer.h>
#include <libplacebo/shaders/custom.h>
#include <libplacebo/utils/frame_queue.h>
#include <libplacebo/log.h>
#include <libplacebo/cache.h>
}

#include <vulkan/vulkan.h>
#if defined(Q_OS_LINUX)
#include <xcb/xcb.h>
#include <vulkan/vulkan_xcb.h>
#include <vulkan/vulkan_wayland.h>
#elif defined(Q_OS_MACOS)
#include <vulkan/vulkan_metal.h>
#elif defined(Q_OS_WIN)
#include <vulkan/vulkan_win32.h>
#endif

Q_DECLARE_LOGGING_CATEGORY(chiakiGui);

class Settings;
class StreamSession;
class FrameGen;
class QmlBackend;
class QOffscreenSurface;
class QOpenGLContext;
class QOpenGLFramebufferObject;
class QWidget;
class QLabel;
class QVBoxLayout;
class QHBoxLayout;
class QFrame;
class StatsOverlayWidget;
class BufferedPlaybackPacerThread;
class DeferredPresentPacerThread;
class DeferredSwapThread;

class QmlMainWindow : public QWindow
{
    Q_OBJECT
    Q_PROPERTY(bool hasVideo READ hasVideo NOTIFY hasVideoChanged)
    Q_PROPERTY(int droppedFrames READ droppedFrames NOTIFY droppedFramesChanged)
    Q_PROPERTY(bool keepVideo READ keepVideo WRITE setKeepVideo NOTIFY keepVideoChanged)
    Q_PROPERTY(bool loadingTransitionComplete READ loadingTransitionComplete NOTIFY loadingTransitionCompleteChanged)
    Q_PROPERTY(VideoMode videoMode READ videoMode WRITE setVideoMode NOTIFY videoModeChanged)
    Q_PROPERTY(float ZoomFactor READ zoomFactor WRITE setZoomFactor NOTIFY zoomFactorChanged)
    Q_PROPERTY(VideoPreset videoPreset READ videoPreset WRITE setVideoPreset NOTIFY videoPresetChanged)
    Q_PROPERTY(bool directStream READ directStream NOTIFY directStreamChanged)
    Q_PROPERTY(int runtimeRendererBackend READ runtimeRendererBackend CONSTANT)
    /**
     * The window the app's QML is drawn into: offscreen, through a render control, so it never counts as
     * visible itself (this window does). An item's Window.window is this one in the main window.
     */
    Q_PROPERTY(QObject *quickWindow READ quickWindowObject CONSTANT)
    /** This system can hand the app a key while another program is in front (globalhotkey.h): Windows and macOS. */
    Q_PROPERTY(bool systemKeys READ systemKeys CONSTANT)
    /** The clips' key could not be had from the system: another program has it. */
    Q_PROPERTY(bool clipKeyRefused READ clipKeyRefused NOTIFY clipKeyRefusedChanged)
    Q_PROPERTY(double queueDepthAverage READ queueDepthAverage NOTIFY queueDepthAverageChanged)
    Q_PROPERTY(double pendingFrameAge READ pendingFrameAge NOTIFY pendingFrameAgeChanged)

public:
    enum class UpdateRequestReason {
        Unknown,
        SceneChanged,
        RenderRequested,
        Timer,
        QueueStoredFrame,
        QueueReset,
        PendingFrame,
        Replay,
        PlaceboReset,
        FinalizePending,
        NoSwapchain,
        VSync
    };
    Q_ENUM(UpdateRequestReason);

    enum class VideoMode {
        Normal,
        Stretch,
        Zoom
    };
    Q_ENUM(VideoMode);

    enum class VideoPreset {
        Fast,
        Default,
        HighQuality,
        HighQualitySpatial,
        HighQualityAdvancedSpatial,
        Custom
    };
    Q_ENUM(VideoPreset);

    QmlMainWindow(Settings *settings,  bool exit_app_on_stream_exit = false);
    QmlMainWindow(const StreamSessionConnectInfo &connect_info);
    ~QmlMainWindow();
    void updateWindowType(WindowType type);
    void setSettings(Settings *new_settings);

    bool hasVideo() const;
    int droppedFrames() const;
    /** Pictures the screen showed in the last second (counted where a new one is drawn); -1 without a stream. */
    int shownFps() const { return shown_fps; }
    /** Pictures that arrived from the decoder in the last second; -1 without a stream. */
    int arrivingFps() const { return arriving_fps; }
    void increaseDroppedFrames();

    bool directStream() const;
    int runtimeRendererBackend() const { return static_cast<int>(render_backend); }
    QObject *quickWindowObject() const { return quick_window; }
    bool loadingTransitionComplete() const { return loading_transition_complete.loadAcquire() != 0; }

    bool keepVideo() const;
    void setKeepVideo(bool keep);

    VideoMode videoMode() const;
    void setVideoMode(VideoMode mode);

    float zoomFactor() const;
    void setZoomFactor(float factor);

    double queueDepthAverage() const;
    double pendingFrameAge() const;
    /** Pictures made in between a second (smoother motion), as of the last second; -1 while none are made. */
    int framesMadeInBetween() const;
    QString describePlaceboDiscardReason(qint64 now_us) const;

    bool amdCard() const;
    bool nvidiaCard() const;
    bool wasMaximized() const { return was_maximized; };
    bool isWindowAdjustable() const { return is_window_adjustable; }
    void setWindowAdjustable(bool adjustable) { is_window_adjustable = adjustable; }

    void fullscreenTime();
    void normalTime();
    /** Full screen or back, as F11 or a double click does it: the stream menu's Full screen. */
    Q_INVOKABLE void toggleFullscreen();

    bool isStreamWindowAdjustable() { return is_stream_window_adjustable; }
    void setStreamWindowAdjustable(bool adjustable) { is_stream_window_adjustable = adjustable; }

    QmlBackend *getBackend();

    VideoPreset videoPreset() const;
    void setVideoPreset(VideoPreset mode);

    Q_INVOKABLE void grabInput();
    Q_INVOKABLE void releaseInput();
    Q_INVOKABLE void requestOverlayUpdate();
    Q_INVOKABLE void setOverlayInteractionActive(bool active);
    /**
     * A stream scene on this screen that takes input (the lobby, StreamView): the mouse and touch
     * go to it instead of the game, and with `keys` (Just talk: no game shared) the keyboard too.
     */
    Q_INVOKABLE void setSceneInput(bool pointer, bool keys);
    Q_INVOKABLE void setStatsOverlayActive(bool active);
    Q_INVOKABLE void noteLoadingTransitionComplete();
    Q_INVOKABLE void presentStartupWarmupFrame(unsigned width, unsigned height, bool hdr);
    /**
     * Going live: the item (a ShaderEffectSource of the display drawn at stream size)
     * whose picture is laid over the game picture of the stream; null for none.
     */
    Q_INVOKABLE void setLiveOverlay(QQuickItem *item, bool upright = false);
    /** A stream scene covers the stream's picture: the game is left out of it. */
    Q_INVOKABLE void setLiveScene(bool active, bool upright = false) { live_captures[upright ? 1 : 0].scene_active.storeRelease(active ? 1 : 0); }
    /**
     * Where the game goes in the upright picture (parts of its width and height), and how it is cut there:
     * `whole` shows all of it, else it fills the place, `zoom` times closer, around `focus` (parts of the
     * game picture). Around it: a blurred copy of the game with `blurred`, else black.
     */
    Q_INVOKABLE void setUprightGame(const QRectF &place, bool whole, const QPointF &focus, double zoom, bool blurred);
    void armVerbosePlaceboQuietWindow();
    bool startupWarmupFrameActive() const { return startup_warmup_frame_active; }

public slots:
    void resetPlaceboQueue();
    void schedulePlaceboReset();
    void queuePlaceboReset(bool preserve_timeline);

    void updatePlacebo();
    void updateVSync();
    void updateVulkanDeferredSwap();
    void show();
    /** This start is not about one's own console: none is connected to by itself. */
    void cancelAutoConnect();
    /** Joins a shared session right away (the "join" command line command). */
    void joinCoPlay(const QString &invite, const QString &name, bool controller_only);
    /** The share command: hosts a window (part of its title), "screen", "test", or the first game. */
    void shareThisComputer(const QString &what);
    void presentFrame(ChiakiFfmpegFrame frame, int32_t frames_lost, qint64 decoder_delivery_us = 0);

    AVBufferRef *vulkanHwDeviceCtx();

    bool systemKeys() const;
    bool clipKeyRefused() const { return clip_key_refused; }

signals:
    void clipKeyRefusedChanged();
    void hasVideoChanged();
    void droppedFramesChanged();
    /** shownFps() and arrivingFps(), once a second. */
    void frameRatesChanged();
    void keepVideoChanged();
    void videoModeChanged();
    void zoomFactorChanged();
    void videoPresetChanged();
    void menuRequested();
    /** Ctrl+T (⌘T): the Play Together chat. */
    void chatRequested();
    /** With a session every grabInput() is forgotten: what still lies over the game takes the input anew now. */
    void inputHoldsDropped();
    void directStreamChanged();
    void queueDepthAverageChanged();
    void pendingFrameAgeChanged();
    void loadingTransitionCompleteChanged();
    void statsOverlayActiveChanged();

private:
    friend class BufferedPlaybackPacerThread;
    friend class DeferredPresentPacerThread;
    friend class DeferredSwapThread;

    struct PendingFrameEntry;

    bool makeOpenGLContextCurrent();
    void doneOpenGLContextCurrent();

    void init(Settings *settings, bool exit_app_on_stream_exit = false);
    pl_gpu placeboGpu() const;
    void update();
    void scheduleUpdate(bool force = false);
    void scheduleUpdate(bool force, UpdateRequestReason reason);
    void scheduleBufferedUpdate();
    void scheduleBufferedUpdate(UpdateRequestReason reason);
    void updateStatsOverlayGeometry();
    bool statsOverlayActive() const { return stats_overlay_visible; }
    void armQuickNeedSync(const char *reason);
    void scheduleRenderIfBacklog(UpdateRequestReason reason = UpdateRequestReason::PendingFrame);
    void handleBufferedPlaybackWake(qint64 timer_fire_us);
    void completeStartupVideoVisibility(quint64 generation);
    bool throttleFramePresentation(double interval_s);
    void handleDeferredPresentWake(qint64 timer_fire_us);
    bool enqueueDeferredSwap(qint64 submit_begin_us,
                             int queue_depth_at_submit,
                             int depth_limit,
                             bool pending_frame_waiting,
                             bool pending_overflow_waiting,
                             qint64 present_interval_us,
                             qint64 present_submit_interval_us);
    void finalizeDeferredPresentIfIdle();
    void processDeferredSwapTask(qint64 submit_begin_us,
                                 int queue_depth_at_submit,
                                 int depth_limit,
                                 bool pending_frame_waiting,
                                 bool pending_overflow_waiting,
                                 qint64 present_interval_us,
                                 qint64 present_submit_interval_us);
    void drainDeferredSwaps();
    void setStreamMaxFPS(unsigned int max_fps);
    void createSwapchain();
    void destroySwapchain();
    void resizeSwapchain();
    void updateSwapchain();
    void drainRenderThread();
    void sync();
    void beginFrame();
    void endFrame();
    void render();
    // Clears the Vulkan startup marker once Vulkan has presented a frame; callable from any thread
    void confirmVulkanStartup();
    /**
     * Waits until the timeline semaphore reaches the value, for at most budget_ns: in short slices,
     * asking its counter between them, since a driver can miss the wake-up of vkWaitSemaphores
     * (AMD on Windows: This computer froze the app, 0.9.7 to 0.9.8).
     */
    VkResult waitTimelineSemaphore(VkSemaphore sem, uint64_t value, uint64_t budget_ns);
    void handleVulkanDeviceLost(const QString &reason);
    void handleVulkanRendererFallback(const QString &title, const QString &message, const QString &fallback_reason);
    void applyPendingFrame();
    void queuePendingFrameRelease();
    bool applyPendingFrameIfQueueHasCapacity();
    bool hasPendingFrame() const;
    bool hasPendingFrameOverflow();
    bool pendingFrameOverflowEnabled() const;
    int effectiveQueueDepthLimit() const;
    int pendingFrameOverflowLimit(int submission_depth_limit) const;
    void clearPendingFrameStateLocked();
    void prunePendingFramesBeforeLocked(double cutoff_pts);
    void insertPendingOverflowLocked(PendingFrameEntry entry);
    bool takePendingFrameLocked(PendingFrameEntry &entry);
    bool dropPendingFrameLocked();
    void resetQueueDepthTracking();
    bool promotePendingFrameFromOverflowLocked();
    bool storePendingFrame(ChiakiFfmpegFrame &frame, bool take_ownership = false, bool synthetic_warmup = false);
    bool storeResetSeedFrame(const AVFrame *frame, double pts, float duration, quint64 generation);
    bool storeResetSeedFromPendingFrame(quint64 generation);
    bool cloneNewestPendingFrameLocked(AVFrame *&clone, double &pts, float &duration, uint64_t *stored_us = nullptr);
    bool applyKeptFrameSnapshot();
    bool applyResetSeedFrame(quint64 generation);
    bool queueStoredFrame(AVFrame *frame, double pts, float duration,
                          void (*discard_cb)(const struct pl_source_frame *),
                          bool synthetic_warmup = false);
    void refreshPendingFrameAge();
    void snapshotPendingFrame();
    bool handleShortcut(QKeyEvent *event);
    /** This key (QKeySequence's portable text, "" for none) was pressed, and the keyboard does not play the game with it. */
    bool isShortcut(const QKeyEvent *event, const QString &key) const;
    /** Shows the statistics at their last level, or hides them: the key, in the window or from the system. */
    void toggleStreamStats();
    /** Takes the statistics' key from the system while sharing this computer, lets go of it otherwise. */
    void updateStatsHotkey();
    QElapsedTimer stats_toggled;
    class GlobalHotkey *stats_hotkey = nullptr;
    /** The clips' key from the system (Settings: clipKey), while something plays. */
    void updateClipHotkey();
    class GlobalHotkey *clip_hotkey = nullptr;
    /** The viewer queue's "Round over" key, while the queue is on. */
    class GlobalHotkey *queue_hotkey = nullptr;
    void updateQueueHotkey();
    bool clip_key_refused = false;
    bool event(QEvent *event) override;
    QObject *focusObject() const override;
    void updateQueueDepthAverage(int depth);
    void updatePendingFrameAge(double age);
    void snapshotLastFrame(AVFrame *frame, double pts, float duration, bool take_ownership = false);
    void clearSnapshotFrame();
    bool hasBufferedWork();
    bool enqueueKeptFrame(double queue_pts_origin_hint, bool deinterlace_enabled, double &used_origin);
    double queuePtsOriginCached() const;
    void setQueuePtsOriginCached(double queue_pts_origin);
    const struct pl_filter_config *effectiveFrameMixerConfig(const struct pl_render_params *render_params = nullptr) const;
    bool effectiveFrameMixerEnabled(const struct pl_render_params *render_params = nullptr) const;
    bool configuredFrameMixerEnabledForScheduling() const;
    bool has_video = false;
    struct pl_queue_params qparams;
    struct pl_frame_mix frame_mix;
    // frame_mix points at frames owned by placebo_queue, and pl_queue_reset frees them, so
    // render() marks the mix in use until it returns; both guarded by placebo_state_mutex
    bool frame_mix_in_use = false;
    // A timestamp rollback that arrived while frame_mix was in use; the next stored frame resets
    // the queue for it. Guarded by placebo_state_mutex
    bool queue_rollback_pending = false;
    quint64 placebo_queue_resets = 0;
    // The moment last asked of the queue, and in which of its timelines (placebo_queue_resets). Guarded
    // by placebo_state_mutex
    double queue_last_pts = 0.0;
    quint64 queue_last_pts_resets = ~quint64(0);
    // Direct rendering retains the displayed mapping and replaces only pending input. Read on every
    // thread; changed only by the render thread, at the start of a draw (syncFrameDelivery())
    std::atomic<bool> bypass_frame_queue{true};
    // What the settings ask for, read on the main thread (readFrameDeliverySettings()) for the render
    // thread: direct delivery, unless smoother motion is on or the frame queue is chosen
    std::atomic<bool> direct_delivery_wanted{true};
    std::atomic<int> smooth_motion_setting{0}; // SmoothMotion
    QMutex direct_frame_mutex;
    AVFrame *direct_pending_frame = nullptr;
    struct pl_frame direct_frame = {};
    QAtomicInteger<int> direct_frame_reset = 0;
    uint64_t ts_start = 0;
    double queue_pts_origin = -1.0;
    double newest_queued_frame_pts = -1.0;
    bool playback_started = false;
    bool preserve_playback_timeline = false;
    bool was_maximized = false;
    bool amd_card = false;
    bool nvidia_card = false;
    bool direct_stream = false;
    std::atomic<qint64> queue_pts_origin_cached_us = -1;
    uint64_t next_frame_target_us = 0;
    double last_throttle_interval_s = 0.0;
    QAtomicInteger<int> present_backpressure_active = 0;
    QAtomicInteger<int> present_pace_timer_rearm = 0;
    QAtomicInteger<int> present_pacing_reset_pending = 0;
    QAtomicInteger<int> ui_priority_update_pending = 0;
    QAtomicInteger<int> overlay_interaction_active = 0;
    bool keep_video = false;
    RenderBackend render_backend = RenderBackend::Vulkan;
    int grab_input = 0;
    /** setSceneInput(): the scene on the screen has the pointer, and the keys. */
    bool scene_pointer = false;
    bool scene_keys = false;
    /**
     * The mouse caught for a game: the pointer stays where it is and is not seen, and this
     * window takes how far the mouse moved instead. For a guest who plays the host's game with
     * mouse and keyboard (Game: StreamSession::CoPlayKeyMouseMove), or for mouse and keyboard
     * as a controller (Pad: KeyMouse), while playing or while trying it in the settings.
     * Desktop is not caught at all: a guest controls the host's computer (remote desktop), the
     * pointer stays free and seen, and where it is over the picture is the host's pointer.
     */
    enum class MouseCatch { None, Game, Pad, Desktop };
    MouseCatch mouse_catch = MouseCatch::None;
    // Where the system has no way of holding the pointer, it is put back in the window's middle
    bool key_mouse_recentering = false;
    bool key_mouse_have_last = false;
    QPoint key_mouse_last;
    /** What a guest's game still has to get of the mouse's way: it takes whole steps. */
    QPointF key_mouse_rest;
    MouseCatch wantedMouseCatch() const;
    /** Catches the mouse or lets it go, as things are now. */
    void updateMouseCatch();
    /**
     * Remote desktop: this computer's pointer hidden where it is over the picture (the other computer's
     * own is drawn in it), shown over the bars around it and wherever the other one is not drawn (Steam's
     * Game Mode). Set again at every move: QML items under the pointer set the window's cursor too.
     */
    void desktopCursor(QPointF pos);
    /** desktopCursor() where the pointer is now (the game computer switched modes). */
    void desktopCursorNow();
    /** The caught mouse moved: in points on a Mac, in the screen's own pixels elsewhere. */
    void mouseCaughtMoved(double dx, double dy);
    /** Takes mouse and keys while the mouse is caught, while a key is chosen in the settings, and while they are tried there; true if the event was taken. */
    bool keyMouseEvent(QEvent *event);
    /** Remote desktop (MouseCatch::Desktop): the pointer, its buttons, the wheel and every key go to the host's computer; true if taken. */
    bool desktopEvent(QEvent *event);
    /** Remote desktop: the pointer is here in the window (in its own points). */
    void desktopPointer(QPointF pos);
    /** Remote desktop: the keys the system keeps for itself (the Windows key, Alt+Tab, Cmd+Tab) go to the host as well, or not. */
    void setSystemKeysTaken(bool taken);
    bool system_keys_taken = false;
    /** Where the picture is in the window (0..1 each way, may reach beyond it when zoomed), as last drawn; empty without one. */
    QMutex picture_rect_mutex;
    QRectF picture_rect;
    int dropped_frames = 0;
    bool is_window_adjustable = false;
    bool is_stream_window_adjustable = false;
    QAtomicInteger<int> dropped_frames_current = 0;
    // The stream statistics' frame rates (StreamStats): pictures drawn anew and pictures arrived, this second
    QAtomicInteger<int> shown_frames_current = 0;
    QAtomicInteger<int> arrived_frames_current = 0;
    int shown_fps = -1;
    int arriving_fps = -1;
    /** The render thread's: the picture drawn last (its signature in the queue), to count a new one. */
    uint64_t last_shown_signature = 0;
    bool going_full = false;
    VideoMode video_mode = VideoMode::Normal;
    float zoom_factor = 0;
    VideoPreset video_preset = VideoPreset::HighQuality;
    Settings *settings = {};

    QmlBackend *backend = {};
    /** As sessionChanged says it. Gone before that where a sleeping console is woken for a room, or shared next. */
    QPointer<StreamSession> session;
    AVBufferRef *vulkan_hw_dev_ctx = nullptr;
    std::atomic<double> queue_depth_average{0.0};
    QAtomicInteger<int> queue_depth_cached = 0;
    double pending_frame_age = 0.0;
    uint64_t last_placebo_reset_ts = 0;
    uint64_t pending_frame_stored_us = 0;
    mutable QMutex pending_frame_age_mutex;
    bool startup_warmup_preserve_next_session_change = false;

    pl_cache placebo_cache = {};
    pl_log placebo_log = {};
    pl_vk_inst placebo_vk_inst = {};
    pl_vulkan placebo_vulkan = {};
    pl_opengl placebo_opengl = {};
    pl_swapchain placebo_swapchain = {};
    pl_renderer placebo_renderer = {};
    pl_queue placebo_queue = {};
    std::array<pl_tex, 8> placebo_tex{};
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    int vk_decode_queue_index = -1;
    QSize swapchain_size;
    QThread *render_thread = {};
    bool owns_render_thread = false;
    QMutex render_schedule_mutex;
    QMutex placebo_state_mutex;
    QMutex placebo_swapchain_mutex;
    bool render_scheduled = false;
    bool render_pending = false;
    QAtomicInteger<int> render_pending_during_cycle = 0;
    QAtomicInteger<int> last_update_request_reason = 0;
    QAtomicInteger<int> queue_stored_frame_pending = 0;
    QAtomicInteger<int> pending_frame_submission_active = 0;
    QMutex pending_frame_mutex;
    struct PendingFrameEntry {
        AVFrame *frame = nullptr;
        double pts = 0.0;
        float duration = 0.0f;
        double queue_origin = 0.0;
        uint64_t stored_us = 0;
        bool synthetic_warmup = false;
    };
    AVFrame *pending_frame = nullptr;
    std::deque<PendingFrameEntry> pending_frame_overflow;
    bool pending_frame_synthetic_warmup = false;
    double pending_pts = 0.0;
    float pending_duration = 0.0f;
    double pending_frame_queue_origin = 0.0;
    QAtomicInteger<int> pending_frame_present = 0;
    QAtomicInteger<int> pending_frame_release_queued = 0;
    QAtomicInteger<qint64> pending_frame_release_queued_us = 0;
    QMutex reset_seed_mutex;
    AVFrame *reset_seed_frame = nullptr;
    double reset_seed_pts = 0.0;
    float reset_seed_duration = 0.0f;
    quint64 reset_seed_generation = 0;
    QAtomicInteger<quint64> snapshot_generation = 0;
    QAtomicInteger<quint64> pending_reset_snapshot_generation = 0;
    QAtomicInteger<quint64> last_reset_snapshot_generation = 0;
    QAtomicInteger<int> stream_session_active = 0;
    QMutex kept_frame_mutex;
    AVFrame *kept_frame = nullptr;
    double kept_frame_pts = 0.0;
    float kept_frame_duration = 0.0f;
    AVFrame *fallback_frame = nullptr;
    QAtomicInteger<int> swapchain_recreate_pending = 0;
    QAtomicInteger<int> vulkan_device_lost = 0;
    QAtomicInteger<int> renderer_cache_flush_pending = 0;
    QAtomicInteger<int> placebo_reset_pending = 0;
    QAtomicInteger<int> placebo_reset_preserve_timeline = 0;
    QAtomicInteger<int> reset_seed_capture_active = 0;
    QAtomicInteger<quint64> reset_seed_capture_generation = 0;
    QAtomicInteger<quint64> placebo_reset_throttle_generation = 0;
    QAtomicInteger<int> render_active = 0;
    QAtomicInteger<int> deferred_present_in_flight = 0;
    QAtomicInteger<int> startup_video_visible_pending = 0;
    QAtomicInteger<int> startup_first_real_frame_queued_pending_visibility = 0;
    QAtomicInteger<int> loading_transition_complete = 0;
    QAtomicInteger<int> startup_video_visible_refresh_pending = 0;
    QAtomicInteger<int> stats_overlay_active = 0;
    StatsOverlayWidget *stats_overlay_widget = nullptr;
    bool stats_overlay_visible = false;
    QAtomicInteger<quint64> startup_video_visible_generation = 0;
    bool startup_warmup_frame_active = false;
    bool vulkan_deferred_swap_enabled = false;
    bool present_vsync_enabled = true;

    QVulkanInstance *qt_vk_inst = {};
    QOpenGLContext *qt_gl_context = {};
    QOffscreenSurface *qt_gl_offscreen_surface = {};
    QQmlEngine *qml_engine = {};
    QQuickWindow *quick_window = {};
    QQuickRenderControl *quick_render = {};
    QQuickItem *quick_item = {};
    BufferedPlaybackPacerThread *buffered_pace_thread = {};
    DeferredPresentPacerThread *present_pace_thread = {};
    DeferredSwapThread *deferred_swap_thread = {};
    VkFormat quick_vk_format = VK_FORMAT_UNDEFINED;
    pl_tex quick_tex = {};
    QOpenGLFramebufferObject *quick_fbo = {};
    VkSemaphore quick_sem = VK_NULL_HANDLE;
    uint64_t quick_sem_value = 0;
    /** Waits that a missed wake-up of vkWaitSemaphores would have held (waitTimelineSemaphore()). */
    quint64 missed_semaphore_wakeups = 0;
    VkImage quick_vk_image = VK_NULL_HANDLE;

    // Going live (livestream.h): the picture drawn once more for each shape a place takes, at the stream's
    // size as NV12, and read back without waiting for it. Render thread only, apart from overlay_item.
    struct LiveReadback {
        pl_buf y = nullptr;
        pl_buf uv = nullptr;
        bool pending = false;
    };
    struct LiveCapture {
        pl_renderer renderer = {};
        pl_tex y = {};
        pl_tex uv = {};
        /** For the upright one (uprightpicture.h). */
        pl_tex tiny = {};
        int width = 0;
        int height = 0;
        LiveReadback readback[3];
        int readback_next = 0;
        std::vector<uint8_t> sync_y;
        std::vector<uint8_t> sync_uv;
        /** What Qt draws for this picture (StreamView's live overlays). */
        QPointer<QQuickItem> overlay_item;
        QPointer<QSGTextureProvider> overlay_provider;
        pl_tex overlay_tex = {};
        VkImage overlay_image = VK_NULL_HANDLE;
        VkImageLayout overlay_layout = VK_IMAGE_LAYOUT_UNDEFINED;
        QSize overlay_size;
        VkSemaphore overlay_sem = VK_NULL_HANDLE;
        uint64_t overlay_sem_value = 0;
        bool overlay_wait = false;
        QAtomicInteger<int> scene_active = 0;
    };
    /** By live::Shape. */
    LiveCapture live_captures[2];
    QMutex upright_game_mutex;
    UprightGame upright_game;
    void captureLiveFrames(const struct pl_frame *image);
    void captureLiveFrame(int shape, const struct pl_frame *image);
    void collectLiveReadbacks(int shape, bool wait);
    void handOverLiveFrame(int shape, const uint8_t *y, const uint8_t *uv);
    bool acquireLiveOverlay(LiveCapture &capture, struct pl_overlay *overlay, struct pl_overlay_part *part, int width, int height);
    void releaseLiveOverlay(LiveCapture &capture);
    void destroyLiveOverlay(LiveCapture &capture);
    void releaseLiveCapture(LiveCapture &capture);
    // Smoother motion by pictures in between (framegen.h, docs/frame-generation.md): the queue's pictures
    // around each refresh in RGB at the stream's size, drawn once, and the one in between, which then goes
    // onto the screen as any picture of the stream. Render thread only.
    struct FrameGenPicture {
        pl_tex tex = nullptr;
        uint64_t signature = 0;
        uint64_t used = 0;
    };
    FrameGen *frame_gen = nullptr;
    FrameGenPicture frame_gen_pictures[3];
    pl_tex frame_gen_out = nullptr;
    uint64_t frame_gen_tick = 0;
    uint64_t frame_gen_pair[2] = { 0, 0 };
    // Where the draws fall within a picture of the stream when they keep to the screen's refresh
    // (renderFrameGen()): a circular mean, so that the pictures in between come at even moments
    double frame_gen_phase_c = 0.0, frame_gen_phase_s = 0.0;
    double frame_gen_refresh_hz = 60.0;
    int frame_gen_w = 0;
    int frame_gen_h = 0;
    bool frame_gen_failed = false;
    int frame_gen_made = 0;   // pictures in between since the last log line
    int frame_gen_pairs = 0;  // pairs whose motion was found since then
    int frame_gen_refreshes = 0; // refreshes drawn here since then
    int frame_gen_single = 0;    // of them with one picture of the queue only (nothing to make between)
    qint64 frame_gen_log_us = 0;
    QAtomicInt frame_gen_draws = 0;
    QAtomicInt frame_gen_on = 0; // frameGenWanted() as the render thread saw it last, for the decoder's thread
    QAtomicInteger<qint64> frame_gen_draw_us = 0;
    int frame_gen_second_made = 0;
    qint64 frame_gen_second_us = 0;
    QAtomicInt frame_gen_rate = 0;
    QAtomicInteger<qint64> frame_gen_rate_us = 0;
    /** Draws the moment of this refresh into target, made between the queue's two pictures around it; false to draw as usual. */
    bool renderFrameGen(struct pl_frame &target, const struct pl_render_params &params);
    void destroyFrameGen();
    /** Pictures in between are asked for and can be made here (Vulkan, the frame queue). */
    bool frameGenWanted() const;
    // Frame delivery switches while a stream runs: smoother motion takes the queue, and leaves it again
    void readFrameDeliverySettings();
    void syncFrameDelivery();
    void resetQueueForDeliveryLocked();
    void mapDirectFrame(AVFrame *incoming);

    // The smaller picture for guests (smallerpicture.h): the game picture alone, never a scene or
    // the display, drawn once more at its size as NV12 and read back without waiting for it.
    // Render thread only (qmlmainwindow_smaller.cpp).
    void captureSmallerFrame(const struct pl_frame *image);
    void collectSmallerReadbacks(bool wait);
    void releaseSmallerCapture();
    pl_renderer smaller_renderer = {};
    pl_tex smaller_y = {};
    pl_tex smaller_uv = {};
    int smaller_width = 0;
    int smaller_height = 0;
    LiveReadback smaller_readback[3];
    int smaller_readback_next = 0;
    std::vector<uint8_t> smaller_sync_y;
    std::vector<uint8_t> smaller_sync_uv;
    bool quick_frame = false;
    QAtomicInteger<int> quick_need_sync = 0;
    QAtomicInteger<int> quick_need_render = 0;
    qint64 quick_begin_wait_last_us = 0;
    int quick_render_skip_next = 0;
    QAtomicInteger<int> update_pending = 0;
    QAtomicInteger<int> schedule_frame_mixer_active = 0;
    double source_frame_interval_ms = 16.6667;
    double stream_configured_frame_interval_ms = 16.6667;
    QAtomicInteger<qint64> last_schedule_update_us = 0;
    QAtomicInteger<qint64> last_render_dispatch_us = 0;
    QAtomicInteger<qint64> last_render_entry_us = 0;
    QAtomicInteger<qint64> last_render_idle_us = 0;
    QAtomicInteger<qint64> last_swap_return_us = 0;
    QAtomicInteger<qint64> last_present_complete_us = 0;
    QAtomicInteger<qint64> last_present_target_us = 0;
    QAtomicInteger<qint64> last_present_wakeup_target_us = 0;
    QAtomicInteger<qint64> swap_to_start_gap_estimate_us = 0;
    QAtomicInteger<qint64> start_frame_block_estimate_us = 0;
    QAtomicInteger<qint64> render_submit_estimate_us = 0;
    QAtomicInteger<int> surface_create_failures = 0;
    qint64 surface_create_failure_first_us = 0;
    QAtomicInteger<int> swapchain_start_failures = 0;
    qint64 swapchain_start_failure_first_us = 0;
    QAtomicInteger<int> buffered_timer_fired = 0;
    qint64 last_update_us = 0;
    qint64 next_buffered_update_us = 0;
    qint64 last_buffered_interval_us = 0;
    QString pending_renderer_fallback_reason;
    QAtomicInteger<int> vulkan_startup_confirmed = 0;
    VkPhysicalDeviceProperties vk_device_props = {};
    VkPhysicalDeviceDriverProperties vk_device_driver_props = {};
    pl_options renderparams_opts = {};
    bool renderparams_changed = false;
    const struct pl_hook *fsr_hook = nullptr;
    const struct pl_hook *fsrcnnx_hook_8 = nullptr;
    const struct pl_hook *fsrcnnx_hook_16 = nullptr;

    struct {
        PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr;
#if defined(Q_OS_LINUX)
        PFN_vkCreateXcbSurfaceKHR vkCreateXcbSurfaceKHR;
        PFN_vkCreateWaylandSurfaceKHR vkCreateWaylandSurfaceKHR;
#elif defined(Q_OS_MACOS)
        PFN_vkCreateMetalSurfaceEXT vkCreateMetalSurfaceEXT;
#elif defined(Q_OS_WIN)
        PFN_vkCreateWin32SurfaceKHR vkCreateWin32SurfaceKHR;
#endif
        PFN_vkDestroySurfaceKHR vkDestroySurfaceKHR;
        PFN_vkWaitSemaphores vkWaitSemaphores;
        PFN_vkGetSemaphoreCounterValue vkGetSemaphoreCounterValue;
        PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties;
        PFN_vkGetPhysicalDeviceProperties2 vkGetPhysicalDeviceProperties2;
    } vk_funcs;

    friend class QmlBackend;
};
