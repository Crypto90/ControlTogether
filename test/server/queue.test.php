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
file_put_contents($work . '/site/psrpt_queue.config.php', "<?php return ['PSRPT_QUEUE_DIR' => " . var_export($work . '/queues', true)
    . ", 'PSRPT_QUEUE_ORIGINS' => 'https://play.controltogether.com', 'PSRPT_QUEUE_SYNC_MS' => 500, 'PSRPT_QUEUE_POLL_MS' => 500"
    . ", 'PSRPT_QUEUE_TTL' => 2, 'PSRPT_QUEUE_ENTRY_TTL' => 2, 'PSRPT_QUEUE_MAX_ENTRIES' => 4, 'PSRPT_QUEUE_JOINS_PER_HOUR' => 6];\n");

$socket = stream_socket_server('tcp://127.0.0.1:0');
$name = (string) stream_socket_get_name($socket, false);
fclose($socket);
$port = (int) substr((string) strrchr($name, ':'), 1);
$log = $work . '/server.log';
$process = proc_open([PHP_BINARY, '-d', 'display_errors=0', '-d', 'log_errors=1', '-d', 'error_reporting=-1', '-S', '127.0.0.1:' . $port, '-t', $work . '/site'],
    [0 => ['file', '/dev/null', 'r'], 1 => ['file', $log, 'a'], 2 => ['file', $log, 'a']], $pipes, null, ['PSRPT_QUEUE_DIR' => ''] + getenv());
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
