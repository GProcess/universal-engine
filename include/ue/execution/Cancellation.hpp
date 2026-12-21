#pragma once

#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>

#include <expected>
#include <new>
#include <stop_token>
#include <system_error>
#include <utility>

namespace ue::execution
{
    // Owns a request source, not a worker or its execution lifecycle.
    // Standard callbacks may run synchronously inside RequestStop().
    // Do not move or destroy the source during an active operation.
    class CancellationSource final
    {
    public:
        CancellationSource() noexcept = default;
        CancellationSource(const CancellationSource&) = delete;
        CancellationSource& operator=(const CancellationSource&) = delete;
        CancellationSource(CancellationSource&&) noexcept = default;

        CancellationSource& operator=(CancellationSource&& other) noexcept
        {
            if (this != &other)
            {
                std::stop_source replacement{std::move(other.Source_)};
                Source_.swap(replacement);
            }
            return *this;
        }

        // Explicit creation of the standard shared stop state may allocate.
        [[nodiscard]] static TResult<CancellationSource> Create() noexcept
        {
            try
            {
                return CancellationSource{std::stop_source{}};
            }
            catch (const std::bad_alloc&)
            {
                return std::unexpected(std::make_error_code(std::errc::not_enough_memory));
            }
        }

        [[nodiscard]] bool IsValid() const noexcept
        {
            return Source_.stop_possible();
        }

        [[nodiscard]] std::stop_token GetToken() const noexcept
        {
            return Source_.get_token();
        }

        // true: first request; false: already requested. Neither establishes
        // acknowledgement, termination, rollback or a business outcome.
        [[nodiscard]] TResult<bool> RequestStop() noexcept
        {
            if (!IsValid())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            return Source_.request_stop();
        }

    private:
        explicit CancellationSource(std::stop_source&& source) noexcept : Source_(std::move(source))
        {
        }

        std::stop_source Source_{std::nostopstate};
    };

    // Execution-side record. The selected token is retained by value.
    // Concurrent access involving a write requires external synchronization.
    // The caller establishes the fact of handling before acknowledging.
    class CancellationAcknowledgement final
    {
    public:
        CancellationAcknowledgement() noexcept = default;

        explicit CancellationAcknowledgement(std::stop_token token) noexcept
            : Token_(std::move(token))
        {
        }

        CancellationAcknowledgement(const CancellationAcknowledgement&) = delete;
        CancellationAcknowledgement& operator=(const CancellationAcknowledgement&) = delete;
        CancellationAcknowledgement(CancellationAcknowledgement&&) = delete;
        CancellationAcknowledgement& operator=(CancellationAcknowledgement&&) = delete;

        [[nodiscard]] bool IsStopRequested() const noexcept
        {
            return Token_.stop_requested();
        }

        [[nodiscard]] bool IsAcknowledged() const noexcept
        {
            return Acknowledged_;
        }

        [[nodiscard]] TResult<bool> Acknowledge() noexcept
        {
            if (!Token_.stop_requested())
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }
            if (Acknowledged_)
            {
                return false;
            }
            Acknowledged_ = true;
            return true;
        }

    private:
        std::stop_token Token_;
        bool Acknowledged_ = false;
    };
} // namespace ue::execution
