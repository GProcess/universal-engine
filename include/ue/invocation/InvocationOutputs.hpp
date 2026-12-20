#pragma once

#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/SemanticValue.hpp>

#include <expected>
#include <functional>
#include <new>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ue::invocation
{
    // Owns native payloads but borrows canonical names and representations.
    // Views remain valid only while their owners and definitions remain alive.
    class InvocationOutputs final
    {
    public:
        InvocationOutputs(const InvocationOutputs&) = delete;
        InvocationOutputs& operator=(const InvocationOutputs&) = delete;

        InvocationOutputs(InvocationOutputs&& other) noexcept
            : Values_(std::move(other.Values_)), Arguments_(std::move(other.Arguments_))
        {
            other.Arguments_.clear();
            other.Values_.clear();
        }

        InvocationOutputs& operator=(InvocationOutputs&&) = delete;

        [[nodiscard]] contract::ArgumentSequenceView Arguments() const& noexcept
        {
            return Arguments_;
        }

        contract::ArgumentSequenceView Arguments() const&& = delete;

        [[nodiscard]] const contract::SNamedArgument* Find(std::string_view name) const& noexcept
        {
            for (const auto& argument : Arguments_)
            {
                if (argument.Name == name)
                {
                    return &argument;
                }
            }

            return nullptr;
        }

        const contract::SNamedArgument* Find(std::string_view) const&& = delete;

    private:
        friend class InvocationOutputWriter;

        InvocationOutputs() noexcept = default;

        std::vector<information::SemanticValue> Values_;
        std::vector<contract::SNamedArgument> Arguments_;
    };

    // A callable can add outputs, but cannot finalize or extract their ownership.
    // The first construction failure is retained, including a caught allocation failure.
    class InvocationOutputWriter final
    {
    public:
        InvocationOutputWriter(const InvocationOutputWriter&) = delete;
        InvocationOutputWriter(InvocationOutputWriter&&) = delete;
        InvocationOutputWriter& operator=(const InvocationOutputWriter&) = delete;
        InvocationOutputWriter& operator=(InvocationOutputWriter&&) = delete;

        // Consumes the supplied value even when the addition is refused.
        // No content validator or contract condition is executed here.
        [[nodiscard]] TResult<void> Add(std::string_view name, information::SemanticValue value)
        {
            if (Finished_)
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            if (Failure_)
            {
                return std::unexpected(Failure_);
            }

            if (!Signature_->HasValue())
            {
                return Fail(make_error_code(EErrorCode::InvalidState));
            }

            const auto* requirement = Signature_->FindOutput(name);

            if (requirement == nullptr || Outputs_.Find(name) != nullptr)
            {
                return Fail(std::make_error_code(std::errc::invalid_argument));
            }

            const auto* representation = requirement->Representation();

            if (representation == nullptr || !representation->HasValue())
            {
                return Fail(make_error_code(EErrorCode::InvalidState));
            }

            const auto view = value.AsReadOnly();

            if (view.Association() != representation || !representation->Matches(view.NativeView()))
            {
                return Fail(std::make_error_code(std::errc::invalid_argument));
            }

            if (Policy_.RequireContentValidation && !representation->CanValidate())
            {
                return Fail(std::make_error_code(std::errc::operation_not_supported));
            }

            try
            {
                Outputs_.Values_.push_back(std::move(value));
                Outputs_.Arguments_.push_back({requirement->Name(), view});
            }
            catch (const std::bad_alloc&)
            {
                RollbackAddition();
                Failure_ = std::make_error_code(std::errc::not_enough_memory);
                throw;
            }
            catch (...)
            {
                RollbackAddition();
                Failure_ = make_error_code(EErrorCode::InvalidState);
                throw;
            }

            return {};
        }

    private:
        friend class InvocationOutputBuilder;

        InvocationOutputWriter(const contract::ContractSignature& signature,
                               contract::SArgumentValidationPolicy policy) noexcept
            : Signature_(&signature), Policy_(policy)
        {
        }

        [[nodiscard]] TResult<void> Fail(std::error_code error) noexcept
        {
            Failure_ = error;

            return std::unexpected(error);
        }

        void RollbackAddition() noexcept
        {
            if (Outputs_.Values_.size() > Outputs_.Arguments_.size())
            {
                Outputs_.Values_.pop_back();
            }
        }

        [[nodiscard]] TResult<InvocationOutputs> Finish() noexcept
        {
            if (Finished_)
            {
                return std::unexpected(make_error_code(EErrorCode::InvalidState));
            }

            Finished_ = true;

            auto outputs = std::move(Outputs_);

            if (Failure_)
            {
                return std::unexpected(Failure_);
            }

            const auto checked = contract::CheckOutputs(*Signature_, outputs.Arguments(), Policy_);

            if (!checked)
            {
                return std::unexpected(checked.error());
            }

            return outputs;
        }

        const contract::ContractSignature* Signature_;
        contract::SArgumentValidationPolicy Policy_;
        bool Finished_ = false;
        std::error_code Failure_;
        InvocationOutputs Outputs_;
    };

    // Owns a writer for one construction attempt. Finish consumes its stored
    // values on both success and failure. It checks structure, not contents.
    class InvocationOutputBuilder final
    {
    public:
        explicit InvocationOutputBuilder(
            std::reference_wrapper<const contract::ContractSignature> signature,
            contract::SArgumentValidationPolicy policy = {}) noexcept
            : Writer_(signature.get(), policy)
        {
        }

        InvocationOutputBuilder(const InvocationOutputBuilder&) = delete;
        InvocationOutputBuilder(InvocationOutputBuilder&&) = delete;
        InvocationOutputBuilder& operator=(const InvocationOutputBuilder&) = delete;
        InvocationOutputBuilder& operator=(InvocationOutputBuilder&&) = delete;

        [[nodiscard]] InvocationOutputWriter& Writer() & noexcept
        {
            return Writer_;
        }

        InvocationOutputWriter& Writer() && = delete;

        [[nodiscard]] TResult<InvocationOutputs> Finish() & noexcept
        {
            return Writer_.Finish();
        }

        TResult<InvocationOutputs> Finish() && = delete;

    private:
        InvocationOutputWriter Writer_;
    };
} // namespace ue::invocation
