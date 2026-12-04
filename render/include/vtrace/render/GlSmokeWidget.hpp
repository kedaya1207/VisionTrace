#pragma once

#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLWidget>
#include <QSurfaceFormat>

class QTimer;

namespace vtrace
{

QSurfaceFormat CreateOpenGl33CoreFormat();

class GlSmokeWidget : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core
{
    Q_OBJECT

public:
    explicit GlSmokeWidget(QWidget* parent = nullptr);
    ~GlSmokeWidget() override = default;

protected:
    void initializeGL() override;
    void resizeGL(int width, int height) override;
    void paintGL() override;

private slots:
    void SlotOnFrameTimerTimeout();

private:
    void LogOpenGlContextInfo();
    void RenderSmokeFrame();

private:
    QTimer* m_frameTimer = nullptr;
    bool m_glFunctionsReady = false;
};

}  // namespace vtrace
