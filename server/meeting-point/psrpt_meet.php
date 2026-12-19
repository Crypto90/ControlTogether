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
// into that key. It stores no IP addresses and writes no log of its own. With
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
// Answer (text/plain):
//     psrpt-meet 1
//     poll 3000
//     note <a note of the other role>      (one line per note)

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
/** How often a sharing host is asked to come back, in milliseconds. Raise it if the server gets busy. */
const PSRPT_MEET_POLL_MS = 3000;
/** Sessions that can have notes here at the same time. One uses a few hundred bytes, at most 12 KB. */
const PSRPT_MEET_MAX_ROOMS = 5000;
/** Notes per room: of hosts (there is one; a second slot covers a host that restarted) and of guests. */
const PSRPT_MEET_MAX_HOSTS = 2;
const PSRPT_MEET_MAX_GUESTS = 10;
/** Longest note, in characters. The app's notes have about 150, those for a web browser up to 700. */
const PSRPT_MEET_MAX_NOTE = 1024;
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

/** Now and then: removes the files of rooms that nobody has written to for a while. */
function psrpt_meet_sweep(string $dir, int $ttl): void
{
    $limit = time() - 2 * $ttl;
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
            'joined' => 0, 'friends_in' => 0, 'friends_out' => 0, 'tries' => 0, 'tries_in' => 0, 'tries_out' => 0];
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

/** Sessions here right now: rooms with a host's note that is not too old, without the tries of one's own. */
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
            if (is_array($entry) && ($entry['role'] ?? '') === 'h' && is_int($entry['t'] ?? null) && $now - $entry['t'] <= $ttl
                && empty($entry['try'])) {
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
$max_note = PSRPT_MEET_MAX_NOTE;

if (!is_string($version) || !is_string($room) || !is_string($id) || !is_string($role) || !is_string($note)
    || !preg_match('/^[A-Za-z0-9_-]{22}$/', $room)
    || !preg_match('/^[0-9a-f]{16}$/', $id)
    || ($role !== 'h' && $role !== 'g')
    || strlen($note) > $max_note
    || ($note !== '' && !preg_match('/^[A-Za-z0-9_-]+$/', $note))) {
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

$dir = psrpt_meet_dir();
if ($dir === null) {
    psrpt_meet_answer(503, ['error the meeting point has nowhere to keep notes']);
}
if (random_int(1, 50) === 1) {
    psrpt_meet_sweep($dir, $ttl);
}

// The file is named after a hash of the room: nothing a client sends becomes part
// of a path, and it works the same on file systems that ignore upper and lower case
$path = $dir . DIRECTORY_SEPARATOR . basename(hash('sha256', $room) . '.room');
$now = time();

$handle = null;
for ($attempt = 0; $attempt < 3; $attempt++) {
    $existed = file_exists($path);
    if (!$existed) {
        if ($note === '') {
            // Nothing to remove and nobody there
            psrpt_meet_answer(200, ['poll ' . $poll]);
        }
        if (iterator_count(new FilesystemIterator($dir, FilesystemIterator::SKIP_DOTS)) >= $max_rooms) {
            psrpt_meet_sweep($dir, $ttl);
            if (iterator_count(new FilesystemIterator($dir, FilesystemIterator::SKIP_DOTS)) >= $max_rooms) {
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

$entries = [];
// For the day's count: whether a host was here already, and the sender
$had_host = false;
$host_tries = false;
$was_here = false;
$raw = stream_get_contents($handle);
if (is_string($raw) && $raw !== '') {
    $decoded = json_decode($raw, true);
    if (is_array($decoded)) {
        foreach ($decoded as $entry) {
            if (is_array($entry) && isset($entry['id'], $entry['role'], $entry['note'], $entry['t'])
                && is_string($entry['id']) && is_string($entry['note']) && is_int($entry['t'])
                && ($entry['role'] === 'h' || $entry['role'] === 'g')
                && $now - $entry['t'] <= $ttl) { // what is too old is forgotten
                if ($entry['role'] === 'h') {
                    $had_host = true;
                    $host_tries = $host_tries || !empty($entry['try']);
                }
                if ($entry['id'] === $id) {
                    $was_here = true;
                    continue; // the sender's own note is replaced below
                }
                $entries[] = $entry;
            }
        }
    }
}

// A host that tries the way in with its owner's phone: no session, counted on its own
$trying = $role === 'h' && ($_POST['try'] ?? '') === '1';

if ($note !== '') {
    $entries[] = ['id' => $id, 'role' => $role, 'note' => $note, 't' => $now] + ($trying ? ['try' => 1] : []);
    // Never more than a handful per role: the oldest make room
    $limit = ['h' => PSRPT_MEET_MAX_HOSTS, 'g' => PSRPT_MEET_MAX_GUESTS];
    foreach ($limit as $which => $most) {
        $count = 0;
        foreach ($entries as $entry) {
            $count += $entry['role'] === $which ? 1 : 0;
        }
        foreach ($entries as $index => $entry) {
            if ($count <= $most) {
                break;
            }
            if ($entry['role'] === $which) {
                unset($entries[$index]);
                $count--;
            }
        }
    }
    $entries = array_values($entries);
}

$lines = ['poll ' . $poll];
foreach ($entries as $entry) {
    if ($entry['role'] !== $role) {
        $lines[] = 'note ' . $entry['note'];
    }
}

if ($entries) {
    rewind($handle);
    ftruncate($handle, 0);
    fwrite($handle, json_encode($entries));
    fflush($handle);
} else {
    @unlink($path);
}
flock($handle, LOCK_UN);
fclose($handle);

// The day's count: a host's first note opens a session, a guest's first note where a host is finds it.
// Newer apps tell more: whether the room goes on from before ("again"), and how many friends got in or
// could not since they last said so. A host's note may come more than once in a round (browsers'
// answers under an id of their own): those carry no tally.
$stats = $note !== '' ? psrpt_meet_stats_dir() : null;
if ($stats !== null && $role === 'h') {
    $again = $_POST['again'] ?? '';
    $in = psrpt_meet_number('in');
    $out = psrpt_meet_number('out');
    $add = [];
    if (!$had_host && $again !== '1') {
        $add[$trying ? 'tries' : 'sessions'] = 1;
        if (!$trying && $again === '0') {
            $add['telling'] = 1;
        }
    }
    if ($in > 0) {
        $add[$trying ? 'tries_in' : 'friends_in'] = $in;
        if (!$trying && ($_POST['first'] ?? '') === '1') {
            $add['joined'] = 1;
        }
    }
    if ($out > 0) {
        $add[$trying ? 'tries_out' : 'friends_out'] = $out;
    }
    if ($add) {
        psrpt_meet_count($stats, $add, isset($add['sessions']) ? ['peak' => psrpt_meet_sessions_now($dir, $ttl)] : []);
    }
} elseif ($stats !== null && $role === 'g' && !$was_here && $had_host && !$host_tries) {
    psrpt_meet_count($stats, ['guests' => 1]);
}

psrpt_meet_answer(200, $lines);
