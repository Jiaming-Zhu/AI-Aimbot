#pragma once

#include <cstdint>
#include <vector>

enum class MakcuProtocolType {
    Ascii = 0,
    V2Unsupported = 1
};

class MakcuProtocol {
public:
    static std::vector<uint8_t> BuildMove(MakcuProtocolType protocol, int dx, int dy, int segments);
    static std::vector<uint8_t> BuildAsciiMove(int dx, int dy, int segments);
    static std::vector<uint8_t> BuildLeftButton(MakcuProtocolType protocol, bool down);
    static std::vector<uint8_t> BuildAsciiLeftButton(bool down);
};
