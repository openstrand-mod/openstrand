#pragma once

#include "update.h"
#include <filesystem>
#include <stdexcept>

namespace launcher::update {
// Validate the staged file again before the Windows caller can start it.
template<class Write, class Hash>
std::filesystem::path stageSetup(const std::filesystem::path& directory, const Release& release,
                                 const Download& download, Write write, Hash hash) {
    const auto name = stagedName(release.tag);
#ifndef MUTANT_UPDATE_STAGE_NAME
    if (name.empty()) throw std::runtime_error("The update tag cannot name a Setup file.");
#endif
    std::error_code ignored;
    std::filesystem::remove_all(directory, ignored);
    const auto file = directory / name;
    write(file, download.bytes);
#ifndef MUTANT_UPDATE_STAGE_HASH
    if (hash(file) != download.sha256) {
        std::filesystem::remove(file, ignored);
        throw std::runtime_error("The saved file does not match its SHA-256. Nothing was started.");
    }
#else
    (void)hash;
#endif
    return file;
}
}
