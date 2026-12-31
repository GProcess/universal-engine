#include "../app/host/BoundedEncoding.hpp"
#include "../app/host/BoundedPlan.hpp"
#include "../app/host/BoundedRequest.hpp"
#include "../app/host/CompositionPlan.hpp"
#include "../app/host/CompositionRequest.hpp"
#include "../app/host/Configuration.hpp"
#include "../app/host/Environment.hpp"
#include "../app/host/Foreground.hpp"
#include "../app/host/LocalControl.hpp"
#include "../app/host/Request.hpp"
#include "../app/host/Service.hpp"
#include "Check.hpp"

#include <ue/contract/ContractDescriptor.hpp>
#include <ue/contract/ContractSignature.hpp>
#include <ue/contract/ContractView.hpp>
#include <ue/contributions/ContributionDescriptor.hpp>
#include <ue/contributions/ContributionView.hpp>
#include <ue/information/Identity.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <latch>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace
{
    namespace host = ue::host;
    namespace contract = ue::contract;
    namespace authority = ue::authority;
    namespace invocation = ue::invocation;
    namespace information = ue::information;
    namespace contributions = ue::contributions;
    using ue::tests::Check;

    bool BoundedEncodingTests()
    {
        constexpr std::byte sentinel{0xa5};
        const auto sourceStorage =
            std::make_unique<std::array<std::byte, ue::interop::MaximumFrameSize + 1>>();
        auto& source = *sourceStorage;
        for (std::size_t index = 0; index < source.size(); ++index)
            source[index] = static_cast<std::byte>(index % 256);
        const auto decodedStorage =
            std::make_unique<std::array<std::byte, ue::interop::MaximumFrameSize + 1>>();
        auto& decoded = *decodedStorage;
        const auto encodedStorage =
            std::make_unique<std::array<char, host::MaximumBoundedFrameText + 1>>();
        auto& encoded = *encodedStorage;
        for (const std::size_t size :
             {std::size_t{1}, std::size_t{2}, std::size_t{3}, std::size_t{256},
              ue::interop::MaximumFrameSize - 1, ue::interop::MaximumFrameSize})
        {
            encoded.fill('!');
            decoded.fill(sentinel);
            const auto input = std::span{source}.first(size);
            const auto textSize = host::EncodeBoundedFrameText(input, encoded);
            if (!Check(textSize == 4 * ((size + 2) / 3) && encoded[*textSize] == '!',
                       "Bounded encoding size and untouched tail"))
                return false;
            const std::string_view text{encoded.data(), *textSize};
            if (!Check(host::DecodeBoundedFrameText(text, decoded) == size &&
                           std::ranges::equal(input, std::span{decoded}.first(size)) &&
                           decoded[size] == sentinel,
                       "Exact bounded round trip and untouched tail"))
                return false;
        }

        constexpr std::array golden{std::byte{0xfb}, std::byte{0xff}, std::byte{0xef}};
        if (!Check(host::EncodeBoundedFrameText(golden, encoded) == 4 &&
                       std::string_view{encoded.data(), 4} == "+//v" &&
                       host::DecodeBoundedFrameText("AA==", decoded) == 1 &&
                       decoded[0] == std::byte{0} &&
                       host::DecodeBoundedFrameText("AAE=", decoded) == 2 &&
                       decoded[0] == std::byte{0} && decoded[1] == std::byte{1},
                   "Independent alphabet and padding vectors"))
            return false;

        for (const std::string_view invalid :
             {"", "A", "AA", "AAA", "AB==", "AAB=", "====", "A===", "A=AA", "AAAA====", "AA==AAAA",
              "AA-_", "A A=", "AA=\\n"})
        {
            decoded.fill(sentinel);
            if (!Check(!host::DecodeBoundedFrameText(invalid, decoded) &&
                           std::ranges::all_of(decoded, [](auto byte) { return byte == sentinel; }),
                       "Noncanonical encoding refused without publication"))
                return false;
        }
        decoded.fill(sentinel);
        encoded.fill('!');
        const std::string oversized(host::MaximumBoundedFrameText + 4, 'A');
        if (!Check(!host::DecodeBoundedFrameText(oversized, decoded) &&
                       !host::DecodeBoundedFrameText("AAAA", std::span{decoded}.first(2)) &&
                       std::ranges::all_of(decoded, [](auto byte) { return byte == sentinel; }) &&
                       !host::EncodeBoundedFrameText(source, encoded) &&
                       !host::EncodeBoundedFrameText({}, encoded) &&
                       !host::EncodeBoundedFrameText(golden, std::span{encoded}.first(3)) &&
                       std::ranges::all_of(encoded, [](auto value) { return value == '!'; }),
                   "Capacity refusal is atomic"))
            return false;

        std::array<char, 4> aliased{'A', 'A', '=', '='};
        if (!Check(!host::DecodeBoundedFrameText({aliased.data(), aliased.size()},
                                                 std::as_writable_bytes(std::span{aliased})) &&
                       !host::EncodeBoundedFrameText(std::as_bytes(std::span{aliased}).first(1),
                                                     aliased) &&
                       std::string_view{aliased.data(), aliased.size()} == "AA==",
                   "Overlapping storage refused"))
            return false;

        host::BoundedTraffic traffic;
        constexpr auto frame = ue::interop::MaximumFrameSize;
        for (std::size_t index = 0; index < 59; ++index)
            if (!Check(traffic.Charge(frame, frame), "Maximum frame pair within budget"))
                return false;
        if (!Check(!traffic.Charge(frame, frame) && traffic.Operations() == 59 &&
                       traffic.Bytes() == 118 * frame && !traffic.Charge(0, 1) &&
                       !traffic.Charge(frame + 1, 1) &&
                       !traffic.Charge(std::numeric_limits<std::size_t>::max(), 1),
                   "Traffic and size refusal preserve counters"))
            return false;

        const auto remaining = host::MaximumBoundedTraffic - traffic.Bytes();
        if (!Check(traffic.Charge(remaining / 2, remaining - remaining / 2) &&
                       traffic.Bytes() == host::MaximumBoundedTraffic && !traffic.Charge(1, 1),
                   "Exact cumulative byte ceiling"))
            return false;

        host::BoundedTraffic operations;
        for (std::size_t index = 0; index < host::MaximumBoundedOperations; ++index)
            if (!Check(operations.Charge(1, 1), "Expanded operation within budget"))
                return false;
        return Check(!operations.Charge(1, 1) &&
                         operations.Operations() == host::MaximumBoundedOperations &&
                         operations.Bytes() == 2 * host::MaximumBoundedOperations,
                     "Exact expanded operation ceiling");
    }

    bool BoundedRequestAccepted(std::string_view text,
                                std::optional<host::EBoundedRoute> route = {})
    {
        const auto parsed = host::ParseBoundedRequest(text);
        return parsed && (!route || parsed->Route == *route);
    }

    bool BoundedCompositionAccepted(std::string_view text)
    {
        return host::ParseBoundedCompositionRequest(text).has_value();
    }

    bool BoundedRequestContents(std::string_view text, std::span<const std::byte> frame,
                                ue::interop::SExpectedValue association)
    {
        const auto parsed = host::ParseBoundedRequest(text);
        return parsed && parsed->Route == host::EBoundedRoute::External &&
               parsed->Contribution.Text() == "demo.exchange" &&
               parsed->Contract.Text() == "demo.contract" && parsed->TimeoutMs == 60000 &&
               std::ranges::equal(parsed->Input.Frame(), frame) &&
               ue::interop::InspectValue(parsed->Input.Frame(), association);
    }

    bool BoundedCompositionContents(std::string_view text, std::span<const std::byte> frame)
    {
        const auto run = host::ParseBoundedCompositionRequest(text);
        return run && run->Plan.Text() == "demo.plan" && run->TimeoutMs == 60000 &&
               std::ranges::equal(run->Input.Frame(), frame);
    }

    bool BoundedRequestTests()
    {
        const auto payloadStorage =
            std::make_unique<std::array<std::byte, ue::interop::MaximumValueSize>>();
        auto& payload = *payloadStorage;
        payload.back() = std::byte{0xff};
        constexpr ue::interop::SExpectedValue association{
            "sample.input", {1, 0, 0}, ue::interop::ERepresentation::Bytes, {1, 0, 0}};
        const auto frameStorage =
            std::make_unique<std::array<std::byte, ue::interop::MaximumFrameSize>>();
        auto& frame = *frameStorage;
        const auto size = ue::interop::EncodeValue(
            {association.SemanticId, ue::boundary::BytesRepresentation, association.SemanticVersion,
             association.RepresentationVersion, payload},
            association, frame);
        if (!Check(size.has_value(), "Create a full-size payload frame"))
            return false;
        const auto encodedStorage =
            std::make_unique<std::array<char, host::MaximumBoundedFrameText>>();
        auto& encoded = *encodedStorage;
        const auto textSize = host::EncodeBoundedFrameText(std::span{frame}.first(*size), encoded);
        if (!Check(textSize.has_value(), "Encode request frame"))
            return false;

        const std::string input = R"("inputs":{"input":{"type":"uebf_base64","value":")" +
                                  std::string{encoded.data(), *textSize} +
                                  R"("}},"timeout_ms":60000})";
        const std::string source =
            R"({"schema":2,"route":"external","contribution":{"id":"demo.exchange","version":"1.0.0"},)"
            R"("contract":{"id":"demo.contract","version":"1.0.0"},)" +
            input;
        const auto replace = [](std::string value, std::string_view from, std::string_view to)
        {
            value.replace(value.find(from), from.size(), to);
            return value;
        };
        if (!Check(BoundedRequestContents(source, std::span{frame}.first(*size), association),
                   "Owned bounded invocation request and exact bytes"))
            return false;
        if (!Check(BoundedRequestAccepted(replace(source, "external", "native"),
                                          host::EBoundedRoute::Native) &&
                       BoundedRequestAccepted(replace(source, "external", "wasm"),
                                              host::EBoundedRoute::Wasm),
                   "Explicit route alternatives"))
            return false;
        const std::string composition =
            R"({"schema":2,"plan":{"id":"demo.plan","version":"1.0.0"},)" + input;
        if (!Check(BoundedCompositionContents(composition, std::span{frame}.first(*size)),
                   "Owned bounded composition request"))
            return false;

        auto padded = source;
        padded.resize(host::MaximumDocumentBytes, ' ');
        const std::string rawNul = source + '\0';
        return Check(
            BoundedRequestAccepted(padded) && !BoundedRequestAccepted(padded + " ") &&
                !BoundedRequestAccepted(rawNul) && !BoundedRequestAccepted(source + "{}") &&
                !host::ParseRequest(source) && !host::ParseCompositionRequest(composition) &&
                !BoundedRequestAccepted(replace(source, R"("schema":2)", R"("schema":1)")) &&
                !BoundedRequestAccepted(replace(source, R"("route":"external",)", "")) &&
                !BoundedRequestAccepted(replace(source, "external", "automatic")) &&
                !BoundedRequestAccepted(replace(source, R"("route":"external",)",
                                                R"("route":"native","route":"external",)")) &&
                !BoundedRequestAccepted(replace(source, "uebf_base64", "uint64")) &&
                !BoundedRequestAccepted(replace(source, "60000", "60001")) &&
                !BoundedRequestAccepted(replace(source, "60000", "0")) &&
                !BoundedRequestAccepted(
                    replace(source, std::string_view{encoded.data(), *textSize}, "AA==")) &&
                !BoundedCompositionAccepted(
                    replace(composition, R"("schema":2)", R"("schema":2,"route":"native")")) &&
                !BoundedCompositionAccepted(replace(composition, R"("schema":2)", R"("schema":1)")),
            "Bounded grammar refuses mixed schemas, malformed frames, duplicate and absent fields");
    }

    bool BoundedPlanTests()
    {
        const std::string leaf =
            R"({"name":"leaf","kind":"sequence","nodes":[{"name":"one","route":"native",)"
            R"("contribution":{"id":"demo.exchange","version":"1.0.0"},)"
            R"("contract":{"id":"demo.contract","version":"1.0.0"},)"
            R"("inputs":{"input":{"input":"input"}}}],"outputs":{"output":{"node":"one","output":"output"}}})";
        const std::string first =
            R"({"name":"main","kind":"sequence","nodes":[{"name":"one","definition":"leaf",)"
            R"("inputs":{"input":{"input":"input"}}},{"name":"two","definition":"leaf",)"
            R"("inputs":{"input":{"node":"one","output":"output"}}}],)"
            R"("outputs":{"output":{"node":"two","output":"output"}}})";
        const std::string prefix =
            R"({"schema":2,"plan":{"id":"demo.plan","version":"1.0.0"},"entry":"main","definitions":[)";
        const std::string source = prefix + first + "," + leaf + "]}";
        const auto replace = [](std::string value, std::string_view from, std::string_view to)
        {
            value.replace(value.find(from), from.size(), to);
            return value;
        };
        const auto parsed = host::ParseBoundedPlan(source);
        if (!Check(parsed && parsed->Id.Text() == "demo.plan" && parsed->Sites.size() == 2 &&
                       parsed->Sites[0].Definition == 1 && parsed->Sites[1].Definition == 1 &&
                       parsed->Sites[0].Node == 0 && parsed->Sites[1].Node == 0 &&
                       parsed->Definitions[1].Nodes[0].Offer->Route == host::EBoundedRoute::Native,
                   "Ordered reusable bounded leaf expansion"))
            return false;

        const std::string association =
            R"({"semantic":"sample.input","semantic_version":"1.0.0","representation":"ue.boundary.bytes","representation_version":"1.0.0"})";
        const std::string adapter =
            R"({"name":"main","kind":"sequence","nodes":[{"name":"one","adapter":{"id":"demo.identity","version":"1.0.0","source":)" +
            association + R"(,"target":)" + association +
            R"(,"preservation":"lossless"},"inputs":{"input":{"input":"input"}}}],)"
            R"("outputs":{"output":{"node":"one","output":"output"}}})";
        const auto conversion = host::ParseBoundedPlan(prefix + adapter + "]}");
        if (!Check(conversion && conversion->Sites.size() == 1 &&
                       conversion->Definitions[0].Nodes[0].Adapter->Source.Semantic ==
                           "sample.input",
                   "Explicit adapter with owned endpoints"))
            return false;
        const auto cycle = replace(first, R"("definition":"leaf")", R"("definition":"main")");
        const auto bypass =
            replace(first, R"("node":"one","output":"output")", R"("input":"input")");
        const auto missing = replace(first, R"("definition":"leaf")", R"("definition":"absent")");
        const auto lossy = replace(adapter, "lossless", "lossy");
        if (!Check(!host::ParseBoundedPlan(prefix + cycle + "," + leaf + "]}") &&
                       !host::ParseBoundedPlan(prefix + bypass + "," + leaf + "]}") &&
                       !host::ParseBoundedPlan(prefix + missing + "," + leaf + "]}") &&
                       !host::ParseBoundedPlan(prefix + adapter + "," + leaf + "]}") &&
                       !host::ParseBoundedPlan(prefix + lossy + "]}") &&
                       !host::ParseBoundedPlan(replace(source, R"("schema":2)", R"("schema":1)")) &&
                       !host::ParseCompositionPlan(source),
                   "Cycles, unused definitions, skipped edges, loss and mixed schemas refused"))
            return false;

        std::string many = R"({"name":"main","kind":"sequence","nodes":[)";
        for (std::size_t index = 0; index < 65; ++index)
        {
            const auto name = "n" + std::to_string(index);
            if (index)
                many += ",";
            many += R"({"name":")" + name + R"(","definition":"leaf","inputs":{"input":)";
            many += index ? R"({"node":"n)" + std::to_string(index - 1) + R"(","output":"output"})"
                          : R"({"input":"input"})";
            many += "}}";
        }
        many += R"(],"outputs":{"output":{"node":"n64","output":"output"}}})";
        return Check(!host::ParseBoundedPlan(prefix + many + "," + leaf + "]}"),
                     "Expanded leaf ceiling refuses repeated definitions");
    }

    bool RequestTests()
    {
        const std::string source =
            R"({"schema":1,"contribution":{"id":"demo.scalar","version":"1.0.0"},)"
            R"("contract":{"version":"4294967295.0.1","id":"demo.contract"},)"
            R"("inputs":{"input":{"value":"18446744073709551615","type":"uint64"}},"timeout_ms":1})";
        const auto replace = [&](std::string_view from, std::string_view to)
        {
            auto bytes = source;
            bytes.replace(bytes.find(from), from.size(), to);
            return bytes;
        };
        const auto exact = host::ParseRequest(source);
        if (!Check(exact && exact->Contribution.Text() == "demo.scalar" &&
                       exact->Contract.Text() == "demo.contract" &&
                       exact->ContractVersion.Major == UINT32_MAX && exact->Input == UINT64_MAX &&
                       exact->TimeoutMs == 1,
                   "Exact request fields"))
            return false;
        const auto validId = std::string{"a."} + std::string(125, 'b');
        const auto valid = replace("demo.scalar", validId);
        auto padded = source;
        padded.resize(host::MaximumDocumentBytes - 1, ' ');
        if (!Check(host::ParseRequest(valid) && host::ParseRequest(padded) &&
                       host::ParseRequest(padded + " ") && !host::ParseRequest(padded + "  ") &&
                       !host::ParseRequest(replace("demo.scalar", validId + "b")) &&
                       host::ParseRequest(replace("18446744073709551615", "0")) &&
                       host::ParseRequest(replace("timeout_ms\":1", "timeout_ms\":60000")),
                   "Request limits"))
            return false;
        for (const auto& pair :
             std::initializer_list<std::pair<std::string_view, std::string_view>>{
                 {"1.0.0", "1.0"},
                 {"1.0.0", "1.00.0"},
                 {"1.0.0", "+1.0.0"},
                 {"1.0.0", "1.0.0."},
                 {"1.0.0", "1.0.0-beta"},
                 {"4294967295", "4294967296"},
                 {"demo.scalar", "demo..scalar"},
                 {"demo.contract", "demo.Upper"},
                 {"demo.scalar", "a.\\u0000"},
                 {"demo.scalar", "\xC0\x80"},
                 {"uint64", "int64"},
                 {"uint64", "uint64 "},
                 {"18446744073709551615", "18446744073709551616"},
                 {"18446744073709551615", " 42"},
                 {"18446744073709551615", "01"},
                 {"18446744073709551615", "-1"},
                 {"18446744073709551615", "1e2"},
                 {R"("18446744073709551615")", "42"},
                 {R"("type":"uint64")", R"("other":"uint64")"},
                 {R"("value":)", R"("val\u0075e":"1","value":)"},
                 {R"("id":"demo.scalar")", R"("id":"demo.scalar","id":"demo.other")"},
                 {R"("schema":1,)", ""},
                 {R"("contract":)", R"("grant":true,"contract":)"},
                 {R"("inputs":)", R"("inputs":{},"inputs":)"},
                 {R"("input":)", R"("input":[],"x":)"},
                 {R"("timeout_ms":1)", R"("timeout_ms":0)"},
                 {R"("timeout_ms":1)", R"("timeout_ms":60001)"},
                 {R"("timeout_ms":1)", R"("timeout_ms":1.0)"},
                 {R"("timeout_ms":1)", R"("timeout_ms":1e0)"},
                 {R"(,"timeout_ms":1)", ""}})
        {
            if (!Check(!host::ParseRequest(replace(pair.first, pair.second)), "Invalid request"))
                return false;
        }
        return Check(!host::ParseRequest(source + '\0') && !host::ParseRequest(source + "{}") &&
                         !host::ParseRequest("\xEF\xBB\xBF" + source) &&
                         !host::ParseConfiguration(source),
                     "Strict request framing");
    }

    bool CompositionRequestTests()
    {
        const std::string source =
            R"({"schema":1,"plan":{"id":"demo.plan","version":"4294967295.0.1"},)"
            R"("inputs":{"input":{"type":"uint64","value":"18446744073709551615"}},"timeout_ms":1})";
        const auto replace = [&](std::string_view from, std::string_view to)
        {
            auto bytes = source;
            bytes.replace(bytes.find(from), from.size(), to);
            return bytes;
        };
        const auto exact = host::ParseCompositionRequest(source);
        const auto reordered = host::ParseCompositionRequest(
            R"({"timeout_ms":60000,"inputs":{"input":{"value":"0","type":"uint64"}},)"
            R"("plan":{"version":"0.0.0","id":"demo.plan"},"schema":1})");
        if (!Check(exact && exact->Plan.Text() == "demo.plan" &&
                       exact->PlanVersion.Major == UINT32_MAX && exact->PlanVersion.Minor == 0 &&
                       exact->PlanVersion.Patch == 1 && exact->Input == UINT64_MAX &&
                       exact->TimeoutMs == 1 && reordered && reordered->Input == 0 &&
                       reordered->TimeoutMs == 60000 && reordered->PlanVersion.Major == 0 &&
                       !host::ParseRequest(source) && !host::ParseConfiguration(source),
                   "Exact and distinct composition request"))
            return false;

        const auto maxId = std::string{"a."} + std::string(125, 'b');
        auto padded = source;
        padded.resize(host::MaximumDocumentBytes, ' ');
        if (!Check(host::ParseCompositionRequest(replace("demo.plan", maxId)) &&
                       !host::ParseCompositionRequest(replace("demo.plan", maxId + "b")) &&
                       host::ParseCompositionRequest(padded) &&
                       !host::ParseCompositionRequest(padded + " "),
                   "Composition request bounds"))
            return false;

        for (const auto& pair :
             std::initializer_list<std::pair<std::string_view, std::string_view>>{
                 {"demo.plan", "demo..plan"},
                 {"demo.plan", "demo.Plan"},
                 {"4294967295.0.1", "4294967296.0.1"},
                 {"4294967295.0.1", "1.00.0"},
                 {"4294967295.0.1", "1.0.0.0"},
                 {"18446744073709551615", "18446744073709551616"},
                 {"18446744073709551615", "01"},
                 {"18446744073709551615", "-1"},
                 {"uint64", "int64"},
                 {R"("value":"18446744073709551615")", R"("value":42)"},
                 {R"("plan":)", R"("contribution":)"},
                 {R"("plan":)", R"("grant":true,"plan":)"},
                 {R"("id":"demo.plan")", R"("id":"demo.plan","i\u0064":"demo.other")"},
                 {R"("schema":1,)", ""},
                 {R"(,"version":"4294967295.0.1")", ""},
                 {R"("timeout_ms":1)", R"("timeout_ms":0)"},
                 {R"("timeout_ms":1)", R"("timeout_ms":60001)"},
                 {R"("timeout_ms":1)", R"("timeout_ms":1.0)"},
                 {R"("timeout_ms":1)", R"("timeout_ms":1e0)"}})
        {
            if (!Check(!host::ParseCompositionRequest(replace(pair.first, pair.second)),
                       "Invalid composition request"))
                return false;
        }
        return Check(!host::ParseCompositionRequest(source + '\0') &&
                         !host::ParseCompositionRequest(source + "{}") &&
                         !host::ParseCompositionRequest("\xEF\xBB\xBF" + source),
                     "Strict composition request framing");
    }

    bool CompositionPlanTests()
    {
        const std::string sequence =
            R"({"name":"increment","kind":"sequence","nodes":[{"name":"step",)"
            R"("contribution":{"id":"demo.scalar","version":"1.0.0"},)"
            R"("contract":{"id":"demo.contract","version":"1.0.0"},)"
            R"("inputs":{"input":{"input":"input"}}}],)"
            R"("outputs":{"output":{"node":"step","output":"output"}}})";
        const std::string repetition =
            R"({"name":"repeat","kind":"repetition",)"
            R"("predicate":{"input":"input","op":"less_than",)"
            R"("constant":{"type":"uint64","value":"42"}},"max_iterations":2,)"
            R"("body":{"definition":"increment","inputs":{"input":"input"},)"
            R"("outputs":{"input":"output"}},)"
            R"("finalizer":{"definition":"increment","inputs":{"input":"input"},)"
            R"("outputs":{"output":"output"}}})";
        const std::string graph = R"({"name":"entry","kind":"graph","nodes":[{"name":"first",)"
                                  R"("definition":"repeat","inputs":{"input":{"input":"input"}}},)"
                                  R"({"name":"second","definition":"increment",)"
                                  R"("inputs":{"input":{"node":"first","output":"output"}}}],)"
                                  R"("outputs":{"output":{"node":"second","output":"output"}}})";
        const std::string prefix = R"({"schema":1,"plan":{"id":"demo.plan","version":"1.0.0"},)"
                                   R"("entry":"entry","definitions":[)";
        const std::string source = prefix + sequence + "," + repetition + "," + graph + "]}";
        const auto replace = [&](std::string_view from, std::string_view to)
        {
            auto bytes = source;
            bytes.replace(bytes.find(from), from.size(), to);
            return bytes;
        };
        const auto exact = host::ParseCompositionPlan(source);
        if (!Check(exact && exact->Id.Text() == "demo.plan" && exact->Entry == "entry" &&
                       exact->Definitions.size() == 3 && exact->Definitions[0].Nodes[0].Offer &&
                       exact->Definitions[0].Nodes[0].Offer->Contribution.Text() == "demo.scalar" &&
                       exact->Definitions[1].Kind == host::EPlanKind::Repetition &&
                       exact->Definitions[1].Predicate.Constant == 42 &&
                       exact->Definitions[1].MaxIterations == 2 &&
                       exact->Definitions[2].Nodes[1].Input.Node == "first",
                   "Owned plan and reusable explicit graph"))
            return false;
        const std::string conditional =
            R"({"name":"repeat","kind":"conditional",)"
            R"("predicate":{"input":"input","op":"equal",)"
            R"("constant":{"type":"uint64","value":"42"}},)"
            R"("when_true":{"definition":"increment","inputs":{"input":"input"},)"
            R"("outputs":{"output":"output"}},)"
            R"("when_false":{"definition":"increment","inputs":{"input":"input"},)"
            R"("outputs":{"output":"output"}}})";
        auto padded = source;
        padded.resize(host::MaximumPlanBytes, ' ');
        if (!Check(host::ParseCompositionPlan(prefix + sequence + "," + conditional + "," + graph +
                                              "]}") &&
                       host::ParseCompositionPlan(
                           replace("max_iterations\":2", "max_iterations\":0")) &&
                       host::ParseCompositionPlan(padded) &&
                       !host::ParseCompositionPlan(padded + " ") &&
                       !host::ParseCompositionRequest(source) && !host::ParseRequest(source),
                   "Conditional, zero iteration, size and distinct root"))
            return false;
        for (const auto& pair :
             std::initializer_list<std::pair<std::string_view, std::string_view>>{
                 {"demo.plan", "demo..plan"},
                 {"demo.scalar", "demo.Scalar"},
                 {"1.0.0", "1.00.0"},
                 {R"("value":"42")", R"("value":"18446744073709551616")"},
                 {R"("value":"42")", R"("value":"042")"},
                 {R"("max_iterations":2)", R"("max_iterations":65)"},
                 {R"("max_iterations":2)", R"("max_iterations":2.0)"},
                 {R"("kind":"sequence")", R"("kind":"unknown")"},
                 {R"("node":"step")", R"("node":"missing")"},
                 {R"({"node":"step","output":"output"})", R"({"input":"input"})"},
                 {R"("definition":"repeat")", R"("definition":"entry")"},
                 {R"("definition":"repeat")", R"("definition":"missing")"},
                 {R"("entry":"entry")", R"("entry":"increment")"},
                 {R"("name":"second")", R"("name":"first")"},
                 {R"("node":"first")", R"("node":"second")"},
                 {R"("outputs":{"input":"output"})", R"("outputs":{"output":"output"})"},
                 {R"("id":"demo.plan")", R"("id":"demo.plan","i\u0064":"demo.other")"},
                 {R"("schema":1)", R"("schema":1,"grant":true)"}})
            if (!Check(!host::ParseCompositionPlan(replace(pair.first, pair.second)),
                       "Reject invalid plan structure or lexical input"))
                return false;
        // Repeated use charges the expanded occurrences, not only definitions.
        auto manyNodes = sequence;
        const auto leafBegin = manyNodes.find(R"([{"name":"step")") + 1;
        const auto leafEnd = manyNodes.find("}],") + 1;
        const auto leaf = manyNodes.substr(leafBegin, leafEnd - leafBegin);
        for (std::size_t index = 0; index < 8; ++index)
        {
            auto additional = leaf;
            additional.replace(additional.find("step"), 4, "step" + std::to_string(index));
            manyNodes.insert(manyNodes.find("}],") + 1, "," + additional);
        }
        auto expanded = prefix + manyNodes + "," + repetition + "," + graph + "]}";
        expanded.replace(expanded.find(R"("max_iterations":2)"),
                         std::string_view{R"("max_iterations":2)"}.size(),
                         R"("max_iterations":64)");
        const auto overBudget = host::ParseCompositionPlan(expanded);
        if (!Check(!overBudget && overBudget.error() == std::errc::value_too_large,
                   "Conservative repeated expansion budget"))
            return false;
        return Check(!host::ParseCompositionPlan(source + '\0') &&
                         !host::ParseCompositionPlan(source + "{}") &&
                         !host::ParseCompositionPlan("\xEF\xBB\xBF" + source),
                     "Strict plan framing");
    }

    bool ConfigurationTests()
    {
        const auto defaults = host::ParseConfiguration(R"({"schema":1})");
        const auto minimum =
            host::ParseConfiguration(R"({"schema":1,"limits":{"max_contributions":1}})");
        const auto maximum =
            host::ParseConfiguration(R"({"limits":{"max_contributions":1024},"schema":1})");

        if (!Check(defaults && defaults->MaxContributions() == 64 && minimum &&
                       minimum->MaxContributions() == 1 && maximum &&
                       maximum->MaxContributions() == 1024,
                   "Configuration defaults, order and limits"))
        {
            return false;
        }

        for (const std::string_view invalid :
             {"",
              "null",
              "[]",
              "{}",
              R"({"schema":2})",
              R"({"schema":1.0})",
              R"({"schema":1e0})",
              R"({"schema":true})",
              R"({"schema":1,"schema":1})",
              R"({"schema":1,"sch\u0065ma":1})",
              R"({"schema":1,"authority":true})",
              R"({"schema":1,"limits":null})",
              R"({"schema":1,"limits":{"max_contributions":0}})",
              R"({"schema":1,"limits":{"max_contributions":1025}})",
              R"({"schema":1,"limits":{"max_contributions":-1}})",
              R"({"schema":1,"limits":{"max_contributions":1.0}})",
              R"({"schema":1,"limits":{"max_contributions":18446744073709551616}})",
              R"({"schema":1,"limits":{"max_contributions":1,"max_contributions":2}})",
              R"({"schema":1,"limits":{"unknown":[]}})",
              R"({"schema":1,"limits":{"unknown":{"a":{"b":{"c":1}}}}})",
              R"({"schema":1,})",
              R"({"schema":1/* comment */})",
              R"({"sch\uD800ema":1})",
              R"({"sch\u0000ema":1})",
              R"({"schema":1} {})",
              "\xEF\xBB\xBF{\"schema\":1}",
              "{\"schema\":1,\"\xFF\":0}"})
        {
            if (!Check(!host::ParseConfiguration(invalid), "Invalid configuration refused"))
            {
                return false;
            }
        }

        std::string padded = R"({"schema":1})";
        padded.resize(host::MaximumDocumentBytes - 1, ' ');
        if (!Check(static_cast<bool>(host::ParseConfiguration(padded)), "Below byte limit"))
        {
            return false;
        }

        padded.push_back(' ');
        if (!Check(static_cast<bool>(host::ParseConfiguration(padded)), "Exact byte limit"))
        {
            return false;
        }

        padded.push_back(' ');
        std::string nul = R"({"schema":1})";
        nul.push_back('\0');
        nul += "{}";
        return Check(!host::ParseConfiguration(padded) && !host::ParseConfiguration(nul),
                     "Oversized and NUL-containing documents refused");
    }

    bool FileTests(const std::filesystem::path& directory)
    {
        std::filesystem::create_directories(directory);
        const auto valid = directory / "valid.json";
        const auto oversized = directory / "oversized.json";
        {
            std::ofstream out(valid, std::ios::binary);
            out << R"({"schema":1,"limits":{"max_contributions":7}})";
            if (!out)
            {
                return false;
            }
        }
        {
            std::ofstream out(oversized, std::ios::binary);
            out << std::string(host::MaximumDocumentBytes + 1, ' ');
            if (!out)
            {
                return false;
            }
        }

        const auto plan = host::ReadDocument(oversized, host::MaximumPlanBytes);
        if (!Check(plan && plan->size() == host::MaximumDocumentBytes + 1 &&
                       !host::ReadDocument(valid, host::MaximumPlanBytes + 1) &&
                       !host::ReadDocument(valid, host::MaximumDocumentBytes + 1),
                   "Only the plan reader accepts the larger document budget"))
            return false;

        const auto loaded = host::ReadConfiguration(valid);
        return Check(loaded && loaded->MaxContributions() == 7 &&
                         !host::ReadConfiguration(oversized) &&
                         !host::ReadConfiguration(directory) &&
                         !host::ReadConfiguration(directory / "missing.json") &&
                         !host::ReadConfiguration({}),
                     "Regular file only, bounded input and absent path");
    }

    struct SProbe
    {
        host::Environment* Owner;
        bool Deny = false;
        bool Revoke = false;
        bool Throw = false;
        unsigned int Observations = 0;
        unsigned int Admissions = 0;
        unsigned int Calls = 0;
        unsigned int Effects = 0;
        bool ReentryDenied = false;
    };

    struct STarget
    {
        SProbe* Probe;
    };

    struct SState
    {
        SProbe* Probe;
        const authority::ProtectedOperation* Operation;
    };

    ue::TResult<void> Observe(const STarget& target)
    {
        ++target.Probe->Observations;
        return {};
    }

    ue::TResult<void> Effect(STarget& target, const int& request, int& response)
    {
        ++target.Probe->Effects;
        response = request;
        return {};
    }

    ue::TResult<void> Admit(const contributions::ContributionBinding&,
                            const invocation::ProtectedInvocationEndpoint& endpoint,
                            contract::ArgumentSequenceView, authority::AuthorityScopeView scope,
                            contract::SArgumentValidationPolicy)
    {
        auto& probe = *endpoint.State().TryGet<SState>()->Probe;
        ++probe.Admissions;
        if (probe.Deny || scope.size() != 1)
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        const auto restrictions = scope.front().get().Restrictions();
        if (!restrictions || restrictions->DelegationDepth != 0 || !restrictions->ExpiresAt)
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        return {};
    }

    ue::TResult<void> Business(information::ValueView value, contract::ArgumentSequenceView,
                               invocation::ProtectedEffectAccess& access,
                               invocation::InvocationOutputWriter&)
    {
        const auto& state = *value.TryGet<SState>();
        auto& probe = *state.Probe;
        ++probe.Calls;
        probe.ReentryDenied = !probe.Owner->Stop();
        if (probe.Throw)
        {
            throw std::runtime_error("test callback failure");
        }

        if (probe.Revoke && !probe.Owner->RevokeActiveAuthority())
        {
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        }

        const int request = 4;
        int response = 0;
        const auto performed =
            access.Perform(*state.Operation, information::ValueView::Borrow(request),
                           information::MutableValueView::Borrow(response));
        if (!performed)
        {
            return performed;
        }

        if (response != request)
        {
            return std::unexpected(std::make_error_code(std::errc::io_error));
        }

        return {};
    }

    bool EnvironmentTests()
    {
        host::Environment env;
        if (!Check(env.State() == host::EEnvironmentState::Created &&
                       !env.CheckContributionCapacity(0) && !env.Stop() && env.Start() &&
                       !env.Start() && env.CheckContributionCapacity(64) &&
                       !env.CheckContributionCapacity(65) &&
                       !env.CheckContributionCapacity(std::numeric_limits<std::size_t>::max()),
                   "Lifecycle and capacity gates"))
        {
            return false;
        }

        const auto restricted =
            host::ParseConfiguration(R"({"schema":1,"limits":{"max_contributions":1}})");
        if (!restricted)
        {
            return false;
        }

        host::Environment independent(*restricted);
        if (!Check(independent.Start() && independent.CheckContributionCapacity(1) &&
                       !independent.CheckContributionCapacity(2) && independent.Stop() &&
                       env.State() == host::EEnvironmentState::Running,
                   "Independent environments and configuration"))
        {
            return false;
        }

        SProbe probe{&env};
        const auto signature =
            contract::ContractSignature::Create(
                contract::ContractDescriptor::Create(
                    information::ContractId::Parse("test.host.invoke").value(), {1, 0, 0})
                    .value(),
                {}, {})
                .value();
        const auto declarations =
            contract::ContractDeclarations::Create(
                signature.Descriptor(),
                {contract::ContractProperty::Create(
                     information::ContractPropertyId::Parse("test.effect").value(),
                     contract::EContractPropertyKind::Effect,
                     contract::EPropertyRequirement::Descriptive)
                     .value(),
                 contract::ContractProperty::Create(
                     information::ContractPropertyId::Parse("test.authority").value(),
                     contract::EContractPropertyKind::AuthorityRequirement,
                     contract::EPropertyRequirement::Descriptive)
                     .value()},
                {.Effects = contract::EDeclarationCoverage::Complete,
                 .Authority = contract::EDeclarationCoverage::Complete})
                .value();
        const auto view =
            contract::ContractView::Create(signature, {.Declarations = std::cref(declarations)})
                .value();
        const auto descriptor =
            contributions::ContributionDescriptor::Create(
                information::ContributionId::Parse("test.host.native").value(), {1, 0, 0},
                information::ContributionKindId::Parse("test.native").value())
                .value();
        const auto contribution = contributions::ContributionView::Create(descriptor, view).value();
        const auto binding = contributions::ContributionBinding::Create(view, contribution).value();
        auto operation = authority::ProtectedOperation::Create<STarget, int, int, Observe, Effect>(
                             declarations, declarations.Properties()[0],
                             information::Value::Make<STarget>(&probe))
                             .value();
        auto foreign = authority::ProtectedOperation::Create<STarget, int, int, Observe, Effect>(
                           declarations, declarations.Properties()[0],
                           information::Value::Make<STarget>(&probe))
                           .value();
        const auto& requirement = declarations.Properties()[1];
        const std::array requirements{std::cref(requirement)};
        const std::array mappings{authority::SEffectBinding{operation, requirements}};
        const auto effects = authority::EffectBindings::Create(contribution, mappings).value();
        const SState state{&probe, &operation};
        const auto endpoint = invocation::ProtectedInvocationEndpoint::Create(
                                  effects, Business, information::ValueView::Borrow(state))
                                  .value();
        const auto until = std::chrono::steady_clock::now() + std::chrono::minutes(1);
        const host::SApprovedEffect approved{operation, requirement, until};
        const auto copiedRequirement = requirement;
        const invocation::SProtectedInvocationPolicy policy{.Admit = Admit};
        const auto initialObservations = probe.Observations;

        if (!Check(
                !env.Invoke(binding, endpoint, {}, std::nullopt, policy) &&
                    !env.Invoke(binding, endpoint, {}, approved) &&
                    !env.Invoke(binding, endpoint, {},
                                host::SApprovedEffect{foreign, requirement, until}, policy) &&
                    !env.Invoke(binding, endpoint, {},
                                host::SApprovedEffect{operation, copiedRequirement, until},
                                policy) &&
                    !env.Invoke(binding, endpoint, {},
                                host::SApprovedEffect{operation, requirement,
                                                      std::chrono::steady_clock::time_point::min()},
                                policy) &&
                    probe.Observations == initialObservations && probe.Admissions == 0 &&
                    probe.Calls == 0 && probe.Effects == 0,
                "Exact host approval and independent admission required"))
        {
            return false;
        }

        probe.Deny = true;
        if (!Check(!env.Invoke(binding, endpoint, {}, approved, policy) && probe.Admissions == 1 &&
                       probe.Calls == 0 && probe.Effects == 0,
                   "Denied admission prevents business callback and effect"))
        {
            return false;
        }

        probe.Deny = false;
        probe.Revoke = true;
        if (!Check(!env.Invoke(binding, endpoint, {}, approved, policy) && probe.Effects == 0 &&
                       probe.ReentryDenied && env.State() == host::EEnvironmentState::Running &&
                       !env.RevokeActiveAuthority(),
                   "Revocation before effect and cleanup"))
        {
            return false;
        }

        probe.Revoke = false;
        probe.Throw = true;
        bool threw = false;
        try
        {
            static_cast<void>(env.Invoke(binding, endpoint, {}, approved, policy));
        }
        catch (const std::runtime_error&)
        {
            threw = true;
        }

        probe.Throw = false;
        return Check(threw && env.State() == host::EEnvironmentState::Running &&
                         !env.RevokeActiveAuthority() &&
                         env.Invoke(binding, endpoint, {}, approved, policy) &&
                         probe.Effects == 1 && !env.RevokeActiveAuthority() && env.Stop() &&
                         env.State() == host::EEnvironmentState::Stopped && !env.Start() &&
                         !env.Invoke(binding, endpoint, {}, approved, policy),
                     "Exception cleanup, authorized effect and terminal stop");
    }
    struct SForegroundProbe
    {
        std::latch Entered{1};
        std::latch Release{1};
        bool SawCancellation = false;
        bool IgnoreCancellation = false;
    };

    host::EForegroundWork HoldForeground(host::Environment& environment,
                                         const std::atomic_bool& cancelled, void* context)
    {
        auto& probe = *static_cast<SForegroundProbe*>(context);
        const bool running = environment.State() == host::EEnvironmentState::Running;
        probe.Entered.count_down();
        probe.Release.wait();
        probe.SawCancellation = cancelled.load();
        if (!running)
            return host::EForegroundWork::Failed;
        return probe.SawCancellation && !probe.IgnoreCancellation
                   ? host::EForegroundWork::Cancelled
                   : host::EForegroundWork::Completed;
    }

    bool ControlGateTests()
    {
        using namespace host;
        using Clock = std::chrono::steady_clock;
        ForegroundHost owner;
        if (!owner.Start())
            return false;
        const auto end = Clock::now() + std::chrono::seconds{10};
        ControlGate status{owner, EControl::Status, end};
        ControlGate drain{owner, EControl::Drain, end};
        ControlGate stop{owner, EControl::Stop, end};
        ControlGate revoked{owner, EControl::Stop, end};
        ControlGate expired{owner, EControl::Stop, Clock::now()};
        ControlGate denied{owner, EControl::None, end};
        if (!Check(revoked.Allows(EControl::Stop), "Initial permission"))
            return false;
        revoked.Revoke();
        if (!Check(!revoked.Apply(EControl::Stop, 0) && !expired.Apply(EControl::Stop, 0) &&
                       !denied.Apply(EControl::Status, 0) && !status.Apply(EControl::Stop, 0) &&
                       !stop.Apply(EControl::Status, 0) && !drain.Apply(EControl::Drain, 1) &&
                       !status.Apply(static_cast<EControl>(255), 0) &&
                       status.Apply(EControl::Status, 0) == 4,
                   "Denied, expired and withdrawn control cannot change readiness"))
            return false;

        SForegroundProbe probe;
        TForegroundResult result = std::unexpected(EForegroundRefusal::Closed);
        std::jthread worker{[&] { result = owner.Submit(HoldForeground, &probe); }};
        probe.Entered.wait();
        const bool observed =
            status.Apply(EControl::Status, 0) == 5 && !owner.Submit() &&
            drain.Apply(EControl::Drain, 0) == 1 && status.Apply(EControl::Status, 0) == 7 &&
            drain.Apply(EControl::Drain, 0) == 1 && stop.Apply(EControl::Stop, 0) == 1 &&
            status.Apply(EControl::Status, 0) == 9 && !owner.WaitUntil(Clock::now());
        probe.Release.count_down();
        worker.join();
        return Check(observed && result == EForegroundWork::Cancelled && probe.SawCancellation &&
                         status.Apply(EControl::Status, 0) == 10 && !owner.Submit(),
                     "Independent control while busy, escalation, observation and cleanup");
    }

    bool ForegroundRaceTests()
    {
        using namespace host;
        ForegroundHost starting;
        SForegroundProbe startup;
        bool started = false;
        std::jthread starter{[&] { started = starting.Start(HoldForeground, &startup); }};
        startup.Entered.wait();
        const auto snapshot = starting.Snapshot();
        const bool closed = !starting.Submit() && !starting.RequestStop() && !starting.Start();
        startup.Release.count_down();
        starter.join();
        if (!Check(snapshot.State == EForegroundState::Starting && closed && started &&
                       starting.RequestDrain(),
                   "Readiness follows startup and competing control is refused"))
            return false;

        const auto countWork = [](Environment&, const std::atomic_bool&, void* context)
        {
            ++*static_cast<int*>(context);
            return EForegroundWork::Completed;
        };
        for (const bool stop : {false, true})
        {
            for (int iteration = 0; iteration < 32; ++iteration)
            {
                ForegroundHost owner;
                if (!Check(owner.Start(), "Race fixture readiness"))
                    return false;
                int calls = 0;
                TForegroundResult result = std::unexpected(EForegroundRefusal::Busy);
                std::latch ready{1};
                std::latch release{1};
                const auto submit = [&]
                {
                    ready.count_down();
                    release.wait();
                    result = owner.Submit(countWork, &calls);
                };
                std::jthread worker{submit};
                ready.wait();
                release.count_down();
                const bool closing = stop ? owner.RequestStop() : owner.RequestDrain();
                worker.join();
                const bool refused = !result && result.error() == EForegroundRefusal::Closed;
                const bool completed = result == EForegroundWork::Completed;
                const bool cancelled = stop && result == EForegroundWork::Cancelled;
                const bool accounted =
                    (completed && calls == 1) || ((refused || cancelled) && calls == 0);
                if (!Check(closing && accounted && !owner.Snapshot().Active &&
                               owner.Snapshot().State == EForegroundState::Stopped,
                           "Competing close and submit account for work exactly once"))
                    return false;
            }
        }
        return true;
    }

    bool ForegroundTests()
    {
        using namespace host;
        const auto fail = [](Environment&, const std::atomic_bool&, void*) -> EForegroundWork
        { throw std::runtime_error("controlled foreground failure"); };
        ForegroundHost failed;
        if (!Check(!failed.Start(fail) && failed.Snapshot().State == EForegroundState::Failed &&
                       !failed.Start() && !failed.Submit() && !failed.RequestStop(),
                   "Startup failure rolls back before terminal publication"))
            return false;

        for (const bool stop : {false, true})
        {
            ForegroundHost owner;
            if (!Check(!owner.Submit() && !owner.RequestDrain() && owner.Start() && !owner.Start(),
                       "Explicit one-time readiness"))
                return false;
            for (int index = 0; index < 64; ++index)
                if (!Check(owner.Submit() == EForegroundWork::Completed, "Fresh repeated assembly"))
                    return false;
            if (!Check(owner.Submit(fail) == EForegroundWork::Failed &&
                           owner.Submit() == EForegroundWork::Completed,
                       "Failure releases admission"))
                return false;

            SForegroundProbe probe;
            TForegroundResult result = std::unexpected(EForegroundRefusal::Closed);
            std::jthread worker{[&] { result = owner.Submit(HoldForeground, &probe); }};
            probe.Entered.wait();
            const auto occupied = owner.Snapshot();
            // Keep the accepted operation at its barrier throughout the burst.
            int busy = 0;
            for (int attempt = 0; attempt < 1024; ++attempt)
            {
                const auto excess = owner.Submit();
                if (!excess && excess.error() == EForegroundRefusal::Busy)
                    ++busy;
            }
            const bool drained = owner.RequestDrain();
            const bool stopped = !stop || owner.RequestStop();
            const auto pending = owner.Snapshot();
            const bool expired = !owner.WaitUntil(std::chrono::steady_clock::now());
            const auto refused = owner.Submit();
            probe.Release.count_down();
            worker.join();

            if (!Check(occupied.State == EForegroundState::Ready && occupied.Active &&
                           busy == 1024 && drained && stopped && pending.Active &&
                           pending.State ==
                               (stop ? EForegroundState::Stopping : EForegroundState::Draining) &&
                           expired && !refused && refused.error() == EForegroundRefusal::Closed &&
                           probe.SawCancellation == stop &&
                           result ==
                               (stop ? EForegroundWork::Cancelled : EForegroundWork::Completed) &&
                           owner.WaitUntil(std::chrono::steady_clock::now()) &&
                           owner.Snapshot().State == EForegroundState::Stopped &&
                           !owner.Snapshot().Active && owner.RequestDrain() &&
                           owner.RequestStop() && !owner.Start(),
                       "Saturation, close admission, pending observer and confirmed cleanup"))
                return false;
        }
        // A stop request cannot relabel a confirmed result from a callback that
        // does not cooperate. An independent observer waits for actual cleanup.
        ForegroundHost owner;
        if (!Check(owner.Start(), "Independent foreground run"))
            return false;
        SForegroundProbe probe;
        probe.IgnoreCancellation = true;
        TForegroundResult result = std::unexpected(EForegroundRefusal::Closed);
        std::jthread worker{[&] { result = owner.Submit(HoldForeground, &probe); }};
        probe.Entered.wait();
        const bool stopped = owner.RequestStop();
        bool observed = false;
        std::jthread observer{[&]
                              {
                                  observed = owner.WaitUntil(std::chrono::steady_clock::now() +
                                                             std::chrono::seconds{5});
                              }};
        probe.Release.count_down();
        worker.join();
        observer.join();
        if (!Check(stopped && observed && probe.SawCancellation &&
                       result == EForegroundWork::Completed &&
                       owner.Snapshot().State == EForegroundState::Stopped,
                   "Cancellation is not proof of failure or termination"))
            return false;

        ForegroundHost idle;
        if (!Check(idle.Start(), "Idle foreground run"))
            return false;
        const auto reenter = [](Environment&, const std::atomic_bool&, void* context)
        {
            auto& current = *static_cast<ForegroundHost*>(context);
            const auto inner = current.Submit();
            return !inner && inner.error() == EForegroundRefusal::Busy ? EForegroundWork::Completed
                                                                       : EForegroundWork::Failed;
        };
        if (!Check(idle.Submit(reenter, &idle) == EForegroundWork::Completed,
                   "Reentrant submission is refused without deadlock"))
            return false;
        return Check(idle.RequestStop() && idle.WaitUntil(std::chrono::steady_clock::now()) &&
                         !idle.Submit(),
                     "Idle stop is terminal without accepted work");
    }
    struct SServiceProbe
    {
        std::array<host::EServiceState, 5> States{};
        std::size_t Count = 0;
        int Waits = 0;
        bool Allowed = true;
        bool Stop = true;
        std::optional<host::EServiceState> Reject;
    };

    bool ServiceTests()
    {
        using host::EServiceState;
        const auto authorize = [](void* context) noexcept
        { return static_cast<SServiceProbe*>(context)->Allowed; };
        const auto report = [](void* context, EServiceState state) noexcept
        {
            auto& probe = *static_cast<SServiceProbe*>(context);
            if (probe.Count == probe.States.size())
                return false;
            probe.States[probe.Count++] = state;
            return probe.Reject != state;
        };
        const auto wait = [](void* context) noexcept
        {
            auto& probe = *static_cast<SServiceProbe*>(context);
            ++probe.Waits;
            return probe.Stop;
        };
        const auto run =
            [&](SServiceProbe& probe, const std::filesystem::path::value_type* config = nullptr)
        { return host::RunServiceLifecycle(config, {&probe, authorize, report, wait}); };
        const auto matches = [](const SServiceProbe& probe, auto expected)
        { return std::ranges::equal(std::span{probe.States}.first(probe.Count), expected); };

        for (int i = 0; i < 2; ++i)
        {
            SServiceProbe probe;
            if (!Check(
                    run(probe) && probe.Waits == 1 &&
                        matches(probe, std::array{EServiceState::Starting, EServiceState::Ready,
                                                  EServiceState::Stopping, EServiceState::Stopped}),
                    "Fresh supervised readiness and terminal stop"))
                return false;
        }
        SServiceProbe denied;
        denied.Allowed = false;
        SServiceProbe invalid;
        const std::filesystem::path empty;
        const auto refused = std::array{EServiceState::Starting, EServiceState::Failed};
        if (!Check(!run(denied) && denied.Waits == 0 && matches(denied, refused) &&
                       !run(invalid, empty.c_str()) && invalid.Waits == 0 &&
                       matches(invalid, refused),
                   "Identity and configuration refusal before readiness"))
            return false;
        const auto failed = std::array{EServiceState::Starting, EServiceState::Ready,
                                       EServiceState::Stopping, EServiceState::Failed};
        SServiceProbe notification;
        notification.Reject = EServiceState::Ready;
        SServiceProbe observer;
        observer.Stop = false;
        return Check(!run(notification) && notification.Waits == 0 &&
                         matches(notification, failed) && !run(observer) && observer.Waits == 1 &&
                         matches(observer, failed) && !host::RunServiceLifecycle(nullptr, {}),
                     "Readiness and wait failures do not publish successful termination");
    }
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        return EXIT_FAILURE;
    }

    return BoundedEncodingTests() && BoundedRequestTests() && BoundedPlanTests() &&
                   RequestTests() && CompositionRequestTests() && CompositionPlanTests() &&
                   ConfigurationTests() && FileTests(argv[1]) && EnvironmentTests() &&
                   ForegroundTests() && ForegroundRaceTests() && ControlGateTests() &&
                   ServiceTests()
               ? EXIT_SUCCESS
               : EXIT_FAILURE;
}
