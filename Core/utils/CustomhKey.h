#pragma once
#include "Core/base_config.h"
#include <vector>
enum class MatchResult {
    Complete,
    Continue,
    Failed
};
class CustomhKey {
    UINT Count = 0;
public:
    std::vector<DWORD> Key;
    CustomhKey() = default;
    ~CustomhKey() = default;
    void AddKey(DWORD key);
    void ClearAllKey();
    MatchResult CheckKey(DWORD key);
    void ResetCheckProgress();
    DWORD GetProgress() const;
    DWORD GetSequenceLength() const;
    bool operator==(CustomhKey& Val);
};
