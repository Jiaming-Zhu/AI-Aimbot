#include "MakcuSerialPort.h"

#include <algorithm>

namespace {

std::string windowsErrorMessage(const char* prefix) {
    return std::string(prefix) + " failed with error " + std::to_string(GetLastError());
}

std::string normalizeComPort(const std::string& port) {
    if (port.rfind("\\\\.\\", 0) == 0) {
        return port;
    }
    if (port.rfind("COM", 0) == 0 || port.rfind("com", 0) == 0) {
        return "\\\\.\\" + port;
    }
    return port;
}

int safeBaud(int baud) {
    return baud > 0 ? baud : 115200;
}

} // namespace

MakcuSerialPort::MakcuSerialPort()
    : m_handle(INVALID_HANDLE_VALUE) {
}

MakcuSerialPort::~MakcuSerialPort() {
    close();
}

bool MakcuSerialPort::open(const std::string& port, int baud) {
    close();
    m_lastError.clear();

    if (port.empty()) {
        m_lastError = "MAKCU serial port is empty";
        return false;
    }

    const std::string devicePath = normalizeComPort(port);
    m_handle = CreateFileA(
        devicePath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    if (m_handle == INVALID_HANDLE_VALUE) {
        m_lastError = windowsErrorMessage("CreateFileA");
        return false;
    }

    DCB dcb{};
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(m_handle, &dcb)) {
        m_lastError = windowsErrorMessage("GetCommState");
        close();
        return false;
    }

    dcb.BaudRate = static_cast<DWORD>(safeBaud(baud));
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_DISABLE;
    dcb.fDsrSensitivity = FALSE;
    dcb.fTXContinueOnXoff = TRUE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    dcb.fRtsControl = RTS_CONTROL_DISABLE;
    dcb.fAbortOnError = FALSE;

    if (!SetCommState(m_handle, &dcb)) {
        m_lastError = windowsErrorMessage("SetCommState");
        close();
        return false;
    }

    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = 1;
    timeouts.ReadTotalTimeoutConstant = 1;
    timeouts.ReadTotalTimeoutMultiplier = 1;
    timeouts.WriteTotalTimeoutConstant = 10;
    timeouts.WriteTotalTimeoutMultiplier = 1;

    if (!SetCommTimeouts(m_handle, &timeouts)) {
        m_lastError = windowsErrorMessage("SetCommTimeouts");
        close();
        return false;
    }

    PurgeComm(m_handle, PURGE_RXCLEAR | PURGE_TXCLEAR);
    return true;
}

void MakcuSerialPort::close() {
    if (m_handle != INVALID_HANDLE_VALUE) {
        CloseHandle(m_handle);
        m_handle = INVALID_HANDLE_VALUE;
    }
}

bool MakcuSerialPort::isOpen() const {
    return m_handle != INVALID_HANDLE_VALUE;
}

bool MakcuSerialPort::writeAll(const std::vector<uint8_t>& data) {
    if (!isOpen()) {
        m_lastError = "MAKCU serial port is not open";
        return false;
    }
    if (data.empty()) {
        return true;
    }

    size_t totalWritten = 0;
    while (totalWritten < data.size()) {
        DWORD written = 0;
        const DWORD remaining = static_cast<DWORD>(data.size() - totalWritten);
        const BOOL ok = WriteFile(
            m_handle,
            data.data() + totalWritten,
            remaining,
            &written,
            nullptr);

        if (!ok || written == 0) {
            m_lastError = windowsErrorMessage("WriteFile");
            close();
            return false;
        }

        totalWritten += written;
    }

    return true;
}

std::string MakcuSerialPort::lastError() const {
    return m_lastError;
}
