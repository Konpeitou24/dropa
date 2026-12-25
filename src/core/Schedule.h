#pragma once
#include <vector>

#include "Project.h"

namespace dropa {

// 再生する音。start と end は曲の先頭からの拍
struct PlayNote {
    double start;
    double end;
    int pitch;
};

// 曲全体を、始まる順の音の並びにする。クリップからはみ出た部分は鳴らさない
std::vector<PlayNote> schedule(const Project& project);

}  // namespace dropa
