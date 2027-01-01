#include "../development/src/LinuxToolOperation.hpp"

#if defined(__linux__)
#include <cstdlib>
#include <iostream>

namespace
{
    using namespace ue::development::detail::linux_tool;
    bool Check(bool value, const char* message)
    {
        if (!value)
            std::cerr << "Failed: " << message << '\n';
        return value;
    }
} // namespace

int main()
{
    Descriptor reader;
    Descriptor writer;
    if (!Pipe(reader, writer, true))
        return EXIT_FAILURE;
    std::array<std::byte, 4> bytes{};
    const auto pending = ReadChunk(reader, bytes);
    bool ok =
        Check(pending && pending->State == EReadState::Pending, "empty live pipe remains pending");
    const std::array data{std::byte{1}, std::byte{0}, std::byte{2}};
    if (::write(writer.Get(), data.data(), data.size()) != 3)
        return EXIT_FAILURE;
    const auto actual = ReadChunk(reader, bytes);
    ok &= Check(actual && actual->State == EReadState::Bytes && actual->Size == 3 &&
                    std::equal(data.begin(), data.end(), bytes.begin()),
                "binary chunk read");
    writer.Reset();
    const auto eof = ReadChunk(reader, bytes);
    ok &= Check(eof && eof->State == EReadState::Eof, "EOF reported separately");
    reader.Reset();
    ok &= Check(!ReadChunk(reader, bytes), "invalid reader refused");

    ExecReport empty;
    const auto absent = empty.Finish();
    ok &= Check(absent && !*absent, "no exec report is not success evidence");
    const int error = EACCES;
    const auto encoded = std::as_bytes(std::span{&error, 1});
    ExecReport report;
    ok &= Check(report.Append(encoded.first(1)) && !report.Finish(), "partial report refused");
    ok &= Check(report.Append(encoded.subspan(1)), "remaining report bytes");
    const auto complete = report.Finish();
    ok &= Check(complete && *complete && **complete == EACCES, "native errno preserved");
    ok &= Check(!report.Append(encoded), "extra status bytes refused");
    const int zero = 0;
    ExecReport malformed;
    ok &= Check(malformed.Append(std::as_bytes(std::span{&zero, 1})) && !malformed.Finish(),
                "zero error report refused");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
#endif
