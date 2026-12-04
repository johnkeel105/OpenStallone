// Level organization: the manual's seven larger story
// levels, each made of one or more internal map segments
// (the ROM's levnum 0-14). The boundaries are the game's
// own: inter-level story screens run before levnum
// 0, 3, 4, 7, 11, 12, 14 (and the ending at 15), so each
// story screen starts a new main level.
#pragma once

namespace openstallone {

// Main level (1-7) for each internal levnum 0-14.
inline constexpr int kLevelMain[15] = {1, 1, 1, 2, 3, 3, 3, 4,
                                       4, 4, 4, 5, 6, 6, 7};
// Sublevel number (1-based) within its main level.
inline constexpr int kLevelSub[15] = {1, 2, 3, 1, 1, 2, 3, 1,
                                      2, 3, 4, 1, 1, 2, 1};
// First internal levnum of each main level (the story
// screen boundaries above).
inline constexpr int kMainLevelStart[7] = {0, 3, 4, 7, 11, 12, 14};
// Manual headings, shortened for small displays.
inline constexpr const char* kMainLevelShort[7] = {
    "ESCAPE",       "SECOND CASE", "TRAVERS CABIN", "CHOPPER",
    "THE CLIMB",    "MONEY LOST",  "QUALEN"};
inline constexpr const char* kMainLevelName[7] = {
    "The Escape from Qualen",
    "In Search of the Second Case",
    "On to Travers' Cabin - and Jessie",
    "Reach for a Chopper - and Grab Jessie!",
    "The Climb to the Top",
    "All That Money, Lost!",
    "Face to Face with Qualen"};

inline int MainLevelOf(int levnum) {
  return (levnum >= 0 && levnum < 15) ? kLevelMain[levnum] : 0;
}
inline int SubLevelOf(int levnum) {
  return (levnum >= 0 && levnum < 15) ? kLevelSub[levnum] : 0;
}

}  // namespace openstallone
