#include <QApplication>
#include <QSurfaceFormat>

#include <spdlog/spdlog.h>

#include "vtrace/core/Logger.hpp"
#include "vtrace/render/GlSmokeWidget.hpp"

#include "vtrace/app/MainWindow.hpp"

int main(int argc, char* argv[])
{
    const vtrace::core::Logger logger(SPDLOG_FILENAME_T("logs/vision_trace.log"));
    QSurfaceFormat::setDefaultFormat(vtrace::CreateOpenGl33CoreFormat());

    QApplication app(argc, argv);

    spdlog::info("VisionTrace started.");

    // vtrace::GlSmokeWidget smokeWidget;
    // smokeWidget.setWindowTitle("VisionTrace - OpenGL 3.3 Core Smoke");
    // smokeWidget.resize(800, 600);
    // smokeWidget.show();

    vtrace::app::MainWindow window;
    window.resize(800, 600);
    window.show();

    return app.exec();
}
