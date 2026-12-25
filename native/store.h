#pragma once
#include "click_config.h"
#include <filesystem>
#include <map>
#include <optional>

J defaultRun();

struct Store {
    J lib, settings;
    ClickConfig click;
    std::wstring clickWarning;
    void saveClick(const ClickConfig&);
    std::wstring warnings;

    std::filesystem::path root() const { return prefs.path.parent_path(); }
    void load(std::filesystem::path root);
    void saveLibrary(J data);
    void saveSettings(J data);

    using Snapshot=std::map<std::filesystem::path,std::string>;
    Snapshot snapshot() const;
    void inspect(std::filesystem::path root);
private:
    using Path = std::filesystem::path;
    using Bytes = std::optional<std::string>;
    struct File { Path path; Bytes raw; };
    File meta, prefs, autoFile;
    void readClick();
    std::map<std::pair<std::string,int64_t>, File> files;
    J readLibrary(bool probe=false);
    J readSettings(bool probe=false);
};
