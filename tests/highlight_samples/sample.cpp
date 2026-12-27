#include <vector>
// Raw strings and templates
namespace sample {
template <typename T> class Box final : public std::vector<T> {
public:
    explicit Box(T value) noexcept : value_{std::move(value)} {}
    auto text() const -> std::string { return R"(a "raw" \n string)"; }
private:
    T value_ = nullptr;
    static constexpr auto kBits = 0b1010'1010;
};
} // namespace sample
