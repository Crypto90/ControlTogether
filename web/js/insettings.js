// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The apps' own pages as a page of their Settings (mobile/: ui/SettingsWeb.kt, SettingsWeb.swift), as
// the desktop's Settings has them: under Settings' own heading, beside its sidebar. Asked for with
// ?in=settings (keys.html, looks.html, livesettings.html, hud.html: its Display options alone), or
// with setInSettings() by a page that is also shown on its own (friends.html, ctFriends.settings).
// The page's own title, Done and tabs give way to Settings' (css/mobileapp.css, css/friendsapp.css).

const root = document.documentElement;

/** Whether the page is shown inside the app's Settings. */
export function inSettings() {
  return root.classList.contains('in-settings');
}

export function setInSettings(on) {
  root.classList.toggle('in-settings', !!on);
}

if (new URLSearchParams(location.search).get('in') === 'settings') setInSettings(true);
