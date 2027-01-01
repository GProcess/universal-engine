#include <ue/toolkit/Diagnostic.hpp>
#include <ue/toolkit/File.hpp>
#include <ue/toolkit/Integrity.hpp>
#include <ue/toolkit/Path.hpp>
#include <ue/toolkit/Text.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace
{
    using namespace ue::toolkit;

    struct SReader
    {
        std::string_view Text;
        std::size_t Offset = 0;
        unsigned Calls = 0;
        bool BadCount = false;
        bool Fail = false;
    };

    ue::TResult<std::size_t> Read(void* context, std::span<std::byte> output) noexcept
    {
        auto& reader = *static_cast<SReader*>(context);
        ++reader.Calls;
        if (reader.Fail)
            return std::unexpected(std::make_error_code(std::errc::permission_denied));
        if (reader.BadCount)
            return output.size() + 1;
        const auto count = std::min(output.size(), reader.Text.size() - reader.Offset);
        for (std::size_t index = 0; index < count; ++index)
            output[index] = static_cast<std::byte>(reader.Text[reader.Offset + index]);
        reader.Offset += count;
        return count;
    }

    bool Check(bool value, std::string_view message)
    {
        if (!value)
            std::cerr << "Failed: " << message << '\n';
        return value;
    }

    bool Hash(std::string_view text, std::string_view expected)
    {
        const auto digest = ComputeSha256(std::as_bytes(std::span{text}));
        if (!digest)
            return false;
        const auto hex = FormatSha256(*digest);
        const auto parsed = ParseSha256(expected);
        return std::string_view{hex.data(), hex.size()} == expected && parsed && *parsed == *digest;
    }

    static_assert(!std::is_copy_constructible_v<Sha256Hasher>);
    static_assert(std::is_nothrow_move_constructible_v<Sha256Hasher>);
} // namespace

int main()
{
    using namespace ue::toolkit;
    bool ok = Check(IsValidUtf8("ascii") && IsValidUtf8("\xf0\x9f\x98\x80") &&
                        IsValidUtf8(std::string_view{"\0", 1}) && !IsValidUtf8("\xc0\x80") &&
                        !IsValidUtf8("\xed\xa0\x80") && !IsValidUtf8("\xf4\x90\x80\x80") &&
                        !IsValidUtf8("\xe2\x82"),
                    "strict UTF-8");
    ok &= Check(ValidateRelativeFilePath("src/Main.cpp").has_value(), "valid path");
    ok &= Check(ValidatePathComponent("Main.cpp").has_value() &&
                    !ValidatePathComponent("src/Main.cpp") && !ValidatePathComponent("NuL.log") &&
                    ValidatePathComponent(std::string(127, 'x')).has_value() &&
                    !ValidatePathComponent(std::string(128, 'x')),
                "single component boundaries");
    for (const auto path : {"", "/", "../file", "a//b", "a/", "a\\b", "C:foo", "a/CON.txt",
                            "a/Lpt1", ".hidden", "a.", "a b", "a/\xc3\xa9"})
        ok &= Check(!ValidateRelativeFilePath(path), path);
    SReader reader{"abc"};
    const auto exact = ReadBounded(Read, &reader, 3);
    ok &= Check(exact && exact->size() == 3 && reader.Calls == 2, "exact read and EOF");
    reader = SReader{"abcd"};
    const auto excess = ReadBounded(Read, &reader, 3);
    ok &= Check(!excess && excess.error() == std::errc::file_too_large && reader.Offset == 4,
                "one extra byte");
    reader = SReader{""};
    ok &= Check(ReadBounded(Read, &reader, 0).has_value() && reader.Calls == 1, "empty read");
    reader.BadCount = true;
    ok &= Check(!ReadBounded(Read, &reader, 3), "bad callback count");
    reader.Fail = true;
    const auto denied = ReadBounded(Read, &reader, 3);
    ok &= Check(!denied && denied.error() == std::errc::permission_denied, "callback error");
    ok &= Check(!ReadBounded(nullptr, nullptr, 3), "missing callback");
    reader = SReader{"x"};
    const auto zero = ReadBounded(Read, &reader, 0);
    ok &= Check(!zero && zero.error() == std::errc::file_too_large && reader.Calls == 1 &&
                    reader.Offset == 1,
                "zero limit probes exactly one byte");
    std::string message(4096, 'm');
    const auto code = std::make_error_code(std::errc::io_error);
    const auto owned = MakeDiagnostic(EDiagnosticSeverity::Error, code, message, 4096);
    message.clear();
    ok &= Check(owned && owned->Message == std::string(4096, 'm') && !owned->Truncated &&
                    owned->Error == code && owned->Severity == EDiagnosticSeverity::Error,
                "owned diagnostic at maximum size");
    const auto truncated = MakeDiagnostic(EDiagnosticSeverity::Information, {}, "text", 0);
    ok &= Check(truncated && truncated->Message.empty() && truncated->Truncated &&
                    !MakeDiagnostic(EDiagnosticSeverity::Warning, {}, "", 4097) &&
                    !MakeDiagnostic(static_cast<EDiagnosticSeverity>(99), {}, "", 0),
                "zero cap, excess cap and unknown severity");
    const auto diagnostic = MakeDiagnostic(EDiagnosticSeverity::Warning, {}, "a\xe2\x82\xac", 3);
    ok &= Check(diagnostic && diagnostic->Message == "a" && diagnostic->Truncated,
                "UTF-8 truncation");
    ok &=
        Check(!MakeDiagnostic(EDiagnosticSeverity::Error, {}, "\xc0\x80", 4), "invalid diagnostic");
    ok &= Check(Hash("", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"),
                "empty SHA-256");
    ok &= Check(Hash("abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"),
                "abc SHA-256");
    ok &= Check(Hash("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
                     "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"),
                "multi-block SHA-256");
    ok &=
        Check(!ParseSha256("A") &&
                  !ParseSha256("Ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"),
              "strict digest parse");
    auto hasher = Sha256Hasher::Create();
    if (!hasher)
        return EXIT_FAILURE;
    auto moved = std::move(*hasher);
    ok &= Check(!hasher->Update({}) && !hasher->Finish(), "moved-from refused");
    const std::string_view a = "a";
    const std::string_view bc = "bc";
    ok &= Check(moved.Update(std::as_bytes(std::span{a})).has_value() &&
                    moved.Update({}).has_value() &&
                    moved.Update(std::as_bytes(std::span{bc})).has_value(),
                "partitioned updates");
    const auto digest = moved.Finish();
    const auto expected =
        ParseSha256("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    ok &= Check(digest && expected && *digest == *expected && !moved.Finish() && !moved.Update({}),
                "finish consumes");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
