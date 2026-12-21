// Minimal client of Contour's ConfigReloadPoller. Use the production filesystem and a
// loader that returns the exact profile line read at the time of the reload.
#include <contour/cli/ConfigReloadPoller.hpp>
#include <core/platform/NativeFileSystem.hpp>

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using contour::cli::ConfigReloadPoller;
using contour::cli::ReloadOutcome;

static void writeConfig(fs::path const& path, std::string const& contents)
{
    std::ofstream file;
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file.open(path);
    file << contents << '\n';
    file.close();
}

// Force distinguishable modification times even on a coarse filesystem.
static void advanceTime(fs::path const& path, fs::file_time_type previous)
{
    fs::last_write_time(path, previous + std::chrono::seconds(10));
    if (fs::last_write_time(path) == previous)
        throw std::runtime_error("The write time did not advance");
}

int main(int argc, char** argv)
{
    if (argc != 2 || !fs::create_directory(argv[1]))
        throw std::runtime_error("Pass a new directory for the fixture");

    auto const root = fs::absolute(argv[1]);
    auto const config = root / "contour.yml";
    auto const profile = root / "profiles" / "main copy.yml";
    fs::create_directory(profile.parent_path());
    auto const fish = std::string { "shell: /bin/fish" };
    auto const bash = std::string { "shell: /bin/bash" };
    writeConfig(config, "default_profile: main copy\nprofiles:\n  main:\n    shell: /bin/fish");
    writeConfig(profile, fish);
    auto const mainTime = fs::last_write_time(config);
    auto const profileTime = fs::last_write_time(profile);

    auto const& files = core::platform::NativeFileSystem::instance();
    auto const readShell = [&]() {
        std::ifstream input(profile);
        std::string line;
        if (!std::getline(input, line))
            throw std::runtime_error("The fixture could not be read");
        return line;
    };
    auto shell = readShell();
    auto poller = ConfigReloadPoller { files, config, [&]() -> std::expected<
        std::shared_ptr<vthost::ProfileCatalog const>, std::string> {
        shell = readShell();
        return std::make_shared<vthost::ProfileCatalog>();
    } };
    if (shell != fish || poller.poll().first != ReloadOutcome::Unchanged)
        throw std::runtime_error("Initial control failed");

    writeConfig(profile, bash);
    advanceTime(profile, profileTime);
    if (readShell() != bash || fs::last_write_time(config) != mainTime)
        throw std::runtime_error("The edit must change only the profile");
    auto const outcome = poller.poll().first;
    auto const afterEdit = shell;
    if (outcome == ReloadOutcome::Failed)
        throw std::runtime_error("The loader reported an error");
    std::cout << "Profile on disk: " << readShell() << '\n'
              << "After profile edit: " << afterEdit << '\n';

    advanceTime(config, mainTime);
    if (poller.poll().first != ReloadOutcome::Reloaded || shell != bash)
        throw std::runtime_error("Main configuration reload control failed");
    std::cout << "After main file timestamp change: " << shell << '\n';
    return 0;
}
