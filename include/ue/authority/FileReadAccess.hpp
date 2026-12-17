#pragma once

#include <ue/foundation/Result.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <span>

namespace ue::authority
{
    class FileReadAccess;

    // Trusted host operation.
    [[nodiscard]] TResult<FileReadAccess> GrantFileRead(const std::filesystem::path& path);

    class FileReadAccess final
    {
    public:
        FileReadAccess() = default;

        FileReadAccess(const FileReadAccess&) = delete;
        FileReadAccess& operator=(const FileReadAccess&) = delete;

        FileReadAccess(FileReadAccess&&) = default;
        FileReadAccess& operator=(FileReadAccess&&) = default;

        ~FileReadAccess() = default;

        [[nodiscard]] bool IsValid() const;

        [[nodiscard]] TResult<std::size_t> Read(std::span<char> destination);

        [[nodiscard]] TResult<void> Close();

    private:
        friend TResult<FileReadAccess> GrantFileRead(const std::filesystem::path& path);

        std::ifstream File_;
    };
} // namespace ue::authority
