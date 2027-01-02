#pragma once
#include "../core/FileOps.h"

namespace dropa::platform {

class Trash : public dropa::IFileTrash, public dropa::IFileReveal {
public:
    bool recycle(const std::filesystem::path& file) override;
    bool reveal(const std::filesystem::path& file) override;
};

}  // namespace dropa::platform
