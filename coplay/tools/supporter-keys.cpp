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
		"supporter-keys check <public-key> <key>\n");
	return 2;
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
