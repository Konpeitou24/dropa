#pragma once
#include <string>

namespace dropa {

// 起きたエラーを書き残す窓口。where はどこで、detail は何が(どちらも UTF-8)
class IErrorLog {
public:
    virtual ~IErrorLog() = default;
    virtual void write(const std::string& where, const std::string& detail) = 0;
};

// 記録先が要らない時の空の実装
class NoErrorLog : public IErrorLog {
public:
    void write(const std::string&, const std::string&) override {}
    static NoErrorLog& instance() { static NoErrorLog log; return log; }
};

}  // namespace dropa
