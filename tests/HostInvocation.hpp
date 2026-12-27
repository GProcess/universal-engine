#pragma once

// Test-only clock and operator. Each executable has an isolated deployment.
namespace
{
    host::Clock::time_point TestTime;
    host::Clock::time_point TestNow() noexcept
    {
        return TestTime;
    }

    struct Operator
    {
        host::Environment* Owner = nullptr;
        bool Allowed = true;
        bool WrongRequirement = false;
        bool Expired = false;
        bool Revoke = false;
        bool ExpireOnAdmission = false;
        bool Late = false;
        bool Throw = false;
        std::size_t Effects = 0;
    };

    bool AllowCall(const host::SOffer& offer, std::uint64_t, void* context) noexcept
    {
        auto& control = *static_cast<Operator*>(context);
        if (control.Owner)
        {
            Check(control.Owner->State() == host::EEnvironmentState::Invoking);
            Check(!control.Owner->Stop());
            if (control.Revoke)
                Check(control.Owner->RevokeActiveAuthority());
            if (control.ExpireOnAdmission)
                TestTime = host::Clock::time_point::max();
        }
        return control.Allowed && offer.Kind.Text() == "demo.operation";
    }

    std::optional<host::SApprovedEffect> ApproveCall(const host::SOffer& offer,
                                                     const authority::ProtectedOperation& operation,
                                                     const ContractProperty& requirement,
                                                     void* context) noexcept
    {
        auto& control = *static_cast<Operator*>(context);
        if (offer.Id.Text() != "demo.protected" ||
            operation.Declarations() != offer.Contract.Declarations())
            return {};
        return host::SApprovedEffect{
            std::cref(operation),
            std::cref(control.WrongRequirement ? *operation.Effect() : requirement),
            control.Expired ? host::Clock::time_point::min() : host::Clock::time_point::max()};
    }

    TResult<void> PerformCall(const host::SOffer&, std::uint64_t input, std::uint64_t& output,
                              void* context)
    {
        auto& control = *static_cast<Operator*>(context);
        ++control.Effects;
        if (control.Throw)
            throw std::runtime_error("private diagnostic");
        if (control.Late)
            TestTime = host::Clock::time_point::max();
        output = input * 2;
        return {};
    }

    void InvocationTests(host::SProfile profile, Operator& control,
                         const std::filesystem::path& marker, bool failure)
    {
        using enum host::ECode;
        host::Environment owner;
        Check(owner.Start());
        control.Owner = &owner;
        TestTime = host::Clock::now();
        const host::SDeadline deadline{TestTime + std::chrono::seconds{60}, TestNow};
        auto request = Take(host::ParseRequest(
            R"({"schema":1,"contribution":{"id":"demo.protected","version":"1.0.0"},)"
            R"("contract":{"id":"demo.protected_contract","version":"1.0.0"},)"
            R"("inputs":{"input":{"type":"uint64","value":"41"}},"timeout_ms":60000})"));
        const auto run = [&]()
        {
            const auto outcome = host::InvokeRequest(owner, profile, request, deadline);
            Check(owner.State() == host::EEnvironmentState::Running);
            Check(!owner.RevokeActiveAuthority());
            return outcome;
        };
        if (failure)
        {
            profile.Modules = profile.Modules.last(1);
            const auto failed = run();
            Check(failed.Code == CleanupFailed && failed.Cleanup == host::ECleanup::Unconfirmed &&
                  !failed.Output && failed.ProducerCalled && control.Effects == 1);
            request.Input = 98;
            const auto both = run();
            Check(both.Code == InvocationFailed && both.Cleanup == host::ECleanup::Unconfirmed &&
                  both.ManagedEffect == host::EEffect::Completed && control.Effects == 2);
            Check(owner.Stop());
            return;
        }
        const auto refused = [&](host::ECode expected)
        {
            const auto result = run();
            Check(result.Code == expected && !result.ProducerCalled && !result.Output &&
                  result.ManagedEffect == host::EEffect::None && control.Effects == 0 &&
                  Marker(marker).find('I') == std::string::npos);
        };
        TestTime = deadline.End;
        refused(DeadlineExceeded);
        TestTime = host::Clock::now();
        request.ContractVersion.Major = 2;
        refused(Incompatible);
        request.ContractVersion.Major = 1;
        request.ContributionVersion.Minor = 2;
        refused(NotFound);
        request.ContributionVersion.Minor = 0;
        const auto modules = profile.Modules;
        const std::array duplicates{modules.back(), modules.back()};
        profile.Modules = duplicates;
        refused(Ambiguous);
        profile.Modules = modules;
        profile.Invocation.Admit = nullptr;
        refused(Denied);
        Check(Marker(marker).empty());
        profile.Invocation.Admit = AllowCall;
        control.Allowed = false;
        refused(Denied);
        control.Allowed = true;
        control.Expired = true;
        refused(Denied);
        control.Expired = false;
        control.WrongRequirement = true;
        refused(Denied);
        control.WrongRequirement = false;
        control.Revoke = true;
        refused(Denied);
        control.Revoke = false;
        control.ExpireOnAdmission = true;
        refused(DeadlineExceeded);
        control.ExpireOnAdmission = false;
        TestTime = host::Clock::now();
        request.Input = 0;
        refused(InvalidRequest);
        request.Input = 99;
        const auto ignored = run();
        Check(ignored.Code == InvocationFailed && ignored.ProducerCalled && control.Effects == 0);
        request.Input = 98;
        const auto after = run();
        Check(after.Code == InvocationFailed && !after.Output && after.ProducerCalled &&
              after.ManagedEffect == host::EEffect::Completed && control.Effects == 1);
        request.Input = 41;
        control.Throw = true;
        const auto uncertain = run();
        Check(uncertain.Code == InvocationFailed &&
              uncertain.ManagedEffect == host::EEffect::Unknown && control.Effects == 2);
        control.Throw = false;
        control.Late = true;
        const auto late = run();
        Check(late.Code == DeadlineExceeded && late.DeadlineExpired && !late.Output &&
              late.ProducerCalled && late.ManagedEffect == host::EEffect::Completed &&
              late.Cleanup == host::ECleanup::Complete && control.Effects == 3);
        Check(owner.Stop());
        TestTime = host::Clock::now();
        Check(host::InvokeRequest(owner, profile, request, deadline).Code == Denied);
    }

    int InvokeFixture(host::SProfile& profile, const std::filesystem::path& marker)
    {
        using Path = std::filesystem::path;
        auto file = marker;
        file += ".json";
        std::array args{Path{"fixture"}.native(),   Path{"invoke"}.native(),
                        Path{"--profile"}.native(), Path{"demo.fixture"}.native(),
                        Path{"--request"}.native(), file.native()};
        std::array pointers{args[0].data(), args[1].data(), args[2].data(),
                            args[3].data(), args[4].data(), args[5].data()};
        return host::RunHost(6, pointers.data(), {&profile, 1});
    }
} // namespace
