#include <ue/contract/ContractDeclarations.hpp>
#include <ue/contract/ContractDescriptor.hpp>
#include <ue/foundation/Error.hpp>
#include <ue/foundation/Result.hpp>
#include <ue/information/Identity.hpp>

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdlib>
#include <expected>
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
    using ue::TResult;
    using ue::contract::ContractDeclarations;
    using ue::contract::ContractDescriptor;
    using ue::contract::ContractProperty;
    using ue::contract::EContractPropertyKind;
    using ue::contract::EDeclarationCoverage;
    using ue::contract::EPropertyRequirement;
    using ue::contract::PropertyAssessmentOperation;
    using ue::contract::SContractDeclarationCoverage;
    using ue::contract::SPropertyAssessment;
    using ue::information::ContractId;
    using ue::information::ContractPropertyId;

    static_assert(!std::same_as<ContractId, ContractPropertyId>);
    static_assert(!std::same_as<ue::information::SemanticTypeId, ContractPropertyId>);
    static_assert(!std::same_as<ue::information::RepresentationId, ContractPropertyId>);
    static_assert(!std::same_as<ue::information::ConversionId, ContractPropertyId>);
    static_assert(!std::is_constructible_v<ContractPropertyId, ContractId>);
    static_assert(!std::is_constructible_v<ContractId, ContractPropertyId>);
    static_assert(std::totally_ordered<ContractPropertyId>);
    static_assert(std::is_trivially_copyable_v<SPropertyAssessment>);
    static_assert(std::is_trivially_copyable_v<SContractDeclarationCoverage>);
    static_assert(!std::is_default_constructible_v<ContractProperty>);
    static_assert(std::is_copy_constructible_v<ContractProperty>);
    static_assert(std::is_nothrow_move_constructible_v<ContractProperty>);
    static_assert(!std::is_copy_assignable_v<ContractProperty>);
    static_assert(!std::is_move_assignable_v<ContractProperty>);
    static_assert(!std::is_default_constructible_v<ContractDeclarations>);
    static_assert(std::is_copy_constructible_v<ContractDeclarations>);
    static_assert(std::is_nothrow_move_constructible_v<ContractDeclarations>);
    static_assert(!std::is_copy_assignable_v<ContractDeclarations>);
    static_assert(!std::is_move_assignable_v<ContractDeclarations>);

    template <typename PropertyType>
    concept CRvalueIdAccessible = requires(PropertyType&& property) { std::move(property).Id(); };

    template <typename DeclarationsType>
    concept CRvaluePropertiesAccessible =
        requires(DeclarationsType&& declarations) { std::move(declarations).Properties(); };

    template <typename DescriptorType>
    concept CTemporaryDescriptorAccepted = requires(DescriptorType&& descriptor) {
        ContractDeclarations::Create(std::move(descriptor), {});
    };

    static_assert(!CRvalueIdAccessible<ContractProperty>);
    static_assert(!CRvaluePropertiesAccessible<ContractDeclarations>);
    static_assert(!CTemporaryDescriptorAccepted<ContractDescriptor>);

    bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }

    template <typename ValueType>
    bool HasError(const TResult<ValueType>& result, std::error_code error)
    {
        return !result && result.error() == error;
    }

    ContractDescriptor MakeContract()
    {
        return ContractDescriptor::Create(ContractId::Parse("example.operation").value(), {1, 0, 0})
            .value();
    }

    ContractProperty
    MakeProperty(std::string_view name,
                 EContractPropertyKind kind = EContractPropertyKind::Guarantee,
                 EPropertyRequirement requirement = EPropertyRequirement::Descriptive)
    {
        return ContractProperty::Create(ContractPropertyId::Parse(name).value(), kind, requirement)
            .value();
    }

    template <bool Supported, bool Verified, bool Enforced>
    TResult<SPropertyAssessment> Assess(const ContractDescriptor&, const ContractProperty&)
    {
        return SPropertyAssessment{Supported, Verified, Enforced};
    }

    TResult<SPropertyAssessment> Reject(const ContractDescriptor&, const ContractProperty&)
    {
        return std::unexpected(std::make_error_code(std::errc::permission_denied));
    }

    TResult<SPropertyAssessment> Throw(const ContractDescriptor&, const ContractProperty&)
    {
        throw std::runtime_error("Assessment failure");
    }

    bool TestPropertyDefinition()
    {
        std::string name{"example.read"};
        auto id = ContractPropertyId::Parse(name);
        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        if (!Check(id.has_value(), "Qualified property identifier is accepted"))
        {
            return false;
        }

        auto property = ContractProperty::Create(*id, EContractPropertyKind::Effect).value();
        name[0] = 'x';
        *id = ContractPropertyId{};
        auto copied = property;
        const auto moved = std::move(copied);

        return Check(property.Id().Text() == "example.read" && moved.Id() == property.Id() &&
                         !copied.HasValue() && moved.Kind() == EContractPropertyKind::Effect &&
                         moved.Requirement() == EPropertyRequirement::Descriptive,
                     "Property owns identity and metadata; move invalidates source") &&
               Check(HasError(ContractPropertyId::Parse("unqualified"), invalid) &&
                         HasError(ContractPropertyId::Parse("example.Invalid"), invalid) &&
                         HasError(ContractProperty::Create({}, EContractPropertyKind::Effect),
                                  invalid) &&
                         HasError(ContractProperty::Create(property.Id(),
                                                           static_cast<EContractPropertyKind>(-1)),
                                  invalid) &&
                         HasError(ContractProperty::Create(property.Id(),
                                                           EContractPropertyKind::Guarantee,
                                                           static_cast<EPropertyRequirement>(-1)),
                                  invalid),
                     "Invalid identifiers and unknown enumerators are rejected");
    }

    bool TestCoverage()
    {
        const auto descriptor = MakeContract();
        const auto unknown = ContractDeclarations::Create(descriptor, {}).value();

        const auto declaredEmpty =
            ContractDeclarations::Create(descriptor, {},
                                         {.Effects = EDeclarationCoverage::Complete,
                                          .Authority = EDeclarationCoverage::Complete})
                .value();

        const auto partial =
            ContractDeclarations::Create(
                descriptor, {MakeProperty("example.read", EContractPropertyKind::Effect)},
                {.Effects = EDeclarationCoverage::Partial})
                .value();

        const auto invalid = std::make_error_code(std::errc::invalid_argument);

        return Check(unknown.Properties().empty() && declaredEmpty.Properties().empty() &&
                         unknown.Coverage().Effects == EDeclarationCoverage::Unspecified &&
                         declaredEmpty.Coverage().Effects == EDeclarationCoverage::Complete &&
                         unknown.Coverage().Authority == EDeclarationCoverage::Unspecified &&
                         declaredEmpty.Coverage().Authority == EDeclarationCoverage::Complete &&
                         partial.Coverage().Effects == EDeclarationCoverage::Partial,
                     "Unknown, partial and explicitly empty complete declarations differ") &&
               Check(HasError(ContractDeclarations::Create(
                                  descriptor,
                                  {MakeProperty("example.read", EContractPropertyKind::Effect)}),
                              invalid) &&
                         HasError(ContractDeclarations::Create(
                                      descriptor, {}, {.Authority = EDeclarationCoverage::Partial}),
                                  invalid) &&
                         HasError(ContractDeclarations::Create(
                                      descriptor, {},
                                      {.Effects = static_cast<EDeclarationCoverage>(-1)}),
                                  invalid),
                     "Inconsistent coverage and unknown coverage values are rejected");
    }

    bool TestIndependentKinds()
    {
        const auto descriptor = MakeContract();
        const auto effect = MakeProperty("example.read", EContractPropertyKind::Effect);
        const auto authority =
            MakeProperty("example.read", EContractPropertyKind::AuthorityRequirement);
        const auto guarantee = MakeProperty("example.read");
        const auto declarations =
            ContractDeclarations::Create(
                descriptor, {effect, authority, guarantee},
                {EDeclarationCoverage::Complete, EDeclarationCoverage::Partial})
                .value();

        const auto properties = declarations.Properties();

        return Check(properties.size() == 3 &&
                         declarations.Find(effect.Kind(), effect.Id()) == &properties[0] &&
                         declarations.Find(authority.Kind(), authority.Id()) == &properties[1] &&
                         declarations.Find(guarantee.Kind(), guarantee.Id()) == &properties[2],
                     "Equal identifiers in distinct declaration families remain independent") &&
               Check(HasError(ContractDeclarations::Create(descriptor, {guarantee, guarantee}),
                              std::make_error_code(std::errc::invalid_argument)),
                     "Duplicate identifier within the same family is rejected");
    }

    bool TestOwnershipAndState()
    {
        auto descriptor = MakeContract();
        const auto property = MakeProperty("example.success");
        auto declarations = ContractDeclarations::Create(descriptor, {property}).value();
        auto copied = declarations;
        const auto moved = std::move(copied);

        if (!Check(moved.Descriptor() == &descriptor &&
                       moved.Properties().data() != declarations.Properties().data() &&
                       !copied.HasValue() && copied.Properties().empty() &&
                       copied.Coverage().Effects == EDeclarationCoverage::Unspecified,
                   "Collections own independent declarations and borrow exact descriptor"))
        {
            return false;
        }

        const auto movedDescriptor = std::move(descriptor);
        const auto invalidState = ue::make_error_code(ue::EErrorCode::InvalidState);
        auto invalidProperty = MakeProperty("example.invalid");
        const auto transferred = std::move(invalidProperty);

        return Check(movedDescriptor.HasValue() &&
                         HasError(moved.CheckMandatoryProperties(), invalidState) &&
                         HasError(copied.CheckMandatoryProperties(), invalidState),
                     "Invalid collection or borrowed descriptor prevents assessment") &&
               Check(transferred.HasValue() &&
                         HasError(ContractDeclarations::Create(movedDescriptor, {invalidProperty}),
                                  std::make_error_code(std::errc::invalid_argument)),
                     "Moved-from property is rejected");
    }

    bool TestDescriptiveAndUnknown()
    {
        const auto descriptor = MakeContract();
        const auto descriptive =
            ContractDeclarations::Create(descriptor, {MakeProperty("external.custom.property")})
                .value();

        const auto mandatory = ContractDeclarations::Create(
                                   descriptor, {MakeProperty("external.custom.property",
                                                             EContractPropertyKind::Guarantee,
                                                             EPropertyRequirement::RequireSupport)})
                                   .value();

        const auto unsupported = std::make_error_code(std::errc::operation_not_supported);

        return Check(descriptive.CheckMandatoryProperties().has_value() &&
                         descriptive.CheckMandatoryProperties(Throw).has_value(),
                     "Descriptive declarations require no assessor and execute no callback") &&
               Check(HasError(mandatory.CheckMandatoryProperties(), unsupported) &&
                         HasError(mandatory.CheckMandatoryProperties(Assess<false, false, false>),
                                  unsupported) &&
                         HasError(mandatory.CheckMandatoryProperties(Assess<false, true, true>),
                                  unsupported) &&
                         mandatory.CheckMandatoryProperties(Assess<true, false, false>).has_value(),
                     "Unknown mandatory property fails closed; support is independently required");
    }

    bool TestIndependentAssessment()
    {
        const auto descriptor = MakeContract();

        constexpr std::array requirements{EPropertyRequirement::RequireSupport,
                                          EPropertyRequirement::RequireVerification,
                                          EPropertyRequirement::RequireEnforcement,
                                          EPropertyRequirement::RequireVerificationAndEnforcement};

        constexpr std::array<PropertyAssessmentOperation, 4> operations{
            Assess<true, false, false>, Assess<true, true, false>, Assess<true, false, true>,
            Assess<true, true, true>};

        constexpr bool Expected[4][4]{{true, true, true, true},
                                      {false, true, false, true},
                                      {false, false, true, true},
                                      {false, false, false, true}};

        for (std::size_t row = 0; row < requirements.size(); ++row)
        {
            const auto declarations =
                ContractDeclarations::Create(
                    descriptor, {MakeProperty("example.property", EContractPropertyKind::Guarantee,
                                              requirements[row])})
                    .value();

            for (std::size_t column = 0; column < operations.size(); ++column)
            {
                const auto result = declarations.CheckMandatoryProperties(operations[column]);

                if (!Check(Expected[row][column]
                               ? result.has_value()
                               : HasError(result,
                                          std::make_error_code(std::errc::operation_not_supported)),
                           "Verification and enforcement are independent requirements"))
                {
                    return false;
                }
            }
        }

        return true;
    }

    TResult<SPropertyAssessment> SelectiveAssessment(const ContractDescriptor& descriptor,
                                                     const ContractProperty& property)
    {
        if (descriptor.Id().Text() != "example.operation" || descriptor.Version().Major != 1)
        {
            return std::unexpected(std::make_error_code(std::errc::invalid_argument));
        }

        if (property.Id().Text() == "example.first")
        {
            return SPropertyAssessment{true, true, false};
        }

        if (property.Id().Text() == "example.reject")
        {
            return Reject(descriptor, property);
        }

        throw std::runtime_error("Unexpected later assessment");
    }

    bool TestAssessmentErrors()
    {
        const auto descriptor = MakeContract();

        const auto declarations =
            ContractDeclarations::Create(
                descriptor, {MakeProperty("example.first", EContractPropertyKind::Guarantee,
                                          EPropertyRequirement::RequireVerification),
                             MakeProperty("example.reject", EContractPropertyKind::Guarantee,
                                          EPropertyRequirement::RequireSupport),
                             MakeProperty("example.later", EContractPropertyKind::Guarantee,
                                          EPropertyRequirement::RequireSupport)})
                .value();

        if (!Check(HasError(declarations.CheckMandatoryProperties(SelectiveAssessment),
                            std::make_error_code(std::errc::permission_denied)),
                   "Assessor receives contract identity/version; first error stops evaluation"))
        {
            return false;
        }

        try
        {
            const auto result = declarations.CheckMandatoryProperties(Throw);
            (void)result;
        }
        catch (const std::runtime_error&)
        {
            return true;
        }

        return Check(false, "Assessor exceptions propagate");
    }

    bool TestExtendedDeclarations()
    {
        const auto descriptor = MakeContract();
        constexpr std::size_t Count = 129;
        std::vector<ContractProperty> properties;
        properties.reserve(Count);

        for (std::size_t i = 0; i < Count; ++i)
        {
            properties.emplace_back(
                MakeProperty(std::string{"external.property_"} + std::to_string(i)));
        }

        const auto declarations = ContractDeclarations::Create(descriptor, std::move(properties));

        return Check(
            declarations.has_value() && declarations->Properties().size() == Count &&
                declarations->CheckMandatoryProperties().has_value() &&
                declarations->Find(EContractPropertyKind::Guarantee,
                                   ContractPropertyId::Parse("external.property_128").value()) ==
                    &declarations->Properties().back(),
            "Open property vocabulary and 129 declarations are supported");
    }
} // namespace

int main()
{
    const std::array results{TestPropertyDefinition(),    TestCoverage(),
                             TestIndependentKinds(),      TestOwnershipAndState(),
                             TestDescriptiveAndUnknown(), TestIndependentAssessment(),
                             TestAssessmentErrors(),      TestExtendedDeclarations()};

    std::cout << "ContractPropertyId: size=" << sizeof(ContractPropertyId)
              << ", alignment=" << alignof(ContractPropertyId) << " bytes\n";
    std::cout << "SContractDeclarationCoverage: size=" << sizeof(SContractDeclarationCoverage)
              << ", alignment=" << alignof(SContractDeclarationCoverage) << " bytes\n";
    std::cout << "SPropertyAssessment: size=" << sizeof(SPropertyAssessment)
              << ", alignment=" << alignof(SPropertyAssessment) << " bytes\n";
    std::cout << "ContractProperty: size=" << sizeof(ContractProperty)
              << ", alignment=" << alignof(ContractProperty) << " bytes\n";
    std::cout << "ContractDeclarations: size=" << sizeof(ContractDeclarations)
              << ", alignment=" << alignof(ContractDeclarations) << " bytes\n";

    for (const bool passed : results)
    {
        if (!passed)
        {
            return EXIT_FAILURE;
        }
    }

    std::cout << "All contract declaration tests passed.\n";

    return EXIT_SUCCESS;
}
