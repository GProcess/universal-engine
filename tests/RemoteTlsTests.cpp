#include <ue/instance/detail/RemoteTls.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <source_location>
#include <utility>

namespace
{
    using namespace ue::instance::remote::detail;

    template <typename T>
    void Check(const T& condition, std::source_location where = std::source_location::current())
    {
        if (!condition)
        {
            std::cerr << "Remote TLS control failed at line " << where.line() << '\n';
            std::abort();
        }
    }

    template <typename T> T Take(Result<T> result)
    {
        Check(result);
        return std::move(*result);
    }

    struct SCredential
    {
        Key PrivateKey{nullptr, EVP_PKEY_free};
        Certificate Cert{nullptr, X509_free};
    };

    SCredential Generate(long serial, const char* commonName)
    {
        SCredential value;
        value.PrivateKey.reset(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "prime256v1"));
        value.Cert.reset(X509_new());
        Check(value.PrivateKey && value.Cert);
        auto* cert = value.Cert.get();
        Check(X509_set_version(cert, 2) == 1);
        Check(ASN1_INTEGER_set(X509_get_serialNumber(cert), serial) == 1);
        Check(X509_gmtime_adj(X509_getm_notBefore(cert), -60) != nullptr);
        Check(X509_gmtime_adj(X509_getm_notAfter(cert), 3600) != nullptr);
        Check(X509_set_pubkey(cert, value.PrivateKey.get()) == 1);
        auto* subject = X509_get_subject_name(cert);
        Check(X509_NAME_add_entry_by_txt(subject, "CN", MBSTRING_ASC,
                                         reinterpret_cast<const unsigned char*>(commonName), -1, -1,
                                         0) == 1);
        Check(X509_set_issuer_name(cert, subject) == 1);
        Check(X509_sign(cert, value.PrivateKey.get(), EVP_sha256()) > 0);
        return value;
    }

    struct SPair
    {
        std::unique_ptr<TlsPeer> Client;
        std::unique_ptr<TlsPeer> Server;
    };

    SPair MakePair(STlsCredentials client, STlsCredentials server)
    {
        BIO* first = nullptr;
        BIO* second = nullptr;
        Check(BIO_new_bio_pair(&first, 4096, &second, 4096) == 1);
        Bio left{first, BIO_free_all};
        Bio right{second, BIO_free_all};
        auto c = Take(TlsPeer::Create(std::move(left), client, false));
        auto s = Take(TlsPeer::Create(std::move(right), server, true));
        return {std::move(c), std::move(s)};
    }

    bool Authenticate(SPair& pair)
    {
        for (int step = 0; step < 1000; ++step)
        {
            if (!pair.Client->Handshake() || !pair.Server->Handshake())
                return false;
            if (pair.Client->Authenticated() && pair.Server->Authenticated())
                return true;
        }
        Check(false);
        return false;
    }
} // namespace

int main()
{
    const auto client = Generate(1, "fixture-client");
    const auto server = Generate(2, "fixture-server");
    const auto untrusted = Generate(3, "fixture-untrusted");
    const STlsCredentials c{client.Cert.get(), client.PrivateKey.get(), server.Cert.get(),
                            Take(Pin(server.Cert.get()))};
    const STlsCredentials s{server.Cert.get(), server.PrivateKey.get(), client.Cert.get(),
                            Take(Pin(client.Cert.get()))};

    auto pair = MakePair(c, s);
    const std::array<std::byte, 4> message{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
    std::array<std::byte, 4> received{};
    Check(!pair.Client->Write(message));
    Check(!pair.Server->Read(received));
    Check(Authenticate(pair));
    Check(Take(pair.Client->Write(message)).Bytes == message.size());
    Check(Take(pair.Server->Read(received)).Bytes == message.size());
    Check(received == message);
    Check(Take(pair.Server->Write(message)).Bytes == message.size());
    Check(Take(pair.Client->Read(received)).Bytes == message.size());
    Check(received == message);

    auto wrongPin = c;
    wrongPin.PeerPin[0] ^= 1;
    auto wrong = MakePair(wrongPin, s);
    Check(!Authenticate(wrong));
    Check(!wrong.Client->Authenticated());
    Check(!wrong.Client->Write(message));

    auto wrongTrust = s;
    wrongTrust.TrustAnchor = untrusted.Cert.get();
    auto refused = MakePair(c, wrongTrust);
    Check(!Authenticate(refused));
    Check(!refused.Server->Authenticated());

    auto emptyPin = c;
    emptyPin.PeerPin = {};
    Check(!TlsPeer::Create(Bio{BIO_new(BIO_s_mem()), BIO_free_all}, emptyPin, false));
    auto wrongKey = c;
    wrongKey.LocalKey = untrusted.PrivateKey.get();
    Check(!TlsPeer::Create(Bio{BIO_new(BIO_s_mem()), BIO_free_all}, wrongKey, false));

    std::cout << "Remote TLS 1.3 mutual certificate and pin controls: OK\n";
}
