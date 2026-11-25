<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The looks for supporters and buyers (server/looks/psrpt_looks.php) as a server runs them: the
// list and the previews for everybody, a pack only for a valid supporter key or to an installation
// that redeemed a code for it, every pack stamped with whom it is for, looks before their day
// hidden, web pages refused, nothing that is not a released look's file handed out, nothing
// personal kept.
//
//   php test/server/looks.test.php
//
// Makes its own supporter key pair with sodium, the way coplay's supporter keys are signed, and
// its own codes with the file's command for whoever runs it.

declare(strict_types=1);

$root = dirname(__DIR__, 2);
$work = sys_get_temp_dir() . '/psrpt-looks-test-' . bin2hex(random_bytes(4));
mkdir($work . '/site', 0700, true);
mkdir($work . '/looks', 0700, true);
copy($root . '/server/looks/psrpt_looks.php', $work . '/site/psrpt_looks.php');

$pair = sodium_crypto_sign_keypair();
$secret = sodium_crypto_sign_secretkey($pair);
$b64 = fn(string $bin): string => rtrim(strtr(base64_encode($bin), '+/', '-_'), '=');
$public = $b64(sodium_crypto_sign_publickey($pair));
$key = function (string $id, int $exp, ?string $with = null) use ($secret, $b64): string {
    $payload = '{"v":1,"id":"' . $id . '","exp":' . $exp . '}';
    return 'psrpt-s1.' . $b64($payload) . '.' . $b64(sodium_crypto_sign_detached($payload, $with ?? $secret));
};
file_put_contents($work . '/revoked.txt', "00000000000000ff\n");
file_put_contents($work . '/site/psrpt_looks.config.php', "<?php return ['PSRPT_LOOKS_DIR' => " . var_export($work . '/looks', true)
    . ", 'PSRPT_SUPPORTER_PUBKEY' => " . var_export($public, true) . ", 'PSRPT_SUPPORTER_REVOKED' => " . var_export($work . '/revoked.txt', true)
    . ", 'PSRPT_LOOKS_PER_KEY_DAY' => 3];\n");

// Looks: two released, one on a day in the future, one listed without its pack
$pack = json_encode(['psrptpack' => 1, 'id' => 'neon-night', 'name' => 'Neon Night', 'files' => []]) . str_repeat(' ', 5000);
$ember = json_encode(['psrptpack' => 1, 'id' => 'ember', 'name' => 'Ember', 'files' => []]);
file_put_contents($work . '/looks/neon-night.psrptpack', $pack);
file_put_contents($work . '/looks/neon-night.jpg', "\xFF\xD8\xFF\xE0" . str_repeat('x', 100));
file_put_contents($work . '/looks/ember.psrptpack', $ember);
file_put_contents($work . '/looks/later.psrptpack', 'later');
file_put_contents($work . '/looks/secret.txt', 'not a look');
file_put_contents($work . '/looks/looks.json', json_encode(['looks' => [
    ['id' => 'neon-night', 'name' => 'Neon Night', 'version' => 2, 'from' => '2020-01-01', 'kofi' => '70827d3b8c'],
    ['id' => 'ember', 'name' => 'Ember', 'kofi' => '05630451B1'],
    ['id' => 'later', 'name' => 'Later', 'from' => gmdate('Y-m-d', time() + 40 * 86400)],
    ['id' => 'missing', 'name' => 'Missing'],
    ['id' => '../secret', 'name' => 'Escape'],
]]));

$socket = stream_socket_server('tcp://127.0.0.1:0');
$name = (string) stream_socket_get_name($socket, false);
fclose($socket);
$port = (int) substr((string) strrchr($name, ':'), 1);
$log = $work . '/server.log';
$process = proc_open([PHP_BINARY, '-d', 'display_errors=0', '-d', 'log_errors=1', '-d', 'error_reporting=-1', '-S', '127.0.0.1:' . $port, '-t', $work . '/site'],
    [0 => ['file', '/dev/null', 'r'], 1 => ['file', $log, 'a'], 2 => ['file', $log, 'a']], $pipes, null, ['PSRPT_LOOKS_DIR' => ''] + getenv());
for ($i = 0; $i < 100; $i++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $error, 0.2);
    if ($probe) {
        fclose($probe);
        break;
    }
    usleep(50000);
}
$url = 'http://127.0.0.1:' . $port . '/psrpt_looks.php';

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
            echo '  got: ', is_string($detail) ? substr($detail, 0, 300) : json_encode($detail, JSON_UNESCAPED_SLASHES), "\n";
        }
    }
}

/** [status, raw body, decoded body or null, content type] */
function call(string $url, string $method, array $fields = [], array $headers = []): array
{
    $context = stream_context_create(['http' => ['method' => $method, 'ignore_errors' => true, 'timeout' => 10,
        'header' => implode("\r\n", array_merge(['Content-Type: application/x-www-form-urlencoded'], $headers)),
        'content' => $method === 'POST' ? http_build_query($fields) : '']]);
    $target = $method === 'GET' && $fields ? $url . '?' . http_build_query($fields) : $url;
    $stream = @fopen($target, 'r', false, $context);
    if ($stream === false) {
        return [0, '', null, ''];
    }
    $body = (string) stream_get_contents($stream);
    $status = 0;
    $type = '';
    foreach (stream_get_meta_data($stream)['wrapper_data'] ?? [] as $line) {
        if (is_string($line) && preg_match('/^HTTP\/\S+\s+([0-9]{3})/', $line, $m)) {
            $status = (int) $m[1];
        }
        if (is_string($line) && stripos($line, 'Content-Type:') === 0) {
            $type = trim(substr($line, 13));
        }
    }
    fclose($stream);
    $json = json_decode($body, true);
    return [$status, $body, is_array($json) ? $json : null, $type];
}

$ann = $key('a1a1a1a1a1a1a1a1', time() + 3600);

// The list, for everybody: released looks with a pack only
[$s, , $b] = call($url, 'GET', ['v' => '1']);
check('the list answers', $s === 200 && ($b['ok'] ?? null) === true, [$s, $b]);
$ids = array_column($b['looks'] ?? [], 'id');
check('only the released looks with their packs are listed', $ids === ['neon-night', 'ember'], $ids);
$first = ($b['looks'] ?? [[]])[0];
check('with its name, version, size, preview and Ko-fi item', ($first['name'] ?? '') === 'Neon Night' && ($first['version'] ?? 0) === 2
    && ($first['size'] ?? 0) === strlen($pack) && ($first['preview'] ?? false) === true && ($first['kofi'] ?? '') === '70827d3b8c', $first);
check('a Ko-fi item code in lower case', (($b['looks'] ?? [[], []])[1]['kofi'] ?? '') === '05630451b1', $b['looks'] ?? null);

// Previews, for everybody: only released ones
[$s, $raw, , $type] = call($url, 'GET', ['v' => '1', 'preview' => 'neon-night']);
check('a released preview is served as JPEG', $s === 200 && $type === 'image/jpeg' && strncmp($raw, "\xFF\xD8", 2) === 0, [$s, $type]);
[$s] = call($url, 'GET', ['v' => '1', 'preview' => 'later']);
check('not the preview of a look before its day', $s === 404, $s);
[$s] = call($url, 'GET', ['v' => '1', 'preview' => '../secret']);
check('no path in a preview', $s === 404, $s);

// A pack: only for a valid supporter key
[$s, $raw, , $type] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ann]);
$stamped = '{"licensee":"a1a1a1a1a1a1a1a1",' . substr($pack, 1);
check('a supporter gets the pack, with the key\'s id in front', $s === 200 && $raw === $stamped && $type === 'application/octet-stream', [$s, $type, substr($raw, 0, 60)]);
$decoded = json_decode($raw, true);
check('the stamped pack is still a pack', is_array($decoded) && ($decoded['licensee'] ?? null) === 'a1a1a1a1a1a1a1a1'
    && ($decoded['psrptpack'] ?? null) === 1 && ($decoded['id'] ?? null) === 'neon-night');
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night']);
check('nobody without a key', $s === 403 && ($b['ok'] ?? null) === false, [$s, $b]);
foreach (['forged' => $key('a1a1a1a1a1a1a1a1', time() + 3600, sodium_crypto_sign_secretkey(sodium_crypto_sign_keypair())),
    'run out' => $key('a1a1a1a1a1a1a1a1', time() - 10), 'withdrawn' => $key('00000000000000ff', time() + 3600),
    'no key at all' => 'psrpt-s1.abc.def'] as $what => $bad) {
    [$s, $raw] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $bad]);
    check("no pack for a key that is $what", $s === 403 && $raw !== $pack, [$s, $raw]);
}
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'later', 'key' => $ann]);
check('not a look before its day, not even for a supporter', $s === 404, $s);
[$s, $raw] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => '../secret', 'key' => $ann]);
check('no other file of the folder', $s === 404 && strpos($raw, 'not a look') === false, [$s, $raw]);
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'list', 'key' => $ann]);
check('an unknown action', $s === 400, $s);

// The day's limit per key: 3 here, the first fetch above counts, refusals do not
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ann]);
check('a second fetch', $s === 200, $s);
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ann]);
check('a third fetch', $s === 200, $s);
[$s, , $b] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ann]);
check('the fourth is over the day\'s limit', $s === 429 && ($b['ok'] ?? null) === false, [$s, $b]);
$ben = $key('b2b2b2b2b2b2b2b2', time() + 3600);
[$s, $raw] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ben]);
check('another key has its own limit and its own stamp', $s === 200 && strpos($raw, '{"licensee":"b2b2b2b2b2b2b2b2",') === 0, $s);
$names = implode(' ', array_map('basename', glob($work . '/looks/counts/*/*') ?: []));
check('the counts name no key id', $names !== '' && strpos($names, 'a1a1a1a1a1a1a1a1') === false && strpos($names, 'b2b2b2b2b2b2b2b2') === false, $names);

// Codes of looks bought on Ko-fi, made with the file's command, as the operator makes one by hand
// (the shop's webhook on the project's website makes them with the same function)
$cli = function (array $args) use ($work): array {
    $process = proc_open(array_merge([PHP_BINARY, '-d', 'display_errors=stderr', '-d', 'error_reporting=-1', $work . '/site/psrpt_looks.php'], $args),
        [0 => ['file', '/dev/null', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']], $pipes, null, ['PSRPT_LOOKS_DIR' => '', 'PSRPT_LOOKS_CODES_DIR' => ''] + getenv());
    $out = (string) stream_get_contents($pipes[1]);
    $err = (string) stream_get_contents($pipes[2]);
    fclose($pipes[1]);
    fclose($pipes[2]);
    return [proc_close($process), $out, $err];
};
$code_re = '/^[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}-[2-9A-HJ-NP-Z]{4}$/m';
$order_stamp = fn (string $order): string => 'o-' . substr(hash('sha256', hash('sha256', $order)), 0, 16);
[$st, $out, $err] = $cli(['issue', 'kofi-order-0001', 'neon-night']);
check('the operator issues a code for a look', $st === 0 && preg_match($code_re, $out, $m) === 1, [$st, $out, $err]);
$code = $m[0] ?? '';
check('and learns what its packs will name', strpos($out, $order_stamp('kofi-order-0001')) !== false, $out);
[$st, $out2] = $cli(['issue', 'kofi-order-0002', 'neon-night', 'ember', 'ember']);
check('one code for several looks', $st === 0 && preg_match($code_re, $out2, $m) === 1, [$st, $out2]);
$code2 = $m[0] ?? '';
[$st, , $err] = $cli(['issue', 'kofi-order-0003', 'no-such-look']);
check('no code for a look looks.json does not have', $st === 1 && strpos($err, 'no-such-look') !== false, [$st, $err]);
[$st] = $cli(['issue']);
check('the command says how it is used', $st === 2, $st);
[$st, $out] = $cli(['find', $order_stamp('kofi-order-0001')]);
check('a stamp leads to its code', $st === 0 && substr_count($out, '.json') === 1 && strpos($out, 'neon-night') !== false, $out);
[$st, $out] = $cli(['find', 'kofi-order-0002']);
check('so does the order', $st === 0 && strpos($out, 'neon-night, ember') !== false, $out);
[$st] = $cli(['find', 'o-0000000000000000']);
check('an unknown stamp leads nowhere', $st === 1, $st);

// Another file of the project's own uses the functions alone
$lib = proc_open([PHP_BINARY, '-r', 'define("PSRPT_LOOKS_LIBRARY", true); require $argv[1]; echo function_exists("psrpt_looks_code_create") && function_exists("psrpt_looks_list") ? "functions" : "none";',
    $work . '/site/psrpt_looks.php'], [0 => ['file', '/dev/null', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']], $pipes);
$said = (string) stream_get_contents($pipes[1]) . (string) stream_get_contents($pipes[2]);
fclose($pipes[1]);
fclose($pipes[2]);
proc_close($lib);
check('as a library it only defines its functions', $said === 'functions', $said);

// Redeeming binds the code to an installation (its owner token), up to three of them
$tokens = array_map(fn () => $b64(random_bytes(32)), range(0, 4));
$redeem = fn (string $code, string $owner) => call($url, 'POST', ['v' => '1', 'action' => 'redeem', 'code' => $code, 'owner' => $owner]);
[$s, , $b] = $redeem(strtolower(str_replace('-', ' ', $code)), $tokens[0]);
check('a code redeems, typed in any case and with spaces, and says its looks', $s === 200 && ($b['looks'] ?? null) === ['neon-night'], [$s, $b]);
[$s, , $b] = $redeem($code, $tokens[0]);
check('the same installation again', $s === 200 && ($b['looks'] ?? null) === ['neon-night'], [$s, $b]);
[$s] = $redeem($code, $tokens[1]);
[$s2] = $redeem($code, $tokens[2]);
check('a second and a third installation', $s === 200 && $s2 === 200, [$s, $s2]);
[$s, , $b] = $redeem($code, $tokens[3]);
check('a fourth is refused', $s === 403 && ($b['ok'] ?? null) === false, [$s, $b]);
[$s] = $redeem($code, $tokens[0]);
check('one of the three still may', $s === 200, $s);
[$s, , $b] = $redeem($code2, $tokens[3]);
check('the fourth redeems a code of its own', $s === 200 && ($b['looks'] ?? null) === ['neon-night', 'ember'], [$s, $b]);

// Unknown and malformed codes, and no token
foreach (['an unknown code' => ['ZZZZ-ZZZZ-ZZZZ-ZZZZ', 404], 'too short' => ['ABCD-EFGH', 400], 'with I and O' => ['ABCD-EFGH-IJKL-MNOP', 400],
    'empty' => ['', 400], 'far too long' => [str_repeat('A', 100), 400]] as $what => [$bad, $status]) {
    [$s, , $b] = $redeem($bad, $tokens[4]);
    check("no looks for a code that is $what", $s === $status && ($b['ok'] ?? null) === false && !isset($b['looks']), [$s, $b]);
}
foreach (['no token' => '', 'a short token' => 'abc', 'a token that is not base64url' => str_repeat('*', 43)] as $what => $bad) {
    [$s] = $redeem($code2, $bad);
    check("no redeeming with $what", $s === 400, $s);
}

// A pack for an installation: only a look its codes cover, stamped with the code's order
$own = fn (string $id, string $owner) => call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => $id, 'owner' => $owner]);
[$s, $raw, , $type] = $own('neon-night', $tokens[0]);
check('an installation gets the look its code covers, with the order\'s stamp in front',
    $s === 200 && $type === 'application/octet-stream' && $raw === '{"licensee":"' . $order_stamp('kofi-order-0001') . '",' . substr($pack, 1), [$s, $type, substr($raw, 0, 60)]);
check('the stamped pack is still a pack', (json_decode($raw, true)['id'] ?? null) === 'neon-night');
[$s, , $b] = $own('ember', $tokens[0]);
check('not a look its code does not cover', $s === 403 && ($b['ok'] ?? null) === false, [$s, $b]);
[$s, $raw] = $own('ember', $tokens[3]);
check('the other code covers it, with its own order', $s === 200 && strpos($raw, '{"licensee":"' . $order_stamp('kofi-order-0002') . '",') === 0, [$s, substr($raw, 0, 60)]);
[$s] = $own('neon-night', $tokens[4]);
check('nothing for an installation without a code', $s === 403, $s);
[$s] = $own('neon-night', 'abc');
check('nothing for a malformed token', $s === 403, $s);
[$s] = $own('later', $tokens[0]);
check('not a look before its day', $s === 404, $s);
// The day's limit counts per installation, as per key (3 here; one fetched above)
[$s] = $own('neon-night', $tokens[0]);
[$s2] = $own('neon-night', $tokens[0]);
[$s3, , $b] = $own('neon-night', $tokens[0]);
check('an installation has the day\'s limit too', $s === 200 && $s2 === 200 && $s3 === 429 && ($b['ok'] ?? null) === false, [$s, $s2, $s3, $b]);
[$s] = $own('neon-night', $tokens[1]);
check('another installation of the same code has its own', $s === 200, $s);
// Deleting a code's file withdraws it
[, $found] = $cli(['find', 'kofi-order-0001']);
@unlink(trim(strtok($found, "\n")));
[$s] = $own('neon-night', $tokens[2]);
[$s2, , $b] = $redeem($code, $tokens[2]);
check('a withdrawn code gets nothing any more', $s === 403 && $s2 === 404, [$s, $s2, $b]);

// Nothing personal in the codes folder: no code, no token, no order id
$kept = '';
$codes_files = array_merge(glob($work . '/looks/codes/*') ?: [], glob($work . '/looks/codes/owners/*') ?: []);
foreach (array_filter($codes_files, 'is_file') as $f) {
    $kept .= basename($f) . "\n" . file_get_contents($f) . "\n";
}
check('the codes folder keeps hashes only', $kept !== '' && strpos($kept, 'kofi-order-') === false
    && strpos(strtoupper($kept), str_replace('-', '', $code2)) === false && strpos($kept, $code2) === false
    && array_filter($tokens, fn ($t) => strpos($kept, $t) !== false) === [], $kept);
check('and is never served', is_file($work . '/looks/codes/.htaccess'));

// Memberships: supporter keys from a pool the project signed ahead (supporter-keys pool), as the shop's
// webhook on the project's website pays them with the file's functions
$lib = function (string $php, array $in = []) use ($work): array {
    $process = proc_open([PHP_BINARY, '-d', 'display_errors=stderr', '-d', 'error_reporting=-1', '-r',
        'define("PSRPT_LOOKS_LIBRARY", true); require $argv[1]; $codes = psrpt_looks_codes_dir(psrpt_looks_setting("PSRPT_LOOKS_DIR", PSRPT_LOOKS_DIR));'
        . ' $in = json_decode((string) stream_get_contents(STDIN), true); echo json_encode((function () use ($codes, $in) { ' . $php . ' })());',
        $work . '/site/psrpt_looks.php'], [0 => ['pipe', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']], $pipes, null,
        ['PSRPT_LOOKS_DIR' => '', 'PSRPT_LOOKS_CODES_DIR' => '', 'PSRPT_SUPPORTER_POOL' => ''] + getenv());
    fwrite($pipes[0], (string) json_encode($in));
    fclose($pipes[0]);
    $out = (string) stream_get_contents($pipes[1]);
    $err = (string) stream_get_contents($pipes[2]);
    fclose($pipes[1]);
    fclose($pipes[2]);
    proc_close($process);
    return [json_decode($out, true), $err];
};
$month0 = (int) gmdate('Y') * 12 + (int) gmdate('n') - 1;
$expiry = fn (int $m): int => gmmktime(0, 0, 0, ($m + 1) % 12 + 1, 8, intdiv($m + 1, 12));
// The pool as supporter-keys writes it: for every id one key per month, each running until the 8th of the next month
$pool_text = function (array $ids, int $months) use ($key, $month0, $expiry): string {
    $out = "# PSRemotePlayTogether supporter keys signed ahead for the shop (test)\n";
    foreach ($ids as $id) {
        for ($m = $month0 - 1; $m < $month0 + $months; $m++) {
            $out .= $id . ' ' . sprintf('%04d-%02d', intdiv($m, 12), $m % 12 + 1) . ' ' . $expiry($m) . ' ' . $key($id, $expiry($m)) . "\n";
        }
    }
    return $out;
};
$soonest = function (string $id, int $until) use ($month0, $expiry, $key): array {
    for ($m = $month0 - 1; $expiry($m) < $until; $m++) {
    }
    return [$expiry($m), $key($id, $expiry($m))];
};
$key_of = function (string $text): ?array {
    $parts = explode('.', $text);
    $payload = count($parts) === 3 ? base64_decode(strtr($parts[1], '-_', '+/'), true) : false;
    return is_string($payload) ? json_decode($payload, true) : null;
};
$pool_ids = array_map(fn () => bin2hex(random_bytes(8)), range(1, 6));
file_put_contents($work . '/looks/codes/pool.txt', $pool_text($pool_ids, 3));
$members = array_map(fn ($n) => hash('sha256', "a keyed hash of buyer $n's address"), range(0, 7));
$pay = fn (int $m, string $tier, int $want, int $days, int $at = 0) => $lib('return psrpt_looks_member_pay($codes, $in[0], $in[1], $in[2], $in[3], $in[4], $in[5] ?: time());',
    [$members[$m], hash('sha256', "a keyed hash of buyer $m's Ko-fi name"), $tier, $want, $days, $at])[0];
$member_code = fn (int $m, array $looks = []) => $lib('return psrpt_looks_code_create($codes, $in[1], "kofi-member-" . $in[0], $in[0]);', [$members[$m], $looks])[0];
$renew = fn (string $owner) => call($url, 'POST', ['v' => '1', 'action' => 'renew', 'owner' => $owner]);
$who = array_map(fn () => $b64(random_bytes(32)), range(0, 15));

// A first payment: a membership with one id of the pool, paid for 31 days
$paid = $pay(0, 'Supporter', 1, 31);
$id1 = $paid['record']['places'][0]['id'] ?? '';
check('a first payment makes a membership with one id of the pool', ($paid['new'] ?? null) === true && in_array($id1, $pool_ids, true)
    && abs(($paid['record']['until'] ?? 0) - (time() + 31 * 86400)) < 60, $paid);
$until1 = (int) ($paid['record']['until'] ?? 0);
$c1 = $member_code(0, ['neon-night']);
[$s, , $b] = $redeem($c1, $who[0]);
[$exp1, $key1] = $soonest($id1, $until1);
check('the code redeems its look and the key of the month that covers the paid time', $s === 200 && ($b['looks'] ?? null) === ['neon-night']
    && ($b['member'] ?? '') === 'active' && ($b['key'] ?? '') === $key1 && ($b['until'] ?? 0) === $until1 && $exp1 >= $until1 && $exp1 - $until1 < 40 * 86400, [$s, $b]);
check('a key of that id', ($key_of($b['key'] ?? '')['id'] ?? '') === $id1);
[$s1, , $b1] = $redeem($c1, $who[1]);
[$s2, , $b2] = $redeem($c1, $who[2]);
[$s3, , $b3] = $redeem($c1, $who[3]);
check('two more installations share the id, a fourth gets nothing', $s1 === 200 && $s2 === 200 && ($b1['key'] ?? '') === $key1 && ($b2['key'] ?? '') === $key1 && $s3 === 403, [$s3, $b3]);
[$s, , $b] = $renew($who[0]);
check('renewing answers the same key while the paid time is the same', $s === 200 && ($b['member'] ?? '') === 'active' && ($b['key'] ?? '') === $key1, [$s, $b]);
[$s] = $renew($who[9]);
[$s2] = $renew('not-a-token');
check('no membership for an installation without one, nor for a malformed token', $s === 404 && $s2 === 400, [$s, $s2]);
// A renewal: 31 days more, the next month's key, no new id
$paid = $pay(0, 'Supporter', 1, 31);
[$exp2, $key2] = $soonest($id1, $until1 + 31 * 86400);
[$s, , $b] = $renew($who[1]);
check('a renewal extends the paid time and the key follows', ($paid['new'] ?? null) === false && ($paid['record']['until'] ?? 0) === $until1 + 31 * 86400
    && count($paid['record']['places'] ?? []) === 1 && ($b['key'] ?? '') === $key2 && $exp2 > $exp1, [$paid, $b]);

// A venue: four ids, one installation each
$paid = $pay(1, 'Venue', 4, 31);
$venue_ids = array_column($paid['record']['places'] ?? [], 'id');
check('a venue gets four ids', count(array_unique(array_filter($venue_ids))) === 4, $paid);
$cv = $member_code(1);
$got = [];
foreach (range(4, 7) as $i) {
    [$s, , $b] = $redeem($cv, $who[$i]);
    $got[] = $key_of($b['key'] ?? '')['id'] ?? '';
}
[$s, , $b] = $redeem($cv, $who[8]);
check('each of four installations gets an id of its own, a fifth gets nothing', count(array_unique($got)) === 4 && array_diff($got, $venue_ids) === [] && $s === 403, [$got, $s, $b]);
// Down to one place: the others keep their id until their paid time runs out, then share the one id
$paid = $pay(1, 'Supporter', 1, 31);
check('a lower tier keeps the extra ids until their time runs out', count($paid['record']['places'] ?? []) === 4, $paid);
[$later] = $lib('return [psrpt_looks_member_key($codes, $in[0], $in[1], true, time() + 40 * 86400), psrpt_looks_member_read($codes, $in[0])];',
    [$members[1], hash('sha256', $who[6])]);
check('then they go, and the installation shares the one id that is left', count($later[1]['places'] ?? []) === 1
    && ($later[0]['member'] ?? '') === 'active' && ($key_of($later[0]['key'] ?? '')['id'] ?? '') === $venue_ids[0], $later);

// A membership whose paid time ran out: no key, and the app keeps its own
$pay(2, 'Supporter', 1, 31, time() - 60 * 86400);
$cl = $member_code(2);
[$s, , $b] = $redeem($cl, $who[10]);
[$s2, , $b2] = $renew($who[10]);
check('a lapsed membership redeems to "ended" and renews to "ended", without a key', $s === 200 && ($b['member'] ?? '') === 'ended' && !isset($b['key'])
    && $s2 === 200 && ($b2['member'] ?? '') === 'ended' && !isset($b2['key']), [$b, $b2]);

// The pool runs dry: the membership waits, and gets its id once the pool has more
$paid = $pay(3, 'Supporter', 1, 31);
$cw = $member_code(3);
[$s, , $b] = $redeem($cw, $who[11]);
[$state] = $lib('return psrpt_looks_pool_state($codes);');
check('without a free id a membership waits', ($paid['waiting'] ?? 0) === 1 && ($b['member'] ?? '') === 'waiting' && ($state['free'] ?? -1) === 0 && ($state['waiting'] ?? 0) === 1, [$paid, $b, $state]);
$more = [bin2hex(random_bytes(8)), bin2hex(random_bytes(8)), bin2hex(random_bytes(8))];
file_put_contents($work . '/looks/codes/pool.txt', $pool_text(array_merge($pool_ids, $more), 3));
[$s, , $b] = $renew($who[11]);
check('a bigger pool gives it its id at the next renewal', $s === 200 && ($b['member'] ?? '') === 'active' && in_array($key_of($b['key'] ?? '')['id'] ?? '', $more, true), [$s, $b]);
// Paid beyond the pool's last month: the last key there is, and the operator is told
$pay(4, 'Supporter', 1, 365);
$cs = $member_code(4);
[$s, , $b] = $redeem($cs, $who[12]);
[$state] = $lib('return psrpt_looks_pool_state($codes);');
check('paid beyond the pool: its last key, and the pool says it is short', ($b['member'] ?? '') === 'active'
    && ($key_of($b['key'] ?? '')['exp'] ?? 0) === $expiry($month0 + 2) && ($state['short'] ?? false) === true, [$b, $state]);
file_put_contents($work . '/looks/codes/pool.txt', $pool_text(array_merge($pool_ids, $more), 15));
[$state] = $lib('return psrpt_looks_pool_state($codes);');
[$s, , $b] = $renew($who[12]);
check('once the pool reaches further the mark goes, and the key covers the year', ($state['short'] ?? true) === false
    && ($key_of($b['key'] ?? '')['exp'] ?? 0) >= time() + 365 * 86400, [$state, $b]);

// The operator: the pool, a membership by its id, ending one (its ids go into the withdrawn list)
[$st, $out] = $cli(['pool']);
check('"pool" says how many ids are left and how far they reach', $st === 0 && strpos($out, '9 ids, 1 never given') !== false, $out);
[$st, $out] = $cli(['member', $id1]);
check('"member" shows the membership of an id', $st === 0 && strpos($out, 'Supporter, 1 place(s)') !== false && strpos($out, $id1) !== false, $out);
[$st, $out] = $cli(['revoke', $id1]);
[$s, , $b] = $renew($who[0]);
check('"revoke" ends it and withdraws its id', $st === 0 && strpos((string) file_get_contents($work . '/revoked.txt'), $id1) !== false
    && ($b['member'] ?? '') === 'ended' && !isset($b['key']), [$st, $out, $b]);
check('an id is never given twice', count(file($work . '/looks/codes/pool-used.txt', FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES)) === 8
    && count(array_unique(file($work . '/looks/codes/pool-used.txt', FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES))) === 8);

// Nothing personal: names are keyed hashes, places hold ids and hashes of tokens
$kept = implode("\n", array_map('file_get_contents', glob($work . '/looks/codes/members/*.json') ?: []));
check('the memberships keep hashes only', $kept !== '' && strpos($kept, 'buyer') === false && array_filter($who, fn ($t) => strpos($kept, $t) !== false) === [], $kept);
// 90 days after the paid time a membership is forgotten; a returning buyer then gets a new id, never an old one
[$gone] = $lib('return psrpt_looks_members_sweep($codes, time() + 600 * 86400);');
$paid = $pay(0, 'Supporter', 1, 31);
check('90 days after its paid time a membership is forgotten', $gone === 5 && glob($work . '/looks/codes/members/*.json') !== false
    && count(glob($work . '/looks/codes/members/*.json')) === 1 && ($paid['new'] ?? null) === true, [$gone, $paid]);
check('the returning buyer gets the one id never given, not the old one', ($paid['record']['places'][0]['id'] ?? '') !== $id1
    && in_array($paid['record']['places'][0]['id'] ?? '', $more, true), $paid);
// After a restore the ledger misses the ids given since the backup: the next ones in the file are passed over
$last = [bin2hex(random_bytes(8)), bin2hex(random_bytes(8))];
file_put_contents($work . '/looks/codes/pool.txt', $pool_text($last, 3), FILE_APPEND);
[$st, $out] = $cli(['pool', 'skip', '1']);
$paid = $pay(5, 'Supporter', 1, 31);
check('"pool skip" passes over the next ids, in the file\'s order', $st === 0 && strpos($out, '1 ids passed over') !== false
    && ($paid['record']['places'][0]['id'] ?? '') === $last[1], [$out, $paid]);
$year = $pay(6, 'Supporter', 1, 365);
check('a membership notes how many days its last payment was for: a month, a year', ($paid['record']['period'] ?? 0) === 31
    && ($year['record']['period'] ?? 0) === 365, [$paid, $year]);

// The withdrawn ids: changed in one place, under a lock, a whole new file moved into place; other lines
// stay; the day each id was added noted beside it (the website's admin panel shows it)
$dates = (string) @file_get_contents($work . '/revoked.txt.dates');
check('"revoke" notes the day it withdrew the id', strpos($dates, $id1 . ' ' . gmdate('Y-m-d') . "\n") !== false, $dates);
[$list] = $lib('return psrpt_looks_revoked($in[0]);', [$work . '/revoked.txt']);
check('the withdrawn ids in the file\'s order, with their days where known', $list === ['00000000000000ff' => '', $id1 => gmdate('Y-m-d')], $list);
file_put_contents($work . '/revoked.txt', "# withdrawn by hand\n", FILE_APPEND);
[$ok] = $lib('return psrpt_looks_revoked_change($in[0], ["c3c3c3c3c3c3c3c3", "c3c3c3c3c3c3c3c3", "not an id", $in[1]], ["00000000000000ff"], time());', [$work . '/revoked.txt', $id1]);
$text = (string) file_get_contents($work . '/revoked.txt');
check('ids added once, one taken out, the other lines as they were', $ok === true && $text === $id1 . "\n# withdrawn by hand\nc3c3c3c3c3c3c3c3\n", $text);
[$list] = $lib('return psrpt_looks_revoked($in[0]);', [$work . '/revoked.txt']);
check('a new id with today, the one taken out without its day', $list === [$id1 => gmdate('Y-m-d'), 'c3c3c3c3c3c3c3c3' => gmdate('Y-m-d')]
    && strpos((string) file_get_contents($work . '/revoked.txt.dates'), '00000000000000ff') === false, $list);
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $key('00000000000000ff', time() + 3600)]);
[$s2] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $key('c3c3c3c3c3c3c3c3', time() + 3600)]);
check('the server reads the changed list at once', $s === 200 && $s2 === 403, [$s, $s2]);
[$none] = $lib('return [psrpt_looks_revoked_change("", ["c3c3c3c3c3c3c3c3"], [], time()), psrpt_looks_revoked("")];');
check('no file of withdrawn ids: nothing to change or read', $none === [false, []], $none);
check('no half-written file left beside it', glob($work . '/revoked.txt.*.tmp') === [], glob($work . '/*'));

// The downloads: clearing a day's counts (the days before yesterday) keeps its sums - packs, keys and
// installations, those at the day's limit (3 here) - and nothing that names a key
$old = gmdate('Y-m-d', time() - 5 * 86400);
mkdir($work . '/looks/counts/' . $old, 0700, true);
file_put_contents($work . '/looks/counts/' . $old . '/' . hash('sha256', 'psrpt-looks:a1a1a1a1a1a1a1a1'), '3');
file_put_contents($work . '/looks/counts/' . $old . '/' . hash('sha256', 'psrpt-looks:b2b2b2b2b2b2b2b2'), '4');
file_put_contents($work . '/looks/counts/' . $old . '/' . hash('sha256', 'psrpt-looks-owner:x'), '1');
[$before] = $lib('return psrpt_looks_downloads($in[0], 3);', [$work . '/looks/counts']);
[$s] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $key('d4d4d4d4d4d4d4d4', time() + 3600)]);
$days = (string) @file_get_contents($work . '/looks/counts/days.txt');
check('a fetch clears the old day and keeps its sums', $s === 200 && !is_dir($work . '/looks/counts/' . $old) && $days === "$old 8 3 2\n", [$s, $days]);
[$after] = $lib('return psrpt_looks_downloads($in[0], 3);', [$work . '/looks/counts']);
check('the days read the same before and after, today\'s folder too, the newest first', ($before[$old] ?? null) === [8, 3, 2] && ($after[$old] ?? null) === [8, 3, 2]
    && array_keys($after)[0] === gmdate('Y-m-d') && ($after[gmdate('Y-m-d')][0] ?? 0) === ($before[gmdate('Y-m-d')][0] ?? 0) + 1, [$before, $after]);
file_put_contents($work . '/looks/counts/days.txt', gmdate('Y-m-d', time() - 800 * 86400) . " 1 1 0\n" . $days);
mkdir($work . '/looks/counts/' . gmdate('Y-m-d', time() - 3 * 86400), 0700, true);
call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $key('d4d4d4d4d4d4d4d4', time() + 3600)]);
check('the sums of days more than two years ago go', (string) @file_get_contents($work . '/looks/counts/days.txt') === "$old 8 3 2\n" . gmdate('Y-m-d', time() - 3 * 86400) . " 0 0 0\n",
    (string) @file_get_contents($work . '/looks/counts/days.txt'));

// A new pool in place of the old one, as the website's admin panel puts it there: only when every key is
// the project's for its line, and nothing of the pool in place or of the ids given is lost
$pool_file = $work . '/looks/codes/pool.txt';
$all_ids = array_merge($pool_ids, $more, $last);
$signed_pool = function (array $ids, int $months, ?string $with = null) use ($key, $month0, $expiry): string {
    $out = "# PSRemotePlayTogether supporter keys signed ahead for the shop (test)\n";
    foreach ($ids as $id) {
        for ($m = $month0 - 1; $m < $month0 + $months; $m++) {
            $out .= $id . ' ' . sprintf('%04d-%02d', intdiv($m, 12), $m % 12 + 1) . ' ' . $expiry($m) . ' ' . $key($id, $expiry($m), $with) . "\n";
        }
    }
    return $out;
};
$install = fn (string $text) => $lib('return psrpt_looks_pool_install($codes, $in[0]);', [$text])[0];
$extended = $signed_pool(array_merge($all_ids, ['f0f0f0f0f0f0f0f0']), 20);
$r = $install($extended);
check('an extended pool is put in place: its ids, the new ones, its keys and how far they reach', ($r['ok'] ?? false) === true && ($r['ids'] ?? 0) === count($all_ids) + 1
    && ($r['new'] ?? 0) === 1 && ($r['keys'] ?? 0) === (count($all_ids) + 1) * 21 && ($r['last'] ?? '') === sprintf('%04d-%02d', intdiv($month0 + 19, 12), ($month0 + 19) % 12 + 1)
    && (string) file_get_contents($pool_file) === $extended, $r);
check('readable by the server\'s user alone, nothing left beside it', substr(sprintf('%o', fileperms($pool_file)), -4) === '0600' && glob($pool_file . '.*') === [], glob($work . '/looks/codes/*'));
$bad_line = explode("\n", $extended);
$bad_line[5] = substr($bad_line[5], 0, -3);
$mismatch = $all_ids[0] . ' ' . sprintf('%04d-%02d', intdiv($month0 + 30, 12), ($month0 + 30) % 12 + 1) . ' ' . $expiry($month0 + 31) . ' ' . $key($all_ids[0], $expiry($month0 + 31)) . "\n";
foreach ([
    'signed with another key pair' => [$signed_pool(array_merge($all_ids, ['f0f0f0f0f0f0f0f0']), 25, sodium_crypto_sign_secretkey(sodium_crypto_sign_keypair())), 'signature'],
    'without an id of the pool in place' => [$signed_pool(array_merge(array_slice($all_ids, 1), ['f0f0f0f0f0f0f0f0']), 25), 'lost'],
    'a new file with other ids' => [$signed_pool([bin2hex(random_bytes(8))], 25), 'lost'],
    'reaching less far' => [$signed_pool(array_merge($all_ids, ['f0f0f0f0f0f0f0f0']), 10), 'lost'],
    'with a broken line' => [implode("\n", $bad_line), 'format'],
    'with a key for another month than its line' => [$extended . $mismatch, 'signature'],
    'without a key' => ["# nothing\n", 'format'],
] as $what => [$text, $why]) {
    $r = $install($text);
    check("no pool $what: refused as a whole, the old one stays", ($r['ok'] ?? true) === false && ($r['why'] ?? '') === $why
        && strpos((string) ($r['error'] ?? ''), 'psrpt-s1.') === false && (string) file_get_contents($pool_file) === $extended, [$what, $r]);
}
file_put_contents($work . '/looks/codes/pool-used.txt', "abababababababab\n", FILE_APPEND);
$r = $install($signed_pool(array_merge($all_ids, ['f0f0f0f0f0f0f0f0']), 22));
check('nor one without an id given to a membership', ($r['why'] ?? '') === 'lost' && strpos((string) ($r['error'] ?? ''), 'abababababababab') !== false, $r);
// The signature alone, whatever the expiry and the withdrawn ids say: a pool holds both
[$both] = $lib('return [psrpt_looks_signed($in[0]), psrpt_looks_supporter($in[0]), psrpt_looks_signed($in[1]), psrpt_looks_supporter($in[1])];',
    [$key('c3c3c3c3c3c3c3c3', time() + 3600), $key('d5d5d5d5d5d5d5d5', time() - 60)]);
check('a withdrawn or run-out key is still the project\'s, but valid nowhere', ($both[0]['id'] ?? '') === 'c3c3c3c3c3c3c3c3' && $both[1] === 'this key was withdrawn'
    && ($both[2]['id'] ?? '') === 'd5d5d5d5d5d5d5d5' && $both[3] === 'this key has run out', $both);

// Web pages are refused, whatever they ask
[$s] = call($url, 'GET', ['v' => '1'], ['Origin: https://play.gamernova.net']);
check('a web page is refused', $s === 403, $s);
[$s, $raw] = call($url, 'POST', ['v' => '1', 'action' => 'get', 'id' => 'neon-night', 'key' => $ann], ['Origin: https://evil.example']);
check('also with a valid key', $s === 403 && $raw !== $pack, $s);

check('the folder is never served', is_file($work . '/looks/.htaccess'));
$text = (string) @file_get_contents($log);
check('no warning, notice or error', preg_match('/(Warning|Notice|Deprecated|Fatal error|Parse error)/', $text) === 0, $text);
check('no key in the folder', strpos(implode('', array_map('file_get_contents', array_filter(array_merge(glob($work . '/looks/*') ?: [], glob($work . '/looks/counts/*/*') ?: []), 'is_file'))), 'psrpt-s1.') === false);

proc_terminate($process);
proc_close($process);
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
