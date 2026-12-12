#pragma once

#include <universal/runtime.hpp>

#include <cstdlib>
#include <expected>
#include <functional>
#include <iostream>
#include <source_location>
#include <utility>

namespace runtime_test {

using namespace universal;
using Entries = std::vector<RuntimeComponentEntry>;

inline void check(bool valid, std::source_location where = std::source_location::current()) {
    if (!valid) {
        std::cerr << where.file_name() << '(' << where.line() << ") check failed\n";
        std::exit(EXIT_FAILURE);
    }
}

template <typename T>
void check_error(const Result<T>& result, ErrorCode code,
                 std::source_location where = std::source_location::current()) {
    check(!result && result.error().code() == code, where);
}

inline void check_state(RuntimeSnapshot snapshot, RuntimeState state, bool requested,
                        std::optional<ErrorCode> failure = std::nullopt,
                        std::source_location where = std::source_location::current()) {
    check(snapshot.state == state && snapshot.stop_requested == requested &&
              snapshot.failure_code == failure,
          where);
}

inline auto failure(ErrorCode code) {
    return std::unexpected{Error{code}};
}

class Component final : public RuntimeComponent {
  public:
    using Start = std::function<Result<void>(std::stop_token)>;
    using Stop = std::function<Result<void>(const ShutdownContext&)>;

    Component(Start begin, Stop end) : begin_(std::move(begin)), end_(std::move(end)) {
    }

    Result<void> start(std::stop_token token) override {
        return begin_(token);
    }

    Result<void> stop(const ShutdownContext& context) override {
        return end_(context);
    }

  private:
    Start begin_;
    Stop end_;
};

inline void add(
    Entries& entries, Component::Start begin,
    Component::Stop end = [](const auto&) { return Result<void>{}; },
    ComponentRequirement requirement = ComponentRequirement::essential) {
    entries.push_back({std::make_unique<Component>(std::move(begin), std::move(end)), requirement});
}

inline std::unique_ptr<Runtime> create(Entries entries = {}, RuntimeOptions options = {}) {
    auto made = make_runtime(options, std::move(entries));
    check(made && *made);
    check_state((*made)->snapshot(), RuntimeState::created, false);
    return std::move(*made);
}

} // namespace runtime_test
