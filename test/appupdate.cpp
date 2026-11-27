// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The app updating itself, the parts that are only working out (gui/src/appupdate.cpp):
// which file is this computer's, which addresses are followed, what a .sha256 file says,
// the script for Windows, and the changelog taken apart.

#include "appupdate.h"

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace appupdate;

static int failures = 0;
static int checks = 0;

#define CHECK(what) \
	do { \
		checks++; \
		if(!(what)) \
		{ \
			failures++; \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #what); \
		} \
	} while(0)

static bool Has(const std::string &text, const std::string &part)
{
	return text.find(part) != std::string::npos;
}

static void Assets()
{
	CHECK(AssetName("0.5.1", "macos", "arm64") == "ControlTogether-0.5.1-macos-arm64.dmg");
	CHECK(AssetName("0.5.1", "windows", "x86_64") == "ControlTogether-0.5.1-windows-x64.zip");
	CHECK(AssetName("0.5.1", "linux", "x86_64") == "ControlTogether-0.5.1-linux-x86_64.AppImage");
	CHECK(AssetName("1.10.0", "linux", "arm64") == "ControlTogether-1.10.0-linux-aarch64.AppImage");
	// No build for these
	CHECK(AssetName("0.5.1", "macos", "x86_64").empty());
	CHECK(AssetName("0.5.1", "windows", "arm64").empty());
	CHECK(AssetName("0.5.1", "freebsd", "x86_64").empty());
	// A version is digits and dots, nothing else
	CHECK(AssetName("", "macos", "arm64").empty());
	CHECK(AssetName("0.5.1/../../x", "macos", "arm64").empty());
	CHECK(AssetName("0.5.1-rc1", "macos", "arm64").empty());
}

static void Addresses()
{
	const std::string base = "https://github.com/Crypto90/ControlTogether/releases/download/";
	CHECK(TrustedUrl(base + "v0.5.1/ControlTogether-0.5.1-macos-arm64.dmg"));
	CHECK(TrustedUrl(base + "v0.5.1/ControlTogether-0.5.1-macos-arm64.dmg.sha256"));
	// The project's address before 0.9.0, which GitHub sends on
	CHECK(TrustedUrl("https://github.com/Crypto90/PSRemotePlayTogether/releases/download/v0.8.3/PSRemotePlayTogether-0.8.3-macos-arm64.dmg"));
	CHECK(!TrustedUrl("https://github.com/Crypto90/PSRemotePlayTogether/releases/download/../x"));
	// Anything else is not followed
	CHECK(!TrustedUrl("http://github.com/Crypto90/ControlTogether/releases/download/v0.5.1/a.dmg"));
	CHECK(!TrustedUrl("https://github.com/Somebody/ControlTogether/releases/download/v0.5.1/a.dmg"));
	CHECK(!TrustedUrl("https://github.com.evil.example/Crypto90/ControlTogether/releases/download/v0.5.1/a.dmg"));
	CHECK(!TrustedUrl("https://evil.example/?https://github.com/Crypto90/ControlTogether/releases/download/v0.5.1/a.dmg"));
	CHECK(!TrustedUrl(base + "v0.5.1/../../../../Somebody/else/a.dmg"));
	CHECK(!TrustedUrl(base + "v0.5.1/a.dmg?x=1"));
	CHECK(!TrustedUrl(base + "v0.5.1/a.dmg#x"));
	CHECK(!TrustedUrl(base + "v0.5.1/a%2e%2e.dmg"));
	CHECK(!TrustedUrl(base));
	CHECK(!TrustedUrl(""));
	// A server of one's own, for trying, only when it is named
	CHECK(!TrustedUrl("http://127.0.0.1:8123/files/a.dmg"));
	CHECK(TrustedUrl("http://127.0.0.1:8123/files/a.dmg", "http://127.0.0.1:8123/"));
	CHECK(!TrustedUrl("http://127.0.0.1:8123/files/../a.dmg", "http://127.0.0.1:8123/"));
	CHECK(!TrustedUrl("http://127.0.0.1:9999/files/a.dmg", "http://127.0.0.1:8123/"));
}

static void Sums()
{
	const std::string sum = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
	const std::string big = "0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF";
	CHECK(Sha256For(sum + "  app.dmg\n", "app.dmg") == sum);
	CHECK(Sha256For(big + " *app.dmg\r\n", "app.dmg") == sum);
	CHECK(Sha256For(sum + "  dist/app.dmg\n", "app.dmg") == sum);
	CHECK(Sha256For(sum + "\n", "app.dmg") == sum);
	// Another file's sum is not this file's
	CHECK(Sha256For(sum + "  other.dmg\n", "app.dmg").empty());
	const std::string other = "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff";
	CHECK(Sha256For(other + "  other.dmg\n" + sum + "  app.dmg\n", "app.dmg") == sum);
	CHECK(Sha256For(other + "\n" + sum + "\n", "app.dmg").empty());
	CHECK(Sha256For("", "app.dmg").empty());
	CHECK(Sha256For("<html>not found</html>", "app.dmg").empty());
	CHECK(Sha256For(sum.substr(1) + "  app.dmg\n", "app.dmg").empty());
	CHECK(Sha256FromDigest("sha256:" + big) == sum);
	CHECK(Sha256FromDigest("sha512:" + sum).empty());
	CHECK(Sha256FromDigest("sha256:abc").empty());
	CHECK(Sha256FromDigest("").empty());
}

static void AppImages()
{
	const std::string asset = "ControlTogether-0.5.1-linux-x86_64.AppImage";
	// As downloaded, the name says the version: the new one says the new one
	CHECK(AppImageTarget("/home/me/Downloads/ControlTogether-0.5.0-linux-x86_64.AppImage", "0.5.0", asset) == "/home/me/Downloads/" + asset);
	// One named after the project's name before 0.9.0: the new one gets the new name
	CHECK(AppImageTarget("/home/me/Downloads/PSRemotePlayTogether-0.5.0-linux-x86_64.AppImage", "0.5.0", asset) == "/home/me/Downloads/" + asset);
	// A name of the user's own stays: something may point to it
	CHECK(AppImageTarget("/home/me/Applications/psrpt.AppImage", "0.5.0", asset) == "/home/me/Applications/psrpt.AppImage");
	CHECK(AppImageTarget("psrpt.AppImage", "0.5.0", asset) == "psrpt.AppImage");
	CHECK(AppImageTarget("/home/me/psrpt-0.5.0.AppImage", "", asset) == "/home/me/psrpt-0.5.0.AppImage");
}

static void SwapScript()
{
	const std::string script = AppImageSwapScript();
	// Everything it works on comes as an argument, quoted wherever it is used
	for(const char *arg : { "$1", "$2", "$3", "$4" })
	{
		for(size_t at = script.find(arg); at != std::string::npos; at = script.find(arg, at + 1))
			CHECK(at > 0 && script[at - 1] == '"' && script[at + 2] == '"');
	}
	CHECK(!Has(script, "$@") && !Has(script, "$*") && !Has(script, "`") && !Has(script, "$("));
	// It waits for the app, removes the old file only if there is one to remove, moves the game
	// computer's service only when told, and starts the new app last
	const size_t wait = script.find("while kill -0 \"$1\"");
	const size_t remove = script.find("if [ -n \"$3\" ]; then rm -f \"$3\"; fi");
	const size_t host = script.find("if [ \"$4\" = 1 ]; then \"$2\" psrpt-host install >/dev/null 2>&1 || true; fi");
	const size_t start = script.find("exec \"$2\"");
	CHECK(wait != std::string::npos && remove != std::string::npos && host != std::string::npos && start != std::string::npos);
	CHECK(wait < remove && remove < host && host < start);
	CHECK(script.size() == start + std::string("exec \"$2\"").size());
	// One line: it is handed to sh -c
	CHECK(!Has(script, "\n"));
}

static void Versions()
{
	CHECK(ReleaseVersion("v0.8.1") == "0.8.1");
	CHECK(ReleaseVersion("0.8.1") == "0.8.1");
	CHECK(ReleaseVersion("v1.10.0") == "1.10.0");
	CHECK(ReleaseVersion("v0.8.1-rc1").empty());
	CHECK(ReleaseVersion("v0.8.1/../x").empty());
	CHECK(ReleaseVersion("v").empty() && ReleaseVersion("").empty() && ReleaseVersion("v.1").empty() && ReleaseVersion("v1..2").empty());
	CHECK(NewerVersion("0.8.1", "0.8.0"));
	CHECK(NewerVersion("0.10.0", "0.9.9"));
	CHECK(NewerVersion("1.0", "0.99.99"));
	CHECK(NewerVersion("0.8.0.1", "0.8.0"));
	CHECK(!NewerVersion("0.8.0", "0.8.0"));
	CHECK(!NewerVersion("0.8", "0.8.0") && !NewerVersion("0.8.0", "0.8"));
	CHECK(!NewerVersion("0.7.9", "0.8.0"));
	// A build that is no release ("dev", "dev-1fb8b07") is never offered anything, and offers nothing
	CHECK(!NewerVersion("0.8.1", "dev") && !NewerVersion("dev", "0.8.0") && !NewerVersion("0.8.1", ""));
	// A part too long to count is not a crash
	CHECK(NewerVersion("99999999999999999999.0", "0.8.0") && !NewerVersion("0.8.0", "99999999999999999999.0"));
}

static void TestServer()
{
	CHECK(TestServerPrefix("http://127.0.0.1:8123/latest.json") == "http://127.0.0.1:8123/");
	CHECK(TestServerPrefix("http://localhost:8123/x/latest.json") == "http://localhost:8123/");
	CHECK(TestServerPrefix("HTTP://LOCALHOST:8123/latest.json") == "http://localhost:8123/");
	CHECK(TestServerPrefix("http://[::1]:8123/latest.json") == "http://[::1]:8123/");
	CHECK(TestServerPrefix("https://127.0.0.1/latest.json") == "https://127.0.0.1/");
	CHECK(TestServerPrefix("http://127.0.0.1:8123?x") == "http://127.0.0.1:8123/");
	// Anywhere else, nothing besides the project's releases is followed
	CHECK(TestServerPrefix("https://api.github.com/repos/Crypto90/ControlTogether/releases/latest").empty());
	CHECK(TestServerPrefix("http://192.168.1.5:8123/latest.json").empty());
	CHECK(TestServerPrefix("http://127.0.0.1.evil.example/latest.json").empty());
	CHECK(TestServerPrefix("http://127.0.0.1@evil.example/latest.json").empty());
	CHECK(TestServerPrefix("http://evil.example\\@127.0.0.1/").empty());
	CHECK(TestServerPrefix("http://127.0.0.1:80x/").empty());
	CHECK(TestServerPrefix("ftp://127.0.0.1/latest.json").empty());
	CHECK(TestServerPrefix("file:///tmp/latest.json").empty());
	CHECK(TestServerPrefix("").empty());
	// What it gives is what TrustedUrl takes
	const std::string also = TestServerPrefix("http://127.0.0.1:8123/latest.json");
	CHECK(TrustedUrl("http://127.0.0.1:8123/v0.9.0/controltogether-host-0.9.0-linux-x86_64.AppImage", also));
	CHECK(!TrustedUrl("http://127.0.0.1:8124/v0.9.0/controltogether-host-0.9.0-linux-x86_64.AppImage", also));
}

static void HostDownload()
{
	// Named after the program since 0.9.0 (the releases have psrpt-host-<version>-… too, for 0.8.x)
	CHECK(HostAssetName("0.9.0", "x86_64") == "controltogether-host-0.9.0-linux-x86_64.AppImage");
	CHECK(HostAssetName("0.9.0", "arm64") == "controltogether-host-0.9.0-linux-aarch64.AppImage");
	CHECK(HostAssetName("0.8.1", "i386").empty() && HostAssetName("", "x86_64").empty());
	CHECK(HostAssetName("0.8.1-rc1", "x86_64").empty() && HostAssetName("../0.8.1", "x86_64").empty());

	// Its place: XDG_DATA_HOME if it is an absolute path, else under the home
	CHECK(HostAppImagePath("", "/home/deck") == "/home/deck/.local/share/psrpt-host/psrpt-host.AppImage");
	CHECK(HostAppImagePath("", "/home/deck/") == "/home/deck/.local/share/psrpt-host/psrpt-host.AppImage");
	CHECK(HostAppImagePath("/data/me", "/home/deck") == "/data/me/psrpt-host/psrpt-host.AppImage");
	CHECK(HostAppImagePath("/data/me/", "/home/deck") == "/data/me/psrpt-host/psrpt-host.AppImage");
	CHECK(HostAppImagePath("relative/data", "/home/deck") == "/home/deck/.local/share/psrpt-host/psrpt-host.AppImage");
	CHECK(HostAppImagePath("", "").empty() && HostAppImagePath("", "relative").empty());
	CHECK(HostUnitPath("", "/home/deck") == "/home/deck/.config/systemd/user/psrpt-host.service");
	CHECK(HostUnitPath("/cfg", "/home/deck") == "/cfg/systemd/user/psrpt-host.service");

	// The program a unit starts, as the game computer wrote it before 0.9.0 (gui/host/hostsystem.cpp),
	// as it writes it since, and as a person might
	const std::string unit =
		"[Unit]\nDescription=PSRemotePlayTogether game computer (psrpt-host)\n\n[Service]\n"
		"ExecStart=/home/deck/Downloads/PSRemotePlayTogether-0.8.0-linux-x86_64.AppImage psrpt-host run\nRestart=always\n";
	CHECK(UnitProgram(unit) == "/home/deck/Downloads/PSRemotePlayTogether-0.8.0-linux-x86_64.AppImage");
	const std::string unit_090 =
		"[Unit]\nDescription=ControlTogether game computer (controltogether-host)\n\n[Service]\n"
		"ExecStart=/home/deck/Downloads/ControlTogether-0.9.0-linux-x86_64.AppImage controltogether-host run\nRestart=always\n";
	CHECK(UnitProgram(unit_090) == "/home/deck/Downloads/ControlTogether-0.9.0-linux-x86_64.AppImage");
	CHECK(UnitProgram("ExecStart=\"/home/deck/My Games/ControlTogether-0.9.0-linux-x86_64.AppImage\" controltogether-host run")
		== "/home/deck/My Games/ControlTogether-0.9.0-linux-x86_64.AppImage");
	CHECK(UnitProgram("[Service]\r\nExecStart=\"/home/deck/My Games/psrpt.AppImage\" psrpt-host run\r\n") == "/home/deck/My Games/psrpt.AppImage");
	CHECK(UnitProgram("[Service]\n  ExecStart = x\nExecStart=-/opt/psrpt-host run\n") == "/opt/psrpt-host");
	CHECK(UnitProgram("ExecStart=/home/deck/100%%/psrpt-host.AppImage run") == "/home/deck/100%/psrpt-host.AppImage");
	CHECK(UnitProgram("ExecStart=/home/deck/.local/share/psrpt-host/psrpt-host.AppImage") == "/home/deck/.local/share/psrpt-host/psrpt-host.AppImage");
	CHECK(UnitProgram("[Service]\n#ExecStart=/old\nRestart=always\n").empty());
	CHECK(UnitProgram("ExecStart=\"/unclosed run").empty());
	CHECK(UnitProgram("").empty());

	// A unit left pointing at an AppImage of the app that an update removed
	const std::string running = "/home/deck/Downloads/ControlTogether-0.8.1-linux-x86_64.AppImage";
	CHECK(StaleAppUnit(unit, running, false));
	// Not while the file is there, not when it is the running one, not for anything but the app's own AppImages
	CHECK(!StaleAppUnit(unit, running, true));
	CHECK(!StaleAppUnit(unit, "/home/deck/Downloads/PSRemotePlayTogether-0.8.0-linux-x86_64.AppImage", false));
	// One of the AppImages named after the project's name since 0.9.0, whichever word for the game
	// computer its command has (psrpt-host before 0.9.0, controltogether-host since)
	CHECK(StaleAppUnit("ExecStart=/home/deck/Downloads/ControlTogether-0.9.0-linux-x86_64.AppImage psrpt-host run", running, false));
	const std::string running_091 = "/home/deck/Downloads/ControlTogether-0.9.1-linux-x86_64.AppImage";
	// An app of 0.8.x updated itself to 0.9.0 from the file under the old name, whose game computer wrote the new word
	CHECK(StaleAppUnit("ExecStart=/home/deck/Downloads/PSRemotePlayTogether-0.9.0-linux-x86_64.AppImage controltogether-host run", running_091, false));
	CHECK(StaleAppUnit(unit_090, running_091, false));
	CHECK(!StaleAppUnit(unit_090, running_091, true));
	CHECK(!StaleAppUnit(unit_090, "/home/deck/Downloads/ControlTogether-0.9.0-linux-x86_64.AppImage", false));
	CHECK(!StaleAppUnit("ExecStart=/home/deck/.local/share/psrpt-host/psrpt-host.AppImage run", running, false));
	CHECK(!StaleAppUnit("ExecStart=/home/deck/psrpt.AppImage psrpt-host run", running, false));
	CHECK(!StaleAppUnit("ExecStart=/usr/bin/psrpt-host run", running, false));
	CHECK(!StaleAppUnit("", running, false));
	CHECK(!StaleAppUnit(unit, "", false));
}

static void WindowsScript()
{
	const std::string script = WindowsSwapScript();
	// What it works on is in its environment, so the script itself is the same every time and plain ASCII
	for(char c : script)
		CHECK(static_cast<unsigned char>(c) < 128);
	const std::string pid = std::string("%") + kSwapPid + "%", app = std::string("%") + kSwapApp + "%",
		fresh = std::string("%") + kSwapNew + "%", stage = std::string("%") + kSwapStage + "%", exe = std::string("%") + kSwapExe + "%";
	const std::string old = "%PSRPT_UPDATE_OLD%";
	CHECK(Has(script, "set \"PSRPT_UPDATE_OLD=" + app + ".old\"\r\n"));
	CHECK(Has(script, "tasklist.exe\" /FI \"PID eq " + pid + "\" /NH"));
	CHECK(Has(script, "find.exe\" \" " + pid + " \""));
	// Nothing comes as an argument: cmd would take a % in a folder's name for a variable
	CHECK(!Has(script, "%1") && !Has(script, "%~1") && !Has(script, "%*"));
	// Every name of a file or folder stands in quotes
	for(const std::string &name : { app, fresh, stage, old })
	{
		for(size_t at = script.find(name); at != std::string::npos; at = script.find(name, at + 1))
			CHECK(at > 0 && (script[at - 1] == '"' || script[at - 1] == '='));
	}
	// It leaves the app's folder before it moves it, and uses Windows' own tools
	const size_t leave = script.find("cd /d \"%~dp0\"");
	// The old folder goes aside before the new one comes, and comes back if that fails
	const size_t aside = script.find("move \"" + app + "\" \"" + old + "\"");
	const size_t swap = script.find("move \"" + fresh + "\" \"" + app + "\"");
	const size_t back = script.find("move \"" + old + "\" \"" + app + "\"");
	const std::string starts = "start \"\" /d \"" + app + "\" \"" + app + "\\" + exe + "\"";
	const size_t start = script.find("\r\n" + starts);
	CHECK(leave != std::string::npos && aside != std::string::npos && swap != std::string::npos && back != std::string::npos && start != std::string::npos);
	CHECK(leave < aside && aside < swap && swap < back && back < start);
	CHECK(Has(script, "set \"PSRPT_UPDATE_SYS=%SystemRoot%\\System32\"\r\n"));
	// A game computer's service stops before the old folder moves, and starts again from the new one
	const size_t host_stop = script.find("taskkill.exe\" /F /IM psrpt-host.exe");
	const size_t host_start = script.find("\\psrpt-host.exe\" run", swap);
	CHECK(host_stop != std::string::npos && host_stop < aside && host_start != std::string::npos);
	CHECK(!Has(script, " tasklist ") && !Has(script, "| find ") && !Has(script, "\nping "));
	// Each step is judged by where the folders are, not by what move says of itself
	CHECK(Has(script, "if not exist \"" + app + "\\\" goto swap\r\n"));
	CHECK(Has(script, "if exist \"" + app + "\\" + exe + "\" goto done\r\n"));
	// The app is started again whether it worked or not (if it is there), but not while it still runs;
	// when it did not work, the one that ran, under its own program's name (0.9.0 renamed the project)
	const std::string was = std::string("%") + kSwapWas + "%";
	CHECK(Has(script, "if \"" + was + "\"==\"\" set \"PSRPT_UPDATE_WAS=" + exe + "\"\r\n"));
	CHECK(Has(script, "if exist \"" + app + "\\" + was + "\" goto failed\r\n"));
	const std::string starts_was = "start \"\" /d \"" + app + "\" \"" + app + "\\" + was + "\"";
	const size_t again = script.find("if exist \"" + app + "\\" + was + "\" " + starts_was, start + 1);
	const size_t giveup = script.find(":giveup");
	CHECK(again != std::string::npos && giveup != std::string::npos && again < giveup);
	CHECK(script.find("start ", giveup) == std::string::npos);
	// Lines as Windows ends them, and no block with brackets around a variable that changes
	CHECK(!Has(script, ") else") && !Has(script, "(\r\n"));
	for(size_t i = 0; i < script.size(); i++)
	{
		if(script[i] == '\n')
			CHECK(i > 0 && script[i - 1] == '\r');
	}
	// Every label that is jumped to is there
	for(const char *label : { "wait", "gone", "aside", "swap", "place", "back", "done", "failed", "giveup", "end" })
	{
		CHECK(Has(script, std::string("\r\n:") + label + "\r\n"));
		CHECK(Has(script, std::string("goto ") + label + "\r\n"));
	}
	// And nothing is jumped to that is not there
	for(size_t at = script.find("goto "); at != std::string::npos; at = script.find("goto ", at + 1))
	{
		const size_t end = script.find("\r\n", at);
		CHECK(Has(script, "\r\n:" + script.substr(at + 5, end - at - 5) + "\r\n"));
	}
	// Every variable it reads is one it was given or has set itself
	for(size_t at = script.find("%PSRPT_UPDATE_"); at != std::string::npos; at = script.find("%PSRPT_UPDATE_", at + 1))
	{
		const size_t end = script.find('%', at + 1);
		const std::string name = script.substr(at + 1, end - at - 1);
		CHECK(name == kSwapPid || name == kSwapApp || name == kSwapNew || name == kSwapStage || name == kSwapExe
			|| Has(script, "set \"" + name + "=") || Has(script, "set " + name + "="));
	}
	// It ends by removing itself, on one line
	CHECK(Has(script, "\r\ndel \"%~f0\" >nul 2>&1 & exit\r\n"));
}

static void Changelog()
{
	const std::string text =
		"# Changelog\n"
		"\n"
		"What changed in each release.\n"
		"\n"
		"## 0.5.1\n"
		"\n"
		"- **New: play with mouse and keyboard.** Switch on **The mouse aims**.\n"
		"- **Every key can be changed**, up to three for each button.\n"
		"- A line with nothing in bold, and `code` in it.\n"
		"- **Good to know:** a console game reads a stick as how fast to turn.\n"
		"\n"
		"## 0.5.0\n"
		"\n"
		"- **New: the intro film.** What the app is for,\n"
		"  on a second line.\n"
		"\n"
		"## 0.4.3\n";
	const std::vector<Version> versions = ParseChangelog(text);
	CHECK(versions.size() == 3);
	if(versions.size() != 3)
		return;
	CHECK(versions[0].version == "0.5.1");
	CHECK(versions[0].changes.size() == 4);
	if(versions[0].changes.size() == 4)
	{
		const Change &first = versions[0].changes[0];
		CHECK(first.is_new && !first.is_note);
		CHECK(first.title == "Play with mouse and keyboard.");
		CHECK(first.text == " Switch on **The mouse aims**.");
		const Change &second = versions[0].changes[1];
		CHECK(!second.is_new && second.title == "Every key can be changed");
		CHECK(second.text == ", up to three for each button.");
		const Change &third = versions[0].changes[2];
		CHECK(third.title.empty() && third.text == "A line with nothing in bold, and `code` in it.");
		CHECK(versions[0].changes[3].is_note);
	}
	CHECK(versions[1].version == "0.5.0");
	CHECK(versions[1].changes.size() == 1);
	if(versions[1].changes.size() == 1)
		CHECK(versions[1].changes[0].text == " What the app is for, on a second line.");
	CHECK(versions[2].version == "0.4.3" && versions[2].changes.empty());
	CHECK(ParseChangelog("").empty());
	CHECK(ParseChangelog("no headings\n- an entry\n").empty());

	// A release's notes: only the list under "What's new"
	const std::string notes =
		"**Play your games together.**\n\n"
		"## What's new\n\n"
		"- **New: one.** Text.\n"
		"- Two.\n\n"
		"## Downloads\n\n"
		"| System | File |\n"
		"- not this\n";
	const std::vector<Change> changes = ParseReleaseNotes(notes);
	CHECK(changes.size() == 2);
	if(changes.size() == 2)
	{
		CHECK(changes[0].is_new && changes[0].title == "One.");
		CHECK(changes[1].title.empty() && changes[1].text == "Two.");
	}
	CHECK(ParseReleaseNotes("## Downloads\n- x\n").empty());
}

static void Html()
{
	CHECK(InlineHtml("plain") == "plain");
	CHECK(InlineHtml("a **b** c") == "a <b>b</b> c");
	CHECK(InlineHtml("run `share \"<x>\"` now") == "run <code>share \"&lt;x&gt;\"</code> now");
	// What comes from the internet stays text
	CHECK(InlineHtml("<img src=x onerror=y> & <a href='z'>") == "&lt;img src=x onerror=y&gt; &amp; &lt;a href='z'&gt;");
	CHECK(InlineHtml("**left open") == "<b>left open</b>");
	CHECK(InlineHtml("`a ** b`") == "<code>a ** b</code>");
	CHECK(InlineHtml("one * star") == "one * star");
}

int main()
{
	Assets();
	Addresses();
	Sums();
	AppImages();
	SwapScript();
	Versions();
	TestServer();
	HostDownload();
	WindowsScript();
	Changelog();
	Html();
	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
