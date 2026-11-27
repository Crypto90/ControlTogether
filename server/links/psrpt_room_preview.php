<?php
// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// ControlTogether room link previews.
//
// A supporter's room link, https://play.controltogether.com/r/nico (docs/supporters.md), gets a preview of
// its own in chat apps: "Nico’s room" with a picture that has the name in it, spelt as its owner writes
// it (psrpt_links.php keeps that: the same name, capitals where its owner wants them). A chat app's preview
// fetcher sends the link's path to the server (what follows a "#" it never sends), and the edge in
// front of the page passes /r/ on to this file. It answers with a tiny page of preview tags that
// sends people on to the page for web browsers as https://play.controltogether.com/#r=nico, which looks the
// link up as before (server/links/psrpt_links.php), and it draws the picture.
//
// Only the link's name is in a preview, never anything about a session (no game, no players, no
// "Open now"): a chat app keeps a preview for days. Only names the room links know, while the support
// behind them runs, get a picture; any other name gets the page's own preview, the same as every link.
// The file reads the room links' folder and never writes it; it keeps the pictures it drew in a
// folder of its own, one per name and design. It reads no address of the caller, starts no session,
// sets no cookie and writes no log.
//
// The picture is drawn with PHP's GD and FreeType: a picture of the design without the name
// (psrpt_room_preview/base.png, drawn with headless Chrome from room-preview-source/source.html),
// the circle for the name's initial (avatar.png), the app's font (Plus Jakarta Sans, SIL Open Font
// License, OFL.txt in that folder) and its advances and kerning (metrics.json). Without GD's FreeType, or without that folder, every link gets the
// page's own picture and only the words name the room. README.md next to this file says how to
// install it. The project: https://github.com/Crypto90/ControlTogether
//
// Requests (GET or HEAD), the room link's name as the path after the file, or as ?name=:
//     psrpt_room_preview.php/<name>          (https://play.controltogether.com/r/<name>)
//   answer: text/html, the preview tags and on to the page; 200 also for a name nobody has, then
//           with the page's own preview; 404 for what is no name of a room link at all
//     psrpt_room_preview.php/<name>.jpg      (https://play.controltogether.com/r/<name>.jpg?v=<design>)
//   answer: image/jpeg, 1200 x 630; for a name the room links do not know, or whose support ended, a
//           redirect (302) to the page's own picture; 404 for what is no name of a room link at all
// A name is 3 to 24 of a-z, 0-9 and "-", starting and ending with a letter or digit, as in psrpt_links.php;
// typed with capitals ("/r/Nico") it is the same link. The addresses in the preview are in small letters.
//
// On the command line: php psrpt_room_preview.php draw <name> <file.jpg>
//   draws the picture for a name, spelt as given ("Nico"), without asking the room links, to look at the design.

declare(strict_types=1);

// ------------------------------------------------------------------ settings
//
// Each one can also be set as an environment variable of the same name, or in a file
// psrpt_room_preview.config.php next to this one that returns them as an array (an environment
// variable wins over the file, the file over the value here).

/** The room links' folder, as psrpt_links.php has it (PSRPT_LINKS_DIR there); read only. Empty: its default. */
const PSRPT_LINKS_DIR = '';
/** Folder for the pictures drawn. Empty: "psrpt-room-previews" in the system's temporary folder. Must not be reachable from the web. */
const PSRPT_ROOM_PREVIEW_DIR = '';
/**
 * The page for web browsers, where people go on to ("#r=<name>" after it): its main address, also for
 * the links of 0.8.1 to 0.9.0 on play.gamernova.net, which the edge passes on here as well.
 */
const PSRPT_PAGE_URL = 'https://play.controltogether.com/';
/** Where the room links are: "<name>" and "<name>.jpg" after it reach this file. */
const PSRPT_ROOM_LINKS_URL = 'https://play.controltogether.com/r/';
/** The page's own preview picture, for every name that gets no picture of its own. */
const PSRPT_PAGE_PICTURE = 'https://play.controltogether.com/img/og.png';
/** Days a picture drawn is kept unless it is asked for again; then it is drawn anew. */
const PSRPT_ROOM_PREVIEW_KEEP_DAYS = 30;

/**
 * The design of the picture: raised with every change of what it shows (base.png, the drawing
 * below), so that its address changes and chat apps fetch it again.
 */
const PSRPT_ROOM_PREVIEW_DESIGN = 2;

// The page's own preview (web/index.html), for names that get none of their own
const PSRPT_ROOM_PREVIEW_PAGE_TITLE = 'Play together from your browser';
const PSRPT_ROOM_PREVIEW_PAGE_TEXT = 'Your friend shares their game: open the link, plug in a controller and play along. Same picture, same sound, nothing to install.';
const PSRPT_ROOM_PREVIEW_PAGE_ALT = 'ControlTogether: play together from your browser. Same picture, same sound, your own controller.';

function psrpt_room_preview_config(): array
{
    static $config = null;
    if ($config === null) {
        $file = __DIR__ . DIRECTORY_SEPARATOR . 'psrpt_room_preview.config.php';
        $read = is_file($file) ? include $file : [];
        $config = is_array($read) ? $read : [];
    }
    return $config;
}

/** @param string|int $default */
function psrpt_room_preview_setting(string $name, $default)
{
    $value = getenv($name);
    if ($value === false || $value === '') {
        $config = psrpt_room_preview_config();
        $value = isset($config[$name]) && is_scalar($config[$name]) ? (string) $config[$name] : '';
    }
    if ($value === '') {
        return $default;
    }
    return is_int($default) ? max(1, (int) $value) : $value;
}

/** An address setting: http(s), nothing that could break out of an attribute; the default otherwise. */
function psrpt_room_preview_url(string $name, string $default): string
{
    $url = (string) psrpt_room_preview_setting($name, $default);
    return preg_match('#^https?://[A-Za-z0-9.:\[\]-]+(/[A-Za-z0-9._~/%-]*)?$#', $url) ? $url : $default;
}

/** A room link's name, exactly as psrpt_links.php takes one; null for anything else. */
function psrpt_room_preview_name($value): ?string
{
    if (!is_string($value) || !preg_match('/^[a-z0-9][a-z0-9-]{1,22}[a-z0-9]$/', $value) || strpos($value, '--') !== false) {
        return null;
    }
    return $value;
}

/** A name typed with capitals is the same name: in small letters, if it is one at all; null otherwise. */
function psrpt_room_preview_asked($value): ?string
{
    return is_string($value) && preg_match('/^[A-Za-z0-9-]{3,24}$/', $value) ? psrpt_room_preview_name(strtolower($value)) : null;
}

/** The name as its owner writes it, exactly as psrpt_links.php takes one: only capitals may differ; null otherwise. */
function psrpt_room_preview_spelling($value, string $name): ?string
{
    if (!is_string($value) || !preg_match('/^[A-Za-z0-9-]{3,24}$/', $value) || strtolower($value) !== $name) {
        return null;
    }
    return $value;
}

function psrpt_room_preview_html(string $text): string
{
    return htmlspecialchars($text, ENT_QUOTES | ENT_SUBSTITUTE | ENT_HTML5, 'UTF-8');
}

/**
 * Whether the room links have this name now, and the name as its owner writes it ("Nico"; the name
 * itself for a link that keeps no spelling): the support behind it runs (psrpt_links.php answers 200
 * for it). Only the name and its spelling are read from the link, never its invite.
 */
function psrpt_room_preview_link(string $name): ?string
{
    $dir = (string) psrpt_room_preview_setting('PSRPT_LINKS_DIR', PSRPT_LINKS_DIR);
    if ($dir === '') {
        $dir = rtrim(sys_get_temp_dir(), '/\\') . DIRECTORY_SEPARATOR . 'psrpt-links';
    }
    // The file psrpt_links_path() names: the folder plus a sha256 hash and a fixed ending
    $path = $dir . DIRECTORY_SEPARATOR . hash('sha256', 'link:' . $name) . '.link';
    $raw = is_file($path) ? @file_get_contents($path) : false;
    $link = is_string($raw) ? json_decode($raw, true) : null;
    if (!is_array($link) || ($link['name'] ?? null) !== $name || (int) ($link['exp'] ?? 0) <= time()) {
        return null;
    }
    return psrpt_room_preview_spelling($link['spelling'] ?? null, $name) ?? psrpt_room_preview_name($link['name']);
}

/** The folder of the pictures drawn, made if need be and refused to the web; null if it cannot be. */
function psrpt_room_preview_dir(): ?string
{
    $dir = (string) psrpt_room_preview_setting('PSRPT_ROOM_PREVIEW_DIR', PSRPT_ROOM_PREVIEW_DIR);
    if ($dir === '') {
        $dir = rtrim(sys_get_temp_dir(), '/\\') . DIRECTORY_SEPARATOR . 'psrpt-room-previews';
    }
    if (!is_dir($dir) && !@mkdir($dir, 0700, true) && !is_dir($dir)) {
        return null;
    }
    $deny = $dir . DIRECTORY_SEPARATOR . '.htaccess';
    if (!is_file($deny)) {
        @file_put_contents($deny, "Require all denied\n");
    }
    return is_writable($dir) ? $dir : null;
}

/** What the picture is drawn with, next to this file. */
function psrpt_room_preview_assets(): string
{
    return __DIR__ . DIRECTORY_SEPARATOR . 'psrpt_room_preview';
}

/** Whether this PHP can draw the picture: GD with FreeType and JPEG, and the files to draw it with. */
function psrpt_room_preview_can_draw(): bool
{
    if (!function_exists('imagettftext') || !function_exists('imagecreatefrompng') || !function_exists('imagejpeg')) {
        return false;
    }
    $assets = psrpt_room_preview_assets();
    foreach (['base.png', 'avatar.png', 'PlusJakartaSans-Title.ttf', 'PlusJakartaSans-Text.ttf'] as $file) {
        if (!is_file($assets . DIRECTORY_SEPARATOR . $file)) {
            return false;
        }
    }
    return true;
}

/** The picture's version for a name as it is spelt: its address and its file change with the design and the spelling. */
function psrpt_room_preview_version(string $shown): string
{
    return substr(hash('sha256', 'psrpt-room-preview:' . PSRPT_ROOM_PREVIEW_DESIGN . ':' . $shown), 0, 16);
}

// ------------------------------------------------------------------ drawing
//
// The design (room-preview-source/source.html#room=<name>), in pixels of the 1200 x 630 picture:
// the name's row 194 from the top, after the brand; the circle (96, with its ring and glow in
// avatar.png) at 72 from the left, the title "<name>’s room" 20 to its right, 72 px Plus Jakarta Sans
// ExtraBold with lines of 1.04 and 1.5 px less between letters, at most two lines (smaller for a
// long name), the circle and the title centred on each other; 26 below them the two lines "Join from
// your browser or the app, / whenever <name> plays.", 30 px SemiBold with lines of 1.35, #c9c4e6
// (down to 24 px for a very wide name, rather than with the name broken in two)
// (drawn at weight 710 and spaced as 600, which looks as Chrome on a Mac draws 600: render.sh).

/** Vertical metrics of Plus Jakarta Sans (hhea, per em): CSS puts a line's baseline by them. */
const PSRPT_ROOM_PREVIEW_ASCENT = 1.038;
const PSRPT_ROOM_PREVIEW_DESCENT = 0.222;

/**
 * The fonts' advances and kerning in font units (metrics.json, made with the fonts by render.sh): GD
 * rounds each advance to whole pixels and reads no kerning, so the letters are placed by these.
 * By the font file's name: "PlusJakartaSans-Title.ttf" is "Title".
 *
 * @return array{upem: int, advance: array<string, int>, kern: array<string, int>, drawn?: array<string, int>}|null
 */
function psrpt_room_preview_metrics(string $font): ?array
{
    static $all = null;
    if ($all === null) {
        $raw = @file_get_contents(psrpt_room_preview_assets() . DIRECTORY_SEPARATOR . 'metrics.json');
        $all = is_string($raw) ? json_decode($raw, true) : null;
        $all = is_array($all) ? $all : [];
    }
    $name = preg_replace('/^PlusJakartaSans-|\.ttf$/', '', basename($font));
    $metrics = $all[$name] ?? null;
    return is_array($metrics) && (int) ($metrics['upem'] ?? 0) > 0 && is_array($metrics['advance'] ?? null) && is_array($metrics['kern'] ?? null)
        ? $metrics : null;
}

/** A character's advance in pixels at a size in pixels: the font's, or as GD measures it (ink, so with an "H" after it). */
function psrpt_room_preview_advance(string $font, float $px, string $char): float
{
    $metrics = psrpt_room_preview_metrics($font);
    if ($metrics !== null && isset($metrics['advance'][$char])) {
        return (int) $metrics['advance'][$char] * $px / (int) $metrics['upem'];
    }
    static $cache = [];
    $key = $font . '|' . $px . '|' . $char;
    if (!isset($cache[$key])) {
        $pt = $px * 0.75; // GD draws at 96 dpi
        $with = imagettfbbox($pt, 0, $font, $char . 'H');
        $alone = imagettfbbox($pt, 0, $font, 'H');
        $cache[$key] = $with === false || $alone === false ? $px * 0.6 : (float) ($with[2] - $alone[2]);
    }
    return $cache[$key];
}

/**
 * How far right of its place a letter is drawn: half of what the weight drawn is narrower than the
 * weight it is spaced by (metrics.json "drawn"), so that a bolder letter stands in the middle of its place.
 */
function psrpt_room_preview_shift(string $font, float $px, string $char): float
{
    $metrics = psrpt_room_preview_metrics($font);
    if ($metrics === null || !isset($metrics['drawn'][$char], $metrics['advance'][$char])) {
        return 0.0;
    }
    return ((int) $metrics['advance'][$char] - (int) $metrics['drawn'][$char]) / 2 * $px / (int) $metrics['upem'];
}

/** The kerning between two characters in pixels at a size in pixels (0 without metrics.json). */
function psrpt_room_preview_kern(string $font, float $px, string $left, string $right): float
{
    $metrics = psrpt_room_preview_metrics($font);
    return $metrics !== null ? (int) ($metrics['kern'][$left . $right] ?? 0) * $px / (int) $metrics['upem'] : 0.0;
}

/** @return list<string> */
function psrpt_room_preview_chars(string $text): array
{
    return preg_split('//u', $text, -1, PREG_SPLIT_NO_EMPTY) ?: [];
}

function psrpt_room_preview_width(string $font, float $px, float $spacing, string $text): float
{
    $width = 0.0;
    $before = '';
    foreach (psrpt_room_preview_chars($text) as $char) {
        $width += psrpt_room_preview_kern($font, $px, $before, $char) + psrpt_room_preview_advance($font, $px, $char) + $spacing;
        $before = $char;
    }
    return $width;
}

/**
 * Lines of at most $max pixels, broken where a browser breaks them: after a space or a "-"; with
 * $anywhere also between any two letters of a word too long for a line.
 *
 * @return list<string>|null null when a word does not fit and $anywhere is false
 */
function psrpt_room_preview_wrap(string $font, float $px, float $spacing, string $text, float $max, bool $anywhere): ?array
{
    $pieces = preg_split('/(?<=[ -])/', $text, -1, PREG_SPLIT_NO_EMPTY) ?: [];
    $lines = [];
    $line = '';
    foreach ($pieces as $piece) {
        if ($line !== '' && psrpt_room_preview_width($font, $px, $spacing, rtrim($line . $piece)) > $max) {
            $lines[] = rtrim($line);
            $line = '';
        }
        $line .= $piece;
        while (psrpt_room_preview_width($font, $px, $spacing, rtrim($line)) > $max) {
            if (!$anywhere) {
                return null;
            }
            // Cut the line where it no longer fits
            $chars = psrpt_room_preview_chars($line);
            $fit = '';
            foreach ($chars as $char) {
                if ($fit !== '' && psrpt_room_preview_width($font, $px, $spacing, $fit . $char) > $max) {
                    break;
                }
                $fit .= $char;
            }
            $lines[] = $fit;
            $line = (string) substr($line, strlen($fit));
        }
    }
    if (trim($line) !== '') {
        $lines[] = rtrim($line);
    }
    return $lines;
}

/**
 * Draws a line letter by letter (for the letter spacing), from its baseline's left end.
 *
 * @param \GdImage $image
 */
function psrpt_room_preview_text($image, string $font, float $px, float $spacing, int $color, float $x, float $y, string $text): void
{
    $before = '';
    foreach (psrpt_room_preview_chars($text) as $char) {
        $x += psrpt_room_preview_kern($font, $px, $before, $char);
        if ($char !== ' ') {
            $at = $x + psrpt_room_preview_shift($font, $px, $char);
            imagettftext($image, $px * 0.75, 0, (int) round($at), (int) round($y), $color, $font, $char);
        }
        $x += psrpt_room_preview_advance($font, $px, $char) + $spacing;
        $before = $char;
    }
}

/** The picture for a name as it is spelt ("Nico"), as JPEG; null if it cannot be drawn. */
function psrpt_room_preview_draw(string $name): ?string
{
    if (!psrpt_room_preview_can_draw()) {
        return null;
    }
    $assets = psrpt_room_preview_assets() . DIRECTORY_SEPARATOR;
    $bold = $assets . 'PlusJakartaSans-Title.ttf';
    $semi = $assets . 'PlusJakartaSans-Text.ttf';
    $image = @imagecreatefrompng($assets . 'base.png');
    $avatar = @imagecreatefrompng($assets . 'avatar.png');
    if ($image === false || $avatar === false || imagesx($image) !== 1200 || imagesy($image) !== 630) {
        return null;
    }
    imagealphablending($image, true);
    $white = imagecolorallocate($image, 255, 255, 255);
    $soft = imagecolorallocate($image, 0xc9, 0xc4, 0xe6);
    if ($white === false || $soft === false) {
        return null;
    }

    // The title: as large as fits in two lines, down to 40 px; then broken anywhere
    $title = $name . "\u{2019}s room";
    $left = 72 + 96 + 20;
    $max = 700 - 96 - 20;
    $px = 72.0;
    $lines = null;
    foreach ([72.0, 66.0, 60.0, 54.0, 48.0, 44.0, 40.0] as $size) {
        $wrapped = psrpt_room_preview_wrap($bold, $size, -1.5 * $size / 72, $title, $max, false);
        if ($wrapped !== null && count($wrapped) <= 2) {
            $px = $size;
            $lines = $wrapped;
            break;
        }
    }
    if ($lines === null) {
        $px = 40.0;
        $lines = array_slice((array) psrpt_room_preview_wrap($bold, $px, -1.5 * $px / 72, $title, $max, true), 0, 3);
    }
    $spacing = -1.5 * $px / 72;
    $line_height = 1.04 * $px;
    $row_top = 194.0;
    $title_height = count($lines) * $line_height;
    $row_height = max(96.0, $title_height);

    // The circle and its initial, centred on the title
    $circle_top = $row_top + ($row_height - 96) / 2;
    imagecopy($image, $avatar, 72 - 52, (int) round($circle_top) - 52, 0, 0, imagesx($avatar), imagesy($avatar));
    $initial = strtoupper($name[0]);
    $initial_px = 46.0;
    $initial_x = 72 + (96 - psrpt_room_preview_advance($bold, $initial_px, $initial)) / 2;
    $initial_y = $circle_top + (96 - (PSRPT_ROOM_PREVIEW_ASCENT + PSRPT_ROOM_PREVIEW_DESCENT) * $initial_px) / 2 + PSRPT_ROOM_PREVIEW_ASCENT * $initial_px;
    psrpt_room_preview_text($image, $bold, $initial_px, 0, $white, $initial_x, $initial_y, $initial);

    // A line's baseline, as CSS puts it in its line box
    $baseline = fn (float $size, float $height): float => ($height - (PSRPT_ROOM_PREVIEW_ASCENT + PSRPT_ROOM_PREVIEW_DESCENT) * $size) / 2
        + PSRPT_ROOM_PREVIEW_ASCENT * $size;
    $y = $row_top + ($row_height - $title_height) / 2;
    foreach ($lines as $line) {
        psrpt_room_preview_text($image, $bold, $px, $spacing, $white, $left, $y + $baseline($px, $line_height), $line);
        $y += $line_height;
    }

    // The two lines below it: smaller rather than with the name broken in two, for a very wide name
    $y = $row_top + $row_height + 26;
    $text_px = 30.0;
    $words = [];
    foreach ([30.0, 27.0, 24.0] as $size) {
        $text_px = $size;
        $words = [];
        foreach (['Join from your browser or the app,', 'whenever ' . $name . ' plays.'] as $line) {
            $parts = psrpt_room_preview_wrap($semi, $size, 0, $line, 700, $size === 24.0);
            if ($parts === null) {
                $words = null;
                break;
            }
            array_push($words, ...$parts);
        }
        if ($words !== null && count($words) <= 3) {
            break;
        }
    }
    $text_height = 1.35 * $text_px;
    foreach (array_slice((array) $words, 0, 4) as $line) {
        psrpt_room_preview_text($image, $semi, $text_px, 0, $soft, 72, $y + $baseline($text_px, $text_height), $line);
        $y += $text_height;
    }

    ob_start();
    imagejpeg($image, null, 88);
    $jpeg = (string) ob_get_clean();
    return $jpeg !== '' ? $jpeg : null;
}

/** The picture for a name as it is spelt, from the folder, drawn and kept there the first time; null if it cannot be. */
function psrpt_room_preview_picture(string $name): ?string
{
    $dir = psrpt_room_preview_dir();
    if ($dir === null) {
        return null;
    }
    // The folder plus a sha256 hash and a fixed ending, never the name itself
    $path = $dir . DIRECTORY_SEPARATOR . hash('sha256', 'psrpt-room-preview:' . PSRPT_ROOM_PREVIEW_DESIGN . ':' . $name) . '.jpg';
    $kept = is_file($path) ? @file_get_contents($path) : false;
    if (is_string($kept) && $kept !== '') {
        return $kept;
    }
    // One drawing at a time: a burst of fetchers for a new link draws it once
    $lock = @fopen($dir . DIRECTORY_SEPARATOR . 'draw.lock', 'c');
    if ($lock === false || !flock($lock, LOCK_EX)) {
        return null;
    }
    try {
        $kept = is_file($path) ? @file_get_contents($path) : false;
        if (is_string($kept) && $kept !== '') {
            return $kept;
        }
        $jpeg = psrpt_room_preview_draw($name);
        if ($jpeg === null) {
            return null;
        }
        $tmp = $path . '.' . bin2hex(random_bytes(6)) . '.tmp';
        if (@file_put_contents($tmp, $jpeg) === false || !@rename($tmp, $path)) {
            @unlink($tmp);
        }
        // Now and then: pictures not drawn for a while go (a name given up, an older design)
        if (random_int(1, 20) === 1) {
            $keep = (int) psrpt_room_preview_setting('PSRPT_ROOM_PREVIEW_KEEP_DAYS', PSRPT_ROOM_PREVIEW_KEEP_DAYS);
            foreach (glob($dir . DIRECTORY_SEPARATOR . '*.jpg') ?: [] as $old) {
                if (preg_match('/^[0-9a-f]{64}\.jpg$/', basename($old)) && (int) @filemtime($old) < time() - $keep * 86400) {
                    @unlink($old); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - a file of the folder's own listing, named by a hash
                }
            }
        }
        return $jpeg;
    } finally {
        flock($lock, LOCK_UN);
        fclose($lock);
    }
}

/**
 * Forgets a name's picture: its link is gone. Only the one in small letters, as the link's spelling is
 * gone with it: one with capitals goes with the pictures not drawn for PSRPT_ROOM_PREVIEW_KEEP_DAYS, and
 * is never answered meanwhile (only a link the room links have gets its picture).
 */
function psrpt_room_preview_forget(string $name): void
{
    $dir = psrpt_room_preview_dir();
    if ($dir !== null) {
        $path = $dir . DIRECTORY_SEPARATOR . hash('sha256', 'psrpt-room-preview:' . PSRPT_ROOM_PREVIEW_DESIGN . ':' . $name) . '.jpg';
        if (is_file($path)) {
            @unlink($path); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the data folder plus a sha256 hash and a fixed ending, never a name itself
        }
    }
}

// ------------------------------------------------------------------ answers

function psrpt_room_preview_headers(int $status, string $type, string $cache): void
{
    http_response_code($status);
    header('Content-Type: ' . $type);
    header('Cache-Control: ' . $cache);
    header('X-Content-Type-Options: nosniff');
    header('Referrer-Policy: no-referrer');
    header('X-Robots-Tag: noindex');
}

/**
 * The page with the preview tags. $room: the name whose preview it is, or null for the page's own;
 * $shown: that name as its owner writes it; $to: where people go on to.
 *
 * @return never
 */
function psrpt_room_preview_page(int $status, ?string $room, string $shown, string $to): void
{
    $page = psrpt_room_preview_url('PSRPT_PAGE_URL', PSRPT_PAGE_URL);
    $links = psrpt_room_preview_url('PSRPT_ROOM_LINKS_URL', PSRPT_ROOM_LINKS_URL);
    $picture = psrpt_room_preview_url('PSRPT_PAGE_PICTURE', PSRPT_PAGE_PICTURE);
    $type = 'image/png';
    $alt = PSRPT_ROOM_PREVIEW_PAGE_ALT;
    if ($room !== null) {
        $title = $shown . "\u{2019}s room \u{00b7} ControlTogether";
        $text = 'Join from your browser or the app, whenever ' . $shown . ' plays.';
        $url = $links . $room;
        $alt = $shown . "\u{2019}s room on ControlTogether. Join from your browser or the app.";
        if (psrpt_room_preview_can_draw() && psrpt_room_preview_dir() !== null) {
            $picture = $links . $room . '.jpg?v=' . psrpt_room_preview_version($shown);
            $type = 'image/jpeg';
        }
        $go = 'Open ' . $shown . "\u{2019}s room";
    } else {
        $title = PSRPT_ROOM_PREVIEW_PAGE_TITLE;
        $text = PSRPT_ROOM_PREVIEW_PAGE_TEXT;
        $url = $page;
        $go = 'Open ControlTogether';
    }
    $h = 'psrpt_room_preview_html';
    $tags = [
        ['property', 'og:type', 'website'],
        ['property', 'og:site_name', 'ControlTogether'],
        ['property', 'og:title', $title],
        ['property', 'og:description', $text],
        ['property', 'og:url', $url],
        ['property', 'og:image', $picture],
        ['property', 'og:image:type', $type],
        ['property', 'og:image:width', '1200'],
        ['property', 'og:image:height', '630'],
        ['property', 'og:image:alt', $alt],
        ['name', 'twitter:card', 'summary_large_image'],
        ['name', 'twitter:title', $title],
        ['name', 'twitter:description', $text],
        ['name', 'twitter:image', $picture],
    ];
    $meta = '';
    foreach ($tags as [$kind, $key, $value]) {
        $meta .= '<meta ' . $kind . '="' . $h($key) . '" content="' . $h($value) . '">' . "\n";
    }
    psrpt_room_preview_headers($status, 'text/html; charset=utf-8', 'public, max-age=600');
    header("Content-Security-Policy: default-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'");
    if (($_SERVER['REQUEST_METHOD'] ?? 'GET') === 'HEAD') {
        exit;
    }
    echo "<!doctype html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
        . "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
        . "<meta name=\"robots\" content=\"noindex\">\n<meta name=\"referrer\" content=\"no-referrer\">\n"
        . "<meta name=\"color-scheme\" content=\"dark\">\n"
        . '<meta http-equiv="refresh" content="' . $h('0; url=' . $to) . '">' . "\n"
        . '<title>' . $h($title) . "</title>\n"
        . '<meta name="description" content="' . $h($text) . '">' . "\n"
        . $meta
        . "</head>\n<body>\n"
        . '<p><a href="' . $h($to) . '">' . $h($go) . "</a></p>\n"
        . "</body>\n</html>\n";
    exit;
}

/** @return never */
function psrpt_room_preview_missing(): void
{
    psrpt_room_preview_headers(404, 'text/plain; charset=utf-8', 'no-store');
    echo "no such room link\n";
    exit;
}

/**
 * The page's own picture in place of a room's: for a name nobody has (any more), whose picture a chat app
 * may still ask for, and when this PHP cannot draw one.
 *
 * @return never
 */
function psrpt_room_preview_page_picture(): void
{
    psrpt_room_preview_headers(302, 'text/plain; charset=utf-8', 'public, max-age=600');
    header('Location: ' . psrpt_room_preview_url('PSRPT_PAGE_PICTURE', PSRPT_PAGE_PICTURE));
    exit;
}

// ------------------------------------------------------------------ the request

if (PHP_SAPI === 'cli') {
    $args = array_slice((array) ($_SERVER['argv'] ?? []), 1);
    $name = psrpt_room_preview_asked($args[1] ?? null);
    if (($args[0] ?? '') !== 'draw' || $name === null || !isset($args[2])) {
        fwrite(STDERR, "usage: php psrpt_room_preview.php draw <name, spelt as it is shown> <file.jpg>\n");
        exit(2);
    }
    $jpeg = psrpt_room_preview_draw((string) $args[1]);
    if ($jpeg === null) {
        fwrite(STDERR, "this PHP cannot draw the picture: it needs GD with FreeType and JPEG, and the folder psrpt_room_preview/\n");
        exit(1);
    }
    file_put_contents((string) $args[2], $jpeg); // nosemgrep: php.lang.security.injection.tainted-filename.tainted-filename - the command line only (PHP_SAPI cli): the operator names the file to draw into, no web request reaches it
    exit(0);
}

$method = $_SERVER['REQUEST_METHOD'] ?? 'GET';
if ($method !== 'GET' && $method !== 'HEAD') {
    header('Allow: GET, HEAD');
    psrpt_room_preview_headers(405, 'text/plain; charset=utf-8', 'no-store');
    echo 'method_not_allowed' . "\n";
    exit;
}

// "/nico" or "/nico.jpg" after the file's name (the edge's /r/), or ?name=nico[&picture=1]
$asked = $_SERVER['PATH_INFO'] ?? '';
$picture = false;
if (is_string($asked) && $asked !== '') {
    $asked = rtrim($asked, '/');
    $picture = substr($asked, -4) === '.jpg';
    $asked = substr($asked, 1, $picture ? -4 : null);
} else {
    $asked = $_GET['name'] ?? null;
    $picture = ($_GET['picture'] ?? '') === '1';
}
$name = psrpt_room_preview_asked($asked);
$page = psrpt_room_preview_url('PSRPT_PAGE_URL', PSRPT_PAGE_URL);
if ($name === null) {
    if ($picture) {
        psrpt_room_preview_missing();
    }
    psrpt_room_preview_page(404, null, '', $page);
}
$shown = psrpt_room_preview_link($name);

if ($picture) {
    if ($shown === null) {
        psrpt_room_preview_forget($name);
        psrpt_room_preview_page_picture();
    }
    $jpeg = psrpt_room_preview_picture($shown);
    if ($jpeg === null) {
        psrpt_room_preview_page_picture();
    }
    psrpt_room_preview_headers(200, 'image/jpeg', 'public, max-age=86400');
    header("Content-Security-Policy: default-src 'none'");
    header('Content-Length: ' . strlen($jpeg));
    if ($method !== 'HEAD') {
        echo $jpeg; // nosemgrep: php.lang.security.injection.echoed-request.echoed-request - the JPEG drawn here, as image/jpeg with nosniff and default-src 'none', never HTML; the name in it is checked by psrpt_room_preview_asked()
    }
    exit;
}

// A name nobody has (or whose support has ended) gets the page's own preview, answered 200 all the
// same: a chat app that previews a mistyped link must not count as a bad visitor at the edge.
// People go on to the page, which says what is wrong with the link.
psrpt_room_preview_page(200, $shown === null ? null : $name, (string) $shown, $page . '#r=' . $name);
