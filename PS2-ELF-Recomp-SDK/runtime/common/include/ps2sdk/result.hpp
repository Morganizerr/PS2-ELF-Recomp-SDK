#pragma once

#include <string>
#include <utility>
#include <variant>

namespace ps2sdk {

enum class ErrorCode {
    None = 0,
    InvalidArgument,
    IoError,
    InvalidFormat,
    OutOfBounds,
    UnsupportedFeature,
    ValidationFailed,
};

struct Error {
    ErrorCode code = ErrorCode::None;
    std::string message;
    std::string context;

    [[nodiscard]] bool Ok() const noexcept { return code == ErrorCode::None; }
};

template <typename T>
class Result {
public:
    Result(T value) : storage_(std::move(value)) {}
    Result(Error error) : storage_(std::move(error)) {}

    [[nodiscard]] bool Ok() const noexcept {
        return std::holds_alternative<T>(storage_);
    }

    [[nodiscard]] explicit operator bool() const noexcept { return Ok(); }

    [[nodiscard]] T& Value() & { return std::get<T>(storage_); }
    [[nodiscard]] const T& Value() const& { return std::get<T>(storage_); }
    [[nodiscard]] T&& Value() && { return std::get<T>(std::move(storage_)); }

    [[nodiscard]] const Error& GetError() const& { return std::get<Error>(storage_); }

    static Result<T> Err(ErrorCode code, std::string message, std::string context = {}) {
        return Result<T>(Error{code, std::move(message), std::move(context)});
    }

private:
    std::variant<T, Error> storage_;
};

}  // namespace ps2sdk
