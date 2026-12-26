#include "stressforge/core.hpp"
#include "stressforge/paths.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace stressforge {
namespace {

bool token_equal(const std::string& got, const std::string& expected, double eps) {
    if (got == expected) {
        return true;
    }
    if (eps <= 0.0) {
        return false;
    }

    try {
        std::size_t got_end = 0;
        std::size_t expected_end = 0;
        const double got_value = std::stod(got, &got_end);
        const double expected_value = std::stod(expected, &expected_end);
        if (got_end != got.size() || expected_end != expected.size()) {
            return false;
        }
        if (std::isinf(got_value) || std::isinf(expected_value)) {
            return got_value == expected_value;
        }
        return std::abs(got_value - expected_value) <=
               eps * std::max(1.0, std::abs(expected_value));
    } catch (const std::invalid_argument&) {
        return false;
    } catch (const std::out_of_range&) {
        return false;
    }
}

void write_file(const std::string& path, const std::string& contents) {
    std::ofstream file(path, std::ios::binary);
    if (!file || !(file << contents)) {
        throw std::runtime_error("cannot write checker input: " + path);
    }
}

}  // namespace

bool tokens_match(const std::string& got, const std::string& expected, double eps) {
    std::istringstream got_stream(got);
    std::istringstream expected_stream(expected);
    std::string got_token;
    std::string expected_token;
    while (got_stream >> got_token) {
        if (!(expected_stream >> expected_token) ||
            !token_equal(got_token, expected_token, eps)) {
            return false;
        }
    }
    return !(expected_stream >> expected_token);
}

Checker::Checker(std::optional<Program> custom, double eps)
    : custom_(std::move(custom)), eps_(eps) {}

bool Checker::ok(const std::string& input,
                 const std::string& got,
                 const std::string& expected) const {
    if (!custom_) {
        return tokens_match(got, expected, eps_);
    }

    TemporaryDirectory temporary;
    const std::string input_path = paths::join(temporary.path(), "input");
    const std::string got_path = paths::join(temporary.path(), "candidate.out");
    const std::string expected_path = paths::join(temporary.path(), "expected.out");
    write_file(input_path, input);
    write_file(got_path, got);
    write_file(expected_path, expected);
    return custom_->run({}, {input_path, got_path, expected_path}, 10.0).status == "OK";
}

std::string json_escape(const std::string& value) {
    std::string escaped;
    escaped.reserve(value.size() + 2);
    for (unsigned char ch : value) {
        switch (ch) {
        case '"': escaped += "\\\""; break;
        case '\\': escaped += "\\\\"; break;
        case '\b': escaped += "\\b"; break;
        case '\f': escaped += "\\f"; break;
        case '\n': escaped += "\\n"; break;
        case '\r': escaped += "\\r"; break;
        case '\t': escaped += "\\t"; break;
        default:
            if (ch < 0x20) {
                constexpr char hex[] = "0123456789abcdef";
                escaped += "\\u00";
                escaped += hex[(ch >> 4) & 0x0f];
                escaped += hex[ch & 0x0f];
            } else {
                escaped += static_cast<char>(ch);
            }
        }
    }
    return escaped;
}

}  // namespace stressforge
