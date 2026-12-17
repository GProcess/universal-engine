#include <ue/authority/FileReadAccess.hpp>

#include "behavior/ReadUpTo.hpp"

#include <expected>
#include <ios>
#include <system_error>
#include <utility>

namespace ue::authority
{
    TResult<FileReadAccess> GrantFileRead(const std::filesystem::path& path)
    {
        const auto& nativePath = path.native();

        if (nativePath.empty() || nativePath.find(std::filesystem::path::value_type{}) !=
                                      std::filesystem::path::string_type::npos)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        FileReadAccess access;

        access.File_.open(path, std::ios::in | std::ios::binary);

        if (!access.File_.is_open())
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        return TResult<FileReadAccess>{std::move(access)};
    }

    bool FileReadAccess::IsValid() const
    {
        return File_.is_open();
    }

    TResult<std::size_t> FileReadAccess::Read(std::span<char> destination)
    {
        if (!IsValid())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return behavior::ReadUpTo(File_, destination);
    }

    TResult<void> FileReadAccess::Close()
    {
        if (!IsValid())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        File_.clear();
        File_.close();

        if (File_.fail())
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        return {};
    }
} // namespace ue::authority
