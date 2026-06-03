#pragma once

#include <fstream>
#include <string>

class RuntimeLogger {
public:
    bool open(const std::string& path);
    void info(const std::string& message);
    void warn(const std::string& message);
    void error(const std::string& message);

private:
    void write(const char* level, const std::string& message, bool stderrOutput);

    std::ofstream m_file;
};
