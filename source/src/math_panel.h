// AirPlayMath, GPL-3.0-or-later. Independent teacher window, never a child of Board.
#pragma once
class Panel final : public QWidget
#ifdef _WIN32
    , public QAbstractNativeEventFilter
#endif
{
    friend struct WindowLayout;
    enum Status { Starting, Waiting, Receiving, Live, Paused, Failed };
    Board &board;
    QLabel *state=new QLabel(this), *hint=new QLabel(this);
    QLabel *clock=new QLabel(this), *warning=new QLabel(this);
    ui::Control *mini=new ui::Control(this,ui::Compact,"Компактный режим");
    ui::Control *minimize=new ui::Control(this,ui::Minimize,"Свернуть панель");
    ui::Control *quit=new ui::Control(this,ui::Close,"Закрыть AirPlayMath");
    ui::Control *full=new ui::Control(this,ui::Full,"Развернуть доску (F11)","На весь экран");
    ui::Control *pin=new ui::Control(this,ui::Pin,"Держать панель поверх других окон","Поверх окон");
    bool registered=false, compact=false, wasFull=false, wasActive=false;
    Status mode=Starting;
    bool initial=true;
    QElapsedTimer pauseTime;
    QColor accent;
    static constexpr int panelWidth=336;
#ifdef _WIN32
    HWND handle() const {return reinterpret_cast<HWND>(winId());}
#elif defined(__APPLE__)
    // Only the registered function key is delivered. No keyboard monitoring
    // or accessibility permission is required for a Carbon hot key.
    static constexpr EventHotKeyID hotkeyId{0x41504d48, keyId};
    EventHandlerRef hotkeyHandler=nullptr;
    EventHotKeyRef hotkey=nullptr;
    bool keyDown=false;
    static OSStatus onHotkey(EventHandlerCallRef,EventRef event,void *context) {
        EventHotKeyID id{};
        if (GetEventParameter(event,kEventParamDirectObject,typeEventHotKeyID,
                              nullptr,sizeof(id),nullptr,&id)!=noErr ||
            id.signature!=hotkeyId.signature || id.id!=hotkeyId.id) return eventNotHandledErr;
        auto *panel=static_cast<Panel*>(context);
        const bool pressed=GetEventKind(event)==kEventHotKeyPressed;
        const bool toggle=pressed && !panel->keyDown;
        panel->keyDown=pressed;
        if (toggle) panel->button->click();
        return noErr;
    }
    bool registerF8() {
        const EventTypeSpec events[]={{kEventClassKeyboard,kEventHotKeyPressed},
                                      {kEventClassKeyboard,kEventHotKeyReleased}};
        const auto target=GetApplicationEventTarget();
        if (!target || InstallEventHandler(target,&Panel::onHotkey,2,events,this,&hotkeyHandler)!=noErr)
            return false;
        if (RegisterEventHotKey(kVK_F8,0,hotkeyId,target,0,&hotkey)==noErr) return true;
        RemoveEventHandler(hotkeyHandler);
        hotkeyHandler=nullptr;
        return false;
    }
#endif
    void arrange() {
        setFixedSize(panelWidth,compact?64:266+(registered?0:26));
        for(auto item:{minimize,quit,full,pin}) item->setVisible(!compact);
        hint->setVisible(!compact);
        warning->setVisible(!compact && !registered);
        mini->symbol=compact?ui::Expand:ui::Compact;
        mini->setToolTip(compact?"Развернуть панель":"Компактный режим");
        mini->setAccessibleName(mini->toolTip());
        mini->setGeometry(compact?QRect(293,15,34,34):QRect(222,12,32,32));
        minimize->setGeometry(256,12,32,32);
        quit->setGeometry(290,12,32,32);
        state->setGeometry(compact?QRect(42,0,162,64):QRect(41,70,223,32));
        state->setFont(ui::type(compact?15:21,QFont::DemiBold));
        clock->setGeometry(compact?QRect(116,0,86,64):QRect(224,70,90,32));
        clock->setFont(ui::type(compact?14:18,QFont::DemiBold));
        hint->setGeometry(21,105,295,44);
        warning->setGeometry(21,149,295,24);
        const int row=registered?158:184;
        button->setGeometry(compact?QRect(213,11,75,42):QRect(19,row,298,54));
        full->setGeometry(11,row+62,155,35);
        pin->setGeometry(170,row+62,155,35);
        if (isVisible() && screen()) {
            auto a=screen()->availableGeometry();
            move(std::clamp(x(),a.left(),std::max(a.left(),a.right()-width()+1)),
                 std::clamp(y(),a.top(),std::max(a.top(),a.bottom()-height()+1)));
        }
        mini->update();
        update();
    }
    void updateClock() {
        const auto secs=pauseTime.elapsed()/1000;
        const QString timer=QString("%1:%2").arg(secs/60,2,10,QChar('0')).arg(secs%60,2,10,QChar('0'));
        if (clock->text()!=timer) clock->setText(timer);
    }
    void renderStatus(Status current,bool connected) {
        const bool paused=current==Paused;
        if (paused && mode!=Paused) pauseTime.start();
        if (paused) updateClock();
        if (!initial && mode==current && wasActive==connected) return;
        initial=false;
        mode=current;
        wasActive=connected;
        static const char *names[]={"Запуск","Ожидание iPad","Ожидание кадра","Идёт показ","Пауза","Сбой приёмника"};
        static const char *colors[]={"#a8b6ff","#a8b6ff","#a8b6ff","#67e9bf","#ffca72","#ff93a1"};
        static const char *tips[]={
            "Запускаем AirPlay. Первый запуск может занять несколько секунд.",
            "На iPad откройте «Повтор экрана» и выберите AirPlayMath.",
            "Ждём новый кадр. Если экран не меняется, сделайте штрих на iPad.",
            "В Телемосте выберите только окно «AirPlayMath — Доска».",
            "Кадр зафиксирован. Звук с iPad по-прежнему может быть слышен.",
            "Проверьте подключение к сети и закройте другие приёмники AirPlay."};
        const auto title=QString::fromUtf8(names[mode]);
        accent=QColor(colors[mode]);
        state->setText(title);
        clock->setVisible(paused);
        auto textColor=(paused||mode==Failed)?accent:QColor("#f5f7ff");
        state->setStyleSheet("color:"+textColor.name()+";background:transparent");
        hint->setText(paused && !connected?"iPad не подключён. После подключения доска останется на паузе.":QString::fromUtf8(tips[mode]));
        setWindowTitle("Преподаватель — "+title);
        button->symbol=paused?ui::Play:ui::Pause;
        button->setEnabled(mode!=Failed);
        button->setText(mode==Failed?"Показ недоступен":paused?"Продолжить":"Поставить на паузу");
        button->setAccessibleName(button->text());
        button->setToolTip(button->text()+(registered?" (F8)":" · F8 недоступна"));
        button->update();
        update();
    }
public:
    ui::Control *button=new ui::Control(this,ui::Pause,"Поставить на паузу");
    bool hasKey() const {return registered;}
    explicit Panel(Board &b,bool useHotkey=true):board(b) {
#ifdef __APPLE__
        // A floating utility panel can follow the board into a fullscreen Space.
        setAttribute(Qt::WA_MacAlwaysShowToolWindow);
        setWindowFlags(Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint|
                       Qt::WindowMinimizeButtonHint|Qt::WindowCloseButtonHint);
#else
        setWindowFlags(Qt::Window|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint|
                       Qt::WindowMinimizeButtonHint|Qt::WindowCloseButtonHint);
#endif
        setAttribute(Qt::WA_TranslucentBackground);
        setAccessibleName("Панель преподавателя");
        for (auto label:{hint,state,clock,warning}) label->setAttribute(Qt::WA_TransparentForMouseEvents);
        clock->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        clock->setStyleSheet("color:#ffca72;background:transparent");
        hint->setFont(ui::type(14));
        hint->setWordWrap(true);
        hint->setAlignment(Qt::AlignTop|Qt::AlignLeft);
        hint->setStyleSheet("color:#bcc8df;background:transparent");
        warning->setText("F8 недоступна. Используйте кнопку.");
        warning->setFont(ui::type(13,QFont::Medium));
        warning->setStyleSheet("color:#ffca72;background:transparent");
        button->primary=true;
        pin->setCheckable(true);
        pin->setChecked(true);
#ifdef __APPLE__
        registered=useHotkey && registerF8();
#else
        registered=useHotkey && RegisterHotKey(handle(),keyId,MOD_NOREPEAT,VK_F8);
#endif
        button->shortcut=registered;
        connect(button,&QPushButton::clicked,this,[this]{feed.toggle(); refresh();});
        connect(mini,&QPushButton::clicked,this,[this]{compact=!compact;arrange();});
        connect(minimize,&QPushButton::clicked,this,&QWidget::showMinimized);
        connect(quit,&QPushButton::clicked,this,&QWidget::close);
        connect(full,&QPushButton::clicked,this,[this]{board.toggleFull();refresh();});
        connect(pin,&QPushButton::clicked,this,[this](bool on) {
#ifdef __APPLE__
            if (auto *window=windowHandle()) window->setFlag(Qt::WindowStaysOnTopHint,on);
            else pin->setChecked(!on);
#else
            // Keep the HWND stable. Changing Qt window flags could lose the F8 registration.
            if (!SetWindowPos(handle(),on?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,
                              SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE)) pin->setChecked(!on);
#endif
            pin->symbol=pin->isChecked()?ui::Pin:ui::Unpin;
            pin->update();
        });
#ifdef _WIN32
        qApp->installNativeEventFilter(this);
#endif
        auto timer=new QTimer(this);
        connect(timer,&QTimer::timeout,this,[this]{refresh();});
        timer->start(125);
        arrange();
        refresh();
    }
    ~Panel() override {
#ifdef __APPLE__
        if (registered) UnregisterEventHotKey(hotkey);
        if (hotkeyHandler) RemoveEventHandler(hotkeyHandler);
#else
        qApp->removeNativeEventFilter(this);
        if (registered) UnregisterHotKey(handle(),keyId);
#endif
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRectF box=QRectF(rect()).adjusted(.5,.5,-.5,-.5);
        QLinearGradient bg(0,0,width(),height());
        bg.setColorAt(0,QColor("#1a233a"));
        bg.setColorAt(1,QColor("#111827"));
        p.setBrush(bg);
        p.setPen(QPen(mode==Paused?QColor("#ad8049"):QColor("#384560"),1));
        p.drawRoundedRect(box,16,16);
        if(!compact) {
            ui::mark(p,QRectF(20,14,28,28));
            p.setFont(ui::type(17,QFont::DemiBold));
            p.setPen(QColor("#f0f3ff"));
            p.drawText(QRect(58,0,158,56),Qt::AlignVCenter|Qt::AlignLeft,"AirPlayMath");
            p.setPen(QColor("#303b54"));
            p.drawLine(20,56,315,56);
            p.drawLine(168,height()-37,168,height()-20);
        } else {
            p.setPen(QPen(QColor("#8493ac"),2.4,Qt::SolidLine,Qt::RoundCap));
            for(int y:{27,32,37}) for(int x:{10,15}) p.drawPoint(x,y);
        }
        auto center=compact?QPointF(30,32):QPointF(26,87);
        p.setPen(Qt::NoPen);
        auto halo=accent;
        halo.setAlpha(38);
        p.setBrush(halo);
        p.drawEllipse(center,9,9);
        p.setBrush(accent);
        p.drawEllipse(center,4.6,4.6);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if(e->button()==Qt::LeftButton && windowHandle() && windowHandle()->startSystemMove()) return;
        QWidget::mousePressEvent(e);
    }
    void keyPressEvent(QKeyEvent *e) override {
        if(e->key()==Qt::Key_F11 && !e->isAutoRepeat()) full->click();
        else if(e->key()==Qt::Key_Escape && board.isFullScreen()) full->click();
        else QWidget::keyPressEvent(e);
    }
    void closeEvent(QCloseEvent*) override {qApp->quit();}
#ifdef _WIN32
    bool nativeEventFilter(const QByteArray&,void *msg,qintptr *result) override {
        auto m=static_cast<MSG*>(msg);
        if(registered && m->message==WM_HOTKEY && m->wParam==keyId && m->hwnd==handle()) {
            button->click();
            if(result) *result=0;
            return true;
        }
        return false;
    }
#endif
    void refresh() {
        bool paused,active,fresh;
        {
            std::lock_guard guard(feed.lock);
            paused=feed.paused;active=feed.active!=nullptr;fresh=feed.fresh;
        }
        if(wasFull!=board.isFullScreen()) {
            wasFull=board.isFullScreen();
            full->symbol=wasFull?ui::Restore:ui::Full;
            full->setText(wasFull?"В окно":"На весь экран");
            full->setToolTip(wasFull?"Вернуть доску в окно (Esc)":"Развернуть доску (F11)");
            full->setAccessibleName(full->toolTip());
        }
        renderStatus(failure?Failed:paused?Paused:!ready?Starting:!active?Waiting:!fresh?Receiving:Live,active);
    }
    friend int runTests(Board&,Panel&);
    friend int previewUi(Board&,Panel&);
};
