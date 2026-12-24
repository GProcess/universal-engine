#pragma once

#include <iostream>
#include <string_view>

namespace ue::tests
{
    inline bool Check(bool condition, std::string_view description)
    {
        if (!condition)
        {
            std::cerr << "Failed: " << description << '\n';
        }

        return condition;
    }
} // namespace ue::tests
