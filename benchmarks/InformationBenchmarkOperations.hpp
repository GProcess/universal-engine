#pragma once

#include <ue/information/Value.hpp>
#include <ue/information/ValueView.hpp>

#include <memory>

namespace ue::benchmarks
{
    [[nodiscard]] int ReadNative(const int* value) noexcept;

    [[nodiscard]] int ReadErased(information::ValueView value) noexcept;

    [[nodiscard]] bool RejectErased(information::ValueView value) noexcept;

    [[nodiscard]] std::unique_ptr<int> MakeNative(int value);

    [[nodiscard]] information::Value MakeErased(int value);

    [[nodiscard]] std::unique_ptr<int> CloneNative(const std::unique_ptr<int>& value);

    [[nodiscard]] information::Value CloneErased(const information::Value& value);

    void TransferNative(std::unique_ptr<int>& destination, std::unique_ptr<int>& source) noexcept;

    void TransferErased(information::Value& destination, information::Value& source) noexcept;
} // namespace ue::benchmarks
