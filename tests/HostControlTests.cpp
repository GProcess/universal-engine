#include "../app/host/LocalControl.hpp"
#include "CapacityTestSupport.hpp"

#include <ue/instance/LocalInstance.hpp>

namespace
{
    using namespace ue;
    using namespace ue::instance;
    using namespace ue::process;
    using namespace ue::host::capacity_test;
    using boundary::LocalEndpoint;
    using Bytes = std::array<std::byte, 2>;

    auto End()
    {
        return execution::MonotonicClock::now() + std::chrono::seconds{10};
    }

    struct Child
    {
        ExternalProcess Process;
        LocalEndpoint Bootstrap;
    };

    Child Launch(const std::filesystem::path& executable, bool server)
    {
        auto spec = Specification(executable);
        spec.Arguments.emplace_back(server ? "local-control" : "local-request");
        const SProcessPolicy policy{AdmitProcess, AdmitProcess, AdmitProcess, &spec};
        auto endpoints = Take(LocalEndpoint::CreatePair());
        auto child = Take(ExternalProcess::LaunchWithEndpoint(
            Take(PreparedProcess::Prepare(spec, policy)), policy, std::move(endpoints[1]),
            {AdmitTransfer, &spec}));
        return {std::move(child), std::move(endpoints[0])};
    }

    void Finish(Child& child, std::uint32_t expected = 0)
    {
        const auto result = Take(child.Process.Wait(End()));
        Check(result && result->Kind == EProcessExitKind::NativeExitCode &&
              result->Value == expected);
        Check(child.Process.Release());
    }

    void Write(Child& child, std::span<const std::byte> data)
    {
        const auto end = End();
        while (!data.empty())
        {
            const auto progress = child.Bootstrap.Write(data, {}, end);
            Check(progress.Stop == execution::ETransferStop::Completed && progress.Transferred);
            data = data.subspan(progress.Transferred);
        }
    }

    template <class T> T Read(Child& child)
    {
        T result{};
        auto data = std::span<std::byte>{result};
        const auto end = End();
        while (!data.empty())
        {
            const auto progress = child.Bootstrap.Read(data, {}, end);
            Check(progress.Stop == execution::ETransferStop::Completed && progress.Transferred);
            data = data.subspan(progress.Transferred);
        }
        return result;
    }

    enum class Fault
    {
        None,
        Key,
        Operation,
        Incarnation,
        Process,
        Revoked,
        LostReceipt
    };

    Publication Trial(Child& hostProcess, const std::filesystem::path& executable,
                      std::byte operation, std::byte grant, Fault fault = Fault::None)
    {
        auto controller = Launch(executable, false);
        Write(hostProcess, Bytes{operation, grant});
        Write(controller,
              Bytes{fault == Fault::Operation ? std::byte{2} : operation, std::byte{0}});
        const auto server = Read<Publication>(hostProcess);
        const auto client = Read<Publication>(controller);
        Check(Take(DecodePublication(server)).Process == hostProcess.Process.Id());
        auto peer = Take(DecodePublication(client));
        Check(peer.Process == controller.Process.Id());
        if (fault == Fault::Incarnation)
            peer.Incarnation.back() ^= std::byte{1};
        if (fault == Fault::Process)
            peer.Process ^= 0x40000000U;
        Write(hostProcess, Take(EncodePublication(peer)));
        Write(controller, server);
        auto key = Take(instance::detail::RandomIdentity());
        Write(hostProcess, key);
        if (fault == Fault::Key)
            key.front() ^= std::byte{1};
        Write(controller, key);
        auto result = Read<Bytes>(hostProcess);
        const bool authenticated =
            grant == operation &&
            (fault == Fault::None || fault == Fault::Revoked || fault == Fault::LostReceipt);
        if (authenticated)
        {
            Check(result == Bytes{std::byte{3}, operation});
            if (fault == Fault::LostReceipt)
                controller.Bootstrap.Close();
            Write(hostProcess, std::array{fault == Fault::Revoked ? std::byte{0} : operation});
            result = Read<Bytes>(hostProcess);
        }
        if (fault == Fault::LostReceipt)
        {
            // The server observed completion. The launcher lost the client
            // receipt and must never infer refusal or replay the operation.
            Check(result == Bytes{std::byte{1}, std::byte{0}});
            Finish(controller, 1);
            return server;
        }
        const auto reply = Read<Bytes>(controller);
        if (authenticated && fault == Fault::None)
        {
            Check(result == Bytes{std::byte{1}, std::byte{0}});
            Check(reply ==
                  Bytes{std::byte{1}, operation == std::byte{1} ? std::byte{4} : std::byte{0}});
        }
        else
            Check(result == Bytes{} && reply == Bytes{});
        Finish(controller);
        return server;
    }
} // namespace

int main(int argc, char** argv)
{
    Check(argc == 2);
    const std::filesystem::path executable{argv[1]};
    constexpr std::byte status{1}, drain{2}, stop{3};
    auto server = Launch(executable, true);
    const auto first = Trial(server, executable, status, status);
    Trial(server, executable, stop, std::byte{0});
    Trial(server, executable, stop, status);
    Trial(server, executable, status, drain);
    Trial(server, executable, drain, stop);
    for (const auto fault :
         {Fault::Key, Fault::Operation, Fault::Incarnation, Fault::Process, Fault::Revoked})
        Trial(server, executable, stop, stop, fault);
    Check(Trial(server, executable, status, status) != first);
    Trial(server, executable, drain, drain);
    Finish(server);
    auto restarted = Launch(executable, true);
    Check(Trial(restarted, executable, status, status) != first);
    const auto old = Take(DecodePublication(first));
    const auto current = Take(NewInstance(old.Logical));
    Check(!Connect(current, old, End()));
    Trial(restarted, executable, stop, stop, Fault::LostReceipt);
    Finish(restarted);
    auto malformed = Launch(executable, true);
    Write(malformed, Bytes{std::byte{4}, stop});
    Finish(malformed, 1);
    auto partial = Launch(executable, false);
    Write(partial, std::array{status});
    partial.Bootstrap.Close();
    Finish(partial, 1);
}
