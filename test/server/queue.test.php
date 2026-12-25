<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The viewer queues (server/queue/psrpt_queue.php) as a server runs them: a streamer opens a queue
// and only its token speaks for it, viewers get in line with a code and a place of their own,
// "nobody new", a full line, a page from elsewhere refused, who is not heard of any more goes,
// and a viewer reads only its own ticket.
//
//   php test/server/queue.test.php

declare(strict_types=1);

$root = dirname(__DIR__, 2);
$work = sys_get_temp_dir() . '/psrpt-queue-test-' . bin2hex(random_bytes(4));
mkdir($work . '/site', 0700, true);
copy($root . '/server/queue/psrpt_queue.php', $work . '/site/psrpt_queue.php');
// The settings from a file of their own: PHP may keep the config file itself as it was at first
file_put_contents($work . '/site/psrpt_queue.config.php', '<?php return json_decode((string) file_get_contents(' . var_export($work . '/config.json', true) . "), true);\n");
file_put_contents($work . '/config.json', json_encode(['PSRPT_QUEUE_DIR' => $work . '/queues',
    'PSRPT_QUEUE_ORIGINS' => 'https://play.controltogether.com', 'PSRPT_QUEUE_SYNC_MS' => 500, 'PSRPT_QUEUE_POLL_MS' => 500,
    'PSRPT_QUEUE_TTL' => 2, 'PSRPT_QUEUE_ENTRY_TTL' => 2, 'PSRPT_QUEUE_MAX_ENTRIES' => 4, 'PSRPT_QUEUE_JOINS_PER_HOUR' => 6]));

$socket = stream_socket_server('tcp://127.0.0.1:0');
$name = (string) stream_socket_get_name($socket, false);
fclose($socket);
$port = (int) substr((string) strrchr($name, ':'), 1);
$log = $work . '/server.log';
$process = proc_open([PHP_BINARY, '-d', 'display_errors=0', '-d', 'log_errors=1', '-d', 'error_reporting=-1', '-S', '127.0.0.1:' . $port, '-t', $work . '/site'],
    [0 => ['file', '/dev/null', 'r'], 1 => ['file', $log, 'a'], 2 => ['file', $log, 'a']], $pipes, null, ['PSRPT_QUEUE_DIR' => '', 'PHP_CLI_SERVER_WORKERS' => '16'] + getenv());
for ($i = 0; $i < 100; $i++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $error, 0.2);
    if ($probe) {
        fclose($probe);
        break;
    }
    usleep(50000);
}
$url = 'http://127.0.0.1:' . $port . '/psrpt_queue.php';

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

/** [status, decoded body] */
function call(string $url, string $method, array $fields = [], array $headers = []): array
{
    $context = stream_context_create(['http' => ['method' => $method, 'ignore_errors' => true, 'timeout' => 10,
        'header' => implode("\r\n", array_merge(['Content-Type: application/x-www-form-urlencoded'], $headers)),
        'content' => $method === 'POST' ? http_build_query($fields) : '']]);
    $target = $method === 'GET' && $fields ? $url . '?' . http_build_query($fields) : $url;
    $stream = @fopen($target, 'r', false, $context);
    if ($stream === false) {
        return [0, null];
    }
    $body = (string) stream_get_contents($stream);
    $status = 0;
    foreach (stream_get_meta_data($stream)['wrapper_data'] ?? [] as $line) {
        if (is_string($line) && preg_match('/^HTTP\/\S+\s+([0-9]{3})/', $line, $m)) {
            $status = (int) $m[1];
        }
    }
    fclose($stream);
    return [$status, json_decode($body, true)];
}

$q = '0123456789abcdef';
$host = 'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa';
$state = function (array $entries = [], bool $open = true): string {
    return (string) json_encode(['title' => 'Play with Nova', 'host' => 'Nova', 'twitch' => 'nova', 'seats' => 2, 'round' => 1,
        'ends' => 0, 'open' => $open, 'count' => count($entries), 'playing' => ['luna_plays'], 'next' => ['sunny_k'], 'entries' => $entries]);
};

[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'join', 'queue' => $q, 'entry' => '1111111111111111', 'token' => str_repeat('1', 32), 'name' => 'Lena', 'kind' => 'browser']);
check('no queue yet: gone, with 200', $s === 200 && $b['ok'] === false && $b['code'] === 'gone', [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'open', 'queue' => $q, 'token' => $host, 'state' => $state()]);
check('the streamer opens it', $s === 200 && $b['ok'] === true && $b['poll'] === 500 && $b['entries'] === [], [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'sync', 'queue' => $q, 'token' => str_repeat('b', 32), 'state' => $state()]);
check('another token does not speak for it', $s === 403, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'sync', 'queue' => $q, 'token' => $host, 'state' => 'not json']);
check('a word that is no JSON', $s === 400, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'sync', 'queue' => '../../etc', 'token' => $host, 'state' => $state()]);
check('a queue id that is none', $s === 400, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '2', 'action' => 'sync', 'queue' => $q, 'token' => $host, 'state' => $state()]);
check('a later version: 200 and why', $s === 200 && $b['ok'] === false && $b['code'] === 'version', [$s, $b]);

$a = ['v' => '1', 'queue' => $q, 'entry' => '1111111111111111', 'token' => str_repeat('1', 32)];
[$s, $b] = call($url, 'POST', $a + ['action' => 'join', 'name' => " Lena\u{202E} ", 'kind' => 'browser', 'ready' => '1']);
check('a viewer gets in line with a code', $s === 200 && $b['ok'] === true && preg_match('/^[A-HJ-NP-Z2-9]{4}$/', $b['code']) === 1, [$s, $b]);
$code = $b['code'] ?? '';
[$s, $b] = call($url, 'POST', $a + ['action' => 'join', 'name' => 'Lena', 'kind' => 'browser', 'ready' => '1']);
check('joining again keeps the place and its code', $s === 200 && ($b['code'] ?? '') === $code, [$s, $b]);
[$s, $b] = call($url, 'POST', ['token' => str_repeat('9', 32)] + $a + ['action' => 'poll']);
check('another token cannot read that place', $s === 403, [$s, $b]);
[$s, $b] = call($url, 'POST', $a + ['action' => 'join', 'name' => 'Lena', 'kind' => 'fridge']);
check('a kind no app is', $s === 400, [$s, $b]);

$v2 = ['v' => '1', 'queue' => $q, 'entry' => '2222222222222222', 'token' => str_repeat('2', 32)];
[$s, $b] = call($url, 'POST', $v2 + ['action' => 'join', 'name' => 'tobi_rx', 'kind' => 'phone']);
check('a second viewer, another code', $s === 200 && ($b['code'] ?? '') !== $code, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'sync', 'queue' => $q, 'token' => $host, 'state' => $state()]);
$ids = array_map(fn($e) => $e['id'], $b['entries'] ?? []);
check('the streamer sees both, in the order they came', $ids === ['1111111111111111', '2222222222222222'], $b);
check('... with names, codes, how and whether ready', ($b['entries'][0]['name'] ?? '') === 'Lena' && ($b['entries'][0]['code'] ?? '') === $code
    && ($b['entries'][0]['ready'] ?? null) === true && ($b['entries'][1]['kind'] ?? '') === 'phone', $b);

// The streamer's word: Lena is called, tobi_rx is third
$entries = ['1111111111111111' => ['p' => 0, 's' => 'called', 'n' => 'Lena', 'r' => '--c', 't' => 'ticket-lena', 'i' => 'https://play.controltogether.com/#AAAA'],
    '2222222222222222' => ['p' => 3, 's' => 'wait', 'n' => 'tobi_rx', 'tw' => true, 'r' => '--c', 't' => 'not-for-a-waiting-one', 'i' => 'x']];
call($url, 'POST', ['v' => '1', 'action' => 'sync', 'queue' => $q, 'token' => $host, 'state' => $state($entries)]);
[$s, $b] = call($url, 'POST', $a + ['action' => 'poll', 'ready' => '1']);
check('a called viewer gets its ticket and the invite', $s === 200 && ($b['you']['state'] ?? '') === 'called'
    && ($b['you']['ticket'] ?? '') === 'ticket-lena' && ($b['you']['invite'] ?? '') === 'https://play.controltogether.com/#AAAA', $b);
check('... and what the line looks like', ($b['line']['playing'] ?? null) === ['luna_plays'] && ($b['queue']['host'] ?? '') === 'Nova'
    && ($b['queue']['seats'] ?? 0) === 2 && !isset($b['entries']), $b);
[$s, $b] = call($url, 'POST', $v2 + ['action' => 'poll']);
check('a waiting one its place, its proven name, and no ticket', ($b['you']['place'] ?? 0) === 3 && ($b['you']['twitch'] ?? false) === true
    && !isset($b['you']['ticket']) && !isset($b['you']['invite']), $b);

// A new code: only instead of one whose name from the chat the streamer's app knows by it
$fresh = $v2 + ['action' => 'code'];
$own = $b['you']['code'] ?? '';
check('an app that does not say which code it knows: no new one is offered', ($b['you']['new_code'] ?? null) === false, $b);
[$s, $b] = call($url, 'POST', $fresh);
check('... and the place keeps its code', $s === 200 && $b['ok'] === true && ($b['code'] ?? '') === $own, [$s, $b]);
$known = function (string $code, bool $tw) use ($url, $q, $host, $state, $entries): void {
    $entries['2222222222222222'] = ['p' => 3, 's' => 'wait', 'n' => $tw ? 'somebody' : 'tobi_rx', 'r' => '--c', 'c' => $code] + ($tw ? ['tw' => true] : []);
    call($url, 'POST', ['v' => '1', 'action' => 'sync', 'queue' => $q, 'token' => $host, 'state' => $state($entries)]);
};
$known($own, false);
[$s, $b] = call($url, 'POST', $fresh);
check('no new one while the code is not used', ($b['code'] ?? '') === $own, $b);
$known($own, true);
[$s, $b] = call($url, 'POST', $v2 + ['action' => 'poll']);
check('a name from the chat, and a new code to have', ($b['you']['name'] ?? '') === 'somebody' && ($b['you']['twitch'] ?? null) === true && ($b['you']['new_code'] ?? null) === true, $b);
[$s, $b] = call($url, 'POST', ['token' => str_repeat('9', 32)] + $fresh);
check('only the place\'s own device gets one', $s === 403, [$s, $b]);
[$s, $b] = call($url, 'POST', $fresh);
$new = $b['code'] ?? '';
check('a new code', $s === 200 && $b['ok'] === true && $new !== $own && preg_match('/^[A-HJ-NP-Z2-9]{4}$/', $new) === 1, [$s, $b]);
[$s, $b] = call($url, 'POST', $fresh);
check('asked twice, still that one', ($b['code'] ?? '') === $new, $b);
[$s, $b] = call($url, 'POST', $v2 + ['action' => 'poll']);
check('the name that came with the code before is gone at once, the place stays', ($b['you']['code'] ?? '') === $new && ($b['you']['name'] ?? '') === 'tobi_rx'
    && ($b['you']['twitch'] ?? null) === false && ($b['you']['new_code'] ?? null) === false && ($b['you']['place'] ?? 0) === 3, $b);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'sync', 'queue' => $q, 'token' => $host, 'state' => $state($entries)]);
check('the streamer\'s app hears of the new code', ($b['entries'][1]['id'] ?? '') === '2222222222222222' && ($b['entries'][1]['code'] ?? '') === $new, $b);
[$s, $b] = call($url, 'POST', ['v' => '1', 'queue' => $q, 'entry' => str_repeat('8', 16), 'token' => str_repeat('8', 32), 'action' => 'code']);
check('no new code without a place', $s === 200 && $b['ok'] === false && $b['code'] === 'out', [$s, $b]);

// A tag in a name or a title is no tag any more, whoever wrote it
$tagged = ['v' => '1', 'queue' => $q, 'entry' => '2222222222222222', 'token' => str_repeat('2', 32)];
call($url, 'POST', $tagged + ['action' => 'join', 'name' => '<b>tobi</b> <3', 'kind' => 'phone']);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'sync', 'queue' => $q, 'token' => $host,
    'state' => (string) json_encode(['title' => '<i>Evening</i>', 'host' => '<Nova>', 'open' => true, 'playing' => ['<b>luna</b>'], 'next' => [], 'entries' => []])]);
check('the streamer gets a name without tags', ($b['entries'][1]['name'] ?? '') === '‹b›tobi‹/b› ‹3', $b);
[$s, $b] = call($url, 'POST', $tagged + ['action' => 'poll']);
check('... and the viewers names and titles without', ($b['line']['playing'] ?? null) === ['‹b›luna‹/b›']
    && ($b['queue']['title'] ?? '') === '‹i›Evening‹/i›' && ($b['queue']['host'] ?? '') === '‹Nova›'
    && ($b['you']['name'] ?? '') === '‹b›tobi‹/b› ‹3', $b);
call($url, 'POST', $v2 + ['action' => 'join', 'name' => 'tobi_rx', 'kind' => 'phone']);

// Nobody new; a full line
call($url, 'POST', ['v' => '1', 'action' => 'sync', 'queue' => $q, 'token' => $host, 'state' => $state($entries, false)]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'queue' => $q, 'entry' => '3333333333333333', 'token' => str_repeat('3', 32), 'action' => 'join', 'name' => 'Mika', 'kind' => 'app']);
check('nobody new gets in line', $s === 200 && $b['ok'] === false && $b['code'] === 'closed', [$s, $b]);
[$s, $b] = call($url, 'POST', $a + ['action' => 'join', 'name' => 'Lena', 'kind' => 'browser']);
check('... but who is in line keeps the place', $s === 200 && $b['ok'] === true, [$s, $b]);
call($url, 'POST', ['v' => '1', 'action' => 'sync', 'queue' => $q, 'token' => $host, 'state' => $state($entries, true)]);
foreach (['3', '4'] as $n) {
    call($url, 'POST', ['v' => '1', 'queue' => $q, 'entry' => str_repeat($n, 16), 'token' => str_repeat($n, 32), 'action' => 'join', 'name' => "V$n", 'kind' => 'app']);
}
[$s, $b] = call($url, 'POST', ['v' => '1', 'queue' => $q, 'entry' => str_repeat('5', 16), 'token' => str_repeat('5', 32), 'action' => 'join', 'name' => 'V5', 'kind' => 'app']);
check('a full line says so', $s === 200 && $b['ok'] === false && $b['code'] === 'full', [$s, $b]);

// A viewer leaves; a page from elsewhere
[$s, $b] = call($url, 'POST', ['v' => '1', 'queue' => $q, 'entry' => str_repeat('4', 16), 'token' => str_repeat('4', 32), 'action' => 'leave']);
check('a viewer leaves', $s === 200 && $b['ok'] === true, [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'queue' => $q, 'entry' => str_repeat('4', 16), 'token' => str_repeat('4', 32), 'action' => 'poll']);
check('... and is no longer in line', $s === 200 && $b['ok'] === false && $b['code'] === 'out', [$s, $b]);
[$s, $b] = call($url, 'POST', $a + ['action' => 'poll'], ['Origin: https://elsewhere.example']);
check('a page from elsewhere is refused', $s === 403, [$s, $b]);
[$s, $b] = call($url, 'POST', $a + ['action' => 'poll'], ['Origin: https://play.controltogether.com']);
check('the project\'s page is not', $s === 200 && $b['ok'] === true, [$s, $b]);

// Nothing a client sends is a file name; who is not heard of goes, and so does the queue
$names = array_map('basename', glob($work . '/queues/q-*/*') ?: []);
$plain = array_filter($names, fn($n) => $n !== 'queue.json' && !preg_match('/^[0-9a-f]{64}\.entry$/', $n));
check('only hashes and queue.json in the folders', $plain === [] && count($names) >= 3, $names);
sleep(3);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'sync', 'queue' => $q, 'token' => str_repeat('c', 32), 'state' => $state()]);
check('a queue whose streamer was gone is anybody\'s to open again', $s === 200 && $b['ok'] === true && $b['entries'] === [], [$s, $b]);
[$s, $b] = call($url, 'POST', $a + ['action' => 'poll']);
check('... with nobody of the old line in it', $s === 200 && $b['ok'] === false && $b['code'] === 'out', [$s, $b]);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'close', 'queue' => $q, 'token' => str_repeat('c', 32)]);
check('the streamer closes it', $s === 200 && $b['ok'] === true, [$s, $b]);
[$s, $b] = call($url, 'POST', $a + ['action' => 'poll']);
check('... and it is gone', $s === 200 && $b['ok'] === false && $b['code'] === 'gone', [$s, $b]);

// The limit of new places from one address
$limited = 0;
for ($i = 0; $i < 8; $i++) {
    call($url, 'POST', ['v' => '1', 'action' => 'open', 'queue' => 'fedcba9876543210', 'token' => $host, 'state' => $state()]);
    [$s, $b] = call($url, 'POST', ['v' => '1', 'queue' => 'fedcba9876543210', 'entry' => sprintf('%016x', 100 + $i), 'token' => str_repeat('7', 32), 'action' => 'join', 'name' => "R$i", 'kind' => 'browser']);
    $limited += $s === 429 ? 1 : 0;
    call($url, 'POST', ['v' => '1', 'queue' => 'fedcba9876543210', 'entry' => sprintf('%016x', 100 + $i), 'token' => str_repeat('7', 32), 'action' => 'leave']);
}
check('too many new places from one address', $limited > 0, $limited);

// ------------------------------------------------------------------ all queues taken, and one address with too many
// Another folder for each, and the clients' addresses as a reverse proxy passes them on

$config = function (string $folder, int $most) use ($work): void {
    file_put_contents($work . '/config.json', json_encode(['PSRPT_QUEUE_DIR' => "$work/$folder",
        'PSRPT_QUEUE_CLIENT_HEADER' => 'X-Real-IP', 'PSRPT_QUEUE_MAX' => $most, 'PSRPT_QUEUE_PER_ADDRESS' => 3]));
};
$open = function (int $n, string $address) use ($url, $state): array {
    return call($url, 'POST', ['v' => '1', 'action' => 'open', 'queue' => sprintf('%016x', $n), 'token' => str_repeat('d', 32), 'state' => $state()],
        ['X-Real-IP: ' . $address])[1] ?? [];
};
$config('per-address', 8);
$answers = [];
for ($i = 0; $i < 6; $i++) {
    $answers[] = $open($i, '203.0.113.7')['code'] ?? 'ok';
}
check('one address opens a few queues and no more', $answers === ['ok', 'ok', 'ok', 'rate_limited', 'rate_limited', 'rate_limited'], $answers);
check('... and keeps those it has', ($open(1, '203.0.113.7')['ok'] ?? false) === true);
[$s, $b] = call($url, 'POST', ['v' => '1', 'action' => 'sync', 'queue' => sprintf('%016x', 1), 'token' => str_repeat('d', 32), 'state' => $state()], ['X-Real-IP: 203.0.113.7']);
check('... which still count after a sync', ($open(7, '203.0.113.7')['code'] ?? '') === 'rate_limited');
check('a streamer elsewhere opens one', ($open(10, '198.51.100.4')['ok'] ?? false) === true);
$six = [$open(20, '2001:db8:1:2::1'), $open(21, '2001:db8:1:2::2'), $open(22, '2001:db8:1:2:3::4'), $open(23, '2001:db8:1:2:ffff::5')];
check('an IPv6 network counts as one', array_map(fn($a) => $a['code'] ?? 'ok', $six) === ['ok', 'ok', 'ok', 'rate_limited'], $six);
check('an IPv4 address written as IPv6 is the same one', ($open(25, '::ffff:203.0.113.7')['code'] ?? '') === 'rate_limited');
check('... and each one of its own', ($open(24, '::ffff:192.0.2.1')['ok'] ?? false) === true);
call($url, 'POST', ['v' => '1', 'action' => 'close', 'queue' => sprintf('%016x', 24), 'token' => str_repeat('d', 32)]);
call($url, 'POST', ['v' => '1', 'action' => 'close', 'queue' => sprintf('%016x', 2), 'token' => str_repeat('d', 32)]);
check('a closed one makes room for another', ($open(8, '203.0.113.7')['ok'] ?? false) === true);
check('all of them taken by streamers that are here', ($open(30, '198.51.100.9')['ok'] ?? false) === true && ($open(31, '198.51.100.10')['code'] ?? '') === 'full');
$kept = (string) implode('', array_map('file_get_contents', glob("$work/per-address/q-*/queue.json") ?: []));
check('no address in what is kept', $kept !== '' && strpos($kept, '203.0.113.7') === false && strpos($kept, '2001:db8') === false);

$config('network', 50);
$answers = [];
for ($i = 0; $i < 16; $i++) {
    $answers[] = $open($i, sprintf('2001:db8:1:%x::1', $i))['code'] ?? 'ok';
}
check('many networks of one connection have four times as many', array_count_values($answers) === ['ok' => 12, 'rate_limited' => 4], $answers);
check('... and another connection its own', ($open(40, '2001:db8:2::1')['ok'] ?? false) === true);

// Many opened at the same moment by one address, on a server with many others' queues
$config('burst', 200);
$long = str_repeat('x', 60000);
for ($i = 0; $i < 100; $i++) {
    $folder = "$work/burst/q-" . hash('sha256', 'queue ' . sprintf('%016x', 1000 + $i));
    mkdir($folder, 0700, true);
    file_put_contents($folder . '/queue.json', json_encode(['token' => 'x', 't' => time(), 'state' => ['title' => $long]]));
}
/** Opens with these queues and tokens, all at once: how many the server took. */
$at_once = function (array $opens) use ($port, $state): int {
    $sockets = [];
    foreach ($opens as [$n, $token]) {
        $body = http_build_query(['v' => '1', 'action' => 'open', 'queue' => sprintf('%016x', $n), 'token' => $token, 'state' => $state()]);
        $socket = stream_socket_client('tcp://127.0.0.1:' . $port, $errno, $error, 10);
        fwrite($socket, "POST /psrpt_queue.php HTTP/1.0\r\nHost: 127.0.0.1\r\nX-Real-IP: 203.0.113.7\r\nContent-Type: application/x-www-form-urlencoded\r\n"
            . 'Content-Length: ' . strlen($body) . "\r\n\r\n" . $body);
        $sockets[] = $socket;
    }
    return count(array_filter($sockets, fn($socket) => strpos((string) stream_get_contents($socket), '"ok":true') !== false));
};
$taken = $at_once(array_map(fn(int $n): array => [500, str_repeat(dechex($n), 32)], range(0, 15)));
check('one queue opened with many tokens at the same moment is the first one\'s', $taken === 1, $taken);
$taken = $at_once(array_map(fn(int $n): array => [$n, str_repeat('d', 32)], range(0, 31)));
check('many at the same moment are counted one by one', $taken === 2, $taken);

// Streamers that ended without a word (a crash): swept before anybody is told that it is full
$config('dead', 20);
for ($i = 0; $i < 20; $i++) {
    $folder = "$work/dead/q-" . hash('sha256', 'queue ' . sprintf('%016x', 1000 + $i));
    mkdir($folder, 0700, true);
    file_put_contents($folder . '/queue.json', json_encode(['token' => 'x', 't' => time() - 90, 'state' => []]));
    touch($folder . '/queue.json', time() - 90);
}
mkdir("$work/dead/q-opening", 0700);
check('dead queues are no reason for "full"', ($open(1, '203.0.113.7')['ok'] ?? false) === true);
check('... and one that is being opened stays', is_dir("$work/dead/q-opening"));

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
