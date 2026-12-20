#include <ue/contract/ArgumentValidation.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/InformationRequirement.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Descriptor.hpp>
#include <ue/information/Identity.hpp>
#include <ue/information/NativeRepresentation.hpp>
#include <ue/information/SemanticValue.hpp>
#include <ue/information/Value.hpp>
#include <ue/invocation/InvocationOutputs.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    namespace contracts = ue::contract;
    namespace information = ue::information;
    namespace invocation = ue::invocation;

    using invocation::InvocationOutputBuilder;
    using invocation::InvocationOutputs;
    using invocation::InvocationOutputWriter;

    static_assert(!std::is_default_constructible_v<InvocationOutputs>);
    static_assert(!std::is_copy_constructible_v<InvocationOutputs>);
    static_assert(std::is_nothrow_move_constructible_v<InvocationOutputs>);
    static_assert(!std::is_copy_assignable_v<InvocationOutputs>);
    static_assert(!std::is_move_assignable_v<InvocationOutputs>);
    static_assert(!std::is_default_constructible_v<InvocationOutputWriter>);
    static_assert(!std::is_copy_constructible_v<InvocationOutputWriter>);
    static_assert(!std::is_move_constructible_v<InvocationOutputWriter>);
    static_assert(!std::is_default_constructible_v<InvocationOutputBuilder>);
    static_assert(!std::is_copy_constructible_v<InvocationOutputBuilder>);
    static_assert(!std::is_move_constructible_v<InvocationOutputBuilder>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ResultType>
    bool HasError(const ue::TResult<ResultType>& result, std::error_code error)
    {
        return !result && result.error() == error;
    }

    information::RepresentationDescriptor MakeRepresentationDescriptor()
    {
        const auto semantic =
            information::SemanticTypeDescriptor::Create(
                information::SemanticTypeId::Parse("example.output").value(), {1, 0, 0})
                .value();

        return information::RepresentationDescriptor::Create(
                   information::RepresentationId::Parse("example.output.native").value(), {1, 0, 0},
                   semantic)
            .value();
    }

    contracts::ContractSignature
    MakeSignature(std::vector<contracts::InformationRequirement> outputs = {})
    {
        return contracts::ContractSignature::Create(
                   contracts::ContractDescriptor::Create(
                       information::ContractId::Parse("example.outputs").value(), {1, 0, 0})
                       .value(),
                   {}, std::move(outputs))
            .value();
    }

    contracts::InformationRequirement Requirement(
        std::string_view name, const information::NativeRepresentation& representation,
        contracts::EInformationPresence presence = contracts::EInformationPresence::Required)
    {
        return contracts::InformationRequirement::Create(name, representation, presence).value();
    }

    information::SemanticValue MakeValue(const information::NativeRepresentation& representation,
                                         int value)
    {
        return information::SemanticValue::Bind(representation,
                                                information::Value::Make<int>(value))
            .value();
    }

    struct SFixture
    {
        information::NativeRepresentation Representation =
            information::NativeRepresentation::Create<int>(MakeRepresentationDescriptor()).value();
        contracts::ContractSignature Signature = MakeSignature(
            {Requirement("first", Representation),
             Requirement("second", Representation, contracts::EInformationPresence::Optional)});
    };

    struct SResource
    {
        explicit SResource(int& destroyed) noexcept : Destroyed(&destroyed)
        {
        }

        SResource(const SResource&) = delete;
        SResource(SResource&&) = delete;
        SResource& operator=(const SResource&) = delete;
        SResource& operator=(SResource&&) = delete;

        ~SResource()
        {
            ++*Destroyed;
        }

        int* Destroyed;
    };

    information::SemanticValue MakeResource(const information::NativeRepresentation& representation,
                                            int& destroyed)
    {
        return information::SemanticValue::Bind(representation,
                                                information::Value::Make<SResource>(destroyed))
            .value();
    }

    ue::TResult<void> UnexpectedContent(const int&)
    {
        throw std::runtime_error("Output construction must not validate contents");
    }

    bool TestEmpty()
    {
        const auto signature = MakeSignature();
        InvocationOutputBuilder builder{signature};
        auto outputs = builder.Finish();

        if (!outputs)
        {
            return false;
        }

        const auto moved = std::move(*outputs);

        return Check(moved.Arguments().empty() && moved.Find("missing") == nullptr &&
                         outputs->Arguments().empty(),
                     "Empty output is a valid owned result");
    }

    bool TestOptional()
    {
        const SFixture fixture;
        const auto signature = MakeSignature({Requirement(
            "optional", fixture.Representation, contracts::EInformationPresence::Optional)});
        InvocationOutputBuilder omitted{signature};
        InvocationOutputBuilder present{signature};
        const auto empty = omitted.Finish();

        if (!present.Writer().Add("optional", MakeValue(fixture.Representation, 9)))
        {
            return false;
        }

        const auto outputs = present.Finish();

        return Check(empty && empty->Arguments().empty() && outputs &&
                         outputs->Arguments().size() == 1 && outputs->Find("optional") != nullptr,
                     "Optional outputs may be absent or present");
    }

    bool TestNamedOwnership()
    {
        const SFixture fixture;
        InvocationOutputBuilder builder{fixture.Signature};
        std::string name = "second";
        auto value = MakeValue(fixture.Representation, 8);
        const auto* original = value.AsReadOnly().NativeView().TryGet<int>();

        if (!builder.Writer().Add(name, std::move(value)) ||
            !builder.Writer().Add("first", MakeValue(fixture.Representation, 7)))
        {
            return false;
        }

        name.assign("changed");

        auto outputs = builder.Finish();

        if (!outputs)
        {
            return false;
        }

        const auto moved = std::move(*outputs);
        const auto* first = moved.Find("first");
        const auto* second = moved.Find("second");

        return Check(
            !value.HasValue() && outputs->Arguments().empty() && moved.Arguments().size() == 2 &&
                moved.Arguments().front().Name == "second" && first != nullptr &&
                second != nullptr && original != nullptr &&
                second->Name.data() == fixture.Signature.FindOutput("second")->Name().data() &&
                second->Value.NativeView().TryGet<int>() == original && *original == 8 &&
                contracts::CheckOutputs(fixture.Signature, moved.Arguments()),
            "Owned values preserve payload identity and canonical names");
    }

    bool TestMoveOnlyPayload()
    {
        int destroyed = 0;

        {
            const auto representation =
                information::NativeRepresentation::Create<SResource>(MakeRepresentationDescriptor())
                    .value();
            const auto signature = MakeSignature({Requirement("resource", representation)});
            InvocationOutputBuilder builder{signature};
            auto value = MakeResource(representation, destroyed);
            const auto* original = value.AsReadOnly().NativeView().TryGet<SResource>();

            if (!Check(!value.CanClone() && builder.Writer().Add("resource", std::move(value)),
                       "Accept a noncopyable and nonmovable native payload"))
            {
                return false;
            }

            auto outputs = builder.Finish();

            if (!outputs)
            {
                return false;
            }

            const auto moved = std::move(*outputs);
            const auto* resource = moved.Find("resource");

            if (!Check(resource != nullptr && original != nullptr &&
                           resource->Value.NativeView().TryGet<SResource>() == original &&
                           destroyed == 0,
                       "Transfer ownership without cloning or moving the native payload"))
            {
                return false;
            }
        }

        return Check(destroyed == 1, "Owned payload is destroyed exactly once");
    }

    bool TestStickyFailure()
    {
        const SFixture fixture;
        InvocationOutputBuilder unknown{fixture.Signature};
        InvocationOutputBuilder duplicate{fixture.Signature};
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        return Check(
            HasError(unknown.Writer().Add("unknown", MakeValue(fixture.Representation, 1)),
                     invalid) &&
                HasError(unknown.Writer().Add("first", MakeValue(fixture.Representation, 2)),
                         invalid) &&
                HasError(unknown.Finish(), invalid) &&
                duplicate.Writer().Add("first", MakeValue(fixture.Representation, 3)) &&
                HasError(duplicate.Writer().Add("first", MakeValue(fixture.Representation, 4)),
                         invalid) &&
                HasError(duplicate.Writer().Add("second", MakeValue(fixture.Representation, 5)),
                         invalid) &&
                HasError(duplicate.Finish(), invalid),
            "Unknown names and duplicates poison the construction attempt");
    }

    bool TestInvalidValue()
    {
        const SFixture fixture;
        const auto independent = fixture.Representation;
        InvocationOutputBuilder mismatch{fixture.Signature};
        InvocationOutputBuilder empty{fixture.Signature};
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        return Check(HasError(mismatch.Writer().Add("first", MakeValue(independent, 1)), invalid) &&
                         HasError(mismatch.Finish(), invalid) &&
                         HasError(empty.Writer().Add("first", {}), invalid) &&
                         HasError(empty.Finish(), invalid),
                     "Reject empty values and independently defined representations");
    }

    bool TestMissingRequired()
    {
        const SFixture fixture;
        InvocationOutputBuilder builder{fixture.Signature};

        return Check(
            builder.Writer().Add("second", MakeValue(fixture.Representation, 1)) &&
                HasError(builder.Finish(), std::make_error_code(std::errc::invalid_argument)),
            "Finalization requires every required output");
    }

    bool TestContentDeferred()
    {
        const auto representation =
            information::NativeRepresentation::CreateValidated<int, UnexpectedContent>(
                MakeRepresentationDescriptor())
                .value();
        const auto signature = MakeSignature({Requirement("value", representation)});
        const contracts::SArgumentValidationPolicy policy{.RequireContentValidation = true};
        InvocationOutputBuilder builder{signature, policy};

        if (!builder.Writer().Add("value", MakeValue(representation, 1)))
        {
            return false;
        }

        const auto outputs = builder.Finish();

        if (!outputs)
        {
            return false;
        }

        try
        {
            const auto checked =
                contracts::ValidateOutputs(signature, outputs->Arguments(), policy);

            return Check(false, checked.has_value() ? "Validator unexpectedly succeeded"
                                                    : "Validator returned instead of throwing");
        }
        catch (const std::runtime_error&)
        {
            return true;
        }
    }

    bool TestRequiredValidator()
    {
        const SFixture fixture;
        InvocationOutputBuilder builder{fixture.Signature, {.RequireContentValidation = true}};
        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);

        return Check(HasError(builder.Writer().Add("first", MakeValue(fixture.Representation, 1)),
                              unsupported) &&
                         HasError(builder.Finish(), unsupported),
                     "Required content validation needs an available validator");
    }

    bool TestInvalidLiveDefinitions()
    {
        SFixture fixture;
        InvocationOutputBuilder builder{fixture.Signature};

        if (!builder.Writer().Add("first", MakeValue(fixture.Representation, 1)))
        {
            return false;
        }

        const auto moved = std::move(fixture.Signature);
        const auto invalid = ue::make_error_code(ue::EErrorCode::InvalidState);

        if (!Check(moved.HasValue() && HasError(builder.Finish(), invalid),
                   "Finalization rejects an invalid live signature"))
        {
            return false;
        }

        SFixture second;
        InvocationOutputBuilder invalidRepresentation{second.Signature};

        if (!invalidRepresentation.Writer().Add("first", MakeValue(second.Representation, 2)))
        {
            return false;
        }

        const auto movedRepresentation = std::move(second.Representation);

        return Check(movedRepresentation.HasValue() &&
                         HasError(invalidRepresentation.Finish(), invalid),
                     "Finalization rechecks all live output representations");
    }

    bool TestSealed()
    {
        const SFixture fixture;
        InvocationOutputBuilder success{fixture.Signature};
        InvocationOutputBuilder failure{fixture.Signature};
        const auto invalid = ue::make_error_code(ue::EErrorCode::InvalidState);

        return Check(
            success.Writer().Add("first", MakeValue(fixture.Representation, 1)) &&
                success.Finish() &&
                HasError(success.Writer().Add("second", MakeValue(fixture.Representation, 2)),
                         invalid) &&
                HasError(success.Finish(), invalid) &&
                HasError(failure.Finish(), std::make_error_code(std::errc::invalid_argument)) &&
                HasError(failure.Writer().Add("first", MakeValue(fixture.Representation, 3)),
                         invalid) &&
                HasError(failure.Finish(), invalid),
            "Finalization seals a successful or failed attempt");
    }

    bool TestFailureCleanup()
    {
        int destroyed = 0;
        const auto representation =
            information::NativeRepresentation::Create<SResource>(MakeRepresentationDescriptor())
                .value();
        const auto signature = MakeSignature({Requirement("resource", representation)});
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        {
            InvocationOutputBuilder builder{signature};

            const auto added =
                builder.Writer().Add("resource", MakeResource(representation, destroyed));

            if (!Check(added && destroyed == 0, "Successful addition transfers ownership"))
            {
                return false;
            }

            const auto rejected =
                builder.Writer().Add("resource", MakeResource(representation, destroyed));

            if (!Check(HasError(rejected, invalid) && destroyed == 1,
                       "Failed addition consumes its value"))
            {
                return false;
            }

            const auto finished = builder.Finish();

            if (!Check(HasError(finished, invalid) && destroyed == 2,
                       "Failed finalization releases previously owned values"))
            {
                return false;
            }
        }

        {
            InvocationOutputBuilder abandoned{signature};

            if (!abandoned.Writer().Add("resource", MakeResource(representation, destroyed)))
            {
                return false;
            }
        }

        return Check(destroyed == 3, "An abandoned builder releases all owned values");
    }

    bool TestLargeOutputs()
    {
        constexpr std::size_t Count = 64;
        int destroyed = 0;

        {
            const auto representation =
                information::NativeRepresentation::Create<SResource>(MakeRepresentationDescriptor())
                    .value();
            std::vector<contracts::InformationRequirement> requirements;
            requirements.reserve(Count);

            for (std::size_t i = 0; i < Count; ++i)
            {
                requirements.push_back(Requirement("output_" + std::to_string(i), representation));
            }

            const auto signature = MakeSignature(std::move(requirements));
            InvocationOutputBuilder builder{signature};
            std::array<const SResource*, Count> identities{};

            for (std::size_t i = 0; i < Count; ++i)
            {
                auto value = MakeResource(representation, destroyed);
                identities[i] = value.AsReadOnly().NativeView().TryGet<SResource>();

                if (!builder.Writer().Add("output_" + std::to_string(i), std::move(value)))
                {
                    return false;
                }
            }

            auto result = builder.Finish();

            if (!Check(result && destroyed == 0, "All required outputs are owned"))
            {
                return false;
            }

            const auto moved = std::move(*result);

            if (!Check(moved.Arguments().size() == Count && result->Arguments().empty(),
                       "Moving a large result preserves the complete argument sequence"))
            {
                return false;
            }

            for (std::size_t i = 0; i < Count; ++i)
            {
                const auto name = "output_" + std::to_string(i);
                const auto* argument = moved.Find(name);
                const auto* requirement = signature.FindOutput(name);

                if (!Check(argument != nullptr && requirement != nullptr &&
                               identities[i] != nullptr &&
                               argument->Name.data() == requirement->Name().data() &&
                               argument->Value.NativeView().TryGet<SResource>() == identities[i],
                           "Vector growth preserves native identity and canonical names"))
                {
                    return false;
                }
            }
        }

        return Check(destroyed == static_cast<int>(Count),
                     "All large result payloads are destroyed exactly once");
    }
} // namespace

int main()
{
    const std::array results{TestEmpty(),
                             TestOptional(),
                             TestNamedOwnership(),
                             TestMoveOnlyPayload(),
                             TestStickyFailure(),
                             TestInvalidValue(),
                             TestMissingRequired(),
                             TestContentDeferred(),
                             TestRequiredValidator(),
                             TestInvalidLiveDefinitions(),
                             TestSealed(),
                             TestFailureCleanup(),
                             TestLargeOutputs()};

    for (const bool result : results)
    {
        if (!result)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "InvocationOutputs: size=" << sizeof(InvocationOutputs)
              << ", alignment=" << alignof(InvocationOutputs) << '\n';
    std::cout << "InvocationOutputWriter: size=" << sizeof(InvocationOutputWriter)
              << ", alignment=" << alignof(InvocationOutputWriter) << '\n';
    std::cout << "InvocationOutputBuilder: size=" << sizeof(InvocationOutputBuilder)
              << ", alignment=" << alignof(InvocationOutputBuilder) << '\n';

    return EXIT_SUCCESS;
}
