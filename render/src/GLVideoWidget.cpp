#include "vtrace/render/GLVideoWidget.hpp"
#include "vtrace/render/GlShaders.hpp"
#include <QOpenGLContext>
#include <QScopeGuard>
#include <QSurfaceFormat>
#include <spdlog/spdlog.h>
#include <cstdio>
#include <exception>
#include <string>
#include <array>

vtrace::render::GLVideoWidget::GLVideoWidget(QWidget* parent) 
    : QOpenGLWidget(parent)
{

}

vtrace::render::GLVideoWidget::~GLVideoWidget() 
{
    QObject::disconnect(m_contextDestroyConnection);
    this->ReleaseGLResources();
}

void vtrace::render::GLVideoWidget::RenderPacket(const core::RenderPacket& packet) 
{

}

void vtrace::render::GLVideoWidget::Clear() 
{

}

QWidget* vtrace::render::GLVideoWidget::AsWidget()
{
    return this;
}

const vtrace::render::RenderStats& vtrace::render::GLVideoWidget::Stats() const noexcept
{
    return m_stats;
}

void vtrace::render::GLVideoWidget::initializeGL() 
{
    const auto* glContext = this->context();
    const auto actualFormat = glContext->format();
    const int major = actualFormat.majorVersion();
    const int minor = actualFormat.minorVersion();
    const auto profile = actualFormat.profile();
    const bool isEs = glContext->isOpenGLES();
    const char* profileName = profile == QSurfaceFormat::CoreProfile ? "Core" :
        (profile == QSurfaceFormat::CompatibilityProfile ? "Compatibility" : "NoProfile");
    spdlog::info("GLVideoWidget context version={}.{} profile={} isOpenGLES={}", major, minor, profileName, isEs);

    if (isEs || profile != QSurfaceFormat::CoreProfile || major < 3 || (major == 3 && minor < 3))
    {
        spdlog::error("GLVideoWidget requires desktop OpenGL 3.3 or newer with Core profile.");
        return;
    }

    auto* gl = glContext->versionFunctions<QOpenGLFunctions_3_3_Core>();
    if (!gl)
    {
        spdlog::error("GLVideoWidget could not obtain OpenGL 3.3 Core functions.");
        return;
    }

    m_contextDestroyConnection = this->connect(glContext, &QOpenGLContext::aboutToBeDestroyed, this, &GLVideoWidget::SlotContextAboutToBeDestroyed, Qt::DirectConnection);
    if (!m_contextDestroyConnection)
    {
        spdlog::error("GLVideoWidget could not register OpenGL context cleanup.");
        return;
    }

    m_gl = gl;
    m_program = this->CreateShaderProgram(shaders::g_vertexShader, shaders::g_fragmentShader);
    if (m_program == 0)
    {
        return;
    }
    m_vbo = this->CreateVertexBuffer();
    if (m_vbo == 0)
    {
        this->ReleaseGLResources();
        return;
    }
    m_vao = this->CreateVertexArray(m_vbo);
    if (m_vao == 0)
    {
        this->ReleaseGLResources();
        return;
    }
    m_ebo = this->CreateElementBuffer(m_vao);
    if (m_ebo == 0)
    {
        this->ReleaseGLResources();
        return;
    }
    
}

void vtrace::render::GLVideoWidget::resizeGL(int width, int height) 
{

}

void vtrace::render::GLVideoWidget::paintGL() 
{
    if (!m_gl)
    {
        return;
    }
    m_gl->glClearColor(0.0f, 1.0f, 0.0f, 1.0f);
    m_gl->glClear(GL_COLOR_BUFFER_BIT);
    if (m_program == 0 || m_vbo == 0 || m_vao == 0 || m_ebo == 0)
    {
        return;
    }
    m_gl->glUseProgram(m_program);
    m_gl->glBindVertexArray(m_vao);
    m_gl->glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
    m_gl->glBindVertexArray(0);
    m_gl->glUseProgram(0);
}

GLuint vtrace::render::GLVideoWidget::CompileShader(GLenum type, const char* source)
try
{
    if (source == nullptr || source[0] == '\0')
    {
        spdlog::error("Missing GLSL source for shader type {:#x}.", type);
        return 0;
    }

    const GLuint shader = m_gl->glCreateShader(type);
    if (shader == 0)
    {
        spdlog::error("glCreateShader failed for shader type {:#x}.", type);
        return 0;
    }

    auto cleanup = qScopeGuard([this, shader]() noexcept
    {
        m_gl->glDeleteShader(shader);
    });
    m_gl->glShaderSource(shader, 1, &source, nullptr);
    m_gl->glCompileShader(shader);
    GLint success = GL_FALSE;
    m_gl->glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (success != GL_TRUE)
    {
        const char* stage = type == GL_VERTEX_SHADER ? "Vertex" :
            (type == GL_FRAGMENT_SHADER ? "Fragment" : "Other");
        GLint logLength = 0;
        m_gl->glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);
        std::string log;
        if (logLength > 0)
        {
            log.resize(static_cast<std::size_t>(logLength));
            GLsizei written = 0;
            m_gl->glGetShaderInfoLog(shader, logLength, &written, log.data());
            log.resize(static_cast<std::size_t>(written));
        }
        spdlog::error("{} shader compilation failed: {}", stage, log.empty() ? "no driver log" : log.c_str());
        return 0;
    }
    cleanup.dismiss();
    return shader;
}
catch (...)
{
    std::fprintf(stderr, "Shader type 0x%x failed during setup or error reporting.\n", type);
    return 0;
}

GLuint vtrace::render::GLVideoWidget::CreateShaderProgram(const char* vertexSource, const char* fragmentSource)
try
{
    const GLuint vertexShader = this->CompileShader(GL_VERTEX_SHADER, vertexSource);
    if (vertexShader == 0)
    {
        return 0;
    }
    const auto vertexGuard = qScopeGuard([this, vertexShader]() noexcept{
        m_gl->glDeleteShader(vertexShader);
    });
    const GLuint fragmentShader = this->CompileShader(GL_FRAGMENT_SHADER, fragmentSource);
    if (fragmentShader == 0)
    {
        return 0;
    }
    const auto fragmentGuard = qScopeGuard([this, fragmentShader]() noexcept{
        m_gl->glDeleteShader(fragmentShader);
    });
    const GLuint program = m_gl->glCreateProgram();
    if (program == 0)
    {
        spdlog::error("glCreateProgram failed to create a shader program.");
        return 0;
    }
    auto programGuard = qScopeGuard([this, program]() noexcept{
        m_gl->glDeleteProgram(program);
    });
    m_gl->glAttachShader(program, vertexShader);
    m_gl->glAttachShader(program, fragmentShader);
    m_gl->glLinkProgram(program);
    GLint success = GL_FALSE;
    m_gl->glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (success != GL_TRUE)
    {
        GLint logLength = 0;
        m_gl->glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLength);
        std::string log;
        if (logLength > 0)
        {
            log.resize(static_cast<std::size_t>(logLength));
            GLsizei written = 0;
            m_gl->glGetProgramInfoLog(program, logLength, &written, log.data());
            log.resize(static_cast<std::size_t>(written));
        }
        spdlog::error("Shader program {} linking failed: {}", program, log.empty() ? "no driver log" : log.c_str());
        return 0;
    }
    m_gl->glDetachShader(program, vertexShader);
    m_gl->glDetachShader(program, fragmentShader);
    programGuard.dismiss();
    return program;
}
catch (const std::exception& error)
{
    std::fprintf(stderr, "CreateShaderProgram failed during setup or error reporting: %s\n", error.what());
    return 0;
}
catch (...)
{
    std::fputs("CreateShaderProgram failed with an unknown exception.\n", stderr);
    return 0;
}

void vtrace::render::GLVideoWidget::ReleaseGLResources() noexcept
{
    if (m_program == 0 && m_vbo == 0 && m_vao == 0 && m_ebo == 0)
    {
        return;
    }

    auto* glContext = this->context();
    if (!m_gl || !glContext || !glContext->isValid())
    {
        std::fprintf(stderr, "Cannot delete program %u: OpenGL context unavailable.\n", m_program);
        return;
    }

    const bool alreadyCurrent = QOpenGLContext::currentContext() == glContext;
    if (!alreadyCurrent)
    {
        this->makeCurrent();
        if (QOpenGLContext::currentContext() != glContext)
        {
            std::fprintf(stderr, "Cannot delete program %u: makeCurrent failed.\n", m_program);
            return;
        }
    }

    m_gl->glDeleteVertexArrays(1, &m_vao);
    m_vao = 0;
    m_gl->glDeleteBuffers(1, &m_ebo);
    m_ebo = 0;
    m_gl->glDeleteBuffers(1, &m_vbo);
    m_vbo = 0;
    m_gl->glDeleteProgram(m_program);
    m_program = 0;
    if (!alreadyCurrent)
    {
        this->doneCurrent();
    }
}

GLuint vtrace::render::GLVideoWidget::CreateVertexBuffer()
try
{
    constexpr std::array<float, 16> vertexArray = {
        -0.5f,  0.5f, 0.0f, 0.0f, // 顶点A
         0.5f,  0.5f, 1.0f, 0.0f, // 顶点B
         0.5f, -0.5f, 1.0f, 1.0f, // 顶点C
        -0.5f, -0.5f, 0.0f, 1.0f  // 顶点D
    };
    constexpr auto vertexDataSize = static_cast<GLsizeiptr>(vertexArray.size() * sizeof(float));

    // 1. 进入函数最开头：检查并记录历史错误（设上限防止异常上下文下死循环）
    for (int i = 0; i < 16; ++i)
    {
        const GLenum staleError = m_gl->glGetError();
        if (staleError == GL_NO_ERROR)
        {
            break;
        }
        spdlog::warn("CreateVertexBuffer cleared stale GL error {:#x}.", staleError);
    }

    // 2. glGenBuffers()（先初始化为 0）
    GLuint vbo = 0;
    m_gl->glGenBuffers(1, &vbo);
    const GLenum genError = m_gl->glGetError();
    if (vbo == 0)
    {
        spdlog::error("glGenBuffers failed to allocate VBO (error={:#x}).", genError);
        return 0;
    }

    auto vboGuard = qScopeGuard([this, vbo]() noexcept
    {
        m_gl->glDeleteBuffers(1, &vbo);
    });

    // 3. 检查生成结果
    if (genError != GL_NO_ERROR)
    {
        spdlog::error("glGenBuffers reported GL error {:#x} for VBO {}.", genError, vbo);
        return 0;
    }

    // 4. 保存原绑定状态
    GLint previousBuffer = 0;
    m_gl->glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previousBuffer);

    // 5. 绑定新 VBO 并挂上不可取消的恢复守卫
    m_gl->glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const auto bindGuard = qScopeGuard([this, previousBuffer]() noexcept
    {
        m_gl->glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previousBuffer));
    });

    // 6. 检查绑定是否成功
    const GLenum bindError = m_gl->glGetError();
    GLint currentBuffer = 0;
    m_gl->glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &currentBuffer);
    if (bindError != GL_NO_ERROR || static_cast<GLuint>(currentBuffer) != vbo)
    {
        spdlog::error("glBindBuffer failed for VBO {} (current={} error={:#x}).", vbo, currentBuffer, bindError);
        return 0;
    }

    // 7. glBufferData()
    m_gl->glBufferData(GL_ARRAY_BUFFER, vertexDataSize, vertexArray.data(), GL_STATIC_DRAW);

    // 8. 检查上传错误
    const GLenum uploadError = m_gl->glGetError();
    if (uploadError != GL_NO_ERROR)
    {
        spdlog::error("glBufferData failed with GL error {:#x}.", uploadError);
        return 0;
    }

    // 9. 查询实际缓冲区大小
    GLint bufferSize = 0;
    m_gl->glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &bufferSize);
    const GLenum queryError = m_gl->glGetError();
    if (queryError != GL_NO_ERROR || static_cast<GLsizeiptr>(bufferSize) != vertexDataSize)
    {
        spdlog::error("VBO upload verification failed (expected={} actual={} error={:#x}).", vertexDataSize, bufferSize, queryError);
        return 0;
    }

    // 全部成功，取消删除守卫并转交所有权（bindGuard 仍会自动恢复绑定）
    vboGuard.dismiss();
    return vbo;
}
catch (const std::exception& error)
{
    std::fprintf(stderr, "CreateVertexBuffer failed during setup or error reporting: %s\n", error.what());
    return 0;
}
catch (...)
{
    std::fputs("CreateVertexBuffer failed with an unknown exception.\n", stderr);
    return 0;
}

GLuint vtrace::render::GLVideoWidget::CreateVertexArray(GLuint vbo)
try
{
    if (vbo == 0)
    {
        spdlog::error("CreateVertexArray requires a nonzero VBO.");
        return 0;
    }

    // 隔离之前的错误，避免将其误判为 VAO 创建失败。
    for (int i = 0; i < 16; ++i)
    {
        const GLenum staleError = m_gl->glGetError();
        if (staleError == GL_NO_ERROR)
        {
            break;
        }
        spdlog::warn("CreateVertexArray cleared stale GL error {:#x}.", staleError);
    }

    GLuint vao = 0;
    m_gl->glGenVertexArrays(1, &vao);
    const GLenum genError = m_gl->glGetError();
    if (vao == 0)
    {
        spdlog::error("glGenVertexArrays returned zero (error={:#x}).", genError);
        return 0;
    }
    auto vaoGuard = qScopeGuard([this, vao]() noexcept
    {
        m_gl->glDeleteVertexArrays(1, &vao);
    });
    if (genError != GL_NO_ERROR)
    {
        spdlog::error("glGenVertexArrays reported GL error {:#x} for VAO {}.", genError, vao);
        return 0;
    }

    GLint previousBuffer = 0;
    m_gl->glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previousBuffer);
    GLint previousVertex = 0;
    m_gl->glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVertex);
    if (const GLenum error = m_gl->glGetError(); error != GL_NO_ERROR)
    {
        spdlog::error("Cannot save VAO and VBO bindings (error={:#x}).", error);
        return 0;
    }
    const auto bindGuard = qScopeGuard([this, previousBuffer, previousVertex]() noexcept
    {
        m_gl->glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previousBuffer));
        m_gl->glBindVertexArray(previousVertex);
    });

    // 绑定失败时必须在配置属性之前退出，避免修改调用方的 VAO。
    m_gl->glBindVertexArray(vao);
    if (const GLenum error = m_gl->glGetError(); error != GL_NO_ERROR)
    {
        spdlog::error("glBindVertexArray failed for VAO {} (error={:#x}).", vao, error);
        return 0;
    }
    m_gl->glBindBuffer(GL_ARRAY_BUFFER, vbo);
    if (const GLenum error = m_gl->glGetError(); error != GL_NO_ERROR)
    {
        spdlog::error("glBindBuffer failed for VBO {} while configuring VAO {} (error={:#x}).", vbo, vao, error);
        return 0;
    }

    m_gl->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, nullptr);
    m_gl->glEnableVertexAttribArray(0);
    m_gl->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, reinterpret_cast<const void*>(2 * sizeof(float)));
    m_gl->glEnableVertexAttribArray(1);
    if (const GLenum error = m_gl->glGetError(); error != GL_NO_ERROR)
    {
        spdlog::error("Vertex attribute setup failed for VAO {} (error={:#x}).", vao, error);
        return 0;
    }
    vaoGuard.dismiss();
    return vao;
}
catch (const std::exception& error)
{
    std::fprintf(stderr, "CreateVertexArray failed during setup or error reporting: %s\n", error.what());
    return 0;
}
catch (...)
{
    std::fputs("CreateVertexArray failed with an unknown exception.\n", stderr);
    return 0;
}

GLuint vtrace::render::GLVideoWidget::CreateElementBuffer(GLuint vao)
try
{
    if (vao == 0)
    {
        spdlog::error("CreateElementBuffer requires a nonzero VAO.");
        return 0;
    }

    // 先隔离历史错误，避免把之前的失败归到本次创建操作上。
    for (int i = 0; i < 16; ++i)
    {
        const GLenum staleError = m_gl->glGetError();
        if (staleError == GL_NO_ERROR)
        {
            break;
        }
        spdlog::warn("CreateElementBuffer cleared stale GL error {:#x}.", staleError);
    }

    constexpr std::array<GLuint, 6> indexArray = {
        0, 2, 1,
        0, 3, 2
    };
    constexpr auto indexDataSize = static_cast<GLsizeiptr>(indexArray.size() * sizeof(GLuint));

    GLint previousVertex = 0;
    m_gl->glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVertex);
    if (const GLenum error = m_gl->glGetError(); error != GL_NO_ERROR)
    {
        spdlog::error("Cannot save VAO binding before EBO setup (error={:#x}).", error);
        return 0;
    }

    GLuint ebo = 0;
    m_gl->glGenBuffers(1, &ebo);
    const GLenum genError = m_gl->glGetError();
    if (ebo == 0)
    {
        spdlog::error("glGenBuffers returned zero for EBO (error={:#x}).", genError);
        return 0;
    }

    // 守卫逆序析构。失败时先在目标 VAO 上删除新 EBO，再恢复调用方的 VAO。
    const auto vaoGuard = qScopeGuard([this, previousVertex]() noexcept
    {
        m_gl->glBindVertexArray(static_cast<GLuint>(previousVertex));
    });
    auto eboGuard = qScopeGuard([this, ebo]() noexcept
    {
        m_gl->glDeleteBuffers(1, &ebo);
    });
    if (genError != GL_NO_ERROR)
    {
        spdlog::error("glGenBuffers reported GL error {:#x} for EBO {}.", genError, ebo);
        return 0;
    }

    m_gl->glBindVertexArray(vao);
    if (const GLenum error = m_gl->glGetError(); error != GL_NO_ERROR)
    {
        spdlog::error("Cannot bind VAO {} for EBO setup (error={:#x}).", vao, error);
        return 0;
    }
    m_gl->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    if (const GLenum error = m_gl->glGetError(); error != GL_NO_ERROR)
    {
        spdlog::error("Cannot bind EBO {} to VAO {} (error={:#x}).", ebo, vao, error);
        return 0;
    }

    m_gl->glBufferData(GL_ELEMENT_ARRAY_BUFFER, indexDataSize, indexArray.data(), GL_STATIC_DRAW);
    if (const GLenum error = m_gl->glGetError(); error != GL_NO_ERROR)
    {
        spdlog::error("Index upload failed for EBO {} (error={:#x}).", ebo, error);
        return 0;
    }
    GLint bufferSize = 0;
    m_gl->glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &bufferSize);
    const GLenum queryError = m_gl->glGetError();
    if (queryError != GL_NO_ERROR || static_cast<GLsizeiptr>(bufferSize) != indexDataSize)
    {
        spdlog::error("EBO upload verification failed (expected={} actual={} error={:#x}).", indexDataSize, bufferSize, queryError);
        return 0;
    }

    eboGuard.dismiss();
    return ebo;
}
catch (const std::exception& error)
{
    std::fprintf(stderr, "CreateElementBuffer failed during setup or error reporting: %s\n", error.what());
    return 0;
}
catch (...)
{
    std::fputs("CreateElementBuffer failed with an unknown exception.\n", stderr);
    return 0;
}

void vtrace::render::GLVideoWidget::SlotContextAboutToBeDestroyed()
{
    this->ReleaseGLResources();
    // 旧上下文即将销毁，即使删除失败，也要清空程序句柄和函数表指针。
    m_program = 0;
    m_vbo = 0;
    m_vao = 0;
    m_ebo = 0;
    m_gl = nullptr;
}
