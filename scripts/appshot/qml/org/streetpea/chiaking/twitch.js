// The Twitch elements of the stream-twitch picture: the made-up channel of TwitchElements::sample()
// (gui/src/twitchelements.cpp), with its spans turned into moments around `now` as real data has
// them, and every element where kElements puts it by default.
.pragma library

// id, shown by default, x, y (kElements)
const ELEMENTS = [
    ["follower", true, 1.0, 0.085], ["subscriber", true, 1.0, 0.193], ["gift", false, 0.62, 0.21],
    ["bits", true, 1.0, 0.301], ["raid", false, 0.62, 0.315], ["redemption", false, 0.62, 0.42],
    ["topcheer", false, 0.62, 0.0], ["session", false, 0.62, 0.105], ["viewers", true, 1.0, 0.0],
    ["uptime", true, 1.0, 0.06], ["goal_follow", true, 0.5, 0.836], ["goal_sub", true, 0.5, 1.0],
    ["hype", true, 0.0, 0.655], ["poll", true, 1.0, 0.535], ["prediction", true, 1.0, 0.99],
    ["charity", true, 0.5, 0.673], ["adbreak", true, 1.0, 0.738], ["recent", false, 0.0, 1.0],
    ["chat", true, 0.0, 0.387]
];

function values(show) {
    const v = { uptime_joined: true, topcheer_span: "stream" };
    for (const [id, on, x, y] of ELEMENTS) {
        v[id + "_show"] = show ? show(id, on) : on;
        v[id + "_x"] = x;
        v[id + "_y"] = y;
        v[id + "_scale"] = 100;
    }
    return v;
}

function data(now) {
    return {
        follower: { name: "luna_plays", at: now - 120000 },
        subscriber: { name: "pixelwolf", tier: "Tier 1", months: 6 },
        gift: { name: "nightowl", count: 5, total: 25 },
        bits: { name: "sunny_k", bits: 500 },
        raid: { name: "tobi_tv", viewers: 42 },
        redemption: { name: "mira", reward: "Jump!", cost: 500 },
        topcheer: { name: "sunny_k", bits: 2500, avatar: "", stream: true },
        session: { followers: 12, subs: 3, bits: 2400 },
        viewers: 1284,
        since: now - (2 * 3600 + 14 * 60 + 5) * 1000,
        goal_follow: { current: 412, target: 500, text: "next goal: a full no-hit run" },
        goal_sub: { current: 37, target: 50, text: "at 50 we play the hardest mode" },
        hype: { level: 3, progress: 720, goal: 1000, top: "nightowl", ends: now + 161000 },
        poll: { title: "Which boss do we fight next?", total: 1024, ends: now + 48000, done: false,
                choices: [{ title: "Fire Golem", votes: 553 }, { title: "Ice Queen", votes: 317 }, { title: "Shadow Twins", votes: 154 }] },
        prediction: { title: "Will Nova beat the boss first try?", locks: now + 72000, locked: false, winner: -1, done: false,
                      outcomes: [{ title: "Yes", points: 48200, users: 310 }, { title: "No", points: 29500, users: 190 }] },
        charity: { name: "[YOUR CAUSE]", current: "€1,240", target: "€2,000", progress: 0.62 },
        adbreak: { next: now + 260000, until: 0 },
        recent: [
            { kind: "follow", name: "luna_plays", text: "followed" },
            { kind: "sub", name: "pixelwolf", text: "subscribed · 6 months" },
            { kind: "bits", name: "sunny_k", text: "cheered 500" },
            { kind: "raid", name: "tobi_tv", text: "raided with 42" },
            { kind: "points", name: "mira", text: "redeemed Jump!" },
            { kind: "gift", name: "nightowl", text: "gifted 5 subs" }
        ],
        chat: [
            { key: "s1", from: "twitch", kind: "say", name: "kirobyte", color: "#FF7F50", text: "that dodge was clean", badges: ["sub"] },
            { key: "s2", from: "tiktok", kind: "say", name: "luna_plays", color: "#5FBFFF", text: "first time here, love the co-op setup!", badges: [] },
            { key: "s3", from: "twitch", kind: "say", name: "sunny_k", color: "#DAA520", text: "do the jump again", badges: ["sub", "bits"] },
            { key: "s4", from: "tiktok", kind: "gift", what: "sent a Rose x5", name: "sam_on_tour", color: "#FF69B4", text: "", badges: [] },
            { key: "s5", from: "youtube", kind: "say", name: "Theo Brandt", color: "#C79BFF", text: "Mia carrying this run", badges: ["mod"] }
        ]
    };
}
