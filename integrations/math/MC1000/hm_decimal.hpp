#pragma once

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

namespace mtb::math::mc1000::hm_aml {

// Exact offline decimal. Value = signed coefficient * 10^(-scale).
// Least-significant digit first. Keep allocations out of the frame loop.
class Decimal {
    std::string digits_ = "0";
    std::size_t scale_ = 0;
    bool negative_ = false;

    static std::size_t sum_size(std::size_t a, std::size_t b) {
        if (b > std::string{}.max_size() - a)
            throw std::length_error("decimal exceeds available string size");
        return a + b;
    }

    void normalize() {
        const auto last = digits_.find_last_not_of('0');
        if (last == std::string::npos) {
            *this = Decimal{};
            return;
        }
        digits_.resize(last + 1);
        const auto trim = (std::min)(scale_, digits_.find_first_not_of('0'));
        digits_.erase(0, trim);
        scale_ -= trim;
    }

    void align(std::size_t scale) {
        digits_.insert(0, scale - scale_, '0');
        scale_ = scale;
    }

public:
    Decimal() = default;

    explicit Decimal(std::string_view input) {
        if (!input.empty() && (input.front() == '-' || input.front() == '+')) {
            negative_ = input.front() == '-';
            input.remove_prefix(1);
        }
        bool point = false;
        digits_.clear();
        for (const char ch : input) {
            if (ch == '.' && !point) {
                point = true;
            } else if (ch >= '0' && ch <= '9') {
                digits_.push_back(ch);
                if (point) ++scale_;
            } else {
                throw std::invalid_argument("expected a signed decimal without exponent");
            }
        }
        if (digits_.empty()) throw std::invalid_argument("missing decimal digits");
        std::reverse(digits_.begin(), digits_.end());
        normalize();
    }

    std::string str() const {
        std::string out(digits_.rbegin(), digits_.rend());
        if (scale_) {
            if (out.size() <= scale_) out.insert(0, scale_ - out.size() + 1, '0');
            out.insert(out.size() - scale_, 1, '.');
        }
        if (negative_) out.insert(0, 1, '-');
        return out;
    }

    friend Decimal operator+(Decimal a, Decimal b) {
        // Padding zero to a fractional scale would give it a misleading
        // magnitude in the length comparison below.
        if (b.digits_ == "0") return a;
        if (a.digits_ == "0") return b;
        const auto scale = (std::max)(a.scale_, b.scale_);
        a.align(scale);
        b.align(scale);
        auto& x = a.digits_;
        auto& y = b.digits_;
        const bool subtract = a.negative_ != b.negative_;
        // Subtract the smaller magnitude from the larger so its sign is known.
        if (x.size() < y.size() || (subtract && x.size() == y.size() &&
                std::lexicographical_compare(x.rbegin(), x.rend(), y.rbegin(), y.rend()))) {
            x.swap(y);
            a.negative_ = b.negative_;
        }
        int carry = 0;
        for (std::size_t i = 0; i < x.size(); ++i) {
            const int digit = i < y.size() ? y[i] - '0' : 0;
            const int v = x[i] - '0' + carry + (subtract ? -digit : digit);
            carry = v < 0 ? -1 : v >= 10 ? 1 : 0;
            x[i] = static_cast<char>('0' + v - 10 * carry);
        }
        if (carry > 0) x.push_back('1');
        a.normalize();
        return a;
    }

    friend Decimal operator-(const Decimal& a, Decimal b) {
        if (b.digits_ != "0") b.negative_ = !b.negative_;
        return a + b;
    }

    friend Decimal operator*(const Decimal& a, const Decimal& b) {
        Decimal out;
        if (a.digits_ == "0" || b.digits_ == "0") return out;
        out.negative_ = a.negative_ != b.negative_;
        out.scale_ = sum_size(a.scale_, b.scale_);
        out.digits_.assign(sum_size(a.digits_.size(), b.digits_.size()), '0');
        for (std::size_t i = 0; i < a.digits_.size(); ++i) {
            if (a.digits_[i] == '0') continue;
            int carry = 0;
            for (std::size_t j = 0; j < b.digits_.size(); ++j) {
                char& digit = out.digits_[i + j];
                const int v = digit - '0' + carry + (a.digits_[i] - '0') * (b.digits_[j] - '0');
                digit = static_cast<char>('0' + v % 10);
                carry = v / 10;
            }
            out.digits_[i + b.digits_.size()] = static_cast<char>('0' + carry);
        }
        out.normalize();
        return out;
    }
};

} // namespace mtb::math::mc1000::hm_aml
