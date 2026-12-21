#pragma once
#include "vtrace/core/RenderPacket.hpp"

class QWidget;
namespace vtrace::render
{
class IVideoRenderer
{
public:
    virtual ~IVideoRenderer() = default;

    virtual void RenderPacket(const core::RenderPacket& packet) = 0;
    virtual void Clear() = 0;
    virtual QWidget* AsWidget() = 0;
};
} // namespace vtrace::render
