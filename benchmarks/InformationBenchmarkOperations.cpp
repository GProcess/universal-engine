#include "InformationBenchmarkOperations.hpp"

#include <memory>
#include <stdexcept>
#include <utility>

namespace ue::benchmarks
{
    int ReadNative(const int* value) noexcept
    {
        return *value;
    }

    int ReadErased(information::ValueView value) noexcept
    {
        const auto* retrieved = value.TryGet<int>();

        return retrieved != nullptr ? *retrieved : 0;
    }

    bool RejectErased(information::ValueView value) noexcept
    {
        return value.TryGet<int>() == nullptr;
    }

    std::unique_ptr<int> MakeNative(int value)
    {
        return std::make_unique<int>(value);
    }

    information::Value MakeErased(int value)
    {
        return information::Value::MakeCopyable<int>(value);
    }

    std::unique_ptr<int> CloneNative(const std::unique_ptr<int>& value)
    {
        return std::make_unique<int>(*value);
    }

    information::Value CloneErased(const information::Value& value)
    {
        auto cloned = value.Clone();

        if (!cloned)
        {
            throw std::runtime_error("Erased clone failed");
        }

        return std::move(*cloned);
    }

    void TransferNative(std::unique_ptr<int>& destination, std::unique_ptr<int>& source) noexcept
    {
        destination = std::move(source);
    }

    void TransferErased(information::Value& destination, information::Value& source) noexcept
    {
        destination = std::move(source);
    }
} // namespace ue::benchmarks
