#include "vtrace/render/GlSmokeWidget.hpp"

#include <QOpenGLContext>
#include <QTimer>

#include <spdlog/spdlog.h>
#include <tracy/Tracy.hpp>

namespace vtrace
{
namespace
{
const char* SafeGlString(const GLubyte* rawText)
{
    if (rawText == nullptr)
    {
        return "<null>";
    }

    return reinterpret_cast<const char*>(rawText);
}
}  // namespace

QSurfaceFormat CreateOpenGl33CoreFormat()
{
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
    format.setDepthBufferSize(24);
    format.setStencilBufferSize(8);
    return format;
}

GlSmokeWidget::GlSmokeWidget(QWidget* parent)
    : QOpenGLWidget(parent)
{
    this->setFormat(CreateOpenGl33CoreFormat());

    m_frameTimer = new QTimer(this);
    m_frameTimer->setInterval(16);
    QObject::connect(m_frameTimer, &QTimer::timeout, this, &GlSmokeWidget::SlotOnFrameTimerTimeout);
    m_frameTimer->start();
}

void GlSmokeWidget::initializeGL()
{
    m_glFunctionsReady = this->initializeOpenGLFunctions();
    this->LogOpenGlContextInfo();
}

void GlSmokeWidget::resizeGL(int width, int height)
{
    if (!m_glFunctionsReady)
    {
        return;
    }

    this->glViewport(0, 0, width, height);
}

void GlSmokeWidget::paintGL()
{
    this->RenderSmokeFrame();
}

void GlSmokeWidget::SlotOnFrameTimerTimeout()
{
    this->update();
}

void GlSmokeWidget::LogOpenGlContextInfo()
{
    if (!m_glFunctionsReady)
    {
        spdlog::error("Failed to initialize OpenGL 3.3 Core functions.");
        return;
    }

    const QSurfaceFormat activeFormat = this->format();
    spdlog::info("OpenGL Context Profile: {}.{} (core={})", activeFormat.majorVersion(), activeFormat.minorVersion(), activeFormat.profile() == QSurfaceFormat::CoreProfile);
    spdlog::info("GL_VENDOR   : {}", SafeGlString(this->glGetString(GL_VENDOR)));
    spdlog::info("GL_RENDERER : {}", SafeGlString(this->glGetString(GL_RENDERER)));
    spdlog::info("GL_VERSION  : {}", SafeGlString(this->glGetString(GL_VERSION)));
}

void GlSmokeWidget::RenderSmokeFrame()
{
    ZoneScoped;

    if (m_glFunctionsReady)
    {
        this->glClearColor(0.10f, 0.14f, 0.20f, 1.0f);
        this->glClear(GL_COLOR_BUFFER_BIT);
    }

    FrameMark;
}

}  // namespace vtrace
