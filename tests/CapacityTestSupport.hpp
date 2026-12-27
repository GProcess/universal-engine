#pragma once

#include "../app/host/Discovery.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <source_location>
#include <string>
#include <utility>

namespace ue::host::capacity_test
{
    using namespace ue;
    using namespace ue::information;
    using namespace ue::contributions;
    using namespace ue::process;

    template <typename T>
    void Check(const T& condition, std::source_location location = std::source_location::current())
    {
        if (!condition)
        {
            std::cerr << "Representative producer check failed at line " << location.line() << '\n';
            std::abort();
        }
    }

    template <typename T, typename E> T Take(std::expected<T, E> value)
    {
        Check(value);
        return std::move(*value);
    }

    // Only test-created producer paths and explicit test-runner environment are admitted.
    // This is not a production trust or import-closure policy.
    inline SProcessSpecification Specification(const std::filesystem::path& producer)
    {
        SProcessSpecification spec{producer, producer.parent_path(), {}, {}};
#if defined(_WIN32)
        for (const auto* name : {L"SystemRoot", L"PATH", L"ASAN_OPTIONS"})
        {
            const DWORD size = ::GetEnvironmentVariableW(name, nullptr, 0);
            if (!size)
                continue;
            std::wstring value(size, L'\0');
            const DWORD length = ::GetEnvironmentVariableW(name, value.data(), size);
            Check(length > 0 && length < size);
            value.resize(length);
            const int count =
                ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                      static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
            Check(count > 0);
            std::string utf8(static_cast<std::size_t>(count), '\0');
            Check(::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                        static_cast<int>(value.size()), utf8.data(), count, nullptr,
                                        nullptr) == count);
            std::string ascii;
            for (const wchar_t c : std::wstring_view{name})
                ascii += static_cast<char>(c);
            spec.Environment.push_back({std::move(ascii), std::move(utf8)});
        }
#else
        for (const auto* name : {"ASAN_OPTIONS", "UBSAN_OPTIONS", "LSAN_OPTIONS"})
            if (const char* value = std::getenv(name))
                spec.Environment.push_back({name, value});
#endif
        return spec;
    }

    inline bool Match(const SProcessSpecification& actual,
                      const SProcessSpecification& expected) noexcept
    {
        if (actual.Executable != expected.Executable ||
            actual.WorkingDirectory != expected.WorkingDirectory ||
            actual.Arguments != expected.Arguments ||
            actual.Environment.size() != expected.Environment.size())
            return false;
        for (std::size_t index = 0; index < actual.Environment.size(); ++index)
            if (actual.Environment[index].Name != expected.Environment[index].Name ||
                actual.Environment[index].Value != expected.Environment[index].Value)
                return false;
        return true;
    }

    inline bool AdmitProcess(const SProcessSpecification& spec, EProcessAdmissionPhase,
                             void* context) noexcept
    {
        return context && Match(spec, *static_cast<const SProcessSpecification*>(context));
    }

    inline bool AdmitTransfer(const SProcessSpecification& spec,
                              const boundary::LocalEndpoint& endpoint, void* context) noexcept
    {
        return context && endpoint.HasValue() &&
               Match(spec, *static_cast<const SProcessSpecification*>(context));
    }

    struct Gate
    {
        std::uint64_t Child = 0;
        bool AllowInvocation = true;
        bool AllowEffect = false;
    };

    inline bool AdmitSession(const ExternalProcess& child, const ExtensionId& origin,
                             const ContributionDescriptor* contribution,
                             ESessionAdmissionPhase phase, void* context) noexcept
    {
        if (!context || !child.Id() || origin.Text() != "ue.capacity.external")
            return false;
        auto& gate = *static_cast<Gate*>(context);
        if (gate.Child && gate.Child != child.Id())
            return false;
        gate.Child = child.Id();
        if (phase == ESessionAdmissionPhase::Negotiation)
            return !contribution;
        if (!contribution)
            return false;
        const auto id = contribution->Id().Text();
        if (phase == ESessionAdmissionPhase::Effect)
            return gate.AllowEffect && id == "ue.capacity.record";
        return phase == ESessionAdmissionPhase::Invocation && gate.AllowInvocation &&
               (id == "ue.capacity.byte_capacity" || id == "ue.capacity.record");
    }
} // namespace ue::host::capacity_test
