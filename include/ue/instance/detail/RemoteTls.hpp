#pragma once

// Internal TLS primitive for the optional remote interaction profile.
// The network adapter owns deadlines, connection quotas and nonblocking BIOs.
#include <openssl/crypto.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <memory>
#include <span>
#include <system_error>

namespace ue::instance::remote::detail
{
    using CertificatePin = std::array<unsigned char, 32>;
    using Bio = std::unique_ptr<BIO, decltype(&BIO_free_all)>;
    using Certificate = std::unique_ptr<X509, decltype(&X509_free)>;
    using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
    using Context = std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)>;
    using Connection = std::unique_ptr<SSL, decltype(&SSL_free)>;

    template <typename T> using Result = std::expected<T, std::error_code>;

    inline std::unexpected<std::error_code> Refuse(std::errc error) noexcept
    {
        return std::unexpected(std::make_error_code(error));
    }

    [[nodiscard]] inline Result<CertificatePin> Pin(X509* certificate) noexcept
    {
        CertificatePin pin{};
        unsigned int size = 0;
        if (!certificate || X509_digest(certificate, EVP_sha256(), pin.data(), &size) != 1 ||
            size != pin.size())
            return Refuse(std::errc::invalid_argument);
        return pin;
    }

    // Trust is provisioned by the host. A valid chain alone is insufficient:
    // the configured logical peer must also have this exact certificate pin.
    struct STlsCredentials
    {
        X509* LocalCertificate = nullptr;
        EVP_PKEY* LocalKey = nullptr;
        X509* TrustAnchor = nullptr;
        CertificatePin PeerPin{};
    };

    enum class ETlsProgress
    {
        Complete,
        WantRead,
        WantWrite
    };

    struct STlsIo
    {
        ETlsProgress Progress;
        std::size_t Bytes;
    };

    inline constexpr std::array<unsigned char, 21> Alpn{20,  'u', 'e', '.', 'i', 'n', 's',
                                                        't', 'a', 'n', 'c', 'e', '.', 'r',
                                                        'e', 'm', 'o', 't', 'e', '/', '1'};

    inline int SelectAlpn(SSL*, const unsigned char** output, unsigned char* length,
                          const unsigned char* input, unsigned int size, void*) noexcept
    {
        unsigned char* selected = nullptr;
        if (SSL_select_next_proto(&selected, length, Alpn.data(),
                                  static_cast<unsigned int>(Alpn.size()), input,
                                  size) != OPENSSL_NPN_NEGOTIATED)
            return SSL_TLSEXT_ERR_ALERT_FATAL;
        *output = selected;
        return SSL_TLSEXT_ERR_OK;
    }

    // Single owner and serialized operations. The supplied BIO must be nonblocking.
    // Retry a pending SSL operation with the same arguments; on cancellation the
    // enclosing adapter destroys the connection, rather than retrying an effect.
    class TlsPeer final
    {
    public:
        TlsPeer(const TlsPeer&) = delete;
        TlsPeer& operator=(const TlsPeer&) = delete;
        TlsPeer(TlsPeer&&) = delete;
        TlsPeer& operator=(TlsPeer&&) = delete;

        [[nodiscard]] static Result<std::unique_ptr<TlsPeer>>
        Create(Bio transport, STlsCredentials credentials, bool server)
        {
            if (!transport || !credentials.LocalCertificate || !credentials.LocalKey ||
                !credentials.TrustAnchor ||
                std::all_of(credentials.PeerPin.begin(), credentials.PeerPin.end(),
                            [](unsigned char value) { return value == 0; }))
                return Refuse(std::errc::invalid_argument);

            ERR_clear_error();
            Context context{SSL_CTX_new(TLS_method()), SSL_CTX_free};
            if (!context || SSL_CTX_set_min_proto_version(context.get(), TLS1_3_VERSION) != 1 ||
                SSL_CTX_set_max_proto_version(context.get(), TLS1_3_VERSION) != 1 ||
                SSL_CTX_use_certificate(context.get(), credentials.LocalCertificate) != 1 ||
                SSL_CTX_use_PrivateKey(context.get(), credentials.LocalKey) != 1 ||
                SSL_CTX_check_private_key(context.get()) != 1 ||
                X509_STORE_add_cert(SSL_CTX_get_cert_store(context.get()),
                                    credentials.TrustAnchor) != 1 ||
                SSL_CTX_set_max_early_data(context.get(), 0) != 1 ||
                SSL_CTX_set_num_tickets(context.get(), 0) != 1)
                return Refuse(std::errc::permission_denied);

            SSL_CTX_set_options(context.get(), SSL_OP_NO_TICKET | SSL_OP_NO_RENEGOTIATION);
            SSL_CTX_set_session_cache_mode(context.get(), SSL_SESS_CACHE_OFF);
            SSL_CTX_set_security_level(context.get(), 2);
            SSL_CTX_set_verify_depth(context.get(), 4);
            SSL_CTX_set_max_cert_list(context.get(), 32768);
            SSL_CTX_set_verify(context.get(),
                               SSL_VERIFY_PEER | (server ? SSL_VERIFY_FAIL_IF_NO_PEER_CERT : 0),
                               nullptr);

            if (server)
                SSL_CTX_set_alpn_select_cb(context.get(), SelectAlpn, nullptr);
            else if (SSL_CTX_set_alpn_protos(context.get(), Alpn.data(),
                                             static_cast<unsigned int>(Alpn.size())) != 0)
                return Refuse(std::errc::protocol_error);

            Connection connection{SSL_new(context.get()), SSL_free};
            if (!connection)
                return Refuse(std::errc::not_enough_memory);
            auto* bio = transport.release();
            SSL_set_bio(connection.get(), bio, bio);
            if (server)
                SSL_set_accept_state(connection.get());
            else
                SSL_set_connect_state(connection.get());

            try
            {
                return std::unique_ptr<TlsPeer>{
                    new TlsPeer{std::move(connection), credentials.PeerPin}};
            }
            catch (const std::bad_alloc&)
            {
                return Refuse(std::errc::not_enough_memory);
            }
        }

        [[nodiscard]] bool Authenticated() const noexcept
        {
            return Authenticated_ && !Failed_;
        }

        [[nodiscard]] Result<ETlsProgress> Handshake() noexcept
        {
            if (Failed_)
                return Refuse(std::errc::not_connected);
            if (Authenticated_)
                return ETlsProgress::Complete;
            ERR_clear_error();
            const auto result = SSL_do_handshake(Connection_.get());
            if (result != 1)
                return Progress(result);

            Certificate peer{SSL_get1_peer_certificate(Connection_.get()), X509_free};
            const auto pin = Pin(peer.get());
            const unsigned char* selected = nullptr;
            unsigned int length = 0;
            SSL_get0_alpn_selected(Connection_.get(), &selected, &length);
            if (SSL_version(Connection_.get()) != TLS1_3_VERSION ||
                SSL_session_reused(Connection_.get()) != 0 ||
                SSL_get_verify_result(Connection_.get()) != X509_V_OK || !pin ||
                CRYPTO_memcmp(pin->data(), ExpectedPin_.data(), ExpectedPin_.size()) != 0 ||
                length != Alpn.size() - 1 || !selected ||
                CRYPTO_memcmp(selected, Alpn.data() + 1, length) != 0)
            {
                Failed_ = true;
                return Refuse(std::errc::permission_denied);
            }
            Authenticated_ = true;
            return ETlsProgress::Complete;
        }

        [[nodiscard]] Result<STlsIo> Read(std::span<std::byte> bytes) noexcept
        {
            if (!Authenticated())
                return Refuse(std::errc::permission_denied);
            if (bytes.empty() || bytes.size() > 16384)
                return Refuse(std::errc::invalid_argument);
            std::size_t count = 0;
            ERR_clear_error();
            const auto result = SSL_read_ex(Connection_.get(), bytes.data(), bytes.size(), &count);
            return IoResult(result, count);
        }

        [[nodiscard]] Result<STlsIo> Write(std::span<const std::byte> bytes) noexcept
        {
            if (!Authenticated())
                return Refuse(std::errc::permission_denied);
            if (bytes.empty() || bytes.size() > 16384)
                return Refuse(std::errc::invalid_argument);
            std::size_t count = 0;
            ERR_clear_error();
            const auto result = SSL_write_ex(Connection_.get(), bytes.data(), bytes.size(), &count);
            return IoResult(result, count);
        }

    private:
        TlsPeer(Connection connection, CertificatePin expected) noexcept
            : Connection_(std::move(connection)), ExpectedPin_(expected)
        {
        }

        [[nodiscard]] Result<ETlsProgress> Progress(int result) noexcept
        {
            const auto error = SSL_get_error(Connection_.get(), result);
            if (error == SSL_ERROR_WANT_READ)
                return ETlsProgress::WantRead;
            if (error == SSL_ERROR_WANT_WRITE)
                return ETlsProgress::WantWrite;
            Failed_ = true;
            if (error == SSL_ERROR_ZERO_RETURN)
                return Refuse(std::errc::connection_reset);
            return Refuse(std::errc::protocol_error);
        }

        [[nodiscard]] Result<STlsIo> IoResult(int result, std::size_t count) noexcept
        {
            if (result == 1 && count)
                return STlsIo{ETlsProgress::Complete, count};
            if (result == 1)
            {
                Failed_ = true;
                return Refuse(std::errc::io_error);
            }
            const auto progress = Progress(result);
            if (!progress)
                return std::unexpected(progress.error());
            return STlsIo{*progress, 0};
        }

        Connection Connection_;
        const CertificatePin ExpectedPin_;
        bool Authenticated_ = false;
        bool Failed_ = false;
    };
} // namespace ue::instance::remote::detail
