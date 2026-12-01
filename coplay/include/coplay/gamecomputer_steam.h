// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef COPLAY_GAMECOMPUTER_STEAM_H
#define COPLAY_GAMECOMPUTER_STEAM_H

/*
 * Steam's installed games on a game computer (from 0.9.10, GcPacket::Launch): Steam keeps its
 * libraries in steamapps/libraryfolders.vdf and each installed game in that library's
 * steamapps/appmanifest_<appid>.acf, both in Valve's KeyValues text. Reading them needs nothing of
 * Steam's: controltogether-host finds the files (hostsystem.cpp), this reads them.
 */

#include "gamecomputer.h"

#include <string>
#include <utility>
#include <vector>

namespace coplay {

/** One key of a KeyValues text: a value, or keys of its own. */
struct VdfNode
{
	std::string value;
	std::vector<std::pair<std::string, VdfNode>> children;

	/** The first key of that name (Valve's keys ignore case); null if there is none. */
	const VdfNode *Find(const std::string &key) const;
	/** Its value, "" if there is no such key. */
	std::string Get(const std::string &key) const;
};

/** Reads a KeyValues text ("key" "value", "key" { ... }, // comments); false if it is broken. */
bool ParseVdf(const std::string &text, VdfNode &root);

/** The library folders libraryfolders.vdf names (both its newer and its older form). */
std::vector<std::string> SteamLibraryFolders(const std::string &libraryfolders_vdf);

/**
 * The game an appmanifest describes, if it is a game that is installed: not Proton, Steam's
 * runtimes, its redistributables or another of Steam's own tools. False otherwise.
 */
bool SteamGameFromManifest(const std::string &appmanifest_acf, GcGame &out);

/** By name, ignoring case; each app id once; at most kGcMaxGames. */
void SortSteamGames(std::vector<GcGame> &games);

} // namespace coplay

#endif // COPLAY_GAMECOMPUTER_STEAM_H
