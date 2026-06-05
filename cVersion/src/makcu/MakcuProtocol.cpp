#include "MakcuProtocol.h"

#include <algorithm>
#include <sstream>
#include <string>

namespace {

int clampSegments(int segments) {
    return std::clamp(segments, 1, 255);
}

std::vector<uint8_t> bytesFromString(const std::string& text) {
    return std::vector<uint8_t>(text.begin(), text.end());
}

} // namespace

std::vector<uint8_t> MakcuProtocol::BuildMove(MakcuProtocolType protocol, int dx, int dy, int segments) {
    switch (protocol) {
    case MakcuProtocolType::Ascii:
        return BuildAsciiMove(dx, dy, segments);
    case MakcuProtocolType::V2Unsupported:
    default:
        return {};
    }
}

std::vector<uint8_t> MakcuProtocol::BuildAsciiMove(int dx, int dy, int segments) {
    const int safeSegments = clampSegments(segments);

    std::ostringstream command;
    command << "km.move(" << dx << "," << dy;
    if (safeSegments > 1) {
        command << "," << safeSegments;
    }
    command << ")\r\n";

    return bytesFromString(command.str());
}

std::vector<uint8_t> MakcuProtocol::BuildLeftButton(MakcuProtocolType protocol, bool down) {
    switch (protocol) {
    case MakcuProtocolType::Ascii:
        return BuildAsciiLeftButton(down);
    case MakcuProtocolType::V2Unsupported:
    default:
        return {};
    }
}

std::vector<uint8_t> MakcuProtocol::BuildAsciiLeftButton(bool down) {
    std::ostringstream command;
    command << "km.left(" << (down ? 1 : 0) << ")\r\n";
    return bytesFromString(command.str());
}
