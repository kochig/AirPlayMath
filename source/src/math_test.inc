// Render only synthetic idle/status UI. The receiver is never started here.
int previewUi(Board &board,Panel &panel) {
    QDir dir("../build/ui");
    if (!dir.exists()) return 6;
    auto draw=[](QWidget &w,double scale=1.) {
        QImage img(w.size()*scale,QImage::Format_ARGB32_Premultiplied);
        img.setDevicePixelRatio(scale);
        img.fill(Qt::transparent);
        w.render(&img);
        return img;
    };
    for (int size:{16,24,32,48,64,128,256})
        ui::icon().pixmap(QSize(size,size),1.).save(dir.filePath(QString("mark%1.png").arg(size)));
    board.resize(800,600);
    if (!draw(board).save(dir.filePath("board.png"))) return 7;
    board.resize(320,220);
    draw(board).save(dir.filePath("small.png"));
    // Illustrate both possible outcomes of registering F8 without taking it.
    panel.button->shortcut=true;
    panel.registered=true;
    panel.arrange();
    QImage preview(1080,685,QImage::Format_RGB32);
    preview.fill(QColor("#e5e9f4"));
    QPainter p(&preview);
    for (int i=0;i<6;i++) {
        panel.renderStatus(Panel::Status(i),i>=2);
        if (i==Panel::Paused) draw(panel,1.5).save(dir.filePath("scaled.png"));
        draw(panel).save(dir.filePath(QString("state%1.png").arg(i)));
        p.drawImage(16+(i%3)*356,16+(i/3)*280,draw(panel));
    }
    panel.mini->click();
    for (int i=0;i<3;i++) {
        panel.renderStatus(i==0?Panel::Waiting:i==1?Panel::Live:Panel::Paused,i!=0);
        p.drawImage(16+i*356,576,draw(panel));
    }
    p.end();
    panel.mini->click();
    panel.registered=false;
    panel.button->shortcut=false;
    panel.arrange();
    draw(panel).save(dir.filePath("busy.png"));
    return preview.save(dir.filePath("panels.png"))?0:8;
}

// Exercises the production UxPlay renderer. No screen capture, network or iPad.
int runTests(Board &board,Panel &panel) {
    auto log=logger_init();
    logger_set_level(log,LOGGER_WARNING);
    int errors=0;
    auto check=[&](bool ok,const char *label) {
        fprintf(stdout,"%s  %s\n",ok?"PASS":"FAIL",label);
        fflush(stdout);
        if (!ok) ++errors;
    };
    auto start=[&] {
        videoflip_t flip[2]={NONE,NONE};
        video_renderer_init(log,"AirPlayMath",flip,"h264parse","",decoderSpec,converterSpec,"appsink","",false,true,false,false,3,nullptr);
        video_renderer_start();
        check(video_renderer_choose_codec(false,false)==0,"H264 pipeline started");
    };
    auto paint=[&] {
        QImage canvas(board.size(),QImage::Format_RGB32);
        board.render(&canvas);
        return canvas.pixelColor(canvas.width()/2,canvas.height()/2);
    };
    auto fitted=[&](double aspect,Qt::GlobalColor channel) {
        QCoreApplication::processEvents();
        QImage canvas(board.size(),QImage::Format_RGB32);
        canvas.fill(Qt::black);
        board.render(&canvas);
        if (!video_window::matches(board.size(),aspect)) return false;
        const auto bounds=canvas.rect();
        for (auto pt:{bounds.topLeft(),bounds.topRight(),bounds.bottomLeft(),bounds.bottomRight()}) {
            const auto c=canvas.pixelColor(pt);
            if (channel==Qt::blue?c.blue()<200:c.red()<200) return false;
        }
        return true;
    };
    bool sizes=true;
    for (double ratio:{4./3,16./9,9./16,1.,2.16,9./21}) {
        auto s=video_window::fit(QSize(1280,920),ratio);
        sizes &= s.width()<=1280 && s.height()<=920 && video_window::matches(s,ratio);
#ifdef _WIN32
        for (int edge=WMSZ_LEFT;edge<=WMSZ_BOTTOMRIGHT;edge++) {
            RECT r{-1200,40,-345,701};
            video_window::constrain(r,edge,{24,68},{240,135},ratio);
            const QSize client(r.right-r.left-24,r.bottom-r.top-68);
            sizes &= video_window::matches(client,ratio) && client.width()>=240 && client.height()>=135;
            sizes &= (edge==WMSZ_LEFT || edge==WMSZ_TOPLEFT || edge==WMSZ_BOTTOMLEFT)?r.right==-345:r.left==-1200;
            sizes &= (edge==WMSZ_TOP || edge==WMSZ_TOPLEFT || edge==WMSZ_TOPRIGHT)?r.bottom==701:r.top==40;
        }
#endif
    }
#ifdef _WIN32
    check(sizes,"6 video shapes and 8 resize handles, native borders and negative screen coordinates");
#else
    check(sizes,"fit six video shapes to the window");
#endif
    auto count=[] {std::lock_guard guard(feed.lock);return feed.decoded;};
    auto accepted=[] {std::lock_guard guard(feed.lock);return feed.accepted;};
    auto push=[&](QString color,int frames=12) {
        QFile f("resources/"+color+".h264");
        if (!f.open(QIODevice::ReadOnly)) {check(false,"missing test fixture");return;}
        auto data=f.readAll();
        auto before=count();
        for (int i=0;i<frames;++i) {
            int len=int(data.size()),n=1;
            static uint64_t step=0;
            uint64_t time=uint64_t(g_get_real_time())*1000+(++step)*GST_SECOND/30;
            video_renderer_render_buffer(reinterpret_cast<unsigned char*>(data.data()),&len,&n,&time);
        }
        // Wait for the last frame too. An idle tablet might never send a
        // following frame to dislodge a delayed stroke. Allow cold DLL loads.
        const auto limit=g_get_monotonic_time()+(before?3000000:35000000);
        while (count()<before+frames && g_get_monotonic_time()<limit) QThread::msleep(5);
        fprintf(stdout,"  decoded %llu / %d %s\n",(unsigned long long)(count()-before),frames,color.toUtf8().constData());
        check(count()==before+frames,"decoder drains including final frame");
    };
#ifdef _WIN32
    check(LoadLibraryW(L"dnssd.dll")!=nullptr,"Bonjour DLL");
#endif
    const auto hwnd=panel.winId();
    check(board.winId()!=hwnd && !panel.parentWidget() && !board.parentWidget(),"independent windows");
    {
        QTemporaryDir tmp;
        const auto initialBoard=board.geometry(),initialPanel=panel.geometry();
        const auto area=QGuiApplication::primaryScreen()->availableGeometry();
        const auto other=QGuiApplication::screens().last()->availableGeometry();
        auto file=tmp.filePath("windows.ini");
        if (tmp.isValid()) {
            WindowLayout::restore(file,board,panel);
            check(board.geometry()==initialBoard && panel.geometry()==initialPanel,"first launch keeps default layout");
            board.setGeometry(QRect(area.topLeft()+QPoint(36,55),QSize(320,180)));
            panel.mini->click();
            panel.move(other.topLeft()+QPoint(21,36));
            const auto savedBoard=board.geometry(),savedPanel=panel.geometry();
            WindowLayout::save(file,board,panel);
            panel.mini->click();
            board.setGeometry(initialBoard);
            panel.setGeometry(initialPanel);
            WindowLayout::restore(file,board,panel);
            check(board.geometry()==savedBoard && panel.geometry()==savedPanel &&
                  panel.compact && panel.winId()==hwnd,"restore both positions, size, compact mode and keep F8 handle");
            {
                QSettings s(file,QSettings::IniFormat);
                s.setValue("board/screen","missing-monitor");
                s.setValue("board/rect",QRect(-4000,8000,9000,9000));
                s.setValue("panel/rect",QRect(7000,-100,336,64));
            }
            WindowLayout::restore(file,board,panel);
            check(area.contains(board.geometry()) && other.contains(panel.geometry()),"missing monitor and smaller work area");
            if (panel.compact) panel.mini->click();
            board.setGeometry(initialBoard);
            panel.setGeometry(initialPanel);
        } else check(false,"temporary layout directory");
    }
    panel.mini->click();
    check(panel.compact && panel.height()==64 && !panel.button->isHidden() && panel.winId()==hwnd,
          "compact mode keeps the same window and button");
#ifdef _WIN32
    if (QApplication::platformName()=="windows") {
        check(panel.hasKey(),"global F8 registration");
        if (panel.hasKey()) {
            PostMessageW(reinterpret_cast<HWND>(panel.winId()),WM_HOTKEY,keyId,MAKELPARAM(0,VK_F8));
            QCoreApplication::processEvents();
            check(feed.paused && panel.mode==Panel::Paused && !panel.clock->isHidden() &&
                  panel.button->symbol==ui::Play,"WM_HOTKEY pauses and shows timer in compact mode");
            if (feed.paused) panel.button->click();
        }
    }
#elif defined(__APPLE__)
    if (panel.hasKey()) {
        auto sendHotkey=[](UInt32 kind) {
            EventRef event=nullptr;
            if (CreateEvent(nullptr,kEventClassKeyboard,kind,GetCurrentEventTime(),
                            kEventAttributeNone,&event)!=noErr) return false;
            const auto id=Panel::hotkeyId;
            const bool ok=SetEventParameter(event,kEventParamDirectObject,typeEventHotKeyID,
                                             sizeof(id),&id)==noErr &&
                SendEventToEventTarget(event,GetApplicationEventTarget())==noErr;
            ReleaseEvent(event);
            return ok;
        };
        check(sendHotkey(kEventHotKeyPressed) && sendHotkey(kEventHotKeyPressed) &&
              sendHotkey(kEventHotKeyReleased) && feed.paused && !panel.keyDown,
              "Carbon F8 registration and synthetic key events with repeat suppression");
    } else {
        fprintf(stdout,"INFO  F8 unavailable, testing panel control\n");
        panel.button->click();
    }
    check(feed.paused && panel.mode==Panel::Paused && !panel.clock->isHidden() &&
          panel.button->symbol==ui::Play,"pause shows timer in compact mode");
    if (feed.paused) panel.button->click();
#endif
    panel.mini->click();
    check(!panel.compact && panel.height()>=266 && panel.clock->isHidden(),"restore panel");
    if (QApplication::platformName()=="windows" || QApplication::platformName()=="cocoa") {
        panel.pin->click();
        check(!panel.pin->isChecked() && panel.winId()==hwnd,"unpin without replacing hotkey window");
        panel.pin->click();
        check(panel.pin->isChecked() && panel.winId()==hwnd,"pin without replacing hotkey window");
    }
    start();
    push("blue",1);
    check(paint().blue()>220 && board.shown.size()==QSize(640,360),"landscape blue displayed");
    check(fitted(16./9,Qt::blue),"landscape fills every corner");
    const auto landscapeSize=board.size();
    push("red",1);
    check(paint().red()>220 && fitted(9./16,Qt::red),"rotation fits portrait without blank edges");
    push("blue",1);
    check(paint().blue()>220 && fitted(16./9,Qt::blue) && board.size()==landscapeSize,
          "rotate back without shrinking the window");
#ifdef _WIN32
    if (QApplication::platformName()=="windows") {
        HWND window=reinterpret_cast<HWND>(board.winId());
        RECT outer{},client{};
        GetWindowRect(window,&outer);
        GetClientRect(window,&client);
        const auto bx=outer.right-outer.left-client.right;
        const auto by=outer.bottom-outer.top-client.bottom;
        RECT proposed{50,80,50+bx+800,80+by+370};
        SendMessageW(window,WM_SIZING,WMSZ_RIGHT,reinterpret_cast<LPARAM>(&proposed));
        SendMessageW(window,WM_EXITSIZEMOVE,0,0);
        check(proposed.right-proposed.left-bx==800 && proposed.bottom-proposed.top-by==450,
              "Windows right-edge drag keeps 800 x 450 client area");
    }
#endif
    push("red");
    panel.button->click(); // pending red was decoded but never painted
    auto publicCount=accepted();
    check(paint().blue()>220,"pause discards unpublished frame");
    QCoreApplication::processEvents();
    check(board.size()==landscapeSize && fitted(16./9,Qt::blue),"unpublished portrait does not change window shape");
    board.setAttribute(Qt::WA_DontShowOnScreen);
    panel.full->click();
    check(board.isFullScreen() && feed.paused && paint().blue()>220,"fullscreen retains public pixels");
    QKeyEvent esc(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
    QApplication::sendEvent(&board,&esc);
    check(!board.isFullScreen() && feed.paused && paint().blue()>220,"Esc keeps board paused");
    QKeyEvent f11(QEvent::KeyPress,Qt::Key_F11,Qt::NoModifier);
    QApplication::sendEvent(&board,&f11);
    check(board.isFullScreen() && feed.paused,"F11 on board");
    QApplication::sendEvent(&panel,&f11);
    check(!board.isFullScreen() && feed.paused,"F11 on panel");
    push("red",40);
    QCoreApplication::processEvents();
    check(fitted(16./9,Qt::blue),"fullscreen exit restores fitted public window");
    board.resize(410,610);
    check(paint().blue()>220 && board.shown.size()==QSize(640,360),"rotation, resize, 40 private frames");
    QThread::msleep(105);
    check(fitted(16./9,Qt::blue),"external resize uses frozen frame shape");
    video_renderer_destroy();
    panel.refresh();
    check(feed.paused && panel.mode==Panel::Paused && !panel.wasActive && paint().blue()>220,"disconnect preserves board");
    start();
    push("red");
    const auto frozen=board.size();
    QCoreApplication::processEvents();
    check(board.size()==frozen && fitted(16./9,Qt::blue),"private reconnect cannot resize the window");
    check(feed.paused && paint().blue()>220,"reconnected portrait stream remains private");
    panel.button->click();
    check(!feed.paused && paint().blue()>220 && accepted()==publicCount,"no replay at resume");
    math_input(feed.active,123,feed.resumeAfter-1);
    {
        std::lock_guard guard(feed.lock);
        check(std::find(feed.admitted.begin(),feed.admitted.end(),123)==feed.admitted.end(),
              "late pre-resume timestamp rejected");
    }
    push("red",1);
    check(paint().red()>220 && fitted(9./16,Qt::red),"first public portrait after resume fits the board");
    push("green",1);
    auto c=paint();
    check(c.green()>90 && c.red()<40 && board.shown.size()==QSize(960,540),"single fresh frame immediately after resume at new resolution");
    push("blue",1);
    check(paint().blue()>220,"last stroke displayed without another frame");
    push("green",1);
    check(paint().green()>90,"final stroke at a different resolution");
    for (int i=0;i<50;++i) {
        panel.button->click();
        panel.button->click();
    }
    check(!feed.paused && paint().green()>90,"100 rapid switches");
    video_renderer_destroy();
    logger_destroy(log);
    fflush(stdout);
    return errors?3:0;
}
