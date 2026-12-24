// AirPlayMath, GPL-3.0-or-later.
#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>

// Load only bundled plugins. Scan in-process so the portable application does
// not depend on a separately installed GStreamer framework or plugin scanner.
void macSetupRuntime() {
    const auto plugins=QDir::cleanPath(QCoreApplication::applicationDirPath()+
                                      "/../PlugIns/gstreamer-1.0").toUtf8();
    for (auto k:{"GST_PLUGIN_PATH","GST_PLUGIN_PATH_1_0","GST_PLUGIN_SCANNER",
                 "GST_PLUGIN_SCANNER_1_0","GST_REGISTRY","GST_REGISTRY_1_0"})
        qunsetenv(k);
    qputenv("GST_PLUGIN_SYSTEM_PATH",plugins);
    qputenv("GST_PLUGIN_SYSTEM_PATH_1_0",plugins);
    qputenv("GST_REGISTRY_FORK","no");
    const auto dir=QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (!dir.isEmpty() && QDir().mkpath(dir))
        qputenv("GST_REGISTRY_1_0",(dir+"/gst-registry-v1.bin").toUtf8());
}
