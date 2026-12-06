#pragma once
#include <string>
#include <utility>

class [[nodiscard]] Status {
public:
    enum class Code {
        kOk,
        kNotFound,
        kCorruption,
        kIOError,
        kInvalidArgument
    };

    static Status OK() {
     return Status(Code::kOk);
    }

    static Status NotFound(std::string message) {
        return Status(Code::kNotFound, std::move(message));
    }

    static Status Corruption(std::string message) {
        return Status(Code::kCorruption, std::move(message));
    }

    static Status IOError(std::string message) {
        return Status(Code::kIOError, std::move(message));
    }

    static Status InvalidArgument(std::string message) {
        return Status(Code::kInvalidArgument, std::move(message));
    }

    bool ok() const noexcept{
        return code_==Code::kOk;
    }

    bool isNotFound() const noexcept{
        return code_==Code::kNotFound;
    }

    bool isCorruption() const noexcept{
        return code_==Code::kCorruption;
    }

    bool isIOError() const noexcept{
        return code_==Code::kIOError;
    }

    bool isInvalidArgument() const noexcept{
        return code_==Code::kInvalidArgument;
    }

    Code code() const noexcept{
        return code_;
    }

    std::string toString() const{
        return message_;
    }

private:
    Status(Code code, std::string message):
    code_(code),
    message_(message){}

    Status(Code code):
    code_(code){}


    Code code_;
    std::string message_;
};