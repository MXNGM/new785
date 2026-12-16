#pragma once

// Result<T>: a value or an error message. Used for loading/IO/initialization,
// never on hot paths. (std::expected is C++23; this is the small C++20 stand-in.)

#include "te/core/assert.hpp"

#include <string>
#include <utility>
#include <variant>

namespace te {

struct Error {
    std::string message;
};

template <typename T>
class [[nodiscard]] Result {
public:
    Result(T value) : m_data(std::in_place_index<0>, std::move(value)) {}
    Result(Error error) : m_data(std::in_place_index<1>, std::move(error)) {}

    [[nodiscard]] bool ok() const noexcept { return m_data.index() == 0; }
    explicit operator bool() const noexcept { return ok(); }

    [[nodiscard]] T& value() & {
        TE_ASSERT(ok());
        return std::get<0>(m_data);
    }
    [[nodiscard]] const T& value() const& {
        TE_ASSERT(ok());
        return std::get<0>(m_data);
    }
    [[nodiscard]] T&& value() && {
        TE_ASSERT(ok());
        return std::get<0>(std::move(m_data));
    }

    [[nodiscard]] const Error& error() const {
        TE_ASSERT(!ok());
        return std::get<1>(m_data);
    }

private:
    std::variant<T, Error> m_data;
};

} // namespace te
