.pragma library

// What is being written in the friends' chats (FriendsPanel.qml), and the message it answers, by chat: once for the
// app, since the panel is there twice (over the start page, and beside a game with each session). Kept while the app
// runs and never written down.

const drafts = {};

function of(chat) {
    return drafts[chat] || { text: "", replyTo: null };
}

function keep(chat, text, replyTo) {
    if (text || replyTo)
        drafts[chat] = { text: text, replyTo: replyTo };
    else
        delete drafts[chat];
}

function clear() {
    for (const chat in drafts)
        delete drafts[chat];
}
