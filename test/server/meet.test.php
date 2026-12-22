<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The meeting point (server/meeting-point/psrpt_meet.php) behind a reverse proxy that passes the clients'
// addresses on: how many rooms one address may open and keep, that a full server lets a room open again once the
// old ones are swept, that an app without a token finds its place when it restarts, that a room is kept for
// its host over a short outage, and that the notes of one address do not push out another guest's.
// What a host's token is for is in server/meeting-point/selftest.sh, which also runs against a server.
//
//   php test/server/meet.test.php

declare(strict_types=1);

$root = dirname(__DIR__, 2);
$work = sys_get_temp_dir() . '/psrpt-meet-test-' . bin2hex(random_bytes(4));
mkdir($work . '/site', 0700, true);
copy($root . '/server/meeting-point/psrpt_meet.php', $work . '/site/psrpt_meet.php');
// The settings from a file of their own: PHP may keep the config file itself as it was at first
file_put_contents($work . '/site/psrpt_meet.config.php', '<?php return json_decode((string) file_get_contents(' . var_export($work . '/config.json', true) . "), true);\n");
function settings(string $folder, array $more = []): void
{
    global $work;
    file_put_contents($work . '/config.json', json_encode($more + ['PSRPT_MEET_DIR' => "$work/$folder", 'PSRPT_MEET_CLIENT_HEADER' => 'X-Real-IP',
        'PSRPT_MEET_ROOMS_PER_ADDRESS' => 5]));
}
settings('first');

$socket = stream_socket_server('tcp://127.0.0.1:0');
$name = (string) stream_socket_get_name($socket, false);
fclose($socket);
$port = (int) substr((string) strrchr($name, ':'), 1);
$log = $work . '/server.log';
$process = proc_open([PHP_BINARY, '-d', 'display_errors=0', '-d', 'log_errors=1', '-d', 'error_reporting=-1', '-S', '127.0.0.1:' . $port, '-t', $work . '/site'],
    [0 => ['file', '/dev/null', 'r'], 1 => ['file', $log, 'a'], 2 => ['file', $log, 'a']], $pipes, null, ['PSRPT_MEET_DIR' => ''] + getenv());
for ($i = 0; $i < 100; $i++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $error, 0.2);
    if ($probe) {
        fclose($probe);
        break;
    }
    usleep(50000);
}
$url = 'http://127.0.0.1:' . $port . '/psrpt_meet.php';

$checks = 0;
$failed = 0;
function check(string $what, bool $good, $detail = null): void
{
    global $checks, $failed;
    $checks++;
    if (!$good) {
        $failed++;
        echo "FAILED: $what\n";
        if ($detail !== null) {
            echo '  got: ', is_string($detail) ? $detail : json_encode($detail, JSON_UNESCAPED_SLASHES), "\n";
        }
    }
}

function b64(string $bytes): string
{
    return rtrim(strtr(base64_encode($bytes), '+/', '-_'), '=');
}

/** What a client at $address posts: the answer's lines, joined by "|". */
function post(string $address, string $room, string $role, string $note, string $id = '', string $token = ''): string
{
    global $url;
    $fields = ['v' => '1', 'room' => $room, 'id' => $id !== '' ? $id : bin2hex(random_bytes(8)), 'role' => $role, 'note' => $note];
    $context = stream_context_create(['http' => ['method' => 'POST', 'ignore_errors' => true, 'timeout' => 10,
        'header' => "Content-Type: application/x-www-form-urlencoded\r\nX-Real-IP: $address",
        'content' => http_build_query($fields + ($token !== '' ? ['token' => $token] : []))]]);
    return str_replace("\n", '|', trim((string) @file_get_contents($url, false, $context)));
}

function room(): string
{
    return b64(random_bytes(16));
}

function note(): string
{
    return b64(random_bytes(60));
}

/** Opens $count rooms from $address: how many it got. */
function opened(string $address, int $count): int
{
    $got = 0;
    for ($i = 0; $i < $count; $i++) {
        $got += post($address, room(), 'h', note()) === 'psrpt-meet 1|poll 3000' ? 1 : 0;
    }
    return $got;
}

/** Lets $seconds go by for a room: what is in its file, and the file itself, are that much older. */
function later(string $folder, string $room, int $seconds): void
{
    global $work;
    $file = "$work/$folder/" . hash('sha256', $room) . '.room';
    $entries = json_decode((string) file_get_contents($file), true);
    foreach ($entries as $index => $entry) {
        $entries[$index]['t'] -= $seconds;
        if (isset($entry['since'])) {
            $entries[$index]['since'] -= $seconds;
        }
    }
    file_put_contents($file, json_encode($entries));
    touch($file, time() - $seconds);
}

/** Lets a room's host have been there $seconds longer than it was. */
function longer(string $folder, string $room, int $seconds): void
{
    global $work;
    $file = "$work/$folder/" . hash('sha256', $room) . '.room';
    $entries = json_decode((string) file_get_contents($file), true);
    foreach ($entries as $index => $entry) {
        if (isset($entry['since'])) {
            $entries[$index]['since'] -= $seconds;
        }
    }
    file_put_contents($file, json_encode($entries));
}

// ------------------------------------------------------------------ rooms for each address

// Rooms are counted in ten minutes by the clock: not over the end of such ten
$left = 600 - time() % 600;
sleep($left < 10 ? $left : 0);

$mine = room();
$id = bin2hex(random_bytes(8));
check('a session starts', post('203.0.113.7', $mine, 'h', note(), $id) === 'psrpt-meet 1|poll 3000');
check('one address opens a few rooms and no more', opened('203.0.113.7', 9) === 4);
$answer = post('203.0.113.7', room(), 'h', note());
check('... and is told why', strpos($answer, '|error too many new sessions') !== false, $answer);
check('the session that is there goes on', post('203.0.113.7', $mine, 'h', note(), $id) === 'psrpt-meet 1|poll 3000');
$answer = post('203.0.113.7', $mine, 'g', note());
check('a guest behind the same address gets in', strpos($answer, '|note ') !== false, $answer);
check('somebody elsewhere starts one', opened('198.51.100.4', 1) === 1);
check('an IPv6 network counts as one', opened('2001:db8:1:2::1', 3) + opened('2001:db8:1:2:3::9', 5) === 5);
$got = 0;
for ($i = 1; $i < 10; $i++) {
    $got += opened("::ffff:198.51.100.$i", 1);
}
check('IPv4 addresses written as IPv6 are one each', $got === 9 && opened('::ffff:203.0.113.7', 1) === 0, $got);
$got = 0;
for ($i = 3; $i < 10; $i++) {
    $got += opened("2001:db8:1:$i::1", 5);
}
check('many networks of one connection have four times as many', $got === 15, $got);
$kept = '';
foreach (new RecursiveIteratorIterator(new RecursiveDirectoryIterator("$work/first", FilesystemIterator::SKIP_DOTS)) as $file) {
    $kept .= $file->getFilename() . (string) file_get_contents($file->getPathname());
}
check('no address in what is kept', strpos($kept, '203.0.113.7') === false && strpos($kept, '2001:db8') === false && strpos($kept, '20010db8') === false);
// Rooms from before count once more in every ten minutes, for whoever keeps them here
settings('window');
$rooms = [];
/** The next ten minutes begin: the rooms were last counted before, and the counts start again. */
$next = function () use (&$rooms, $work): void {
    foreach ($rooms as $room) {
        later('window', $room, 600);
    }
    array_map('unlink', glob("$work/window/limits/rate-*/*") ?: []);
};
$more = function (string $role) use (&$rooms, $id): int {
    $got = 0;
    for ($i = 0; $i < 8; $i++) {
        $room = room();
        if (post('203.0.113.7', $room, $role, note(), $id) === 'psrpt-meet 1|poll 3000') {
            $rooms[] = $room;
            $got++;
        }
    }
    return $got;
};
$still = function (string $role) use (&$rooms, $id): int {
    $got = 0;
    foreach ($rooms as $room) {
        $got += post('203.0.113.7', $room, $role, note(), $id) === 'psrpt-meet 1|poll 3000' ? 1 : 0;
    }
    return $got;
};
foreach (['h', 'g'] as $role) {
    $rooms = [];
    $next();
    $more($role);
    $next();
    check("one address keeps its rooms over ten minutes ($role)", $still($role) === 5 && $still($role) === 5);
    check("... and opens as many new ones ($role)", $more($role) === 5 && $still($role) === 10);
    $next();
    check("... but they do not add up ($role)", $still($role) === 5 && $more($role) === 5);
}
$answer = post('203.0.113.7', $rooms[9], 'g', note(), $id);
check('... it is told why', strpos($answer, '|error too many new sessions') !== false, $answer);
$answer = post('198.51.100.4', $rooms[9], 'h', note());
check('... and somebody elsewhere goes on in such a room', strpos($answer, '|error') === false, $answer);
$answer = post('203.0.113.7', $rooms[9], 'g', note());
check('... where a guest gets in as before', strpos($answer, '|note ') !== false, $answer);
// A room as a meeting point from before these limits left it
$rooms = [room()];
file_put_contents("$work/window/" . hash('sha256', $rooms[0]) . '.room', json_encode([['id' => $id, 'role' => 'h', 'note' => note(), 't' => time() - 3]]));
check('a room from an earlier version of this file goes on', $still('h') === 1);

settings('unlimited', ['PSRPT_MEET_ROOMS_PER_ADDRESS' => 0]);
check('0 is no limit', opened('203.0.113.7', 8) === 8);
settings('proxy', ['PSRPT_MEET_CLIENT_HEADER' => '']);
check('behind a proxy nobody has named, nobody is limited', opened('203.0.113.7', 8) === 8);

// What is counted does not count as a room, and a full server sweeps first
settings('full', ['PSRPT_MEET_MAX_ROOMS' => 3, 'PSRPT_MEET_ROOMS_PER_ADDRESS' => 50]);
check('as many rooms as it takes', opened('203.0.113.7', 5) === 3);
foreach (glob("$work/full/*.room") ?: [] as $file) {
    touch($file, time() - 100);
}
check('old rooms make place', opened('203.0.113.7', 1) === 1);

// ------------------------------------------------------------------ an app without a token that restarts

settings('restarts', ['PSRPT_MEET_ROOMS_PER_ADDRESS' => 50]);
$mine = room();
$start = function (string $address, string $id, string $note) use ($mine): string {
    return post($address, $mine, 'h', $note, $id);
};
$notes = [note(), note(), note(), note(), note()];
foreach ([0, 1, 2, 3] as $i) {
    $answer = $start('192.0.2.1', str_repeat("a$i", 8), $notes[$i]);
}
check('its fourth start in a row finds its place', $answer === 'psrpt-meet 1|poll 3000', $answer);
$start('192.0.2.1', substr(str_repeat('a3', 8), 0, 15) . '4', $notes[4]);
$answer = post('198.51.100.4', $mine, 'g', '');
check('... and guests find its last note only, with its second one', $answer === "psrpt-meet 1|poll 3000|note $notes[3]|note $notes[4]", $answer);
$start('198.51.100.9', str_repeat('b0', 8), note());
$answer = $start('203.0.113.7', str_repeat('c0', 8), note());
check('from other addresses only one more gets a place', strpos($answer, '|taken 1') !== false, $answer);
$answer = post('198.51.100.4', $mine, 'g', '');
check('... and none of them takes the first one\'s', strpos($answer, "|note $notes[3]|note $notes[4]") !== false, $answer);

// ------------------------------------------------------------------ a host with a token that is away for a moment

settings('kept', ['PSRPT_MEET_ROOMS_PER_ADDRESS' => 50, 'PSRPT_MEET_STATS_DIR' => "$work/stats"]);
$mine = room();
$token = bin2hex(random_bytes(16));
$other = bin2hex(random_bytes(16));
$guests = note();
post('192.0.2.1', $mine, 'h', note(), $id, $token);
longer('kept', $mine, 900);
later('kept', $mine, 40);
$answer = post('198.51.100.4', $mine, 'g', $guests);
check('its note goes as before', $answer === 'psrpt-meet 1|poll 3000', $answer);
$answer = post('203.0.113.7', $mine, 'h', note(), '', $other);
check('nobody else gets its room', $answer === 'psrpt-meet 1|poll 3000|taken 1', $answer);
$answer = post('203.0.113.7', $mine, 'h', note());
check('... nor an app without a token', $answer === 'psrpt-meet 1|poll 3000|taken 1', $answer);
post('203.0.113.7', room(), 'h', note());
$answer = (string) file_get_contents("$work/stats/meet-" . gmdate('Y-m-d') . '.json');
check('it is no session meanwhile', strpos($answer, '"guests":0,"peak":1,') !== false, $answer);
$answer = post('198.51.100.20', $mine, 'h', note(), '', $token);
check('it finds its room and its guest again, from another address too', $answer === "psrpt-meet 1|poll 3000|note $guests", $answer);
later('kept', $mine, 100);
for ($i = 0; $i < 300; $i++) {
    post('198.51.100.4', room(), 'g', ''); // now and then old rooms are swept
}
$answer = post('203.0.113.7', $mine, 'h', note(), '', $other);
check('the sweep leaves the room to it', strpos($answer, '|taken 1') !== false, $answer);
$answer = post('198.51.100.20', $mine, 'h', note(), $id, $other);
check('the app started anew without its token, at the same address: it gets the room', $answer === 'psrpt-meet 1|poll 3000', $answer);
$answer = post('192.0.2.1', $mine, 'h', note(), '', $token);
check('... which is its own from then on', strpos($answer, '|taken 1') !== false, $answer);
longer('kept', $mine, 900);
post('198.51.100.20', $mine, 'h', '', $id, $other);
check('a host takes its note away', post('198.51.100.4', $mine, 'g', '') === 'psrpt-meet 1|poll 3000');
$answer = post('203.0.113.7', $mine, 'h', note());
check('... and keeps the room as long', strpos($answer, '|taken 1') !== false, $answer);
later('kept', $mine, 601);
$answer = post('203.0.113.7', $mine, 'h', note());
check('after ten minutes it is anybody\'s', $answer === 'psrpt-meet 1|poll 3000', $answer);
settings('kept-full', ['PSRPT_MEET_MAX_ROOMS' => 1]);
post('192.0.2.1', $mine, 'h', note(), $id, $token);
longer('kept-full', $mine, 900);
later('kept-full', $mine, 100);
post('198.51.100.4', $mine, 'g', ''); // who only asks for it does not make it look new
check('a full server keeps no room for who is away', opened('203.0.113.7', 1) === 1);

// A room is kept as long as its host was here: one note alone keeps nobody out for long
settings('kept-short', ['PSRPT_MEET_ROOMS_PER_ADDRESS' => 50]);
post('203.0.113.7', $mine, 'h', note(), '', $other);
later('kept-short', $mine, 31);
$answer = post('192.0.2.1', $mine, 'h', note(), $id, $token);
check('whoever was here for a moment only keeps no room', $answer === 'psrpt-meet 1|poll 3000', $answer);
longer('kept-short', $mine, 120);
later('kept-short', $mine, 100);
$answer = post('203.0.113.7', $mine, 'h', note(), '', $other);
check('two minutes here, kept for two minutes', strpos($answer, '|taken 1') !== false, $answer);
later('kept-short', $mine, 21);
$answer = post('203.0.113.7', $mine, 'h', note(), '', $other);
check('... and not for longer', $answer === 'psrpt-meet 1|poll 3000', $answer);

// ------------------------------------------------------------------ guests' notes

settings('guests', ['PSRPT_MEET_ROOMS_PER_ADDRESS' => 50]);
$token = bin2hex(random_bytes(16));
post('192.0.2.1', $mine, 'h', note(), $id, $token);
$honest = note();
$guest = bin2hex(random_bytes(8));
post('198.51.100.4', $mine, 'g', $honest, $guest);
for ($i = 0; $i < 30; $i++) {
    post('203.0.113.7', $mine, 'g', note());
}
$answer = post('192.0.2.1', $mine, 'h', note(), $id, $token);
check('ten guests\' notes at most', substr_count($answer, '|note ') === 10, substr_count($answer, '|note '));
check('thirty from one address leave the honest guest\'s in place', strpos($answer, '|note ' . $honest) !== false);

proc_terminate($process);
proc_close($process);
$errors = (string) @file_get_contents($log);
check('no PHP warnings', !preg_match('/(Warning|Notice|Deprecated|Fatal)/', $errors), $errors);
$remove = function (string $path) use (&$remove): void {
    if (is_dir($path) && !is_link($path)) {
        foreach (scandir($path) ?: [] as $n) {
            if ($n !== '.' && $n !== '..') {
                $remove("$path/$n");
            }
        }
        @rmdir($path);
    } else {
        @unlink($path);
    }
};
$remove($work);
echo "$checks checks, $failed failed\n";
exit($failed === 0 ? 0 : 1);
