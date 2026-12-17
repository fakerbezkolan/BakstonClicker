#pragma once
#include <filesystem>
#include <system_error>

namespace pulse {
// Copy old settings without deleting them or replacing an existing new config.
// Commit the primary file last so a failed copy can safely fall back to legacy.
inline std::filesystem::path profileDirectory(const std::filesystem::path& roaming) {
    namespace fs=std::filesystem;
    auto current=roaming/"BakstonClicker",legacy=roaming/"PulseClicker";
    std::error_code ec;
    fs::create_directories(current,ec);
    if(ec) {
        if(fs::exists(legacy/"profiles.json")) return legacy;
        throw fs::filesystem_error("Cannot create settings directory",current,ec);
    }
    if(fs::exists(current/"profiles.json")||!fs::exists(legacy/"profiles.json")) return current;
    for(const auto* name:{"profiles.json.bak","profiles.json"}) {
        auto source=legacy/name,target=current/name;
        if(!fs::exists(source)||fs::exists(target)) continue;
        auto temporary=target;temporary+=".migration";
        fs::copy_file(source,temporary,fs::copy_options::overwrite_existing,ec);
        if(!ec) fs::rename(temporary,target,ec);
        if(ec) {std::error_code ignored;fs::remove(temporary,ignored);return legacy;}
    }
    return current;
}
} // namespace pulse
