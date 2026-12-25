#pragma once
#include <deque>
#include <optional>

#include "Project.h"

namespace dropa {

// 元に戻す / やり直し。曲全体の写しを持つだけなので、操作が増えても手を入れなくてよい。
class History {
public:
    static constexpr std::size_t kLimit = 200;

    void reset(const Project& project) {
        current_ = project;
        past_.clear();
        future_.clear();
    }

    // 曲を変えた直後に呼ぶ
    void record(const Project& project) {
        past_.push_back(std::move(current_));
        if (past_.size() > kLimit) past_.pop_front();
        current_ = project;
        future_.clear();
    }

    std::optional<Project> undo() { return step(past_, future_); }
    std::optional<Project> redo() { return step(future_, past_); }

private:
    std::optional<Project> step(std::deque<Project>& from, std::deque<Project>& to) {
        if (from.empty()) return std::nullopt;
        to.push_back(std::move(current_));
        current_ = std::move(from.back());
        from.pop_back();
        return current_;
    }

    Project current_;
    std::deque<Project> past_, future_;
};

}  // namespace dropa
