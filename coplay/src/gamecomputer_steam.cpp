// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Steam's installed games from its own files (gamecomputer_steam.h).

#include <coplay/gamecomputer_steam.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>

namespace coplay {

namespace {

bool SameKey(const std::string &a, const std::string &b)
{
	return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
		return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
	});
}

std::string Lower(std::string s)
{
	for(char &c : s)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return s;
}

bool StartsWith(const std::string &s, const std::string &prefix)
{
	return s.compare(0, prefix.size(), prefix) == 0;
}

/** Reads KeyValues text token by token: quoted strings, bare words, braces; comments are skipped. */
struct VdfReader
{
	const std::string &text;
	size_t pos = 0;

	enum class Token { End, Open, Close, Text, Broken };

	Token Next(std::string &out)
	{
		for(;;)
		{
			while(pos < text.size() && std::isspace(static_cast<unsigned char>(text[pos])))
				pos++;
			if(pos + 1 < text.size() && text[pos] == '/' && text[pos + 1] == '/')
			{
				while(pos < text.size() && text[pos] != '\n')
					pos++;
				continue;
			}
			break;
		}
		if(pos >= text.size())
			return Token::End;
		const char c = text[pos];
		if(c == '{')
		{
			pos++;
			return Token::Open;
		}
		if(c == '}')
		{
			pos++;
			return Token::Close;
		}
		out.clear();
		if(c == '"')
		{
			pos++;
			while(pos < text.size() && text[pos] != '"')
			{
				char ch = text[pos++];
				if(ch == '\\' && pos < text.size())
				{
					const char e = text[pos++];
					ch = e == 'n' ? '\n' : e == 't' ? '\t' : e;
				}
				out.push_back(ch);
			}
			if(pos >= text.size())
				return Token::Broken;
			pos++;
			return Token::Text;
		}
		// A bare word, up to white space or a brace; a [condition] after a value is part of it here
		while(pos < text.size() && !std::isspace(static_cast<unsigned char>(text[pos])) && text[pos] != '{' && text[pos] != '}'
			&& text[pos] != '"')
			out.push_back(text[pos++]);
		return Token::Text;
	}

	/** The keys up to the closing brace (or the end at the top). */
	bool Read(VdfNode &node, int depth)
	{
		if(depth > 32)
			return false;
		std::string key;
		for(;;)
		{
			const Token t = Next(key);
			if(t == Token::End)
				return depth == 0;
			if(t == Token::Close)
				return depth > 0;
			if(t != Token::Text)
				return false;
			std::string value;
			const Token v = Next(value);
			VdfNode child;
			if(v == Token::Open)
			{
				if(!Read(child, depth + 1))
					return false;
			}
			else if(v == Token::Text)
				child.value = value;
			else
				return false;
			node.children.emplace_back(key, std::move(child));
		}
	}
};

} // namespace

const VdfNode *VdfNode::Find(const std::string &key) const
{
	for(const auto &c : children)
	{
		if(SameKey(c.first, key))
			return &c.second;
	}
	return nullptr;
}

std::string VdfNode::Get(const std::string &key) const
{
	const VdfNode *n = Find(key);
	return n ? n->value : std::string();
}

bool ParseVdf(const std::string &text, VdfNode &root)
{
	root = VdfNode();
	VdfReader reader{ text };
	return reader.Read(root, 0);
}

std::vector<std::string> SteamLibraryFolders(const std::string &libraryfolders_vdf)
{
	std::vector<std::string> folders;
	VdfNode root;
	if(!ParseVdf(libraryfolders_vdf, root))
		return folders;
	const VdfNode *list = root.Find("libraryfolders");
	if(!list)
		return folders;
	for(const auto &c : list->children)
	{
		// Numbered entries only: "0", "1", ...; the older form has the path as their value
		if(c.first.empty() || !std::all_of(c.first.begin(), c.first.end(), [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)); }))
			continue;
		const std::string path = c.second.children.empty() ? c.second.value : c.second.Get("path");
		if(!path.empty() && std::find(folders.begin(), folders.end(), path) == folders.end())
			folders.push_back(path);
	}
	return folders;
}

bool SteamGameFromManifest(const std::string &appmanifest_acf, GcGame &out)
{
	VdfNode root;
	if(!ParseVdf(appmanifest_acf, root))
		return false;
	const VdfNode *app = root.Find("AppState");
	if(!app)
		return false;
	const std::string id = app->Get("appid");
	const std::string name = app->Get("name");
	char *end = nullptr;
	const unsigned long appid = std::strtoul(id.c_str(), &end, 10);
	if(id.empty() || !end || *end != '\0' || appid == 0 || appid > 0xffffffffUL || name.empty())
		return false;
	// Installed whole (StateFlags' 4); one being downloaded or updated still counts, it can be started
	const unsigned long flags = std::strtoul(app->Get("StateFlags").c_str(), nullptr, 10);
	if(!(flags & 4))
		return false;
	// Steam's own tools: Proton, its runtimes, the redistributables, SteamVR
	static const std::set<unsigned long> tools = { 228980, 1070560, 1391110, 1628350, 1826330, 1161040, 250820 };
	const std::string lower = Lower(name);
	if(tools.count(appid) || lower == "proton" || StartsWith(lower, "proton ") || StartsWith(lower, "steam linux runtime")
		|| StartsWith(lower, "steamworks common redistributables") || StartsWith(lower, "steamvr"))
		return false;
	out.appid = static_cast<uint32_t>(appid);
	out.name = name;
	return true;
}

void SortSteamGames(std::vector<GcGame> &games)
{
	std::sort(games.begin(), games.end(), [](const GcGame &a, const GcGame &b) {
		const std::string la = Lower(a.name), lb = Lower(b.name);
		return la != lb ? la < lb : a.appid < b.appid;
	});
	std::set<uint32_t> seen;
	games.erase(std::remove_if(games.begin(), games.end(), [&seen](const GcGame &g) { return !seen.insert(g.appid).second; }),
		games.end());
	if(games.size() > kGcMaxGames)
		games.resize(kGcMaxGames);
}

} // namespace coplay
