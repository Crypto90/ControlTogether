<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ControlTogether viewer queues (docs/viewer-queue.md).
//
// A streamer's viewers line up here and play with the streamer in turns. This file is only the
// mailbox between them: it keeps who waits (a place each viewer's page or app holds with a token of
// its own, and the short code it types after "!join" in the streamer's chat) and the streamer's last
// word (the order, who is called with which one-time ticket and invite, what each may use). It
// decides nothing; the streamer's app does. A viewer never talks to the streamer and learns nothing
// about the streamer's address: the invite it gets when called leads through the streamer's relay.
//
// It stores no IP addresses (a keyed hash of the streamer's goes with its queue, see
// PSRPT_QUEUE_PER_ADDRESS) and writes no log of its own; names are what the viewers typed or what
// the streamer's app proved from its chat. Everything of a queue is gone a minute after its streamer
// stops.
//
//   POST v=1&action=open|sync&queue=<16 hex>&token=<32 hex>&state=<JSON>  the streamer: its word;
//        answer {"ok":true,"poll":<ms>,"entries":[{"id","code","name","kind","ready","age"}]}
//   POST v=1&action=close&queue=&token=                                    the streamer stops
//   POST v=1&action=join&queue=&entry=<16 hex>&token=<32 hex>&name=&kind=&ready=0|1
//        a viewer gets in line (again: the same place); answer {"ok":true,"code":"K7P2","poll":<ms>}
//   POST v=1&action=poll&queue=&entry=&token=&ready=0|1                     a viewer asks for its place;
//        answer {"ok":true,"you":{...},"line":{...},"queue":{...},"poll":<ms>}
//   POST v=1&action=code&queue=&entry=&token=                               the name on its place is not the
//        viewer's: a new code, without that name; answer {"ok":true,"code":"M4XT","poll":<ms>}
//   POST v=1&action=leave&queue=&entry=&token=                              a viewer leaves the line
//
// Answers are JSON {"v":1,"ok":...}. What an honest app can cause is answered with 200 and
// "ok":false and a "code" (gone, closed, full), so that a proxy never bans it for errors.
//
// One file, no dependencies, PHP 7.4 or newer. README.md next to it says how to install it.
// The project: https://github.com/Crypto90/ControlTogether
//
declare(strict_types=1);

// ------------------------------------------------------------------ settings
//
// Each one can also be set as an environment variable of the same name, or in a file
// psrpt_queue.config.php next to this one that returns them as an array (an environment variable
// wins over the file, the file over the value here), so that this file can be replaced as it is.

/** Folder for the queues. Empty: "psrpt-queue" in the system's temporary folder. Must not be reachable from the web. */
const PSRPT_QUEUE_DIR = '';
/** Seconds a queue lives when its streamer's app is not heard (it syncs every PSRPT_QUEUE_SYNC_MS). */
const PSRPT_QUEUE_TTL = 60;
/** Seconds a viewer keeps its place when its page or app is not heard (it asks every PSRPT_QUEUE_POLL_MS). */
const PSRPT_QUEUE_ENTRY_TTL = 60;
/** How often the streamer's app syncs, in milliseconds. */
const PSRPT_QUEUE_SYNC_MS = 2000;
/** How often a viewer asks for its place, in milliseconds. */
const PSRPT_QUEUE_POLL_MS = 3000;
/** Queues at the same time. */
const PSRPT_QUEUE_MAX = 200;
/**
 * Queues one address may have open at the same time; '0': no limit. Keeps one address from taking all of
 * them. Of an IPv6 address the first 64 bits count, and four times as many queues for the first 48.
 * Counted under a keyed hash of the address that goes with the queue. Behind a reverse proxy name
 * the header with the client's address in PSRPT_QUEUE_CLIENT_HEADER: queues from a private address are
 * not limited, because that is most likely the proxy, and so everybody.
 */
const PSRPT_QUEUE_PER_ADDRESS = '5';
/** Viewers in one line at most (the app's kQueueMaxEntries). */
const PSRPT_QUEUE_MAX_ENTRIES = 300;
/** New places one address may take in an hour (a viewer coming back to its place does not count). */
const PSRPT_QUEUE_JOINS_PER_HOUR = 30;
/** The largest streamer's word, in bytes. */
const PSRPT_QUEUE_STATE_MAX = 131072;
/** The header "Access-Control-Allow-Origin" for the web page: '*', one origin, or empty (a proxy adds it). */
const PSRPT_QUEUE_CORS = '';
/** Web pages that may use the queues, comma-separated origins; empty: every page. The apps send no Origin. */
const PSRPT_QUEUE_ORIGINS = '';
/** The header a reverse proxy passes the client's address in ('X-Forwarded-For', 'X-Real-IP'); empty: the connection's own. */
const PSRPT_QUEUE_CLIENT_HEADER = '';

/** The codes viewers type after "!join": no letters that look alike (0/O, 1/I/L). */
const PSRPT_QUEUE_CODE_LETTERS = 'ABCDEFGHJKMNPQRSTUVWXYZ23456789';

function psrpt_queue_config(): array
{
    static $config = null;
    if ($config === null) {
        $file = __DIR__ . DIRECTORY_SEPARATOR . 'psrpt_queue.config.php';
        $read = is_file($file) ? include $file : [];
        $config = is_array($read) ? $read : [];
    }
    return $config;
}

function psrpt_queue_setting(string $name, $default)
{
    $value = getenv($name);
    if ($value === false || $value === '') {
        $config = psrpt_queue_config();
        $value = isset($config[$name]) && is_scalar($config[$name]) ? (string) $config[$name] : '';
    }
    if ($value === '') {
        return $default;
    }
    return is_int($default) ? max(1, (int) $value) : $value;
}

function psrpt_queue_origin_allowed(): bool
{
    $list = trim((string) psrpt_queue_setting('PSRPT_QUEUE_ORIGINS', PSRPT_QUEUE_ORIGINS));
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

function psrpt_queue_answer(int $status, array $body): void
{
    http_response_code($status);
    header('Content-Type: application/json; charset=utf-8');
    header('Cache-Control: no-store');
    header('X-Content-Type-Options: nosniff');
    header('X-Robots-Tag: noindex, nofollow');
    $cors = (string) psrpt_queue_setting('PSRPT_QUEUE_CORS', PSRPT_QUEUE_CORS);
    if ($cors !== '' && preg_match('/^(\*|https?:\/\/[A-Za-z0-9.:\[\]-]+)$/', $cors)) {
        header('Access-Control-Allow-Origin: ' . $cors);
    }
    echo json_encode(['v' => 1] + $body, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES);
    exit;
}

function psrpt_queue_dir(): ?string
{
    $dir = (string) psrpt_queue_setting('PSRPT_QUEUE_DIR', PSRPT_QUEUE_DIR);
    if ($dir === '') {
        $dir = rtrim(sys_get_temp_dir(), '/\\') . DIRECTORY_SEPARATOR . 'psrpt-queue';
    }
    if (!is_dir($dir) && !@mkdir($dir, 0700, true) && !is_dir($dir)) {
        return null;
    }
    return is_writable($dir) ? $dir : null;
}

/** No < and no >, their look-alikes ‹ and › instead. */
function psrpt_queue_plain(string $value): string
{
    return strtr($value, ['<' => "\u{2039}", '>' => "\u{203A}"]);
}

/** A line of text as a person wrote it: valid UTF-8, no control characters, at most $most characters; null if not text. */
function psrpt_queue_text($value, int $most): ?string
{
    if (!is_string($value) || strlen($value) > 4 * $most + 16 || !mb_check_encoding($value, 'UTF-8')) {
        return null;
    }
    $value = preg_replace('/[\x{0000}-\x{001F}\x{007F}-\x{009F}\x{200B}-\x{200F}\x{202A}-\x{202E}\x{2066}-\x{2069}]/u', ' ', $value);
    $value = trim((string) preg_replace('/\s+/u', ' ', (string) $value));
    if (mb_strlen($value, 'UTF-8') > $most) {
        $value = rtrim(mb_substr($value, 0, $most, 'UTF-8'));
    }
    return psrpt_queue_plain($value);
}

/** An IPv4 address as it is, also where a listener for both families gives it as IPv6 ("::ffff:192.0.2.1"). */
function psrpt_queue_plain_address(string $address): string
{
    $bytes = filter_var($address, FILTER_VALIDATE_IP, FILTER_FLAG_IPV6) !== false ? (string) inet_pton($address) : '';
    return strncmp($bytes, str_repeat("\0", 10) . "\xff\xff", 12) === 0 ? (string) inet_ntop(substr($bytes, 12)) : $address;
}

/** The client's address: the one a reverse proxy passes on, where it is named, else the connection's own. */
function psrpt_queue_address(): string
{
    $address = '';
    $header = (string) psrpt_queue_setting('PSRPT_QUEUE_CLIENT_HEADER', PSRPT_QUEUE_CLIENT_HEADER);
    if ($header !== '') {
        $passed = $_SERVER['HTTP_' . strtoupper(str_replace('-', '_', $header))] ?? '';
        $list = explode(',', is_string($passed) ? $passed : '');
        $address = trim((string) end($list));
    }
    return psrpt_queue_plain_address(filter_var($address, FILTER_VALIDATE_IP) === false ? (string) ($_SERVER['REMOTE_ADDR'] ?? '') : $address);
}

/** The start of an address, for the limits per address: of an IPv6 one its first $bytes, an IPv4 one as it is. */
function psrpt_queue_network(string $address, int $bytes): string
{
    return filter_var($address, FILTER_VALIDATE_IP, FILTER_FLAG_IPV6) !== false
        ? bin2hex(substr((string) inet_pton($address), 0, $bytes)) : $address;
}

/** A keyed hash, for the limits per address: the key is a random file in the folder. */
function psrpt_queue_hash(string $dir, string $what): string
{
    $key_path = $dir . DIRECTORY_SEPARATOR . 'key';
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
    return hash_hmac('sha256', $what, $key);
}

/** Counts one more new place for the client's address in this hour: true while below $most, null when nothing can be counted. */
function psrpt_queue_take(string $dir, int $most): ?bool
{
    $hour = intdiv(time(), 3600);
    $folder = $dir . DIRECTORY_SEPARATOR . 'rate-' . $hour;
    if (!is_dir($folder)) {
        if (!@mkdir($folder, 0700) && !is_dir($folder)) {
            return null;
        }
        foreach (glob($dir . DIRECTORY_SEPARATOR . 'rate-*', GLOB_ONLYDIR) ?: [] as $old) {
            if ($old !== $folder) {
                foreach (glob($old . DIRECTORY_SEPARATOR . '*') ?: [] as $file) {
                    @unlink($file);
                }
                @rmdir($old);
            }
        }
    }
    $path = $folder . DIRECTORY_SEPARATOR . hash('sha256', 'join '
        . psrpt_queue_hash($dir, gmdate('Y-m-d') . ' ' . psrpt_queue_network(psrpt_queue_address(), 8)));
    $handle = @fopen($path, 'c+');
    if (!$handle) {
        return null;
    }
    if (!flock($handle, LOCK_EX)) {
        fclose($handle);
        return null;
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

/** Writes a file whole or not at all. */
function psrpt_queue_put(string $path, string $data): bool
{
    $temp = $path . '.' . bin2hex(random_bytes(4)) . '.tmp';
    if (@file_put_contents($temp, $data) === false || !@rename($temp, $path)) { // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - folders and names are hashes (psrpt_queue_folder(), psrpt_queue_entry_path())
        @unlink($temp); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - as above
        return false;
    }
    return true;
}

/** A queue's folder, named after a hash: nothing a client sends becomes part of a path. */
function psrpt_queue_folder(string $dir, string $queue): string
{
    return $dir . DIRECTORY_SEPARATOR . 'q-' . basename(hash('sha256', 'queue ' . $queue));
}

function psrpt_queue_entry_path(string $folder, string $entry): string
{
    return $folder . DIRECTORY_SEPARATOR . basename(hash('sha256', 'entry ' . $entry)) . '.entry';
}

/** The queue's own file, or null when there is none or its streamer has not been heard for $ttl seconds. */
function psrpt_queue_read(string $folder, int $ttl): ?array
{
    $raw = @file_get_contents($folder . DIRECTORY_SEPARATOR . 'queue.json');
    $queue = is_string($raw) ? json_decode($raw, true) : null;
    if (!is_array($queue) || time() - (int) ($queue['t'] ?? 0) > $ttl) {
        return null;
    }
    return $queue;
}

/** Removes a queue's folder and everything in it. */
function psrpt_queue_remove(string $folder): void
{
    foreach (glob($folder . DIRECTORY_SEPARATOR . '*') ?: [] as $file) {
        @unlink($file);
    }
    @rmdir($folder);
}

/** Now and then, and at once where room is needed: queues nobody has heard of for a while go. */
function psrpt_queue_sweep(string $dir, int $ttl, bool $at_once = false): void
{
    if (!$at_once && random_int(1, 50) !== 1) {
        return;
    }
    foreach (glob($dir . DIRECTORY_SEPARATOR . 'q-*', GLOB_ONLYDIR) ?: [] as $folder) {
        $mtime = @filemtime($folder . DIRECTORY_SEPARATOR . 'queue.json');
        // One that is being opened this moment has only its folder yet
        $made = $mtime === false ? @filemtime($folder) : false;
        if ($made !== false && time() - $made < 60) {
            continue;
        }
        if ($mtime === false || time() - $mtime > ($at_once ? $ttl : 2 * $ttl)) {
            psrpt_queue_remove($folder);
        }
    }
}

/**
 * Whether this client may open one more queue now (PSRPT_QUEUE_PER_ADDRESS); $by gets what to keep with it: a
 * hash of its address, and for IPv6 one of the wider network. It is in a small file of its own, so that
 * counting does not read every streamer's word.
 */
function psrpt_queue_may_open(string $dir, int $ttl, array &$by): bool
{
    $most = (int) psrpt_queue_setting('PSRPT_QUEUE_PER_ADDRESS', PSRPT_QUEUE_PER_ADDRESS);
    $named = (string) psrpt_queue_setting('PSRPT_QUEUE_CLIENT_HEADER', PSRPT_QUEUE_CLIENT_HEADER) !== '';
    $address = psrpt_queue_address();
    if ($most <= 0 || (!$named && filter_var($address, FILTER_VALIDATE_IP,
        FILTER_FLAG_NO_PRIV_RANGE | FILTER_FLAG_NO_RES_RANGE) === false)) {
        return true;
    }
    $by = array_unique([psrpt_queue_hash($dir, 'open ' . psrpt_queue_network($address, 8)),
        psrpt_queue_hash($dir, 'open ' . psrpt_queue_network($address, 6))]);
    $mine = [0, 0];
    foreach (glob($dir . DIRECTORY_SEPARATOR . 'q-*', GLOB_ONLYDIR) ?: [] as $folder) {
        $theirs = explode(' ', (string) @file_get_contents($folder . DIRECTORY_SEPARATOR . 'opened-by'));
        $same = array_keys(array_intersect_assoc($by, $theirs));
        if ($same && time() - (int) @filemtime($folder . DIRECTORY_SEPARATOR . 'queue.json') <= $ttl) {
            foreach ($same as $which) {
                $mine[$which]++;
            }
        }
    }
    return $mine[0] < $most && $mine[1] < 4 * $most;
}

/** The viewers in line: [entry hash => entry], dropping who has not been heard for $ttl seconds. */
function psrpt_queue_entries(string $folder, int $ttl): array
{
    $out = [];
    foreach (glob($folder . DIRECTORY_SEPARATOR . '*.entry') ?: [] as $file) {
        $seen = @filemtime($file);
        if ($seen === false || time() - $seen > $ttl) {
            @unlink($file);
            continue;
        }
        $entry = json_decode((string) @file_get_contents($file), true);
        if (!is_array($entry)) {
            continue;
        }
        $entry['seen'] = $seen;
        $out[basename($file, '.entry')] = $entry;
    }
    return $out;
}

/** A new code for a viewer, none of the others' in this queue. */
function psrpt_queue_new_code(array $entries): string
{
    $taken = [];
    foreach ($entries as $entry) {
        $taken[(string) ($entry['code'] ?? '')] = true;
    }
    $letters = PSRPT_QUEUE_CODE_LETTERS;
    for ($tries = 0; $tries < 100; $tries++) {
        $code = '';
        for ($i = 0; $i < 4; $i++) {
            $code .= $letters[random_int(0, strlen($letters) - 1)];
        }
        if (!isset($taken[$code])) {
            return $code;
        }
    }
    // A full line of unlucky draws: one letter more
    return $code . $letters[random_int(0, strlen($letters) - 1)];
}

// ------------------------------------------------------------------ the request

if (!psrpt_queue_origin_allowed()) {
    psrpt_queue_answer(403, ['ok' => false, 'error' => 'this page may not use these queues: a page of its own runs its own (one PHP file)']);
}
$dir = psrpt_queue_dir();
if ($dir === null) {
    psrpt_queue_answer(503, ['ok' => false, 'error' => 'the queues have nowhere to be kept']);
}
$sync_ms = (int) psrpt_queue_setting('PSRPT_QUEUE_SYNC_MS', PSRPT_QUEUE_SYNC_MS);
$poll_ms = (int) psrpt_queue_setting('PSRPT_QUEUE_POLL_MS', PSRPT_QUEUE_POLL_MS);
// A queue and a place have to outlive a few pauses between two words
$ttl = max((int) psrpt_queue_setting('PSRPT_QUEUE_TTL', PSRPT_QUEUE_TTL), (int) ceil($sync_ms * 4 / 1000));
$entry_ttl = max((int) psrpt_queue_setting('PSRPT_QUEUE_ENTRY_TTL', PSRPT_QUEUE_ENTRY_TTL), (int) ceil($poll_ms * 4 / 1000));

if (($_SERVER['REQUEST_METHOD'] ?? 'GET') !== 'POST') {
    psrpt_queue_answer(200, ['ok' => true, 'info' => 'ControlTogether viewer queues, version 1']);
}
$version = $_POST['v'] ?? '';
$action = $_POST['action'] ?? '';
$queue_id = $_POST['queue'] ?? '';
$token = $_POST['token'] ?? '';
if (!is_string($version) || !is_string($action) || !is_string($queue_id) || !is_string($token)
    || !preg_match('/^[0-9a-f]{16}$/', $queue_id) || !preg_match('/^[0-9a-f]{32}$/', $token)
    || !in_array($action, ['open', 'sync', 'close', 'join', 'poll', 'code', 'leave'], true)) {
    psrpt_queue_answer(400, ['ok' => false, 'error' => 'malformed request']);
}
if ($version !== '1') {
    psrpt_queue_answer(200, ['ok' => false, 'error' => 'these queues only know version 1 of the protocol', 'code' => 'version']);
}
psrpt_queue_sweep($dir, $ttl);
$folder = psrpt_queue_folder($dir, $queue_id);

// ------------------------------------------------------------------ the streamer

if ($action === 'open' || $action === 'sync' || $action === 'close') {
    $token_hash = hash('sha256', $token);
    $queue = psrpt_queue_read($folder, $ttl);
    $opening = null;
    if ($queue === null && $action !== 'close') {
        // One queue opens after the other, so that what is counted below still holds when the new one is
        // there. This one may just have been opened, too
        $opening = @fopen($dir . DIRECTORY_SEPARATOR . 'open.lock', 'c');
        if ($opening) {
            flock($opening, LOCK_EX);
        }
        $queue = psrpt_queue_read($folder, $ttl);
    }
    if ($queue !== null && !hash_equals((string) ($queue['token'] ?? ''), $token_hash)) {
        psrpt_queue_answer(403, ['ok' => false, 'error' => 'this queue belongs to somebody else']);
    }
    if ($action === 'close') {
        if ($queue !== null) {
            psrpt_queue_remove($folder);
        }
        psrpt_queue_answer(200, ['ok' => true]);
    }
    $state = $_POST['state'] ?? '';
    $max_state = (int) psrpt_queue_setting('PSRPT_QUEUE_STATE_MAX', PSRPT_QUEUE_STATE_MAX);
    $decoded = is_string($state) && strlen($state) <= $max_state ? json_decode($state, true) : null;
    if (!is_array($decoded)) {
        psrpt_queue_answer(400, ['ok' => false, 'error' => 'malformed request']);
    }
    if ($queue === null) {
        // A new queue (or one whose streamer was gone too long): room for it?
        if (is_dir($folder)) { // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the queue folder and the entry are named by hashes (psrpt_queue_folder(), psrpt_queue_entry_path())
            psrpt_queue_remove($folder);
        }
        $by = [];
        // 200: other streamers behind the same address may have them
        if (!psrpt_queue_may_open($dir, $ttl, $by)) {
            psrpt_queue_answer(200, ['ok' => false, 'error' => 'too many queues from your internet address right now', 'code' => 'rate_limited']);
        }
        $most = (int) psrpt_queue_setting('PSRPT_QUEUE_MAX', PSRPT_QUEUE_MAX);
        if (count(glob($dir . DIRECTORY_SEPARATOR . 'q-*', GLOB_ONLYDIR) ?: []) >= $most) {
            // Those whose streamers are gone first
            psrpt_queue_sweep($dir, $ttl, true);
        }
        if (count(glob($dir . DIRECTORY_SEPARATOR . 'q-*', GLOB_ONLYDIR) ?: []) >= $most) {
            header('Retry-After: 60');
            psrpt_queue_answer(200, ['ok' => false, 'error' => 'too many queues right now, try again in a minute', 'code' => 'full']);
        }
        if (!@mkdir($folder, 0700) && !is_dir($folder)) { // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the queue folder and the entry are named by hashes (psrpt_queue_folder(), psrpt_queue_entry_path())
            psrpt_queue_answer(503, ['ok' => false, 'error' => 'the queue cannot be kept']);
        }
        if ($by) {
            psrpt_queue_put($folder . DIRECTORY_SEPARATOR . 'opened-by', implode(' ', $by));
        }
    }
    $written = ['token' => $token_hash, 't' => time(), 'state' => $decoded];
    if (!psrpt_queue_put($folder . DIRECTORY_SEPARATOR . 'queue.json', (string) json_encode($written, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES))) {
        psrpt_queue_answer(503, ['ok' => false, 'error' => 'the queue cannot be kept']);
    }
    if ($opening) {
        flock($opening, LOCK_UN);
        fclose($opening);
    }
    $line = [];
    foreach (psrpt_queue_entries($folder, $entry_ttl) as $entry) {
        $line[] = [
            'id' => (string) ($entry['id'] ?? ''),
            'code' => (string) ($entry['code'] ?? ''),
            'name' => (string) ($entry['name'] ?? ''),
            'kind' => (string) ($entry['kind'] ?? ''),
            'ready' => !empty($entry['ready']),
            'joined' => (int) ($entry['joined'] ?? 0),
            'age' => max(0, (time() - (int) $entry['seen']) * 1000),
        ];
    }
    // In the order they came
    usort($line, function (array $a, array $b): int {
        return $a['joined'] <=> $b['joined'];
    });
    psrpt_queue_answer(200, ['ok' => true, 'poll' => $sync_ms, 'entries' => $line]);
}

// ------------------------------------------------------------------ a viewer

$entry_id = $_POST['entry'] ?? '';
if (!is_string($entry_id) || !preg_match('/^[0-9a-f]{16}$/', $entry_id)) {
    psrpt_queue_answer(400, ['ok' => false, 'error' => 'malformed request']);
}
$queue = psrpt_queue_read($folder, $ttl);
if ($queue === null) {
    psrpt_queue_answer(200, ['ok' => false, 'error' => 'this queue is closed', 'code' => 'gone']);
}
$state = is_array($queue['state'] ?? null) ? $queue['state'] : [];
$path = psrpt_queue_entry_path($folder, $entry_id);
$token_hash = hash('sha256', $token);
$entry = null;
if (is_file($path)) { // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the queue folder and the entry are named by hashes (psrpt_queue_folder(), psrpt_queue_entry_path())
    $seen = @filemtime($path); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the queue folder and the entry are named by hashes (psrpt_queue_folder(), psrpt_queue_entry_path())
    $entry = $seen !== false && time() - $seen <= $entry_ttl ? json_decode((string) @file_get_contents($path), true) : null; // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the queue folder and the entry are named by hashes (psrpt_queue_folder(), psrpt_queue_entry_path())
    if (is_array($entry) && !hash_equals((string) ($entry['token'] ?? ''), $token_hash)) {
        psrpt_queue_answer(403, ['ok' => false, 'error' => 'this place belongs to somebody else']);
    }
    if (!is_array($entry)) {
        $entry = null;
    }
}
$ready = ($_POST['ready'] ?? '0') === '1';

if ($action === 'leave') {
    if ($entry !== null) {
        @unlink($path); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - a hash (psrpt_queue_entry_path())
    }
    psrpt_queue_answer(200, ['ok' => true]);
}

if ($action === 'join') {
    $name = psrpt_queue_text($_POST['name'] ?? '', 32);
    $kind = $_POST['kind'] ?? '';
    if ($name === null || !is_string($kind) || !in_array($kind, ['browser', 'app', 'phone'], true)) {
        psrpt_queue_answer(400, ['ok' => false, 'error' => 'malformed request']);
    }
    if ($entry === null) {
        if (isset($state['open']) && $state['open'] === false) {
            psrpt_queue_answer(200, ['ok' => false, 'error' => 'nobody new gets in line right now', 'code' => 'closed']);
        }
        $entries = psrpt_queue_entries($folder, $entry_ttl);
        if (count($entries) >= (int) psrpt_queue_setting('PSRPT_QUEUE_MAX_ENTRIES', PSRPT_QUEUE_MAX_ENTRIES)) {
            psrpt_queue_answer(200, ['ok' => false, 'error' => 'the line is full', 'code' => 'full']);
        }
        $taken = psrpt_queue_take($dir, (int) psrpt_queue_setting('PSRPT_QUEUE_JOINS_PER_HOUR', PSRPT_QUEUE_JOINS_PER_HOUR));
        if ($taken === false) {
            header('Retry-After: ' . (3600 - time() % 3600));
            psrpt_queue_answer(429, ['ok' => false, 'error' => 'too many places from one address', 'code' => 'rate_limited']);
        }
        $entry = ['id' => $entry_id, 'token' => $token_hash, 'code' => psrpt_queue_new_code($entries), 'joined' => time()];
    }
    $entry['name'] = $name;
    $entry['kind'] = $kind;
    $entry['ready'] = $ready;
    if (!psrpt_queue_put($path, (string) json_encode($entry, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES))) {
        psrpt_queue_answer(503, ['ok' => false, 'error' => 'the place cannot be kept']);
    }
    psrpt_queue_answer(200, ['ok' => true, 'code' => $entry['code'], 'poll' => $poll_ms]);
}

if ($entry === null) {
    psrpt_queue_answer(200, ['ok' => false, 'error' => 'you are not in this line (any more)', 'code' => 'out']);
}
// What the streamer says about it. A name from the chat goes with the code it was typed with: the streamer's app
// says which one it knows (from 1.4.7), and what it says of the code before a new one does not count
$word = is_array($state['entries'][$entry_id] ?? null) ? $state['entries'][$entry_id] : [];
$knows = is_string($word['c'] ?? null);
$current = !$knows || $word['c'] === (string) $entry['code'];
$proven = !empty($word['tw']) && $current;

if ($action === 'code') {
    // Only instead of one that is used, and only where the streamer's app learns the new one: else it stays
    if ($proven && $knows) {
        $entry['code'] = psrpt_queue_new_code(psrpt_queue_entries($folder, $entry_ttl));
        if (!psrpt_queue_put($path, (string) json_encode($entry, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES))) {
            psrpt_queue_answer(503, ['ok' => false, 'error' => 'the place cannot be kept']);
        }
    }
    psrpt_queue_answer(200, ['ok' => true, 'code' => $entry['code'], 'poll' => $poll_ms]);
}

// poll: the viewer is still there
if (!empty($entry['ready']) !== $ready) {
    $entry['ready'] = $ready;
    psrpt_queue_put($path, (string) json_encode($entry, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES));
} else {
    @touch($path); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - a hash (psrpt_queue_entry_path())
}
$you = [
    'code' => (string) $entry['code'],
    'state' => is_string($word['s'] ?? null) ? $word['s'] : 'wait',
    'place' => is_int($word['p'] ?? null) ? $word['p'] : 0,
    'name' => psrpt_queue_plain($current && is_string($word['n'] ?? null) ? $word['n'] : (string) ($entry['name'] ?? '')),
    'twitch' => $proven,
    'new_code' => $proven && $knows,
    'rights' => is_string($word['r'] ?? null) ? $word['r'] : '',
];
if ($you['state'] === 'called' && is_string($word['t'] ?? null) && is_string($word['i'] ?? null)) {
    $you['ticket'] = $word['t'];
    $you['invite'] = $word['i'];
}
$about = [];
foreach (['title' => 'string', 'host' => 'string', 'twitch' => 'string', 'seats' => 'integer', 'round' => 'integer',
    'ends' => 'integer', 'open' => 'boolean', 'only_twitch' => 'boolean', 'chat' => 'boolean', 'count' => 'integer'] as $key => $type) {
    if (isset($state[$key]) && gettype($state[$key]) === $type) {
        $about[$key] = $type === 'string' ? psrpt_queue_plain($state[$key]) : $state[$key];
    }
}
$line = [];
foreach (['playing', 'next'] as $key) {
    $names = [];
    foreach (is_array($state[$key] ?? null) ? array_slice($state[$key], 0, 16) : [] as $name) {
        if (is_string($name)) {
            $names[] = psrpt_queue_plain($name);
        }
    }
    $line[$key] = $names;
}
psrpt_queue_answer(200, ['ok' => true, 'you' => $you, 'line' => $line, 'queue' => $about, 'poll' => $poll_ms]);
