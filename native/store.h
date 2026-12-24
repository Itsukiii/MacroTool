#pragma once
#include "common.h"
#include <filesystem>
#include <map>
#include <optional>

J defaultRun();

struct Store {
    J lib, settings;
    std::wstring warnings;

    std::filesystem::path root() const { return prefs.path.parent_path(); }
    void load(std::filesystem::path root);
    void saveLibrary(J data);
    void saveSettings(J data);

private:
    using Path = std::filesystem::path;
    using Bytes = std::optional<std::string>;
    struct File { Path path; Bytes raw; };
    File meta, prefs;
    std::map<std::pair<std::string,int64_t>, File> files;
    J readLibrary();
    J readSettings();
};
