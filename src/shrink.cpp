#include "stressforge/core.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace stressforge {
namespace {

struct BudgetExceeded {};

template <typename Item, typename Test>
std::vector<Item> ddmin(std::vector<Item> items, Test test) {
    std::size_t partitions = 2;
    while (items.size() >= 2) {
        const std::size_t chunk = (items.size() + partitions - 1) / partitions;
        bool reduced = false;
        for (std::size_t start = 0; start < items.size(); start += chunk) {
            std::vector<Item> complement;
            complement.reserve(items.size() - std::min(chunk, items.size() - start));
            complement.insert(complement.end(), items.begin(), items.begin() + start);
            const std::size_t end = std::min(start + chunk, items.size());
            complement.insert(complement.end(), items.begin() + end, items.end());
            if (!complement.empty() && test(complement)) {
                items = std::move(complement);
                partitions = std::max<std::size_t>(partitions - 1, 2);
                reduced = true;
                break;
            }
        }
        if (!reduced) {
            if (partitions >= items.size()) {
                break;
            }
            partitions = std::min(items.size(), partitions * 2);
        }
    }
    return items;
}

std::vector<std::string> split_lines(const std::string& text) {
    std::istringstream input(text);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

std::vector<std::string> split_tokens(const std::string& line) {
    std::istringstream input(line);
    std::vector<std::string> tokens;
    std::string token;
    while (input >> token) {
        tokens.push_back(token);
    }
    return tokens;
}

std::string render_rows(const std::vector<std::vector<std::string>>& rows) {
    std::string result;
    for (const auto& row : rows) {
        if (row.empty()) {
            continue;
        }
        for (std::size_t i = 0; i < row.size(); ++i) {
            if (i != 0) {
                result += ' ';
            }
            result += row[i];
        }
        result += '\n';
    }
    return result;
}

bool parse_integer(const std::string& token, long long& value) {
    if (token.empty()) {
        return false;
    }
    const char* begin = token.data();
    const char* end = begin + token.size();
    const auto parsed = std::from_chars(begin, end, value);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

std::uint64_t magnitude(long long value) {
    if (value >= 0) {
        return static_cast<std::uint64_t>(value);
    }
    return static_cast<std::uint64_t>(-(value + 1)) + 1;
}

std::vector<std::vector<std::string>> rebuild_rows(
    const std::vector<std::pair<std::size_t, std::string>>& selected,
    std::size_t line_count) {
    std::vector<std::vector<std::string>> rows(line_count);
    for (const auto& item : selected) {
        rows[item.first].push_back(item.second);
    }
    return rows;
}

void count_aware_reduce(std::vector<std::vector<std::string>>& rows,
                        const std::function<bool(const std::vector<std::vector<std::string>>&)>& test) {
    struct Candidate {
        std::size_t count_row;
        std::size_t count_column;
        bool delete_row;
        std::size_t target_row;
        std::size_t target_column;
    };

    while (true) {
        std::vector<Candidate> candidates;
        for (std::size_t row = 0; row < rows.size(); ++row) {
            for (std::size_t column = 0; column < rows[row].size(); ++column) {
                long long count = 0;
                if (!parse_integer(rows[row][column], count) || count < 2) {
                    continue;
                }

                for (std::size_t target = 0; target < rows.size(); ++target) {
                    if (target != row && rows[target].size() == static_cast<std::size_t>(count)) {
                        for (std::size_t j = rows[target].size(); j > 0; --j) {
                            candidates.push_back({row, column, false, target, j - 1});
                        }
                    }
                }
                if (rows[row].size() - column - 1 == static_cast<std::size_t>(count)) {
                    for (std::size_t j = rows[row].size(); j > column + 1; --j) {
                        candidates.push_back({row, column, false, row, j - 1});
                    }
                }
                if (rows.size() - row - 1 == static_cast<std::size_t>(count)) {
                    for (std::size_t j = rows.size(); j > row + 1; --j) {
                        candidates.push_back({row, column, true, j - 1, 0});
                    }
                }
            }
        }

        bool progressed = false;
        for (const auto& candidate : candidates) {
            auto reduced = rows;
            long long count = 0;
            if (!parse_integer(reduced[candidate.count_row][candidate.count_column], count)) {
                continue;
            }
            reduced[candidate.count_row][candidate.count_column] = std::to_string(count - 1);
            if (candidate.delete_row) {
                reduced.erase(reduced.begin() + candidate.target_row);
            } else {
                auto& target = reduced[candidate.target_row];
                if (candidate.target_column < target.size()) {
                    target.erase(target.begin() + candidate.target_column);
                }
            }
            if (test(reduced)) {
                rows = std::move(reduced);
                progressed = true;
                break;
            }
        }
        if (!progressed) {
            return;
        }
    }
}

void simplify_integers(
    std::vector<std::vector<std::string>>& rows,
    const std::function<bool(const std::vector<std::vector<std::string>>&)>& test) {
    bool changed = true;
    while (changed) {
        changed = false;
        for (std::size_t row = 0; row < rows.size(); ++row) {
            for (std::size_t column = 0; column < rows[row].size(); ++column) {
                long long value = 0;
                if (!parse_integer(rows[row][column], value)) {
                    continue;
                }
                std::vector<long long> candidates{0, 1, value / 2};
                if (value > 0) {
                    candidates.push_back(value - 1);
                } else if (value < 0) {
                    candidates.push_back(value + 1);
                }
                std::vector<long long> visited;
                for (long long candidate : candidates) {
                    if (std::find(visited.begin(), visited.end(), candidate) != visited.end() ||
                        magnitude(candidate) >= magnitude(value)) {
                        continue;
                    }
                    visited.push_back(candidate);
                    const std::string original = rows[row][column];
                    rows[row][column] = std::to_string(candidate);
                    if (test(rows)) {
                        changed = true;
                        break;
                    }
                    rows[row][column] = original;
                }
            }
        }
    }
}

}  // namespace

ShrinkResult shrink(const std::string& input,
                    const std::function<bool(const std::string&)>& still_fails,
                    int max_tests) {
    if (max_tests < 0) {
        throw std::invalid_argument("max_tests must be non-negative");
    }
    std::unordered_map<std::string, bool> cache;
    int evaluations = 0;
    auto check = [&](const std::string& candidate) {
        const auto found = cache.find(candidate);
        if (found != cache.end()) {
            return found->second;
        }
        if (evaluations >= max_tests) {
            throw BudgetExceeded{};
        }
        ++evaluations;
        const bool fails = still_fails(candidate);
        cache.emplace(candidate, fails);
        return fails;
    };

    try {
        auto lines = split_lines(input);
        lines = ddmin<std::string>(std::move(lines), [&](const auto& candidate) {
            std::string text;
            for (const auto& line : candidate) {
                text += line + '\n';
            }
            return check(text);
        });

        std::vector<std::pair<std::size_t, std::string>> flat;
        for (std::size_t row = 0; row < lines.size(); ++row) {
            for (auto& token : split_tokens(lines[row])) {
                flat.emplace_back(row, std::move(token));
            }
        }
        flat = ddmin<std::pair<std::size_t, std::string>>(
            std::move(flat), [&](const auto& candidate) {
                return check(render_rows(rebuild_rows(candidate, lines.size())));
            });

        auto rows = rebuild_rows(flat, lines.size());
        auto test_rows = [&](const std::vector<std::vector<std::string>>& candidate) {
            return check(render_rows(candidate));
        };
        while (true) {
            const std::string before = render_rows(rows);
            count_aware_reduce(rows, test_rows);
            simplify_integers(rows, test_rows);
            if (render_rows(rows) == before) {
                break;
            }
        }
    } catch (const BudgetExceeded&) {
    }

    std::string smallest = input;
    for (const auto& candidate : cache) {
        if (candidate.second &&
            (candidate.first.size() < smallest.size() ||
             (candidate.first.size() == smallest.size() && candidate.first < smallest))) {
            smallest = candidate.first;
        }
    }
    return {smallest, evaluations};
}

}  // namespace stressforge
