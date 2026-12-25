#pragma once
// The house rules. Loosen them here.
namespace rules
{
    // false = no undo button. Erased takes are still kept in the reel's hidden "safety" folder.
    inline constexpr bool allowUndo = false;
    // false = the tape has to physically wind to get anywhere.
    inline constexpr bool instantLocate = false;
    // How much disk the hidden safety copies may use per reel before the oldest go.
    inline constexpr long long safetyBytes = 4LL * 1024 * 1024 * 1024;
}
