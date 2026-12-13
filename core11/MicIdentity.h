#pragma once
#include <filesystem>
#include <string>

namespace Core11::Cast {
struct MicIdentity {
    std::string publicRoot, leafPem, keyPem, fingerprint;
    ~MicIdentity();
    void load(const std::filesystem::path& directory, const std::string& ipv4);
};
}
