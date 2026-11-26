#include "Core/utils/CustomhKey.h"
void CustomhKey::AddKey(DWORD key) {
    Key.push_back(key);
}
void CustomhKey::ClearAllKey() {
    Key.clear();
    ResetCheckProgress();
}
MatchResult CustomhKey::CheckKey(DWORD key) {
    if (Key.empty() || Count >= Key.size()) return MatchResult::Failed;
    if (Key[Count] == key) {
        ++Count;
        return (Count == Key.size()) ? MatchResult::Complete : MatchResult::Continue;
    }
    return MatchResult::Failed;
}
void CustomhKey::ResetCheckProgress() {
    Count = 0;
}
DWORD CustomhKey::GetProgress() const {
    return Count;
}
DWORD CustomhKey::GetSequenceLength() const {
    return Key.size();
}
bool CustomhKey::operator==(CustomhKey& Val) {
    return Val.Key == Key;
}
