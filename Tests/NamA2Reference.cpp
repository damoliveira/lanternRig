// Compile the unmodified, pinned NAM A2 model under a separate namespace.
// This lets the regression suite compare independent engines in one process.
#define a2_fast reference_a2
#include "NAM/wavenet/a2_fast.cpp"
#undef a2_fast

#include <filesystem>
#include <fstream>

std::unique_ptr<nam::DSP> loadReferenceA2(const std::filesystem::path& file)
{
    std::ifstream stream(file);
    const auto root = nlohmann::json::parse(stream);
    const auto& model = root.at("architecture") == "SlimmableContainer"
        ? root.at("config").at("submodels").back().at("model") : root;
    const double rate = root.value("sample_rate", 48000.0);
    auto config = nam::wavenet::reference_a2::create_a2_fast_config(model.at("config"), rate);
    return config->create(model.at("weights").get<std::vector<float>>(), rate);
}
