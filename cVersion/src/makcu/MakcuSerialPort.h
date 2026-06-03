#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <windows.h>

class IMakcuSerialPort {
public:
    virtual ~IMakcuSerialPort() = default;

    virtual bool open(const std::string& port, int baud) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual bool writeAll(const std::vector<uint8_t>& data) = 0;
    virtual std::string lastError() const = 0;
};

class MakcuSerialPort : public IMakcuSerialPort {
public:
    MakcuSerialPort();
    ~MakcuSerialPort() override;

    bool open(const std::string& port, int baud) override;
    void close() override;
    bool isOpen() const override;
    bool writeAll(const std::vector<uint8_t>& data) override;
    std::string lastError() const override;

private:
    HANDLE m_handle;
    std::string m_lastError;
};
