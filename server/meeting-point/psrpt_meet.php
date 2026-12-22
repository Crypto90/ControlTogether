<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ControlTogether meeting point.
//
// Lets a friend join a host whose router has no forwarded port: host and guest
// each leave a short note here that says under which addresses they can be
// reached, read the other side's note, and then connect to each other directly.
// Nothing of a session ever passes through this file; it only keeps the notes,
// for half a minute.
//
// The notes are sealed with a key that only the people with the invite have.
// This script cannot read them, and the name of a "room" cannot be turned back
// into that key. A host also shows a token of its own: while its note is here, and for
// up to ten minutes after its last one, no other host gets into the room or sees who
// wants to join. It stores no IP addresses and writes no log of its own. With
// PSRPT_MEET_STATS_DIR set it counts, per day, how many sessions met here: numbers
// only, nothing about which session or who.
//
// One file, no dependencies, PHP 7.4 or newer. README.md next to it says how to
// install it and what to tell a reverse proxy. The protocol is described in
// coplay/include/coplay/meet.h and docs/nat-traversal.md of the project:
// https://github.com/Crypto90/ControlTogether
//
// Request (POST, form fields):
//     v=1  room=<22 characters>  id=<16 hex digits>  role=h|g  note=<sealed note, or empty to remove it>
//     token=<32 hex digits>                a host's own, the same as long as it shares (older apps send none)
// Answer (text/plain):
//     psrpt-meet 1
//     poll 3000
//     note <a note of the other role>      (one line per note)
//     taken 1                              (to a host: another one holds the room, nothing was kept)

declare(strict_types=1);

// ------------------------------------------------------------------ settings
//
// Each one can also be set as an environment variable of the same name, or in a file
// psrpt_meet.config.php next to this one that returns them as an array, for example
//     <?php return ['PSRPT_MEET_DIR' => '/var/lib/psrpt-meet'];
// (an environment variable wins over the file, the file over the value here), so that this file
// can be replaced by a newer one as it is.

/** Folder for the notes. Empty: "psrpt-meet" in the system's temporary folder. Must not be reachable from the web. */
const PSRPT_MEET_DIR = '';
/** Seconds a note stays when it is not posted again. Hosts post every PSRPT_MEET_POLL_MS. */
const PSRPT_MEET_TTL = 30;
/**
 * Seconds a room is kept at most for its host after that host's last note, if it showed a token: as long as
 * it was here (PSRPT_MEET_TTL at least), so that a short outage does not give the room to whoever asks next. An app waits up to five minutes between two tries while the
 * meeting point does not answer. Where this server is full, rooms with nothing else in them go first.
 */
const PSRPT_MEET_OWNER_TTL = 600;
/** How often a sharing host is asked to come back, in milliseconds. Raise it if the server gets busy. */
const PSRPT_MEET_POLL_MS = 3000;
/** Sessions that can have notes here at the same time. One uses a few hundred bytes, at most 12 KB. */
const PSRPT_MEET_MAX_ROOMS = 5000;
/**
 * Hosts per room (there is one; a second slot covers an older app that restarted at another address), the
 * notes of each (its own, and its answers to browsers), and guests' notes.
 */
const PSRPT_MEET_MAX_HOSTS = 2;
const PSRPT_MEET_HOST_NOTES = 2;
const PSRPT_MEET_MAX_GUESTS = 10;
/**
 * New rooms one address may open in ten minutes, and as many from before that it may keep here in them;
 * '0': no limit. Keeps one address from filling this server. A room is opened when a session starts, or
 * when a guest comes before its host: far fewer than this even where many players share one address. Of
 * an IPv6 address the first 64 bits count, and four times as many rooms for the first 48. Counted under
 * a keyed hash of the address that changes every day; the address itself is written nowhere.
 */
const PSRPT_MEET_ROOMS_PER_ADDRESS = '60';
/**
 * The header a reverse proxy passes the client's address in ('X-Forwarded-For', 'X-Real-IP'); empty: the
 * connection's own. Behind a proxy that is not named here everybody would count as one: connections
 * from a private address are not limited then.
 */
const PSRPT_MEET_CLIENT_HEADER = '';
/** Longest note, in characters. The app's notes have about 150, those for a web browser up to 700. */
const PSRPT_MEET_MAX_NOTE = 1024;
/** Shortest note that opens a room: a browser's seal and the first bytes of what it holds (31 bytes). */
const PSRPT_MEET_MIN_NOTE = 42;
/**
 * For friends who join from a web browser: the page they open is served from somewhere
 * else and may only read this script's answers if they carry the header
 * "Access-Control-Allow-Origin". '*' sends it for every page (fine: there are no cookies
 * here, and a note is of no use without the invite), an address such as
 * 'https://example.org' for that page only. Empty sends none: for a server whose
 * reverse proxy adds the header already, because two of them count as none.
 */
const PSRPT_MEET_CORS = '';
/**
 * Web pages that may use this meeting point from a browser, comma-separated origins such as
 * 'https://example.org'. Empty: every page. A browser says which page a request comes from
 * ("Origin"); one from any other page is refused with 403. The app sends no Origin and is never
 * refused by this. Another project's page (a fork) is meant to use a meeting point of its own.
 */
const PSRPT_MEET_ORIGINS = '';
/**
 * Folder for a count of each day, one small file per day (UTC): how many sessions began here, how
 * many guests found their host here, the most sessions at once, and from apps that say it how many
 * friends got in and how many could not. Numbers only: no room, note, id or address. Empty: nothing
 * is counted. Must not be reachable from the web.
 */
const PSRPT_MEET_STATS_DIR = '';

/** The settings of psrpt_meet.config.php next to this file, if there is one. */
function psrpt_meet_config(): array
{
    static $config = null;
    if ($config === null) {
        $file = __DIR__ . DIRECTORY_SEPARATOR . 'psrpt_meet.config.php';
        $read = is_file($file) ? include $file : [];
        $config = is_array($read) ? $read : [];
    }
    return $config;
}

function psrpt_meet_setting(string $name, $default)
{
    $value = getenv($name);
    if ($value === false || $value === '') {
        $config = psrpt_meet_config();
        $value = isset($config[$name]) && is_scalar($config[$name]) ? (string) $config[$name] : '';
    }
    if ($value === '') {
        return $default;
    }
    return is_int($default) ? max(1, (int) $value) : $value;
}

/** Whether the request may come in: from the app (no Origin), or from a page on the list. */
function psrpt_meet_origin_allowed(): bool
{
    $list = trim((string) psrpt_meet_setting('PSRPT_MEET_ORIGINS', PSRPT_MEET_ORIGINS));
    $origin = $_SERVER['HTTP_ORIGIN'] ?? null;
    if ($list === '' || !is_string($origin)) {
        return true;
    }
    foreach (explode(',', $list) as $allowed) {
        if (strcasecmp(rtrim(trim($allowed), '/'), $origin) === 0) {
            return true;
        }
    }
    return false;
}

function psrpt_meet_answer(int $status, array $lines): void
{
    http_response_code($status);
    header('Content-Type: text/plain; charset=utf-8');
    header('Cache-Control: no-store');
    header('X-Content-Type-Options: nosniff');
    header('X-Robots-Tag: noindex, nofollow');
    $cors = (string) psrpt_meet_setting('PSRPT_MEET_CORS', PSRPT_MEET_CORS);
    if ($cors !== '' && preg_match('/^(\*|https?:\/\/[A-Za-z0-9.:\[\]-]+)$/', $cors)) {
        header('Access-Control-Allow-Origin: ' . $cors);
    }
    echo "psrpt-meet 1\n";
    foreach ($lines as $line) {
        echo $line, "\n";
    }
    exit;
}

/** The folder with the notes, created on first use; null if that is not possible. */
function psrpt_meet_dir(): ?string
{
    $dir = (string) psrpt_meet_setting('PSRPT_MEET_DIR', PSRPT_MEET_DIR);
    if ($dir === '') {
        $dir = rtrim(sys_get_temp_dir(), '/\\') . DIRECTORY_SEPARATOR . 'psrpt-meet';
    }
    if (!is_dir($dir) && !@mkdir($dir, 0700, true) && !is_dir($dir)) {
        return null;
    }
    return is_writable($dir) ? $dir : null;
}

/** Now and then: removes the files of rooms that nobody has written to for $age seconds. */
function psrpt_meet_sweep(string $dir, int $age): void
{
    $limit = time() - $age;
    foreach (new FilesystemIterator($dir, FilesystemIterator::SKIP_DOTS) as $file) {
        if (!$file->isFile() || $file->getExtension() !== 'room' || $file->getMTime() >= $limit) {
            continue;
        }
        // Only when nobody is working on it right now
        $handle = @fopen($file->getPathname(), 'c+');
        if (!$handle) {
            continue;
        }
        if (flock($handle, LOCK_EX | LOCK_NB)) {
            clearstatcache(true, $file->getPathname());
            if (@filemtime($file->getPathname()) < $limit) {
                @unlink($file->getPathname());
            }
            flock($handle, LOCK_UN);
        }
        fclose($handle);
    }
}

/** How long after its last note a room is kept for its host: as long as that was here, at most $owner_ttl. */
function psrpt_meet_kept_for(array $kept, int $ttl, int $owner_ttl): int
{
    $since = is_int($kept['since'] ?? null) ? $kept['since'] : $kept['t'];
    return min($owner_ttl, max($ttl, $kept['t'] - $since));
}

/** The rooms here, of whatever age. */
function psrpt_meet_rooms(string $dir): int
{
    $rooms = 0;
    foreach (new FilesystemIterator($dir, FilesystemIterator::SKIP_DOTS) as $file) {
        $rooms += $file->getExtension() === 'room' ? 1 : 0;
    }
    return $rooms;
}

/** The folder of what is counted for each address, apart from the rooms; null when there can be none. */
function psrpt_meet_limits_dir(string $dir): ?string
{
    $limits = $dir . DIRECTORY_SEPARATOR . 'limits';
    return is_dir($limits) || @mkdir($limits, 0700) || is_dir($limits) ? $limits : null;
}

/** An IPv4 address as it is, also where a listener for both families gives it as IPv6 ("::ffff:192.0.2.1"). */
function psrpt_meet_plain_address(string $address): string
{
    $bytes = filter_var($address, FILTER_VALIDATE_IP, FILTER_FLAG_IPV6) !== false ? (string) inet_pton($address) : '';
    return strncmp($bytes, str_repeat("\0", 10) . "\xff\xff", 12) === 0 ? (string) inet_ntop(substr($bytes, 12)) : $address;
}

/**
 * Who asks: a keyed hash of the client's address that changes every day (the key is a random file in the
 * folder). Of an IPv6 address the first 64 bits, and as a second one the first 48. Empty when nobody can
 * tell: a private address that no header explains is most likely a reverse proxy, and so everybody.
 */
function psrpt_meet_client(string $dir): array
{
    $address = '';
    $header = (string) psrpt_meet_setting('PSRPT_MEET_CLIENT_HEADER', PSRPT_MEET_CLIENT_HEADER);
    if ($header !== '') {
        $passed = $_SERVER['HTTP_' . strtoupper(str_replace('-', '_', $header))] ?? '';
        $list = explode(',', is_string($passed) ? $passed : '');
        $address = trim((string) end($list));
    }
    $address = psrpt_meet_plain_address($address);
    if (filter_var($address, FILTER_VALIDATE_IP) === false) {
        $address = psrpt_meet_plain_address((string) ($_SERVER['REMOTE_ADDR'] ?? ''));
        if (filter_var($address, FILTER_VALIDATE_IP, FILTER_FLAG_NO_PRIV_RANGE | FILTER_FLAG_NO_RES_RANGE) === false) {
            return [];
        }
    }
    $limits = psrpt_meet_limits_dir($dir);
    if ($limits === null) {
        return [];
    }
    $who = [$address];
    if (filter_var($address, FILTER_VALIDATE_IP, FILTER_FLAG_IPV6) !== false) {
        $bytes = (string) inet_pton($address);
        $who = [bin2hex(substr($bytes, 0, 8)), bin2hex(substr($bytes, 0, 6))];
    }
    $key_path = $limits . DIRECTORY_SEPARATOR . 'key';
    $key = @file_get_contents($key_path);
    if (!is_string($key) || strlen($key) !== 32) {
        $key = random_bytes(32);
        $temp = $key_path . '.' . bin2hex(random_bytes(4)) . '.tmp';
        if (@file_put_contents($temp, $key) === false || !@rename($temp, $key_path)) {
            @unlink($temp);
        }
        $kept = @file_get_contents($key_path);
        $key = is_string($kept) && strlen($kept) === 32 ? $kept : $key;
    }
    $hashes = [];
    foreach ($who as $one) {
        $hashes[] = hash_hmac('sha256', gmdate('Y-m-d') . ' ' . $one, $key);
    }
    return $hashes;
}

/** Counts one more in a file: true while there were fewer than $most, also when nothing can be counted. */
function psrpt_meet_take(string $path, int $most): bool
{
    $handle = @fopen($path, 'c+');
    if (!$handle) {
        return true;
    }
    if (!flock($handle, LOCK_EX)) {
        fclose($handle);
        return true;
    }
    $count = (int) stream_get_contents($handle);
    $taken = $count < $most;
    if ($taken) {
        rewind($handle);
        ftruncate($handle, 0);
        fwrite($handle, (string) ($count + 1));
        fflush($handle);
    }
    flock($handle, LOCK_UN);
    fclose($handle);
    return $taken;
}

/** Whether this client may open one more room now, or keep one more from before (PSRPT_MEET_ROOMS_PER_ADDRESS). */
function psrpt_meet_may_have(string $dir, array $client, bool $from_before): bool
{
    $most = (int) psrpt_meet_setting('PSRPT_MEET_ROOMS_PER_ADDRESS', PSRPT_MEET_ROOMS_PER_ADDRESS);
    $limits = $most > 0 && $client ? psrpt_meet_limits_dir($dir) : null;
    if ($limits === null) {
        return true;
    }
    $folder = $limits . DIRECTORY_SEPARATOR . 'rate-' . intdiv(time(), 600);
    if (!is_dir($folder)) {
        if (!@mkdir($folder, 0700) && !is_dir($folder)) {
            return true;
        }
        // The ten minutes before are over
        foreach (glob($limits . DIRECTORY_SEPARATOR . 'rate-*', GLOB_ONLYDIR) ?: [] as $old) {
            if ($old !== $folder) {
                foreach (glob($old . DIRECTORY_SEPARATOR . '*') ?: [] as $file) {
                    @unlink($file);
                }
                @rmdir($old);
            }
        }
    }
    foreach ($client as $coarser => $who) {
        if (!psrpt_meet_take($folder . DIRECTORY_SEPARATOR . $who . ($from_before ? '-kept' : ''), $coarser ? 4 * $most : $most)) {
            return false;
        }
    }
    return true;
}

/** An id counted up by one: under this one an app without a token leaves its host's second note. */
function psrpt_meet_next_id(string $id): string
{
    for ($i = strlen($id) - 1; $i >= 0; $i--) {
        if ($id[$i] !== 'f') {
            $id[$i] = dechex(hexdec($id[$i]) + 1);
            break;
        }
        $id[$i] = '0';
    }
    return $id;
}

/** The folder for the day's counts, created on first use; null when nothing is counted. */
function psrpt_meet_stats_dir(): ?string
{
    $dir = (string) psrpt_meet_setting('PSRPT_MEET_STATS_DIR', PSRPT_MEET_STATS_DIR);
    if ($dir === '' || (!is_dir($dir) && !@mkdir($dir, 0700, true) && !is_dir($dir))) {
        return null;
    }
    return is_writable($dir) ? $dir : null;
}

/**
 * Adds to the day's count: $add to what is there, $most kept as the day's highest. Never in the way
 * of a note: what cannot be counted is not counted.
 */
function psrpt_meet_count(string $stats, array $add, array $most = []): void
{
    $day = gmdate('Y-m-d');
    $handle = @fopen($stats . DIRECTORY_SEPARATOR . 'meet-' . $day . '.json', 'c+');
    if (!$handle) {
        return;
    }
    if (flock($handle, LOCK_EX)) {
        $read = json_decode((string) stream_get_contents($handle), true);
        $counts = ['v' => 1, 'day' => $day, 'sessions' => 0, 'guests' => 0, 'peak' => 0, 'telling' => 0,
            'joined' => 0, 'friends_in' => 0, 'friends_out' => 0];
        foreach (is_array($read) ? $read : [] as $name => $value) {
            if (isset($counts[$name]) && is_int($value) && $name !== 'v') {
                $counts[$name] = $value;
            }
        }
        $counts['day'] = $day;
        foreach ($add as $name => $value) {
            $counts[$name] += $value;
        }
        foreach ($most as $name => $value) {
            $counts[$name] = max($counts[$name], $value);
        }
        rewind($handle);
        ftruncate($handle, 0);
        fwrite($handle, json_encode($counts));
        fflush($handle);
        flock($handle, LOCK_UN);
    }
    fclose($handle);
}

/** A small number of a host's tally ("in", "out"): 0 for none or anything else, at most 16 at once. */
function psrpt_meet_number(string $name): int
{
    $value = $_POST[$name] ?? '';
    return is_string($value) && preg_match('/^\d{1,3}$/', $value) ? min(16, (int) $value) : 0;
}

/** Sessions here right now: rooms with a host's note that is not too old. */
function psrpt_meet_sessions_now(string $dir, int $ttl): int
{
    $now = time();
    $sessions = 0;
    foreach (new FilesystemIterator($dir, FilesystemIterator::SKIP_DOTS) as $file) {
        if (!$file->isFile() || $file->getExtension() !== 'room' || $file->getMTime() < $now - $ttl) {
            continue;
        }
        $entries = json_decode((string) @file_get_contents($file->getPathname()), true);
        foreach (is_array($entries) ? $entries : [] as $entry) {
            if (is_array($entry) && ($entry['role'] ?? '') === 'h' && is_int($entry['t'] ?? null) && $now - $entry['t'] <= $ttl) {
                $sessions++;
                break;
            }
        }
    }
    return $sessions;
}

// ------------------------------------------------------------------ the request

if (!psrpt_meet_origin_allowed()) {
    psrpt_meet_answer(403, ['error this page may not use this meeting point: a page of its own runs its own (one PHP file)']);
}

$method = $_SERVER['REQUEST_METHOD'] ?? 'GET';
if ($method !== 'POST') {
    // Somebody looking with a browser, or a monitoring check. Answered with 200 on
    // purpose: many reverse proxies ban an address after a number of 4xx answers.
    psrpt_meet_answer(200, ['info ControlTogether meeting point. Nothing to see here: the app talks to it.']);
}

$version = $_POST['v'] ?? '';
$room = $_POST['room'] ?? '';
$id = $_POST['id'] ?? '';
$role = $_POST['role'] ?? '';
$note = $_POST['note'] ?? '';
$token = $_POST['token'] ?? '';
$max_note = PSRPT_MEET_MAX_NOTE;

if (!is_string($version) || !is_string($room) || !is_string($id) || !is_string($role) || !is_string($note) || !is_string($token)
    || !preg_match('/^[A-Za-z0-9_-]{22}$/', $room)
    || !preg_match('/^[0-9a-f]{16}$/', $id)
    || ($role !== 'h' && $role !== 'g')
    || strlen($note) > $max_note
    || ($note !== '' && !preg_match('/^[A-Za-z0-9_-]+$/', $note))
    || ($token !== '' && !preg_match('/^[0-9a-f]{32}$/', $token))) {
    psrpt_meet_answer(400, ['error malformed request']);
}
if ($version !== '1') {
    // 200: an app that is newer than this file has done nothing wrong
    psrpt_meet_answer(200, ['error this meeting point only knows version 1 of the protocol']);
}

$ttl = (int) psrpt_meet_setting('PSRPT_MEET_TTL', PSRPT_MEET_TTL);
$poll = (int) psrpt_meet_setting('PSRPT_MEET_POLL_MS', PSRPT_MEET_POLL_MS);
$max_rooms = (int) psrpt_meet_setting('PSRPT_MEET_MAX_ROOMS', PSRPT_MEET_MAX_ROOMS);
// A note has to outlive the pause between two visits of its host
$ttl = max($ttl, (int) ceil($poll * 4 / 1000));
$owner_ttl = max($ttl, (int) psrpt_meet_setting('PSRPT_MEET_OWNER_TTL', PSRPT_MEET_OWNER_TTL));

$dir = psrpt_meet_dir();
if ($dir === null) {
    psrpt_meet_answer(503, ['error the meeting point has nowhere to keep notes']);
}
if (random_int(1, 50) === 1) {
    psrpt_meet_sweep($dir, max(2 * $ttl, $owner_ttl));
}

// The file is named after a hash of the room: nothing a client sends becomes part
// of a path, and it works the same on file systems that ignore upper and lower case
$path = $dir . DIRECTORY_SEPARATOR . basename(hash('sha256', $room) . '.room');
$now = time();
$client = $note !== '' ? psrpt_meet_client($dir) : [];
// 200: somebody else behind the same address may have used it up
$too_many = ['error too many new sessions from your internet address, try again in ten minutes'];

$handle = null;
$opened = false;
for ($attempt = 0; $attempt < 3; $attempt++) {
    $existed = file_exists($path);
    if (!$existed) {
        if ($note === '') {
            // Nothing to remove and nobody there
            psrpt_meet_answer(200, ['poll ' . $poll]);
        }
        // Whatever is no sealed note opens none: too short for one, or no base64url at all
        if (strlen($note) < PSRPT_MEET_MIN_NOTE || strlen($note) % 4 === 1) {
            psrpt_meet_answer(400, ['error malformed request']);
        }
        if (!$opened && !psrpt_meet_may_have($dir, $client, false)) {
            psrpt_meet_answer(200, $too_many);
        }
        $opened = true;
        if (psrpt_meet_rooms($dir) >= $max_rooms) {
            // Also those that are only kept for their hosts
            psrpt_meet_sweep($dir, 2 * $ttl);
            if (psrpt_meet_rooms($dir) >= $max_rooms) {
                header('Retry-After: 60');
                psrpt_meet_answer(503, ['error the meeting point is full, try again in a minute']);
            }
        }
    }
    $handle = @fopen($path, 'c+');
    if (!$handle || !flock($handle, LOCK_EX)) {
        if ($handle) {
            fclose($handle);
        }
        psrpt_meet_answer(503, ['error the meeting point cannot keep the note']);
    }
    // The sweep may have removed the file between opening and locking it: then what
    // we hold is no longer the room's file
    clearstatcache(true, $path);
    $held = fstat($handle);
    $named = @stat($path);
    if ($held && $named && $held['ino'] === $named['ino']) {
        break;
    }
    flock($handle, LOCK_UN);
    fclose($handle);
    $handle = null;
}
if (!$handle) {
    psrpt_meet_answer(503, ['error the meeting point cannot keep the note']);
}

$hosts = [];
$guests = [];
// Whose room it is, or was last: which host, the hash of its address, and when its last note came
$kept = null;
$raw = stream_get_contents($handle);
// When the room was last counted for an address. A file that does not say so is from before that was kept
$counted = $opened || $raw !== '' ? $now : 0;
if (is_string($raw) && $raw !== '') {
    $decoded = json_decode($raw, true);
    if (is_array($decoded)) {
        foreach ($decoded as $entry) {
            if (is_array($entry) && isset($entry['id'], $entry['role'], $entry['note'], $entry['t'])
                && is_string($entry['id']) && is_string($entry['note']) && is_int($entry['t'])
                && ($entry['role'] === 'h' || $entry['role'] === 'g')
                && $now - $entry['t'] <= $ttl) { // what is too old is forgotten
                if ($entry['role'] === 'h') {
                    $entry['host'] = is_string($entry['host'] ?? null) ? $entry['host'] : $entry['id'];
                    $hosts[] = $entry;
                } else {
                    $entry['by'] = is_string($entry['by'] ?? null) ? $entry['by'] : '';
                    $guests[] = $entry;
                }
            } elseif (is_array($entry) && isset($entry['host'], $entry['role'], $entry['by'], $entry['t'])
                && $entry['role'] === 'kept' && is_string($entry['host']) && is_string($entry['by']) && is_int($entry['t'])
                && $now - $entry['t'] <= psrpt_meet_kept_for($entry, $ttl, $owner_ttl)) {
                $kept = $entry;
            } elseif (is_array($entry) && ($entry['role'] ?? '') === 'counted' && is_int($entry['t'] ?? null)) {
                $counted = $entry['t'];
            }
        }
    }
}
// For the day's count: whether a host was here already, and this guest
$had_host = (bool) $hosts;
$was_here = in_array($id, array_column($guests, 'id'), true);
// Who left a note, as a hash of the address it came from
$by = substr($client[0] ?? '', 0, 16);

$lines = ['poll ' . $poll];
$taken = false;
if ($role === 'h') {
    // Which host this is: the one with this token (only its hash is kept), or without one the one with
    // this id, whose second note comes under the next id
    $host = $token !== '' ? hash('sha256', 'host ' . $token) : $id;
    $owner = '';
    foreach ($hosts as $entry) {
        if (!empty($entry['own'])) {
            $owner = $entry['host'];
        }
        if ($token === '' && $entry['host'] === $entry['id'] && psrpt_meet_next_id($entry['id']) === $id) {
            $host = $entry['id'];
        }
    }
    // While its note is not here the room is kept for it, but not from its own address: whoever comes from
    // there is most likely the same app, without the token it had
    if ($owner === '' && $kept !== null && ($by === '' || $by !== $kept['by'])) {
        $owner = $kept['host'];
    }
    // An app without a token that restarted comes under another id: its new note takes the place of the
    // old ones without a token from the same address
    if ($token === '' && $note !== '' && $by !== '') {
        $hosts = array_values(array_filter($hosts, function (array $entry) use ($host, $by): bool {
            return $entry['host'] === $host || strlen($entry['host']) > 16 || ($entry['by'] ?? '') !== $by;
        }));
    }
    $mine = [];
    $others = [];
    foreach ($hosts as $entry) {
        if ($entry['host'] === $host) {
            $mine[] = $entry;
        } else {
            $others[] = $entry;
        }
    }
    $known = (bool) $mine;
    // Nobody pushes a host out that is here. One that showed a token has the room to itself, unless an
    // app without one was here before it: that one is not to be locked out by whoever comes later
    $taken = ($owner !== '' && $owner !== $host)
        || (!$known && $note !== '' && count(array_unique(array_column($others, 'host'))) >= PSRPT_MEET_MAX_HOSTS);
    if ($taken) {
        $lines[] = 'taken 1';
    } else {
        $mine = array_values(array_filter($mine, function (array $entry) use ($id): bool {
            return $entry['id'] !== $id; // replaced below
        }));
        if ($note !== '') {
            $mine[] = ['id' => $id, 'role' => 'h', 'note' => $note, 't' => $now, 'by' => $by, 'host' => $host];
        }
        $mine = array_slice($mine, -PSRPT_MEET_HOST_NOTES);
        foreach ($mine as $index => $entry) {
            $mine[$index]['own'] = $token !== '' && !$others;
        }
        if ($note !== '') {
            // Since when it has been here: as long as that, the room is kept for it afterwards
            $since = $kept !== null && $kept['host'] === $host && is_int($kept['since'] ?? null) ? $kept['since'] : $now;
            $kept = $token !== '' && !$others
                ? ['role' => 'kept', 'host' => $host, 'by' => $by, 't' => $now, 'since' => $since] : null;
        }
        $hosts = array_merge($others, $mine);
        // Who wants to join is for a host that is here, not for one that only looks
        foreach ($known || $note !== '' ? $guests : [] as $entry) {
            $lines[] = 'note ' . $entry['note'];
        }
    }
} else {
    $guests = array_values(array_filter($guests, function (array $entry) use ($id): bool {
        return $entry['id'] !== $id; // replaced below
    }));
    if ($note !== '') {
        $guests[] = ['id' => $id, 'role' => 'g', 'note' => $note, 't' => $now, 'by' => $by];
    }
    // Never more than a handful: of the address with the most notes the oldest makes room, so that one
    // address cannot push out what others left
    while (count($guests) > PSRPT_MEET_MAX_GUESTS) {
        $notes = array_count_values(array_column($guests, 'by'));
        $most = max($notes);
        foreach ($guests as $index => $entry) {
            if ($notes[$entry['by']] === $most) {
                unset($guests[$index]);
                break;
            }
        }
        $guests = array_values($guests);
    }
    foreach ($hosts as $entry) {
        $lines[] = 'note ' . $entry['note'];
    }
}
// A room counts once in each ten minutes for whoever keeps it here. A guest whose host is here does not:
// its host will
if ($note !== '' && !$taken && ($role === 'h' || !$hosts) && intdiv($counted, 600) < intdiv($now, 600)) {
    if (!psrpt_meet_may_have($dir, $client, true)) {
        flock($handle, LOCK_UN);
        fclose($handle);
        psrpt_meet_answer(200, $too_many);
    }
    $counted = $now;
}
$entries = array_merge($hosts, $guests, $kept !== null ? [$kept] : []);

if ($entries) {
    $entries[] = ['role' => 'counted', 't' => $counted];
    rewind($handle);
    ftruncate($handle, 0);
    fwrite($handle, json_encode($entries));
    fflush($handle);
    // As old as the newest thing in it: who only asks does not make a room look new to the sweep
    @touch($path, max(array_column(array_merge($hosts, $guests, $kept !== null ? [$kept] : []), 't')));
} else {
    @unlink($path);
}
flock($handle, LOCK_UN);
fclose($handle);

// The day's count: a host's first note opens a session, a guest's first note where a host is finds it.
// Newer apps tell more: whether the room goes on from before ("again"), and how many friends got in or
// could not since they last said so. A host's note may come more than once in a round (browsers'
// answers under an id of their own): those carry no tally.
$stats = $note !== '' && !$taken ? psrpt_meet_stats_dir() : null;
if ($stats !== null && $role === 'h') {
    $again = $_POST['again'] ?? '';
    $in = psrpt_meet_number('in');
    $out = psrpt_meet_number('out');
    $add = [];
    if (!$had_host && $again !== '1') {
        $add['sessions'] = 1;
        if ($again === '0') {
            $add['telling'] = 1;
        }
    }
    if ($in > 0) {
        $add['friends_in'] = $in;
        if (($_POST['first'] ?? '') === '1') {
            $add['joined'] = 1;
        }
    }
    if ($out > 0) {
        $add['friends_out'] = $out;
    }
    if ($add) {
        psrpt_meet_count($stats, $add, isset($add['sessions']) ? ['peak' => psrpt_meet_sessions_now($dir, $ttl)] : []);
    }
} elseif ($stats !== null && $role === 'g' && !$was_here && $had_host) {
    psrpt_meet_count($stats, ['guests' => 1]);
}

psrpt_meet_answer(200, $lines);
