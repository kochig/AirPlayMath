// Development build only. Measure admission -> completed offscreen Qt paint.
// A fixed stream of byte-stream access units without B frames and with AUDs.
#include <vector>
int benchmark(Board &board) {
    QFile f("../build/latency/1080.h264");
    if (!f.open(QIODevice::ReadOnly)) return 8;
    auto stream=f.readAll();
    std::vector<int> offsets;
    QByteArray aud=QByteArray::fromHex("0000000109");
    for (int i=stream.indexOf(aud);i>=0;i=stream.indexOf(aud,i+5)) offsets.push_back(i);
    if (offsets.size()!=180) return 9;
    offsets.push_back(stream.size());
    auto log=logger_init();
    logger_set_level(log,LOGGER_ERR);
    board.resize(1280,960);
    QImage canvas(board.size(),QImage::Format_RGB32);
    auto pace=qEnvironmentVariableIntValue("BENCH_FPS");
    if (pace!=30) pace=60;
    const auto selected=qgetenv("BENCH_CASE");
    auto timer=CreateWaitableTimerExW(nullptr,nullptr,0x2,TIMER_ALL_ACCESS);
    if (!timer) return 12;
    for (auto decoder:{"decodebin","d3d12h264dec","d3d11h264dec","avdec_h264 max-threads=1","avdec_h264 thread-type=slice max-threads=4"}) {
        if (!selected.isEmpty() && selected!=decoder) continue;
        videoflip_t flip[2]={NONE,NONE};
        video_renderer_init(log,"AirPlayMath",flip,"h264parse","",decoder,converterSpec,"appsink","",false,true,false,false,3,nullptr);
        video_renderer_start();
        if (video_renderer_choose_codec(false,false)) return 10;
        std::vector<gint64> durations,paints;
        const uint64_t first=uint64_t(g_get_real_time())*1000+GST_SECOND;
        auto push=[&](int i) {
            uint64_t stamp=first+GST_SECOND*i/pace;
            int len=offsets[i+1]-offsets[i],n=1;
            video_renderer_render_buffer(reinterpret_cast<unsigned char*>(stream.data()+offsets[i]),&len,&n,&stamp);
        };
        auto paint=[&](bool record){
            { std::lock_guard guard(feed.lock); if (feed.pending.isNull()) return; }
            auto begin=g_get_monotonic_time();
            board.render(&canvas);
            auto end=g_get_monotonic_time();
            if (record) {
                durations.push_back(end-feed.shownStart);
                paints.push_back(end-begin);
            }
        };
        // Warm up the plugin, device, memory pool and Qt renderer.
        for(int i=0;i<20;i++) {push(i);QThread::msleep(8);}
        const auto limit=g_get_monotonic_time()+35000000;
        while (g_get_monotonic_time()<limit) {
            { std::lock_guard guard(feed.lock); if (feed.decoded>=18) break; }
            QThread::msleep(5);
        }
        fprintf(stdout,"warmup %s %llu\n",decoder,(unsigned long long)feed.decoded); fflush(stdout);
        paint(false);
        for(int i=20;i<60;++i) {push(i);QThread::msleep(12);paint(false);}
        auto t0=g_get_monotonic_time();
        int i=60;
        for(;;) {
            auto now=g_get_monotonic_time();
            if (i<180 && now-t0>=(i-60)*1000000LL/pace) push(i++);
            paint(true);
            QCoreApplication::processEvents();
            if (now-t0>122000000LL/pace) break;
            LARGE_INTEGER due;
            due.QuadPart=-2000;
            SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE);
            WaitForSingleObject(timer,20);
        }
        video_renderer_destroy();
        if (durations.size()<10) return 11;
        std::sort(durations.begin(),durations.end());
        std::sort(paints.begin(),paints.end());
        fprintf(stdout,"%s %dfps | painted %zu | p50=%.2f ms p95=%.2f ms | Qt p50=%.2f ms | decoded=%llu\n",decoder,pace,durations.size(),
          durations[durations.size()/2]/1000.,durations[durations.size()*95/100]/1000.,paints[paints.size()/2]/1000.,(unsigned long long)feed.decoded);
        fflush(stdout);
        feed.decoded=0;
    }
    CloseHandle(timer);
    logger_destroy(log);
    return 0;
}
