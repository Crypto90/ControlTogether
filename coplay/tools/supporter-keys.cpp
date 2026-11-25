// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The project's supporter keys (coplay/include/coplay/supporter.h, docs/supporters.md), for
// whoever runs the project:
//
//   supporter-keys new <private-key-file>
//       Makes the project's key pair. Writes the private key into the file (readable only by
//       you; an existing file is never overwritten) and prints the public key, which goes into
//       the build (PSRPT_SUPPORTER_PUBKEY) and the servers' settings. Keep the file safe and
//       backed up: whoever has it can make supporter keys, and without it no key can be made
//       that today's apps take.
//   supporter-keys public <private-key-file>
//       Prints the public key of that private key again.
//   supporter-keys issue <private-key-file> (--days N | --until YYYY-MM-DD) [--id ID]
//       Prints a supporter key valid for N days from now, or until the end of that day (UTC).
//       Without --id a new supporter; with the id of an earlier key, the same supporter again
//       (their room link stays theirs).
//   supporter-keys check <public-key> <key>
//       Says whether a key is valid, its id and until when.
//   supporter-keys pool <private-key-file> <pool-file> --ids N --until YYYY-MM
//       Signs keys ahead for the shop, so that a supporter who pays on Ko-fi gets their key at
//       once, without the private key ever being on the server. The pool holds N ids, and for
//       each id one key per month up to that month. A month's key runs until the 8th of the
//       next month, 00:00 UTC (a week for a late renewal). Run it again with the same file to add
//       ids or months: the lines in it stay, keys that ran out more than 35 days ago go. Each
//       line is "<id> <YYYY-MM> <expiry, Unix seconds> <key>". The server hands each paying
//       supporter one id and, month by month, that id's next key. The keys in the file are
//       valid keys: keep it private, like the keys you hand out.

#include <coplay/crypto.h>
#include <coplay/supporter.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

using namespace coplay;

static const char kFileHead[] = "# PSRemotePlayTogether supporter signing key. Keep it secret and backed up.";

static int Usage()
{
	std::fprintf(stderr,
		"supporter-keys new <private-key-file>\n"
		"supporter-keys public <private-key-file>\n"
		"supporter-keys issue <private-key-file> (--days N | --until YYYY-MM-DD) [--id ID]\n"
		"supporter-keys check <public-key> <key>\n"
		"supporter-keys pool <private-key-file> <pool-file> --ids N --until YYYY-MM\n");
	return 2;
}

static bool ReadPrivate(const char *path, SupporterPrivateKey &priv);
static std::string Date(int64_t t);

static int64_t MonthStart(int month_index)
{
	std::tm tm{};
	tm.tm_year = month_index / 12 - 1900;
	tm.tm_mon = month_index % 12;
	tm.tm_mday = 1;
#ifdef _WIN32
	return static_cast<int64_t>(_mkgmtime(&tm));
#else
	return static_cast<int64_t>(timegm(&tm));
#endif
}

static int MonthIndexOf(int64_t t)
{
	std::time_t tt = static_cast<std::time_t>(t);
	std::tm tm{};
#ifdef _WIN32
	gmtime_s(&tm, &tt);
#else
	gmtime_r(&tt, &tm);
#endif
	return (tm.tm_year + 1900) * 12 + tm.tm_mon;
}

static std::string MonthText(int month_index)
{
	char buf[16];
	std::snprintf(buf, sizeof(buf), "%04d-%02d", month_index / 12, month_index % 12 + 1);
	return buf;
}

static bool ParseMonth(const std::string &text, int &month_index)
{
	int year = 0, month = 0;
	char rest = 0;
	if(text.size() != 7 || std::sscanf(text.c_str(), "%4d-%2d%c", &year, &month, &rest) != 2 || year < 2000 || year > 9999 || month < 1 || month > 12)
		return false;
	month_index = year * 12 + month - 1;
	return true;
}

/** The key for one month runs until the 8th of the next month, 00:00 UTC. */
static int64_t PoolExpiry(int month_index)
{
	return MonthStart(month_index + 1) + 7 * 86400;
}

struct PoolLine
{
	std::string id;
	int month = 0;
	int64_t expires = 0;
	std::string key;
};

static int Pool(int argc, char **argv)
{
	if(argc < 4)
		return Usage();
	SupporterPrivateKey priv;
	SupporterPublicKey pub;
	if(!ReadPrivate(argv[2], priv) || !SupporterPublicFromPrivate(priv, pub))
		return 1;
	const std::string path = argv[3];
	long want_ids = -1;
	int until = -1;
	for(int i = 4; i + 1 < argc; i += 2)
	{
		const std::string opt = argv[i];
		const std::string val = argv[i + 1];
		if(opt == "--ids")
			want_ids = std::strtol(val.c_str(), nullptr, 10);
		else if(opt == "--until")
		{
			if(!ParseMonth(val, until))
				return Usage();
		}
		else
			return Usage();
	}
	const int64_t now = static_cast<int64_t>(std::time(nullptr));
	const int this_month = MonthIndexOf(now);
	if(want_ids < 1 || want_ids > 10000 || until < this_month || until > this_month + 60)
	{
		std::fprintf(stderr, "Say how many ids (--ids 1..10000) and up to which month (--until YYYY-MM, from this month to 5 years ahead)\n");
		return 2;
	}

	// What the file holds already: each line must be a key of this private key, or nothing is written
	std::vector<PoolLine> lines;
	std::vector<std::string> ids;
	std::set<std::string> known;
	size_t dropped = 0;
	{
		std::ifstream in(path);
		std::string text;
		size_t number = 0;
		while(std::getline(in, text))
		{
			number++;
			if(text.empty() || text[0] == '#')
				continue;
			char id[64] = {}, month[16] = {}, key[kMaxSupporterKeyText + 1] = {};
			long long expires = 0;
			PoolLine line;
			SupporterKey checked;
			if(std::sscanf(text.c_str(), "%63s %15s %lld %200s", id, month, &expires, key) != 4 || !ParseMonth(month, line.month)
				|| CheckSupporterKey(key, pub, 0, {}, &checked) != SupporterCheck::Valid || checked.id != id
				|| checked.expires != expires || expires != PoolExpiry(line.month))
			{
				std::fprintf(stderr, "%s, line %zu: not a key of this private key, or changed. Nothing written.\n", path.c_str(), number);
				return 1;
			}
			if(known.insert(id).second)
				ids.push_back(id);
			if(expires < now - 35 * 86400)
			{
				dropped++;
				continue;
			}
			line.id = id;
			line.expires = expires;
			line.key = key;
			lines.push_back(line);
		}
	}

	const size_t had_ids = ids.size();
	while(ids.size() < static_cast<size_t>(want_ids))
	{
		const std::string id = NewSupporterId();
		if(id.size() == 16 && known.insert(id).second)
			ids.push_back(id);
	}

	// For every id, the months after its last key up to `until`
	size_t added = 0;
	for(const std::string &id : ids)
	{
		int last = this_month - 1;
		for(const PoolLine &line : lines)
			if(line.id == id && line.month > last)
				last = line.month;
		for(int month = last + 1; month <= until; month++)
		{
			PoolLine line;
			line.id = id;
			line.month = month;
			line.expires = PoolExpiry(month);
			line.key = IssueSupporterKey(priv, id, line.expires);
			if(line.key.empty())
			{
				std::fprintf(stderr, "Could not sign a key. Nothing written.\n");
				return 1;
			}
			lines.push_back(line);
			added++;
		}
	}

	std::string out = "# PSRemotePlayTogether supporter keys signed ahead for the shop (docs/supporters.md).\n"
		"# Every line is a valid key: keep this file private. <id> <month> <expiry> <key>\n";
	for(const std::string &id : ids)
		for(const PoolLine &line : lines)
			if(line.id == id)
				out += line.id + " " + MonthText(line.month) + " " + std::to_string(line.expires) + " " + line.key + "\n";

	const std::string tmp = path + ".new";
#ifndef _WIN32
	unlink(tmp.c_str());
	int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
	bool ok = fd >= 0 && write(fd, out.data(), out.size()) == static_cast<ssize_t>(out.size());
	if(fd >= 0)
		close(fd);
	ok = ok && rename(tmp.c_str(), path.c_str()) == 0;
#else
	bool ok;
	{
		std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
		file << out;
		ok = file.good();
	}
	std::remove(path.c_str());
	ok = ok && std::rename(tmp.c_str(), path.c_str()) == 0;
#endif
	if(!ok)
	{
		std::fprintf(stderr, "Could not write %s\n", path.c_str());
		return 1;
	}
	std::printf("%s: %zu ids (%zu new), keys up to %s (until %s); %zu keys added, %zu that ran out removed.\n", path.c_str(), ids.size(),
		ids.size() - had_ids, MonthText(until).c_str(), Date(PoolExpiry(until)).c_str(), added, dropped);
	return 0;
}

static bool ReadPrivate(const char *path, SupporterPrivateKey &priv)
{
	std::ifstream in(path);
	std::string line;
	while(std::getline(in, line))
	{
		if(line.empty() || line[0] == '#')
			continue;
		std::vector<uint8_t> raw;
		if(Base64UrlDecode(line, raw) && raw.size() == priv.size())
		{
			std::memcpy(priv.data(), raw.data(), priv.size());
			return true;
		}
	}
	std::fprintf(stderr, "%s holds no supporter signing key\n", path);
	return false;
}

static std::string Date(int64_t t)
{
	std::time_t tt = static_cast<std::time_t>(t);
	std::tm tm{};
#ifdef _WIN32
	gmtime_s(&tm, &tt);
#else
	gmtime_r(&tt, &tm);
#endif
	char buf[32];
	std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M UTC", &tm);
	return buf;
}

int main(int argc, char **argv)
{
	if(argc < 3)
		return Usage();
	const std::string cmd = argv[1];
	if(cmd == "new")
	{
		SupporterPrivateKey priv;
		SupporterPublicKey pub;
		if(!GenerateSupporterKeyPair(priv, pub))
		{
			std::fprintf(stderr, "Could not make a key pair\n");
			return 1;
		}
		const std::string text = std::string(kFileHead) + "\n" + Base64UrlEncode(priv.data(), priv.size()) + "\n";
#ifndef _WIN32
		int fd = open(argv[2], O_WRONLY | O_CREAT | O_EXCL, 0600);
		if(fd < 0)
		{
			std::fprintf(stderr, "%s exists already or cannot be made: not overwritten\n", argv[2]);
			return 1;
		}
		bool ok = write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size());
		close(fd);
#else
		if(std::ifstream(argv[2]).good())
		{
			std::fprintf(stderr, "%s exists already: not overwritten\n", argv[2]);
			return 1;
		}
		std::ofstream out(argv[2], std::ios::binary);
		out << text;
		bool ok = out.good();
#endif
		if(!ok)
		{
			std::fprintf(stderr, "Could not write %s\n", argv[2]);
			return 1;
		}
		std::printf("Private key written to %s (back it up, keep it secret).\nPublic key: %s\n", argv[2], SupporterPublicKeyToText(pub).c_str());
		return 0;
	}
	if(cmd == "public")
	{
		SupporterPrivateKey priv;
		SupporterPublicKey pub;
		if(!ReadPrivate(argv[2], priv) || !SupporterPublicFromPrivate(priv, pub))
			return 1;
		std::printf("%s\n", SupporterPublicKeyToText(pub).c_str());
		return 0;
	}
	if(cmd == "issue")
	{
		SupporterPrivateKey priv;
		if(!ReadPrivate(argv[2], priv))
			return 1;
		std::string id;
		int64_t expires = 0;
		const int64_t now = static_cast<int64_t>(std::time(nullptr));
		for(int i = 3; i + 1 < argc; i += 2)
		{
			const std::string opt = argv[i];
			const std::string val = argv[i + 1];
			if(opt == "--id")
				id = val;
			else if(opt == "--days")
				expires = now + static_cast<int64_t>(std::atoi(val.c_str())) * 86400;
			else if(opt == "--until")
			{
				std::tm tm{};
				if(std::sscanf(val.c_str(), "%d-%d-%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday) != 3)
					return Usage();
				tm.tm_year -= 1900;
				tm.tm_mon -= 1;
				tm.tm_hour = 23;
				tm.tm_min = 59;
				tm.tm_sec = 59;
#ifdef _WIN32
				expires = static_cast<int64_t>(_mkgmtime(&tm));
#else
				expires = static_cast<int64_t>(timegm(&tm));
#endif
			}
			else
				return Usage();
		}
		if(expires <= now)
		{
			std::fprintf(stderr, "Say until when: --days N or --until YYYY-MM-DD (in the future)\n");
			return 2;
		}
		if(id.empty())
			id = NewSupporterId();
		const std::string key = IssueSupporterKey(priv, id, expires);
		if(key.empty())
		{
			std::fprintf(stderr, "Could not make the key (an id is 16 hex digits)\n");
			return 1;
		}
		std::printf("%s\n", key.c_str());
		std::fprintf(stderr, "id %s, valid until %s\n", id.c_str(), Date(expires).c_str());
		return 0;
	}
	if(cmd == "pool")
		return Pool(argc, argv);
	if(cmd == "check" && argc >= 4)
	{
		SupporterKey key;
		const SupporterCheck check = CheckSupporterKey(argv[3], argv[2], static_cast<int64_t>(std::time(nullptr)), {}, &key);
		std::printf("%s", SupporterCheckText(check));
		if(!key.id.empty())
			std::printf(": id %s, until %s", key.id.c_str(), Date(key.expires).c_str());
		std::printf("\n");
		return check == SupporterCheck::Valid ? 0 : 1;
	}
	return Usage();
}
