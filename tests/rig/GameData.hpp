#pragma once
// The part of Blur that add-ons need, without starting the game: its database, its file system, its data packs and its
// sounds, made by the game's own code. tests/packs.py prepares the folder:
//
//   packs\        the data packs the game reads when it starts, in the order of their names
//   files\        files the game reads later: audio\..., gamedata\xt\...
//   sounds.txt    a sound bank and a sound in it on every line

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace rig {

void check(bool good, const std::string& what);
int failures();

/// Makes the game's database and file system and reads the data packs.
void startGame(const std::filesystem::path& folder);

/// What the game does with its cars after it has read all data.
void finishData();

/// Does what the game does when it starts its sound, up to where it would open the sound card.
void startSound();

/// How many sounds of cars and so on there are.
int soundCount();

/// Checks what the game has made of a sound: whether its graphs are connected, and whether it finds all their files.
void checkSound(int number);

/// Has the game load the sounds that sounds.txt names.
void checkBanks(const std::filesystem::path& folder);

/// The file on the disk the game takes for a path of its own, or nothing when it doesn't find one.
std::string whereGameLooks(const std::string& path);

/// Has the game open and read a file. Nothing when it can't.
std::vector<char> readInGame(const std::string& path);

std::string contentOf(const std::filesystem::path& file);

} // namespace rig
