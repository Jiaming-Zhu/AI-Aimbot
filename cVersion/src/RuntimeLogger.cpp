#include "RuntimeLogger.h"

#include <iostream>

bool RuntimeLogger::open(const std::string& path) {
    m_file.open(path, std::ios::out | std::ios::app);
    if (!m_file.is_open()) {
        std::cerr << "[WARN] Failed to open runtime log file: " << path << std::endl;
        return false;
    }
    return true;
}

void RuntimeLogger::info(const std::string& message) {
    write("INFO", message, false);
}

void RuntimeLogger::warn(const std::string& message) {
    write("WARN", message, false);
}

void RuntimeLogger::error(const std::string& message) {
    write("ERROR", message, true);
}

void RuntimeLogger::write(const char* level, const std::string& message, bool stderrOutput) {
    std::ostream& out = stderrOutput ? std::cerr : std::cout;
    out << "[" << level << "] " << message << std::endl;

    if (m_file.is_open()) {
        m_file << "[" << level << "] " << message << std::endl;
        m_file.flush();
    }
}
