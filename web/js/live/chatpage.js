// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings › Chat in the phone, tablet and TV apps: the viewers' chat of every platform in one (js/live/chat.js), as
// the desktop's ChatPage.qml: how each one comes in, what the stream shows of it, and the chat beside the game.

import { group, pill, row } from '../setparts.js';

/**
 * @param {{values: function(string): any, bind: function(function(): void): void, post: function(object): void, openPage: function(string): void,
 *   switchOf: function, badge: function, twitch: object, live: function(): boolean}} o the settings page's own (settingsapp.js)
 */
export function chatPage(o) {
  const { bind, post, openPage, switchOf, twitch } = o;

  const lamp = o.badge('', '');
  const logIn = pill('ghost', 'Log in', '', () => openPage('twitch'));
  const twitchRow = row({ title: 'Twitch', controls: [lamp, logIn] });
  bind(() => {
    const on = twitch.state === 'logged_in';
    const writes = on && twitch.canWrite;
    lamp.hidden = !on;
    lamp.textContent = twitch.events === 'on' ? 'Connected' : 'Connecting …';
    lamp.className = `badge dot ${twitch.events === 'on' ? 'good' : 'wait'}`;
    logIn.hidden = writes || (on && twitch.events !== 'on');
    logIn.set('ghost', on ? 'Log in again' : 'Log in', '');
    twitchRow.setSubtitle(!on ? 'Read and write. Uses the Twitch account you log in with.'
      : writes || twitch.events !== 'on' ? `Read and write, as ${twitch.login}.`
        : `Reads along as ${twitch.login}. To write as well, log in to Twitch once more: the app did not ask for that before.`);
  });

  const open = pill('primary', 'Open the chat', 'chat', () => post({ type: 'chat-open' }));
  bind(() => { open.disabled = !o.live(); });

  return {
    title: 'Chat',
    text: 'Everything your viewers write, from all places you stream to, in one chat. Each message carries the sign of its platform.',
    parts: [
      group('Your chats', [twitchRow]),
      group('On the stream', [
        row({ title: 'Chat on the wide stream', subtitle: 'The last messages, over the game. Its place and size: Twitch elements.',
          switch: switchOf('twitch_elements/chat_show', 'Chat on the wide stream') }),
        row({ title: 'Chat on the upright stream', subtitle: 'Clear of TikTok\'s own buttons and its own chat.',
          switch: switchOf('live/upright_chat', 'Chat on the upright stream') }),
        row({ title: 'Sign of the platform', subtitle: 'A small sign before every name.', switch: switchOf('chat/signs', 'Sign of the platform') }),
        row({ title: 'Gifts, subs and follows in the chat', subtitle: 'Marked in colour between the messages.',
          switch: switchOf('chat/events', 'Gifts, subs and follows in the chat') }),
        row({ title: 'Show links', subtitle: 'Off, a link in a message is left out on the stream. In your own chat you always see it.',
          switch: switchOf('chat/links', 'Show links on the stream') }),
        row({ title: 'Hidden words', subtitle: 'The same list as for the alerts: a message with one of them stays off the stream.',
          controls: [pill('ghost', 'Alerts', '', () => openPage('alerts'))] }),
      ]),
      group('With your viewers', [
        row({ title: '!join from every chat', subtitle: 'Viewers get in line for your viewer queue from TikTok\'s and YouTube\'s chat as well. Twitch\'s always counts.',
          switch: switchOf('chat/join', '!join from every chat') }),
        row({ title: 'The chat beside the game', subtitle: 'While you are live, under Go live in the stream menu: read, show a message big on the stream, hide one, and write back.',
          controls: [open] }),
      ]),
    ],
  };
}
