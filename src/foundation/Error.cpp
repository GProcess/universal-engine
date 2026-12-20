#include <ue/foundation/Error.hpp>

#include <string>

namespace ue
{
    namespace
    {
        class ErrorCategory final : public std::error_category
        {
        public:
            const char* name() const noexcept override
            {
                return "universal_engine";
            }

            std::string message(int value) const override
            {
                switch (value)
                {
                case static_cast<int>(EErrorCode::None):
                    return "No error";

                case static_cast<int>(EErrorCode::InvalidState):
                    return "Invalid state";

                case static_cast<int>(EErrorCode::AlreadyExists):
                    return "Already exists";

                case static_cast<int>(EErrorCode::NotFound):
                    return "Not found";

                case static_cast<int>(EErrorCode::Ambiguous):
                    return "Ambiguous";

                default:
                    return "Unknown Universal Engine error";
                }
            }
        };
    } // namespace

    std::error_code make_error_code(EErrorCode code) noexcept
    {
        static const ErrorCategory category{};

        return {static_cast<int>(code), category};
    }
} // namespace ue
