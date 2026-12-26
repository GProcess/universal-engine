#pragma once

#include <ue/foundation/Result.hpp>

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace ue::host
{
    inline constexpr std::size_t MaximumDocumentBytes = 16 * 1024;
    inline constexpr std::size_t MaximumDocumentDepth = 4;
    inline constexpr std::size_t MaximumDocumentEvents = 256;
    inline constexpr std::size_t MaximumKeyBytes = 64;
    inline constexpr std::size_t MaximumContributions = 1024;

    class Configuration final
    {
    public:
        Configuration() noexcept = default;

        [[nodiscard]] std::size_t MaxContributions() const noexcept
        {
            return MaxContributions_;
        }

    private:
        friend TResult<Configuration> ParseConfiguration(std::string_view) noexcept;

        explicit Configuration(std::size_t maximum) noexcept : MaxContributions_(maximum)
        {
        }

        std::size_t MaxContributions_ = 64;
    };

    [[nodiscard]] TResult<std::string> ReadDocument(const std::filesystem::path& path,
                                                    std::size_t limit) noexcept;
    [[nodiscard]] TResult<Configuration> ParseConfiguration(std::string_view bytes) noexcept;
    [[nodiscard]] TResult<Configuration>
    ReadConfiguration(const std::filesystem::path& path) noexcept;
} // namespace ue::host
