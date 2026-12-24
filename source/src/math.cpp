// AirPlayMath, GPL-3.0-or-later. Qt frontend for AirPlay-Windows / libuxplay.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__APPLE__)
#define __ASSERT_MACROS_DEFINE_VERSIONS_WITHOUT_UNDERSCORES 0
#include <Carbon/Carbon.h>
#include <QLockFile>
#include <QStandardPaths>
extern void macSetupRuntime();
#endif
#include "math_video.h"
#include "renderers/video_renderer.h"
#include "uxplay_api.h"
#include <gst/app/gstappsink.h>
#include <gst/video/video.h>
#include <QApplication>
#include <QAbstractNativeEventFilter>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include "math_style.h"
#include <QCloseEvent>
#include <array>
#include <mutex>
#include <atomic>
#include <algorithm>
#include <thread>
#include <memory>

namespace {
std::atomic_bool ready{false};
std::atomic_int failure{0};
constexpr int keyId = 0x4d38;
// Frame threading holds complete pictures in the decoder. Slice threading
// works within one picture and can publish even the very last Pencil stroke.
constexpr char decoderSpec[]="avdec_h264 thread-type=slice max-threads=4";
constexpr char converterSpec[]="videoconvert n-threads=3";

// Keep a read-only reference to the negotiated BGRx buffer for as long as
// Qt uses its pixels. The backing buffer cannot be recycled during a pause.
struct MappedImage {
    GstVideoFrame frame{};
    ~MappedImage() { if (frame.buffer) gst_video_frame_unmap(&frame); }
    static void release(void *p) { delete static_cast<MappedImage*>(p); }
    static QImage wrap(GstSample *sample,double &aspect) {
        GstVideoInfo info;
        if (!gst_video_info_from_caps(&info,gst_sample_get_caps(sample)) ||
            GST_VIDEO_INFO_FORMAT(&info)!=GST_VIDEO_FORMAT_BGRx) return {};
        aspect=double(info.width)/info.height;
        if (info.par_n>0 && info.par_d>0) aspect*=double(info.par_n)/info.par_d;
        if (!std::isfinite(aspect) || aspect<0.01 || aspect>100.) aspect=double(info.width)/info.height;
        auto owner=std::make_unique<MappedImage>();
        auto &frame=owner->frame;
        if (!gst_video_frame_map(&frame,&info,gst_sample_get_buffer(sample),GST_MAP_READ)) return {};
        auto data=static_cast<const uchar*>(GST_VIDEO_FRAME_PLANE_DATA(&frame,0));
        QImage image(data,info.width,info.height,GST_VIDEO_FRAME_PLANE_STRIDE(&frame,0),
                     QImage::Format_RGB32,release,owner.get());
        if (!image.isNull()) owner.release();
        return image;
    }
};

// The sink always drains. Only a timestamp admitted on the compressed side
// during the current live interval may reach the widget. No queued signal
// owns pixels, so invalidating pending also cancels already posted repaints.
struct Feed {
    std::mutex lock;
    GstElement *active = nullptr;
    std::array<GstClockTime,128> admitted{};
    size_t index = 0;
    GstClockTime resumeAfter = 0;
    bool paused = false, notified = false, fresh = false;
    QImage pending;
    double pendingAspect=0.;
    QWidget *target = nullptr;
    uint64_t decoded = 0, accepted = 0;
#ifdef MATH_BENCH
    std::array<gint64,128> started{};
    gint64 pendingStart=0, shownStart=0;
#endif
    void invalidate() {
        admitted.fill(GST_CLOCK_TIME_NONE);
        pending = {};
        pendingAspect=0.;
        fresh = false;
    }
    void toggle() {
        std::lock_guard guard(lock);
        paused = !paused;
        // UxPlay maps the source clock to CLOCK_REALTIME (in ns). Reject
        // delayed network packets produced before F8, even after a reset.
        if (!paused) resumeAfter = uint64_t(g_get_real_time()) * 1000;
        invalidate();
    }
    void post() {
        if (!notified && target) {
            notified = true;
            QMetaObject::invokeMethod(target,[this] {
                std::lock_guard guard(lock);
                notified = false;
                target->update();
            },Qt::QueuedConnection);
        }
    }
} feed;

GstFlowReturn sampleReady(GstAppSink *sink, gpointer pipeline) {
    auto sample = gst_app_sink_pull_sample(sink);
    if (!sample) return GST_FLOW_EOS;
    auto buffer = gst_sample_get_buffer(sample);
    auto pts = GST_BUFFER_PTS(buffer);
    {
        std::lock_guard guard(feed.lock);
        ++feed.decoded;
        auto &ids = feed.admitted;
        auto found = std::find(ids.begin(),ids.end(),pts);
        if (!feed.paused && pipeline == feed.active && GST_CLOCK_TIME_IS_VALID(pts)
            && found != ids.end()) {
            *found = GST_CLOCK_TIME_NONE;
            double aspect;
            auto image=MappedImage::wrap(sample,aspect);
            if (!image.isNull()) {
                feed.pending=std::move(image);
                feed.pendingAspect=aspect;
#ifdef MATH_BENCH
                feed.pendingStart=feed.started[found-ids.begin()];
#endif
                ++feed.accepted;
                feed.post();
            }
        }
    }
    gst_sample_unref(sample);
    return GST_FLOW_OK;
}
}

void math_ready() { ready=true; }
void math_attach(GstElement *pipeline) {
    auto sink=gst_bin_get_by_name(GST_BIN(pipeline),"board");
    if (!sink || !GST_IS_APP_SINK(sink)) g_error("Board sink unavailable");
    GstAppSinkCallbacks callbacks{};
    callbacks.new_sample = sampleReady;
    g_object_set(sink,"max-buffers",1u,"drop",TRUE,"enable-last-sample",FALSE,
                 "wait-on-eos",FALSE,"async",FALSE,nullptr);
    gst_app_sink_set_callbacks(GST_APP_SINK(sink),&callbacks,pipeline,nullptr);
    gst_object_unref(sink);
}
void math_begin(GstElement *pipeline) {
    std::lock_guard guard(feed.lock);
    feed.invalidate();
    feed.active=pipeline;
}
void math_input(GstElement *pipeline, GstClockTime pts, GstClockTime local_time) {
    std::lock_guard guard(feed.lock);
    if (feed.active==pipeline && !feed.paused && local_time>feed.resumeAfter) {
#ifdef MATH_BENCH
        feed.started[feed.index%feed.started.size()]=g_get_monotonic_time();
#endif
        feed.admitted[feed.index++ % feed.admitted.size()]=pts;
    }
}
void math_detach(GstElement *pipeline) {
    std::lock_guard guard(feed.lock);
    if (feed.active==pipeline) {
        feed.active=nullptr;
        feed.invalidate();
        feed.post();
    }
}

// Fit the client area, not the native title bar and window borders.
namespace video_window {
QSize fit(QSize bounds,double aspect) {
    if (bounds.width()>=bounds.height()*aspect)
        return {std::max(1,qRound(bounds.height()*aspect)),bounds.height()};
    return {bounds.width(),std::max(1,qRound(bounds.width()/aspect))};
}

bool matches(QSize size,double aspect) {
    // At fractional DPI the two axes can each be rounded by one pixel.
    return std::abs(size.width()-size.height()*aspect)<=std::max(1.,aspect);
}

#ifdef _WIN32
// WM_SIZING uses native pixels. Keep the corner opposite the drag anchored.
void constrain(RECT &r,WPARAM edge,QSize border,QSize minimum,double aspect) {
    int w=std::max(1,int(r.right-r.left)-border.width());
    int h=std::max(1,int(r.bottom-r.top)-border.height());
    const bool vertical=edge==WMSZ_TOP || edge==WMSZ_BOTTOM;
    const bool horizontal=edge==WMSZ_LEFT || edge==WMSZ_RIGHT;
    if (vertical) w=qRound(h*aspect);
    else if (!horizontal) w=qRound((w*aspect+h)*aspect/(1.+aspect*aspect));
    w=std::max({w,minimum.width(),int(std::ceil(minimum.height()*aspect))});
    h=std::max(minimum.height(),qRound(w/aspect));
    w+=border.width();
    h+=border.height();
    if (edge==WMSZ_LEFT || edge==WMSZ_TOPLEFT || edge==WMSZ_BOTTOMLEFT) r.left=r.right-w;
    else r.right=r.left+w;
    if (edge==WMSZ_TOP || edge==WMSZ_TOPLEFT || edge==WMSZ_TOPRIGHT) r.top=r.bottom-h;
    else r.bottom=r.top+h;
}
#endif
}

class Board final : public QWidget {
    friend struct WindowLayout;
    bool wasMaximized=false;
    double aspect=0.;
    QSize preferred;
    bool dragging=false, adjusting=false;
    QTimer fitTimer;
    bool windowed() const { return !isMinimized() && !isMaximized() && !isFullScreen(); }
    void fitWindow() {
        if (!aspect || !windowed() || dragging || !screen()) return;
        // Always start from the user's preferred bounds, not the last fitted
        // rectangle. Otherwise repeated portrait/landscape changes shrink it.
        if (preferred.isEmpty()) preferred=size();
        const auto margins=windowHandle()?windowHandle()->frameMargins():QMargins{};
        const auto work=screen()->availableGeometry().marginsRemoved(margins);
        if (work.isEmpty()) return;
        auto bounds=preferred.boundedTo(work.size());
        auto next=video_window::fit(bounds,aspect);
        if (next.width()<minimumWidth() || next.height()<minimumHeight()) {
            const auto h=std::max(minimumHeight(),int(std::ceil(minimumWidth()/aspect)));
            next=video_window::fit(QSize(qRound(h*aspect),h).boundedTo(work.size()),aspect);
        }
        QRect target(QPoint(),next);
        target.moveCenter(geometry().center());
        target.moveLeft(std::clamp(target.left(),work.left(),work.right()-target.width()+1));
        target.moveTop(std::clamp(target.top(),work.top(),work.bottom()-target.height()+1));
        if (geometry()==target) return;
        adjusting=true;
        setGeometry(target);
        adjusting=false;
    }
#ifdef _WIN32
    bool nativeEvent(const QByteArray &type,void *message,qintptr *result) override {
        auto *msg=static_cast<MSG*>(message);
        if (msg->message==WM_EXITSIZEMOVE && dragging) {
            dragging=false;
            const int side=std::max(width(),height());
            preferred=QSize(side,side);
            if (!video_window::matches(size(),aspect)) fitTimer.start(0);
        }
        if (aspect && windowed() && msg->message==WM_SIZING && msg->lParam) {
            RECT outer{},client{};
            if (GetWindowRect(msg->hwnd,&outer) && GetClientRect(msg->hwnd,&client)) {
                dragging=true;
                QSize border(outer.right-outer.left-client.right,outer.bottom-outer.top-client.bottom);
                video_window::constrain(*reinterpret_cast<RECT*>(msg->lParam),msg->wParam,border,
                                        minimumSize()*devicePixelRatioF(),aspect);
                if(result) *result=TRUE;
                return true;
            }
        }
        return QWidget::nativeEvent(type,message,result);
    }
#endif
    void changeEvent(QEvent *event) override {
        QWidget::changeEvent(event);
        if (event->type()==QEvent::WindowStateChange && aspect && windowed())
            fitTimer.start(0);
    }
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        if (!aspect && windowed() && !event->oldSize().isEmpty() && event->oldSize()!=size())
            preferred={};
        if (!adjusting && !dragging && aspect && windowed() &&
            !video_window::matches(size(),aspect) && !fitTimer.isActive()) {
            // Handle resizing by keyboard, Snap or changes of monitor/DPI.
            preferred=size();
            fitTimer.start(80);
        }
    }
public:
    QImage shown;
    Board() {
        setWindowTitle("AirPlayMath — Доска");
        setAttribute(Qt::WA_OpaquePaintEvent);
        setMinimumSize(160,90);
        fitTimer.setSingleShot(true);
        connect(&fitTimer,&QTimer::timeout,this,[this]{fitWindow();});
        feed.target=this;
    }
    void toggleFull() {
        if (isFullScreen()) {
            if (wasMaximized) showMaximized();
            else showNormal();
        } else {
            wasMaximized=isMaximized();
            showFullScreen();
        }
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (!e->isAutoRepeat() && (e->key()==Qt::Key_F11 ||
            (e->key()==Qt::Key_Escape && isFullScreen()))) toggleFull();
        else QWidget::keyPressEvent(e);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if(e->button()==Qt::LeftButton) toggleFull();
        else QWidget::mouseDoubleClickEvent(e);
    }
    void closeEvent(QCloseEvent*) override { qApp->quit(); }
    void paintEvent(QPaintEvent*) override {
        const auto previousAspect=aspect;
        {
            std::lock_guard guard(feed.lock);
            if (!feed.paused && !feed.pending.isNull()) {
                shown=std::move(feed.pending);
                aspect=feed.pendingAspect;
#ifdef MATH_BENCH
                feed.shownStart=feed.pendingStart;
#endif
                feed.fresh=true;
            }
        }
        // Queue geometry changes outside paintEvent. Only public frames can
        // change the window, even if a private pipeline renegotiates caps.
        if (aspect!=previousAspect && windowed()) fitTimer.start(0);
        QPainter p(this);
        const QColor background("#101820");
        if (shown.isNull()) {
            ui::waiting(p,size());
            return;
        }
        auto size=video_window::matches(this->size(),aspect)
            ? this->size() : video_window::fit(this->size(),aspect);
        QRect area(QPoint(),size);
        area.moveCenter(rect().center());
        // The frame is opaque. Only clear letterboxing, not the pixels we
        // are about to replace with a full-resolution image.
        if (area.top()>0) p.fillRect(0,0,width(),area.top(),background);
        if (area.bottom()<height()-1) p.fillRect(0,area.bottom()+1,width(),height()-area.bottom()-1,background);
        if (area.left()>0) p.fillRect(0,0,area.left(),height(),background);
        if (area.right()<width()-1) p.fillRect(area.right()+1,0,width()-area.right()-1,height(),background);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(area,shown);
    }
};

#include "math_panel.h"

// Keep each window on its own monitor. Use Qt logical pixels relative to
// the work area, so moving a monitor in Windows doesn't strand the windows.
struct WindowLayout {
    static void saveWindow(QSettings &s,const QString &key,QWidget &w) {
        const auto rect=(w.isMaximized() || w.isMinimized() || w.isFullScreen())
            ? w.normalGeometry() : w.geometry();
        // A hidden HWND may still report its previous monitor during shutdown.
        auto *screen=QGuiApplication::screenAt(rect.center());
        if (!screen || w.isMaximized() || w.isFullScreen()) screen=w.screen();
        if (!rect.isValid() || !screen) return;
        s.setValue(key+"/screen",screen->name());
        s.setValue(key+"/origin",screen->geometry().topLeft());
        s.setValue(key+"/rect",rect.translated(-screen->availableGeometry().topLeft()));
    }
    static void restoreWindow(QSettings &s,const QString &key,QWidget &w) {
        const auto saved=s.value(key+"/rect").toRect();
        if (!saved.isValid()) return;
        auto *screen=QGuiApplication::primaryScreen();
        const auto name=s.value(key+"/screen").toString();
        for (auto *candidate:QGuiApplication::screens()) {
            if (candidate->name()!=name) continue;
            screen=candidate;
            if (candidate->geometry().topLeft()==s.value(key+"/origin").toPoint()) break;
        }
        if (!screen) return;
        // The panel already owns the HWND used to register F8. Keep it intact.
        w.winId();
        const auto area=screen->availableGeometry();
        const auto work=area.marginsRemoved(w.windowHandle()->frameMargins());
        if (work.isEmpty()) return;
        const auto size=saved.size().boundedTo(w.maximumSize()).boundedTo(work.size())
                                   .expandedTo(w.minimumSize());
        auto axis=[](int origin,int offset,int low,int high) {
            return int(std::clamp<qint64>(qint64(origin)+offset,low,std::max(low,high)));
        };
        w.setGeometry(axis(area.x(),saved.x(),work.left(),work.right()-size.width()+1),
                      axis(area.y(),saved.y(),work.top(),work.bottom()-size.height()+1),
                      size.width(),size.height());
    }
    static void save(const QString &file,Board &b,Panel &p) {
        QSettings s(file,QSettings::IniFormat);
        saveWindow(s,"board",b);
        saveWindow(s,"panel",p);
        s.setValue("board/maximized",b.isFullScreen()?b.wasMaximized:b.isMaximized());
        s.setValue("board/fullscreen",b.isFullScreen());
        s.setValue("board/preferred",b.preferred);
        s.setValue("panel/compact",p.compact);
    }
    static bool restore(const QString &file,Board &b,Panel &p) {
        if (!QFile::exists(file)) return false;
        QSettings s(file,QSettings::IniFormat);
        p.compact=s.value("panel/compact",false).toBool();
        p.arrange();
        restoreWindow(s,"board",b);
        restoreWindow(s,"panel",p);
        b.preferred=s.value("board/preferred").toSize();
        if (s.value("board/maximized",false).toBool()) b.setWindowState(Qt::WindowMaximized);
        return s.value("board/fullscreen",false).toBool();
    }
};

#include "math_test.inc"
#ifdef MATH_BENCH
#include "math_bench.inc"
#endif

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setApplicationName("AirPlayMath");
    auto path=QCoreApplication::applicationDirPath();
    app.setWindowIcon(ui::icon());
#ifdef __APPLE__
    const auto settingsDir=QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (settingsDir.isEmpty() || !QDir().mkpath(settingsDir)) {
        fprintf(stderr,"Cannot create the settings directory\n");
        return 1;
    }
    QDir::setCurrent(path+"/../Resources");
    macSetupRuntime();
#else
    const auto settingsDir=path;
    QDir::setCurrent(path);
    auto abs=[&](const char *name){return QDir::toNativeSeparators(path+name).toUtf8();};
    for (auto k:{"GST_PLUGIN_PATH","GST_PLUGIN_PATH_1_0","GST_PLUGIN_SYSTEM_PATH","GST_PLUGIN_SYSTEM_PATH_1_0"})
        qputenv(k,abs("/lib/gstreamer-1.0"));
    for (auto k:{"GST_PLUGIN_SCANNER","GST_PLUGIN_SCANNER_1_0"})
        qputenv(k,abs("/libexec/gstreamer-1.0/gst-plugin-scanner.exe"));
    qputenv("GST_REGISTRY_1_0",abs("/registry.bin"));
    qputenv("FONTCONFIG_PATH",abs("/etc/fonts"));
    qputenv("GIO_EXTRA_MODULES",abs("/lib/gio/modules"));
    qputenv("PATH",abs("")+";"+qgetenv("PATH"));
#endif
    bool preview=app.arguments().contains("--ui-preview");
    bool test=app.arguments().contains("--self-test") || preview;
    bool smoke=app.arguments().contains("--receiver-test");
#ifdef __APPLE__
    QLockFile instance(settingsDir+"/receiver.lock");
    instance.setStaleLockTime(0);
    if (!test && !instance.tryLock()) {
#else
    if (app.arguments().contains("--lan-only")) qputenv("AIRPLAYMATH_LAN_ONLY","1");
    auto instance=test?nullptr:CreateMutexW(nullptr,FALSE,L"Local\\AirPlayMath.Receiver.1");
    if (!test && (!instance || GetLastError()==ERROR_ALREADY_EXISTS)) {
#endif
        if (smoke) return 1;
        QMessageBox::information(nullptr,"AirPlayMath","Программа уже запущена.");
        return 1;
    }
    auto init=[]() -> bool {
    gst_init(nullptr,nullptr);
    for (auto name:{"appsrc","appsink","h264parse","avdec_h264","decodebin","videoconvert","videoscale","autoaudiosink","avdec_aac","avdec_alac"}) {
        auto f=gst_element_factory_find(name);
        if (!f) {
            fprintf(stderr,"Missing plugin: %s\n",name);
            return false;
        }
        gst_object_unref(f);
    }
    return true;
    };
    Board board;
#ifdef MATH_BENCH
    Panel panel(board,false);
#else
    Panel panel(board,!preview);
#endif
    auto screen=app.primaryScreen()->availableGeometry();
    int width=std::max(320,std::min(1280,screen.width()-panel.width()-65));
    int height=std::max(240,std::min(width*3/4,screen.height()-95));
    int x=screen.x()+std::max(10,(screen.width()-width-panel.width()-24)/2);
    int y=screen.y()+std::max(36,(screen.height()-height)/2);
    board.setGeometry(x,y,width,height);
    panel.move(x+width+20,y);
    if (preview) return previewUi(board,panel);
#ifdef MATH_BENCH
    return init()?benchmark(board):2;
#endif
    if (test) return init()?runTests(board,panel):2;
    if (!smoke) {
        const auto layoutFile=settingsDir+"/windows.ini";
        const bool fullscreen=WindowLayout::restore(layoutFile,board,panel);
        QObject::connect(&app,&QCoreApplication::aboutToQuit,&app,[&board,&panel,layoutFile]{
            WindowLayout::save(layoutFile,board,panel);
        });
        board.show();
        // Windows assigns the native monitor on first show. Going fullscreen
        // before that can discard the saved position on a secondary display.
        if (fullscreen) board.toggleFull();
        panel.show();
    } else {
        QTimer::singleShot(3500,&app,&QCoreApplication::quit);
    }
    const bool limitFps=app.arguments().contains("--fps30");
    std::thread worker([smoke,init,limitFps]{
        if (!init()) { failure=5; return; }
        char name[]="AirPlayMath", n[]="-n", nh[]="-nh", vs[]="-vs", sink[]="appsink";
        char probe[]="AirPlayMath-Test", random[]="-m";
        char vd[]="-vd",vc[]="-vc",fps[]="-fps",low[]="30",high[]="60";
        QByteArray decoder(decoderSpec),converter(converterSpec);
        char *args[]={name,n,smoke?probe:name,nh,vs,sink,vd,decoder.data(),vc,converter.data(),
                      fps,limitFps?low:high,smoke?random:nullptr,nullptr};
        int rc=start_uxplay(smoke?13:12,args);
        failure=rc;
    });
    int result=app.exec();
    stop_uxplay();
    worker.join();
#ifdef _WIN32
    CloseHandle(instance);
#endif
    if (smoke) {
        fprintf(stdout,"receiver ready=%d error=%d\n",int(ready.load()),failure.load());
        return ready && !failure ? 0 : 4;
    }
    return result;
}
