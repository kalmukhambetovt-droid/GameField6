#pragma once
#include <functional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

class GameMediator;

// значения хранятся до конца команды, а после успеха — до undo или вытеснения из истории
class GameSnapshot {
private:
    std::vector<std::function<void()>> restoreSteps;

    template<class... Values>
    void save(Values&... fields) {
        auto original = std::tie(fields...);
        auto saved = std::make_tuple(fields...);
        restoreSteps.emplace_back([original, saved = std::move(saved)]() mutable noexcept {
            static_assert((std::is_nothrow_swappable_v<Values> && ...));
            std::apply([&](auto&... values) { std::tie(values...).swap(original); }, saved);
        });
    }
public:
    explicit GameSnapshot(GameMediator& game);
    GameSnapshot(const GameSnapshot&) = delete;
    GameSnapshot& operator=(const GameSnapshot&) = delete;
    void restore() noexcept;
};
