// Offline driver for the release update test. This target is separate from the shipped Windows launcher.
#include "install.h"
#include "update_stage.h"
#include "../common/fileio.h"
#include <cstdio>
#include <fstream>

namespace fs = std::filesystem;
namespace update = launcher::update;

static bool readAsset(const fs::path& file, size_t limit, std::string& body) {
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    if (!input) return false;
    const auto size = input.tellg();
    if (size < 0 || static_cast<uint64_t>(size) > limit) return false;
    body.resize(static_cast<size_t>(size));
    input.seekg(0);
    return bool(input.read(body.data(), static_cast<std::streamsize>(body.size())));
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) {
        std::fputs("Usage: update-chain-probe <installed data folder> <release feed folder>\n", stderr);
        return 2;
    }
    try {
        const fs::path data = argv[1], feed = argv[2];
        const auto old = launcher::install::readManifest(data / "app");
        auto fetch = [&](const std::string& url, size_t limit, int& status, std::string& body) {
            const auto name = url == update::ListUrl ? "releases.json" : url.substr(url.rfind('/') + 1);
            if (name != "releases.json" && name != update::SetupAsset && name != update::SetupHashAsset) return false;
            status = 200;
            return readAsset(feed / name, limit, body);
        };
        update::Settings settings;
        settings.prereleases = true;
        const auto offer = update::check(fetch, old.version, settings, 0, true);
        if (offer.state != update::State::Available) throw std::runtime_error(offer.message);
        const auto download = update::download(fetch, offer.release);
        if (!download.ok) throw std::runtime_error(download.message);
        auto write = [](const fs::path& file, const std::string& bytes) {
            fs::create_directories(file.parent_path());
            common::replaceFileOrThrow(file, bytes);
        };
        update::stageSetup(data / "update", offer.release, download, write, launcher::install::sha256File);
        std::printf("%s -> %s verified and staged\n", old.version.c_str(), offer.release.tag.c_str());
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
