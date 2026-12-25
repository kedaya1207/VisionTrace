#pragma once
#include <QOpenGLWidget>
#include <QOpenGLFunctions_3_3_Core>
#include "vtrace/render/IVideoRenderer.hpp"
#include "vtrace/render/RenderStats.hpp"

namespace vtrace::render
{
class GLVideoWidget final : public QOpenGLWidget, public IVideoRenderer
{
Q_OBJECT

public:
    explicit GLVideoWidget(QWidget* parent = nullptr);
    ~GLVideoWidget() override;

    void RenderPacket(const core::RenderPacket& packet) override;
    void Clear() override;
    QWidget* AsWidget() override;
    [[nodiscard]] const RenderStats& Stats() const noexcept;

protected:
    void initializeGL() override;
    void resizeGL(int width, int height) override;
    void paintGL() override;

private:
    [[nodiscard]] GLuint CompileShader(GLenum type, const char* source);
    [[nodiscard]] GLuint CreateShaderProgram(const char* vertexSource, const char* fragmentSource);
    void ReleaseGLResources() noexcept;
    [[nodiscard]] GLuint CreateVertexBuffer();
    [[nodiscard]] GLuint CreateVertexArray(GLuint vbo);
    [[nodiscard]] GLuint CreateElementBuffer(GLuint vao);

private slots:
    void SlotContextAboutToBeDestroyed();

private:
    QOpenGLFunctions_3_3_Core* m_gl = nullptr; // 由控件的 OpenGL 上下文持有，控件仅借用。
    RenderStats m_stats;
    GLuint m_program = 0;
    GLuint m_vbo = 0;
    GLuint m_vao = 0;
    GLuint m_ebo = 0;
    QMetaObject::Connection m_contextDestroyConnection;
};
} // 命名空间 vtrace::render
