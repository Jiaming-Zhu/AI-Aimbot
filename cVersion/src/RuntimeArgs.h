#pragma once

#include <string>

struct RuntimeArgs {
    std::string modelPath;
    std::string configPath = "aimbot_config.ini";
    std::string logDir;
    std::string logFile;

    static RuntimeArgs Parse(int argc, char** argv) {
        RuntimeArgs args;

        for (int i = 1; i < argc; ++i) {
            std::string current = argv[i] ? argv[i] : "";
            if (current.empty()) {
                continue;
            }

            if (current == "--model" ||
                current == "--config" ||
                current == "--log-dir" ||
                current == "--log-file") {
                std::string value;
                if (i + 1 < argc && argv[i + 1] && argv[i + 1][0] != '-') {
                    value = argv[++i];
                }

                if (current == "--model") {
                    args.modelPath = value;
                } else if (current == "--config") {
                    args.configPath = value.empty() ? args.configPath : value;
                } else if (current == "--log-dir") {
                    args.logDir = value;
                } else if (current == "--log-file") {
                    args.logFile = value;
                }
                continue;
            }

            if (!current.empty() && current[0] == '-') {
                continue;
            }

            if (args.modelPath.empty()) {
                args.modelPath = current;
            }
        }

        return args;
    }
};
