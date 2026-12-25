#pragma once

namespace vtrace::render::shaders
{
inline constexpr char g_vertexShader[] = R"glsl(
#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoord;
out vec2 vTexCoord;
void main()
{
    gl_Position = vec4(aPos, 0.0, 1.0);
    vTexCoord = aTexCoord;
}
)glsl";

inline constexpr char g_fragmentShader[] = R"glsl(
#version 330 core
in vec2 vTexCoord;
layout(location = 0) out vec4 FragColor;
void main()
{
    FragColor = vec4(vTexCoord.x, vTexCoord.y, 0.0, 1.0);
}
)glsl";
}