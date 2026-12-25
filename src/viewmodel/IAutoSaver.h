#pragma once

namespace dropa {

// 変更があったことを伝えると、手が止まった頃に保存を呼んでくれる相手
class IAutoSaver {
public:
    virtual ~IAutoSaver() = default;
    virtual void schedule() = 0;
    virtual void cancel() = 0;
};

}  // namespace dropa
