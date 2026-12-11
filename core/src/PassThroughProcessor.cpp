#include "vtrace/core/PassThroughProcessor.hpp"

vtrace::core::RenderPacket vtrace::core::PassThroughProcessor::Process(VideoFrame&& videoFrame)
{
   RenderPacket renderPacket{std::move(videoFrame), {}};
   return renderPacket;
}