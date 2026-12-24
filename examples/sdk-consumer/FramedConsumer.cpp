#include "FramedFixture.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <type_traits>

namespace
{
    namespace demo = ue::examples::framed;
    namespace ext = ue::extension;
    using enum ext::EInteractionPhase;
    using demo::Bytes;
    using Byte = std::byte;

    void Require(bool condition, const char* message)
    {
        if (!condition)
            throw std::runtime_error(message);
    }

    void RoundTrip()
    {
        demo::SFixture f;
        f.SecondState.Catalog = &f.Catalog;
        f.SecondState.Point = &f.Point;
        for (const std::size_t capacity : {1U, 3U, 32U})
        {
            auto result = f.Exchange({64, capacity, 1});
            Require(result && result->Reply == Bytes{Byte{4}, Byte{3}, Byte{2}, Byte{1}},
                    "Actual typed reply");
            const auto& facts = result->Facts;
            Require(facts.InitiatorMayHaveRun && facts.ResponderMayHaveRun && facts.CodecCalls == 4,
                    "Independent participants and selected codec");
            for (const auto progress : {facts.Request, facts.Reply})
            {
                Require(
                    progress.Accepted == 18 && progress.Received == 18 && progress.Closed &&
                        progress.EndOfStream &&
                        (capacity >= 18 ? progress.Backpressure == 0 : progress.Backpressure > 0),
                    "Observed prefixes, backpressure and permanent EOF");
            }
        }
        Require(f.CodecState.Calls == 12 && f.FirstState.Calls == 3 && f.SecondState.Calls == 3 &&
                    f.SecondState.ReentryRefused,
                "Distinct callbacks and gated point");
        auto retained = f.Exchange();
        f.Input.clear();
        Require(retained && retained->Reply.size() == 4 && f.Exchange()->Reply.empty(),
                "Owned reply, empty payload");
        f.Input.assign(ext::MaxInteractionPayload, Byte{7});
        Require(f.Exchange({ext::MaxInteractionPayload, 1024, 1})->Reply == f.Input,
                "Maximum bounded payload");
    }

    void Refusals()
    {
        demo::SFixture f;
        Require(!f.Exchange({3, 3, 1}) && !f.Exchange({64, 0, 1}) && !f.Exchange({64, 3, 0}) &&
                    !f.Exchange({64, 3, 1, true}) &&
                    !f.Exchange({ext::MaxInteractionPayload + 1, 3, 1}),
                "Limits and isolation");
        const auto execute = [&](ext::SInteractionPolicies p, const ext::PointHandle& point,
                                 const ext::PointBinding& selected,
                                 ext::SInteractionParticipant second, std::uint64_t id = 42)
        {
            return ext::ExtensionInteraction::Exchange(f.Catalog, point, selected, f.CodecEndpoint,
                                                       {f.FirstBinding, f.FirstEndpoint}, second,
                                                       f.Input, id, {64, 3, 1}, p);
        };
        const ext::SInteractionParticipant second{f.SecondBinding, f.SecondEndpoint};
        auto policies = f.Policies();
        policies.Profile = ext::EInteractionProfile::Unsupported;
        Require(!execute(policies, f.Point, f.Selected, second), "Untrusted profile");
        policies = f.Policies();
        policies.Point = ue::examples::points::Deny;
        Require(!execute(policies, f.Point, f.Selected, second), "Point admission");
        Require(
            !execute(f.Policies(), f.Other, f.Selected, second) &&
                !execute(f.Policies(), f.Point, f.Selected, {f.SecondBinding, f.FirstEndpoint}) &&
                !execute(f.Policies(), f.Point, f.Selected, {f.FirstBinding, f.FirstEndpoint}) &&
                !execute(f.Policies(), f.Point, f.Selected, second, 0),
            "Exact associations");
        f.Active = false;
        Require(!f.Exchange(), "Inactive provider");
        f.Active = true;
        f.ResponderAllowed = false;
        Require(!f.Exchange(), "Independent responder admission");
        f.ResponderAllowed = true;
        std::stop_source stopped;
        stopped.request_stop();
        Require(!f.Exchange({64, 3, 1}, {stopped.get_token(), {}}) &&
                    !f.Exchange({64, 3, 1}, {{}, ue::execution::Deadline::min()}),
                "Stop/deadline before behavior");
        Require(f.FirstState.Calls == 0 && f.SecondState.Calls == 0 && f.CodecState.Calls == 0,
                "No behavior on refusal");
        const ue::authority::AuthorityGrant empty;
        const std::array scope{std::cref(empty)};
        Require(
            !ext::ExtensionInteraction::Exchange(f.Catalog, f.Point, f.Selected, f.CodecEndpoint,
                                                 {f.FirstBinding, f.FirstEndpoint}, second, f.Input,
                                                 42, {64, 3, 1}, f.Policies(), {}, scope),
            "No ambient scope");
        demo::SFixture effect{
            {demo::seq::fixture::MakeProperty(ue::contract::EContractPropertyKind::Effect,
                                              ue::contract::EPropertyRequirement::RequireSupport)}};
        Require(!effect.Exchange() && effect.FirstState.Calls == 0, "Declared effects refused");
        demo::SFixture mandatory{{demo::seq::fixture::MakeProperty(
            ue::contract::EContractPropertyKind::Guarantee,
            ue::contract::EPropertyRequirement::RequireVerification)}};
        const auto missing = mandatory.Exchange();
        Require(!missing && missing.error().Invocation &&
                    missing.error().Invocation->Phase ==
                        ue::invocation::EInvocationPhase::MandatoryProperties &&
                    mandatory.FirstState.Calls == 0,
                "Mandatory evidence retained");

        policies = f.Policies();
        policies.Responder.Admit = demo::seq::DenyNode;
        const auto refused = execute(policies, f.Point, f.Selected, second);
        Require(!refused && refused.error().Phase == Responder && refused.error().Invocation &&
                    !refused.error().Facts.ResponderMayHaveRun &&
                    refused.error().Facts.Request.EndOfStream,
                "Independent invocation admission");
        f.Catalog
            .WithdrawAssociation(f.Point, f.Provider.Id(), f.Provider.Version(),
                                 ue::examples::points::Allow)
            .value();
        const auto fresh = f.Register();
        const auto calls = f.CodecState.Calls;
        Require(!f.Exchange() && f.CodecState.Calls == calls, "Stale association");
        f.Catalog
            .SetAvailability(f.Point, f.Provider.Id(), f.Provider.Version(),
                             ue::contributions::EContributionAvailability::Unavailable,
                             ue::examples::points::Allow)
            .value();
        Require(!execute(f.Policies(), f.Point, fresh, second), "Unavailable association");
    }

    void Failures()
    {
        demo::SFixture f;
        for (const auto mode : {demo::ECodecMode::WrongCorrelation,
                                demo::ECodecMode::WrongDirection, demo::ECodecMode::WrongLength,
                                demo::ECodecMode::Truncated, demo::ECodecMode::CorruptDecode})
        {
            f.CodecState.Mode = mode;
            const auto result = f.Exchange();
            Require(!result && result.error().Phase == DecodeRequest &&
                        result.error().Facts.Request.EndOfStream && f.SecondState.Calls == 0,
                    "Malformed received frame/decoded payload never reaches responder");
        }
        f.CodecState.Mode = demo::ECodecMode::Oversized;
        const auto large = f.Exchange();
        Require(!large && large.error().Phase == EncodeRequest &&
                    large.error().Facts.Request.Accepted == 0,
                "Oversized frame before transfer");
        f.CodecState.Mode = demo::ECodecMode::Throw;
        const auto exception = f.Exchange();
        Require(!exception && exception.error().Exception &&
                    exception.error().Phase == EncodeRequest,
                "Original callback exception");
        f.CodecState.Mode = demo::ECodecMode::Normal;
        std::stop_source stop;
        f.Stop = &stop;
        const auto partial = f.Exchange({64, 3, 1}, {stop.get_token(), {}});
        Require(!partial && partial.error().Phase == TransferRequest &&
                    partial.error().Error == std::errc::operation_canceled &&
                    partial.error().Facts.Request.Accepted == 3 &&
                    partial.error().Facts.Request.Received == 0 &&
                    partial.error().Facts.Request.Closed &&
                    !partial.error().Facts.Request.EndOfStream && f.SecondState.Calls == 0,
                "Deterministic cancellation after admitted prefix");
        f.Stop = nullptr;
        f.DenyAfterTransfer = true;
        const auto revoked = f.Exchange();
        Require(!revoked && revoked.error().Phase == Responder &&
                    revoked.error().Facts.Request.EndOfStream && f.SecondState.Calls == 0,
                "Renewed participant authorization after actual transfer");
        f.DenyAfterTransfer = false;
        f.ResponderAllowed = true;
        f.SecondState.Fail = true;
        const auto failure = f.Exchange();
        Require(!failure && failure.error().Phase == Responder && failure.error().Invocation &&
                    failure.error().Invocation->Error == std::errc::io_error &&
                    failure.error().Facts.ResponderMayHaveRun &&
                    failure.error().Facts.Reply.Accepted == 0,
                "Original child failure");
        f.SecondState.Fail = false;
        Require(f.Exchange().has_value(), "Scope reusable after failures");

        auto stream = ue::execution::ByteStream::Create(2).value();
        Require(stream->Close().value(), "Explicit close");
        std::array input{Byte{1}, Byte{2}}, output{Byte{99}, Byte{99}};
        ext::SFrameProgress progress{};
        const auto closed = ext::detail::TransferFrame(
            *stream, input, output, ext::EFrameDirection::Request, {}, progress, nullptr, nullptr);
        Require(!closed && closed.error() == std::errc::broken_pipe && progress.Accepted == 0 &&
                    progress.Received == 0 && progress.Closed && output[0] == Byte{99},
                "Closed transfer preserves progress and destination");
    }
} // namespace

int main()
{
    try
    {
        RoundTrip();
        Refusals();
        Failures();
        std::cout << "Extension-provided interaction: OK\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
