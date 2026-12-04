#include <QApplication>
#include <QSurfaceFormat>

#include <spdlog/spdlog.h>

#include "vtrace/core/CoreSmoke.hpp"
#include "vtrace/render/GlSmokeWidget.hpp"

int main(int argc, char* argv[])
{
    QSurfaceFormat::setDefaultFormat(vtrace::CreateOpenGl33CoreFormat());

    QApplication app(argc, argv);

    vtrace::InitLogging();
    const int smokeResult = vtrace::RunCoreSmoke(41);
    spdlog::info("VisionTrace startup smoke result={}", smokeResult);

    vtrace::GlSmokeWidget smokeWidget;
    smokeWidget.setWindowTitle("VisionTrace - OpenGL 3.3 Core Smoke");
    smokeWidget.resize(800, 600);
    smokeWidget.show();

    return app.exec();
}
