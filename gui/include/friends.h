// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_FRIENDS_H
#define CHIAKI_FRIENDS_H

#include <coplay/friends_crypto.h>

#include "shownlink.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>

class QNetworkAccessManager;

/*
 * Friends, chats and status (docs/friends.md, the protocol in docs/friends-protocol.md).
 *
 * One identity per player, this computer one of its devices. What it knows (keys, friends,
 * conversations, chats, groups) is kept in one file in the app's data folder, sealed with a
 * key from the system's password store (keystore.h). It talks to the friends server
 * (server/friends/psrpt_friends.php) with signed requests; the server only ever sees sealed
 * notes. Everything sealed and opened here goes through coplay/friends_crypto.h.
 *
 * Nothing happens before the player switches friends on: no identity is made, no server asked.
 */
class FriendsClient : public QObject
{
	Q_OBJECT

	/** Friends are on: an identity exists and the server is used. */
	Q_PROPERTY(bool enabled READ Enabled NOTIFY changed)
	/** Talking to the server works right now. */
	Q_PROPERTY(bool online READ Online NOTIFY changed)
	Q_PROPERTY(QString problem READ Problem NOTIFY changed)
	/** The friends server; empty for the default one. */
	Q_PROPERTY(QString server READ ServerAddress WRITE SetServer NOTIFY changed)
	Q_PROPERTY(QString defaultServer READ DefaultServer CONSTANT)
	/** The own friend link, for the app (psrpt://friend/...) and for a browser. */
	Q_PROPERTY(QString link READ LinkShown NOTIFY changed)
	Q_PROPERTY(QString webLink READ WebLink NOTIFY changed)
	/** The own friend code, twelve digits for the link, as shown ("1234 5678 9012"); empty until the server has it. */
	Q_PROPERTY(QString friendCode READ FriendCodeText NOTIFY changed)
	/** Linking another device: "" (not), "waiting" (for the other device), "code" (both show linkCode),
	 *  "sending", "receiving", "done", "failed". */
	Q_PROPERTY(QString linkState READ LinkState NOTIFY changed)
	/** The six digits both devices show, to compare. */
	Q_PROPERTY(QString linkCode READ LinkCodeText NOTIFY changed)
	/** On the device that has the friends: what the new device needs (psrpt://link/...). */
	Q_PROPERTY(QString linkText READ LinkText NOTIFY changed)
	/** The devices of this identity: id, kind (1 the app, 2 a web browser), me (this one). */
	Q_PROPERTY(QVariantList devices READ Devices NOTIFY changed)
	/** This identity's fingerprint (base64url), empty while friends are off. */
	Q_PROPERTY(QString fingerprint READ Fingerprint NOTIFY changed)
	/** Each: fp, name, avatar (data URL), state ("online", "away", "busy", "web", "offline"), activity, room (map or null), free, checked, safety. */
	Q_PROPERTY(QVariantList friends READ Friends NOTIFY changed)
	/**
	 * Bring your friends (docs/friends.md): {brought: [{fp, name, avatar, minutes, done}], came: {fp,
	 * name, r, minutes, vouched} or null}, as the page's FriendsClient.bring.
	 */
	Q_PROPERTY(QVariantMap bring READ Bring NOTIFY changed)
	/** Bring your friends as the looks server says (SetBringState): {r, rewarded, code}; empty before it answered. */
	Q_PROPERTY(QVariantMap invite READ Invite NOTIFY changed)
	/** Each: fp, name, avatar, text, incoming (bool), at. */
	Q_PROPERTY(QVariantList requests READ Requests NOTIFY changed)
	/** Each: fp, name. */
	Q_PROPERTY(QVariantList blocked READ Blocked NOTIFY changed)
	/** Each: id, kind ("friend" or "group"), title, avatar, last (text), at, unread. */
	Q_PROPERTY(QVariantList chats READ Chats NOTIFY changed)
	Q_PROPERTY(int unread READ Unread NOTIFY changed)
	/** online, away, busy, invisible */
	Q_PROPERTY(QString myState READ MyState WRITE SetMyState NOTIFY changed)
	Q_PROPERTY(QString myFree READ MyFree WRITE SetMyFree NOTIFY changed)
	/** Settings: who sees the status ("all", "nobody"), whether the game shows, whether friends may join the sessions ("always", "never"). */
	Q_PROPERTY(QString showStatus READ ShowStatus WRITE SetShowStatus NOTIFY changed)
	Q_PROPERTY(bool showGame READ ShowGame WRITE SetShowGame NOTIFY changed)
	Q_PROPERTY(QString friendsJoin READ FriendsJoin WRITE SetFriendsJoin NOTIFY changed)
	/** Read receipts, both ways: off sends none and shows none. */
	Q_PROPERTY(bool readReceipts READ ReadReceipts WRITE SetReadReceipts NOTIFY changed)
	/** Whether friends are told what this app owns (docs/friends-protocol.md "Owned"); on unless switched off. */
	Q_PROPERTY(bool shareOwned READ ShareOwned WRITE SetShareOwned NOTIFY changed)

	public:
		explicit FriendsClient(QObject *parent = nullptr);
		~FriendsClient() override;

		/** Where the state file lives (tests use a folder of their own) and which server to ask. */
		void SetStorage(const QString &folder, const QString &secret_name);
		void SetServer(const QString &url);
		/** The name and picture (a JPEG) friends see, from the player's profile. */
		void SetProfile(const QString &name, const QByteArray &avatar_jpeg);
		/**
		 * The own controller in its look, as friends see it next to the name (PadField(): {kind
		 * "skin", id, shape} or {kind "colour", colour, own, shape}); empty for none.
		 */
		void SetPad(const QVariantMap &pad);
		/** The own nameplate (coplay/nameplates.h), as friends see it round the picture and in the name; "" for none. */
		void SetPlate(const QString &id);
		/**
		 * What this app owns ("look:<id>", "skin:<id>", "plate:<id>", "emotes:<id>", "entrance:<id>"; all for a
		 * supporter), told to the friends while sharing it is on, once for each change, so that nobody gives
		 * one something twice (docs/friends-protocol.md "Owned").
		 */
		void SetOwned(const QStringList &items, bool all);
		/**
		 * Bring your friends as the looks server says: one's invite code (on the card, for new friends),
		 * whether the Kindred set is ours, and its code.
		 */
		void SetBringState(const QString &r, bool rewarded, const QString &code);
		QVariantMap Invite() const { return invite_state; }
		QVariantMap Bring() const;
		/**
		 * Some time played together in a session with these players (their names): the friends of Bring
		 * your friends among them get it; the one we came through, at 20 minutes, is due a vouch (vouchDue).
		 */
		Q_INVOKABLE void played(const QStringList &names, int ms);
		/** The one we came through was vouched for (or never can be): asked no more. */
		Q_INVOKABLE void vouched(const QString &fp);
		/** What this computer is doing, for the status: "Playing X on PS5", a room to join. */
		void SetActivity(const QString &activity, const QVariantMap &room);
		/** How often to ask the server: the app's window open, or only in the tray. */
		void SetBackground(bool in_tray);

		bool Enabled() const { return enabled; }
		QString ServerAddress() const;
		static QString DefaultServer();
		/** Requests to the server and link previews still under way (tests wait for none). */
		int Pending() const { return pending_calls; }
		/** This identity's fingerprint, base64url. */
		QString Fingerprint() const;
		/**
		 * For a session (Friends may control this computer, docs/remote-desktop.md): this identity's
		 * keys; false while friends are off.
		 */
		bool SessionIdentity(coplay::friends::Identity &out) const;
		/** For a session: every friend whose card is here, with its identity's public keys. */
		std::vector<coplay::friends::KnownFriend> SessionFriends() const;
		/** Whether a fingerprint (base64url) is a friend's now: on the list, not only asked, nor blocked. */
		bool IsFriend(const QString &fp) const;
		/** A friend's name as the friends list shows it; empty for none. */
		QString FriendName(const QString &fp) const;
		bool Online() const { return online; }
		QString Problem() const { return problem; }
		QString Link() const;
		/** The friend link as people see and copy it ("controltogether://friend/…"). */
		QString LinkShown() const { return ShownLink(Link()); }
		QString WebLink() const;
		QString FriendCodeText() const;
		QVariantList Friends() const;
		QVariantList Requests() const;
		QVariantList Blocked() const;
		QVariantList Devices() const;
		/** Takes another device of this identity off the card: friends no longer write to it. */
		Q_INVOKABLE void removeDevice(const QString &id);
		QVariantList Chats() const;
		int Unread() const;
		QString MyState() const { return my_state; }
		void SetMyState(const QString &state);
		QString MyFree() const { return my_free; }
		void SetMyFree(const QString &text);
		QString ShowStatus() const;
		void SetShowStatus(const QString &who);
		bool ShowGame() const;
		void SetShowGame(bool on);
		QString FriendsJoin() const;
		bool ReadReceipts() const;
		void SetReadReceipts(bool on);
		bool ShareOwned() const;
		void SetShareOwned(bool on);
		/** Links in own messages get a preview (the app's setting, shared with a session's chat). */
		void SetLinkPreviews(bool on) { link_previews = on; }
		void SetFriendsJoin(const QString &who);

		/** Switches friends on: makes the identity and this device's keys, and puts the card on the server. */
		Q_INVOKABLE void enable();
		/** Switches them off on this device: forgets everything here (the friends keep their copy of the card). */
		Q_INVOKABLE void disable();
		/** Asks the server now: requests, messages, statuses. */
		Q_INVOKABLE void refresh();

		/**
		 * A friend link or friend code: looks it up and answers with linkLooked(ok, fp, name, avatar,
		 * error, link), link being the friend link a code stands for. Fewer than twelve digits (still
		 * typing) answer not ok, without an error.
		 */
		Q_INVOKABLE void lookUp(const QString &link);
		/**
		 * Whether a text is a friend link (psrpt://friend/…, a page's https://…/#f=…, or the part
		 * after it): the Join field hands those to the friends, as the page's field does.
		 */
		Q_INVOKABLE bool isFriendLink(const QString &text) const;
		/** A request to the owner of a friend link or friend code. */
		Q_INVOKABLE void sendRequest(const QString &link, const QString &text);
		/** A request that did not go out (or got no answer), once more. */
		Q_INVOKABLE void resendRequest(const QString &fp);
		Q_INVOKABLE void accept(const QString &fp);
		Q_INVOKABLE void decline(const QString &fp);
		Q_INVOKABLE void unfriend(const QString &fp);
		Q_INVOKABLE void block(const QString &fp);
		/** They may send requests again (they become no friend by it). */
		Q_INVOKABLE void unblock(const QString &fp);
		Q_INVOKABLE void setChecked(const QString &fp, bool checked);
		/** A new link: the old one stops working, the friends stay. */
		Q_INVOKABLE void newLink();

		/**
		 * The messages of a chat, oldest first: id, from (fp), name, mine, text, html, at, state
		 * ("sending", "sent", "failed"), join (map), plan, embed, reactions; deleted (a stand-in for
		 * a message its writer deleted), replyTo ({id, name, text, deleted, found}), mentionsMe.
		 */
		Q_INVOKABLE QVariantList messages(const QString &chat) const;
		/** A text message; reply is the id of the message it answers (empty: none). */
		Q_INVOKABLE void send(const QString &chat, const QString &text, const QString &reply = QString());
		/** Deletes one of this player's own messages for everybody in the chat. */
		Q_INVOKABLE void deleteMessage(const QString &chat, const QString &message);
		/** Mutes a chat on this device: minutes, or -1 until turned back on; 0 turns it back on. */
		Q_INVOKABLE void mute(const QString &chat, int minutes);
		/** Until when a chat is muted (ms since 1970; far ahead: until turned back on), 0 if it is not. */
		Q_INVOKABLE double mutedUntil(const QString &chat) const;
		/** The names that can be mentioned in a chat (the members of a group, the friend), without this player. */
		Q_INVOKABLE QVariantList mentionable(const QString &chat) const;
		/** A join card for a room: invite, title, game, console. */
		Q_INVOKABLE void sendJoin(const QString &chat, const QVariantMap &room);
		/**
		 * A gift for a friend (never a group): a code from Ko-fi with what it is (code, what, name,
		 * design, note; friendgift.h), sealed into their chat as a message whose text carries the code
		 * for an older app. False when the chat is no friend's or the gift is not well-formed.
		 */
		Q_INVOKABLE bool sendGift(const QString &chat, const QVariantMap &gift);
		/** The receipt for a gift opened here, to its giver: the gift card shows it opened on both sides. */
		Q_INVOKABLE void sendGiftOpened(const QString &chat, const QString &giftMessage);
		/** Everything that can be given (friendgift::Catalogue): from Chiaki.scenes.storeLooks and Chiaki.skins.skins. */
		/** pieces: a look's own pieces the app knows (friendgift::Catalogue). */
		Q_INVOKABLE QVariantList giftCatalogue(const QVariantList &looks, const QVariantList &skins, const QVariantList &pieces = {},
			const QVariantList &memberships = {}) const;
		/** {code}: the code in a pasted text (an e-mail whole, or the code as typed), "" if none. */
		Q_INVOKABLE QVariantMap giftCode(const QString &text) const;
		/** The Ko-fi page to buy a gift on. */
		Q_INVOKABLE QString giftKofiUrl(const QString &what, const QString &kofi) const;
		/** What a linked purchase is as a gift ("what"), from its looks, skins, credits and member; "" when it is several things. */
		Q_INVOKABLE QString giftWhatOf(const QVariantMap &purchase) const;
		/**
		 * Asks the looks server what a code holds, redeeming nothing: giftPeeked(code, {fits, holds,
		 * used, what}), fits "ok", "other", "used", "unknown", "replaced", "bad", or "" (no answer);
		 * what: the gift it was asked for, so that an answer for a gift picked before is told apart.
		 */
		Q_INVOKABLE void peekGift(const QString &code, const QString &what);
		/** Where peekGift asks (a test's own server); empty: the project's. */
		void SetLooksUrl(const QString &url) { looks_url = url; }
		Q_INVOKABLE void markRead(const QString &chat);

		// ---- groups (a chat whose id is the group's id)
		/** A new group with these friends in it, this player its admin; its id. */
		Q_INVOKABLE QString createGroup(const QString &name, const QStringList &friends);
		/** A group as the panel shows it: id, name, admin (this player is one), add ("admins" or "all"),
		 *  left, members (each: fp, name, admin, friend, me), banned (each: fp, name). Empty if there is none. */
		Q_INVOKABLE QVariantMap group(const QString &chat) const;
		Q_INVOKABLE bool isGroup(const QString &chat) const;
		Q_INVOKABLE void addToGroup(const QString &chat, const QStringList &friends);
		/** Admins only; a ban keeps them from being added again. */
		Q_INVOKABLE void removeFromGroup(const QString &chat, const QString &fp, bool ban);
		Q_INVOKABLE void setGroupAdmin(const QString &chat, const QString &fp, bool admin);
		Q_INVOKABLE void renameGroup(const QString &chat, const QString &name);
		/** "admins" or "all": who may add people. */
		Q_INVOKABLE void setGroupAdd(const QString &chat, const QString &who);
		Q_INVOKABLE void leaveGroup(const QString &chat);

		// ---- agreeing on a time, in any chat
		/** A plan: a title and times to choose from (ms since 1970). */
		Q_INVOKABLE void sendPlan(const QString &chat, const QString &title, const QVariantList &times);
		/** This player's answers to a plan: one per time, 0 no, 1 maybe, 2 yes. */
		Q_INVOKABLE void vote(const QString &chat, const QString &plan, const QVariantList &answers);

		// ---- reactions and who read what
		/** This player's reaction to a message: given, or taken back if it was given already. */
		Q_INVOKABLE void react(const QString &chat, const QString &message, const QString &emoji);
		/** Who has read the chat how far, for their pictures under the last message they saw:
		 *  each fp, name, avatar, at (the newest message they read, by its writer's clock). Empty with read receipts off. */
		Q_INVOKABLE QVariantList readers(const QString &chat) const;

		// ---- reports
		/** Sends these messages of a chat, opened, to the server's operator, with a line of why. */
		Q_INVOKABLE void report(const QString &chat, const QStringList &message_ids, const QString &why);

		// ---- linking another device (docs/friends-protocol.md, "Linking a device")
		QString LinkState() const { return link_state; }
		QString LinkCodeText() const { return link_code; }
		QString LinkText() const { return ShownLink(link_text); }
		/** On the device that has the friends: a link for the new one, then waits for it. */
		Q_INVOKABLE void startLinking();
		/** The codes are the same on both: the keys and friends go to the new device. */
		Q_INVOKABLE void confirmLinking();
		Q_INVOKABLE void cancelLinking();
		/** On the new device (friends off here): the link the other device shows. */
		Q_INVOKABLE void joinLink(const QString &text);

		/** The backup file: everything of the identity, sealed with the passphrase. */
		Q_INVOKABLE bool saveBackup(const QString &path, const QString &passphrase);
		Q_INVOKABLE bool restoreBackup(const QString &path, const QString &passphrase);

	signals:
		/** Bring your friends: 20 minutes with the friend we came through; the app vouches with its installation key. */
		void vouchDue(const QString &fp, const QString &r);
		void changed();
		void linkLooked(bool ok, const QString &fp, const QString &name, const QString &avatar, const QString &error, const QString &link);
		/** For notifications: a request came, a message came, a friend started hosting. */
		void requestArrived(const QString &fp, const QString &name);
		/** A message to tell of (not in a muted chat, unless it mentions this player: `mention`). */
		/** What peekGift found out about a code. */
		void giftPeeked(const QString &code, const QVariantMap &answer);
		void messageArrived(const QString &chat, const QString &name, const QString &text, bool mention);
		void friendHosting(const QString &fp, const QString &name, const QString &title);

	private:
		/** Where an envelope goes: a device's inbox (with a write token), a request box, or a group's box (with its token). */
		enum class Route { Inbox, RequestBox, GroupBox };

		// ---- state, kept in one sealed file
		void Load();
		void Save();
		/** The key of that file in the password store; false if it gives none (right now). */
		bool StoredKey(coplay::friends::Key32 &key) const;
		/** The one next to the file, where there is no password store; false if there is none. */
		bool KeyBesideFile(coplay::friends::Key32 &key) const;
		/** Before the first save of new friends: the key that is there, else a new one, kept in the store or next to the file. */
		void MakeFileKey();
		/** Moves a file that could not be read out of the way before a new one is written; false (and `problem` says so) if it cannot be. */
		bool PutAside();
		/** Tells the own other devices about a changed friend, the friends key or the link key. */
		void SyncOwn(const QString &friend_fp = QString(), bool fk = false, bool lk = false);
		/** The own friends key, for one friend. */
		void SendFriendsKey(const QString &fp);

		// ---- talking to the server
		using Reply = std::function<void(bool ok, const QJsonObject &answer)>;
		/** A request to the server; signed ones are made again once when the server says this computer's clock is off. */
		void Call(const QString &op, const QMap<QString, QString> &fields, bool sign, Reply done, bool again = false);
		void Poll();
		/**
		 * The card with this device on it and the other own devices, without the ones taken off it (removeDevice);
		 * leaving: without this device (friends switched off here). Again at the next poll until the server took it.
		 */
		void PublishCard(std::function<void()> after = nullptr, bool leaving = false);
		void TopUpPrekeys();
		void PutStatus();
		/** Puts the own friend code's alias when the link key changed, or it was put days ago; force: also right after a failure. */
		void PutCode(bool force = false);
		/** The friend link a friend code stands for (from the server), or why there is none. */
		void ResolveCode(const QString &digits, std::function<void(const QString &link, const QString &error)> done);
		/** A friend link looked up: the name and picture behind it. from_code: what was typed was a code. */
		void LookUpLink(const QString &link, bool from_code);

		// ---- conversations with friends' devices
		bool Identity(coplay::friends::Identity &out) const;
		/** Seals a payload for every device of a friend (and of the own identity), and sends it. */
		void SendPayload(const QString &fp, QJsonObject payload, bool to_own_devices = true, std::function<void(bool)> done = nullptr);
		/** Only some devices of an identity ("fp:device"): the ones it wants, told of each one that got it. */
		struct Only
		{
			std::function<bool(const QString &device)> wants;
			std::function<void(const QString &device)> got;
		};
		/**
		 * A sealed payload for every device of one identity (but this one, and the own ones taken off), the way the
		 * route says; with `only`, for some of them, and none by a card from before a device was taken off it.
		 */
		void SendSealed(const QString &fp, const QByteArray &plain, Route route, const QString &target, const QString &token,
			std::function<void(bool)> done, const Only &only = Only());
		/** The newest card of an identity known here; the own one: the one this device put, or one fetched since. */
		bool CardOf(const QString &fp, coplay::friends::Card &card) const;
		/**
		 * Whether a card may be asked for now: a few times in a row, then once in a while. Notes and answers can
		 * have the same card looked at again and again; whatever they say, this keeps it from going on without a pause.
		 */
		bool MayAsk(const QString &fp);
		/**
		 * A card, from the cache if it was fetched a short while ago, else from the server. While it may not be asked
		 * for (MayAsk) none, or with `known` the newest one known here.
		 */
		void WithCard(const QString &fp, std::function<void(bool ok, const coplay::friends::Card &card)> done, bool known = false);
		void SendToDevice(const QString &fp, const coplay::friends::Card &card, const coplay::friends::CardDevice &device,
			const QJsonObject &opk, const QByteArray &plain, Route route, const QString &target, const QString &token, std::function<void(bool)> done);
		/** Notes from an inbox or the request box: unknown senders' cards first, then each one, then the ack; `taken`: the server took some away. */
		void TakeNotes(const QJsonArray &notes, bool from_request_box, const QString &ack_field, const QString &ack_value,
			std::function<void()> taken = nullptr);
		/** False if it has to wait (the sender's card is missing); true once it is done with, opened or not. */
		bool HandleEnvelope(const QByteArray &note, bool from_request_box, const QString &group = QString());
		void HandlePayload(const QString &from_fp, const QJsonObject &payload, bool own_device, const QString &from_device = QString(),
			const QString &group = QString());
		/** A device wrote: if it is not on the card known here, that card is fetched again (WithCard). */
		void MeetDevice(const QString &fp, const coplay::friends::DeviceId &device);

		// ---- groups
		/** A payload sealed for every device of one member (with `only`, for some), through the group's box (members need not be friends). */
		void SendInGroup(const QString &gid, const QString &fp, const QJsonObject &payload, const Only &only = Only(),
			std::function<void(bool)> done = nullptr);
		/** A group message: sealed once with this device's sender key, into the group's box. */
		void SendGroup(const QString &gid, QJsonObject payload, std::function<void(bool)> done = nullptr);
		/** This device's sender key, new, to every member's devices. */
		void NewSenderKey(const QString &gid);
		/**
		 * This device's sender key of a group (`key`, else as it is now: nothing written before opens with it) to
		 * the devices of one member that do not have it: only those on their card when it goes out, and only while
		 * they are in the group and the key is the newest.
		 */
		void HandOutKey(const QString &gid, const QString &fp, QJsonObject key = QJsonObject());
		/** A member's card came: their devices without this device's sender key get it, in every group shared with them. */
		void HandOutKeys(const QString &fp);
		/**
		 * Who has to get this device's sender key before the next message, by the cards known here: the members with
		 * a device that does not have it. False when a new key is due: there is none yet, it is a week old, a device
		 * was taken off a member's card (`over`), or one has it that is on no member's card any more.
		 */
		bool MembersWithoutKey(const QString &gid, QStringList &out) const;
		/**
		 * This device's sender key to every device on the members' cards that does not have it, a new one where one is
		 * due. True if every device (by the cards known here) has it already.
		 */
		bool KeyToAll(const QString &gid);
		/** In every group with `fp`: the next message comes with a new sender key of this device. */
		void RenewKeys(const QString &fp);
		/**
		 * A device was taken off the card of `fp`; `seq`: the number of the card without it, the same whoever says
		 * so. That device may have this one's sender keys from another of its player's devices, so they are over,
		 * whatever is noted here (`has`).
		 */
		void DeviceGone(const QString &fp, double seq);
		/**
		 * Asks for the sender keys that messages here have waited for a while (their writer's app did not send one, or
		 * it was lost): the writer's device, and the own other devices, which may have it.
		 */
		void AskForKeys(const QString &gid);
		/**
		 * A member's device asks for sender keys (`of`: whose; without it, an own device for all of them): this
		 * device's own, and to an own other device the others' as they are here. Only if it is on their card, looked
		 * at now.
		 */
		void AnswerKeys(const QString &gid, const QString &from, const QString &from_device, const QJsonValue &of);
		/**
		 * Keeps the sender key of another device in a group, sent by itself or (`handed`) by an own other device,
		 * which never takes the place of a newer one. True if it is new here.
		 */
		bool TakeKey(const QString &gid, const QString &device, const QJsonObject &key, bool handed = false);
		/** After sender keys came: the messages that waited for them. */
		void OpenWaiting(const QString &gid);
		/**
		 * The own card lists a device more or less (`tell`: since when): in every group the others get a new sender
		 * key of this device. By it they see one that is new on the card, and hear of one that was taken off
		 * (HandOutKey). At every poll again, until each device of the members has it.
		 */
		void TellGroups();
		/** The group's newest version, signed by this player, to every member (and to whoever was removed). */
		void PublishGroup(const QString &gid, const QStringList &also_to = QStringList());
		bool ApplyGroup(const QString &from, const QJsonObject &payload);
		void PollGroups();
		/** What came through a group's box: envelopes for this device, and group messages; `then`: once they are read and stored. */
		void TakeGroupNotes(const QString &gid, const QJsonArray &notes, std::function<void()> then = nullptr);
		/** False if the writer's sender key has not come yet. */
		bool HandleGroupMessage(const QString &gid, const QByteArray &note);
		/** Sends to a chat, whichever it is: a friend's devices, or a group. */
		void SendToChat(const QString &chat, const QJsonObject &payload, std::function<void(bool)> done = nullptr);
		/** Marks a code sent as a gift on the looks server (action gift), so that the friend may keep it. */
		void MarkGift(const QString &code);
		/** A message of one's own: sent, and marked sent or not sent. */
		void SendOwnMessage(const QString &chat, const QJsonObject &payload);
		/** The link preview of a message of one's own, once it is made. */
		void SetOwnEmbed(const QString &chat, const QString &id, const QJsonObject &embed);
		/**
		 * The identity from a backup or another device: this computer becomes one more device of it. `keys`: from
		 * the other device itself, with the groups' sender keys as it has them.
		 */
		bool RestoreFrom(QJsonObject restored, bool keys = false);
		/** What a backup or a linked device (`keys`) gets: everything but this device's own keys and conversations. */
		QJsonObject Bundle(bool keys = false) const;
		void PollLink();
		/** The digits from the other side's key; false if it is no key. */
		bool LinkKeyFrom(const coplay::friends::Bytes &data);
		void LinkFailed(const QString &why);
		/** Somebody read a chat up to the message written at `at` (the writer's clock). */
		void ApplyRead(const QString &chat, const QString &fp, double at);
		/** Another own device read it: here too. */
		void MarkSeenUpTo(const QString &chat, double at);
		/** A plan's answers from one player, kept with the plan. */
		void ApplyVote(const QString &chat, const QString &plan, const QString &fp, const QJsonValue &answers);
		/** A reaction from one player to a message, given or taken back. */
		/** False if it changed nothing (given already, over the limits, no such message). */
		bool ApplyReaction(const QString &chat, const QString &message, const QString &fp, const QString &emoji, bool on);
		/** A message deleted by its writer (by): a stand-in in its place; one not here yet is kept out when it comes. */
		bool ApplyDelete(const QString &chat, const QString &message, const QString &by);
		/** A message of a chat by id, or empty. */
		QJsonObject FindMessage(const QString &chat, const QString &id) const;
		bool Muted(const QString &chat) const;
		/** A message arrived: a notification, unless the chat is muted and it does not mention this player. */
		void Notify(const QString &chat, const QString &name, const QString &text);
		/** Takes the next of `removals` out of a group: a new write token, then the version without them. */
		void RemoveNext(const QString &gid);
		/** A new owner key for a group (when an admin goes): signed with the one before. */
		void RotateOwner(const QString &gid, std::function<void(bool)> then);
		/** Of this identity's devices, the one that acts where only one may (the lowest id). */
		bool ActingDevice() const;
		/** A request signed with a group's owner key (group_token). */
		void CallOwner(const QString &op, QMap<QString, QString> fields, const coplay::friends::KeyPair &owner, Reply done);
		void AddMessage(const QString &chat, const QJsonObject &message);

		QNetworkAccessManager *network = nullptr;
		QString looks_url;
		QTimer poll_timer;
		/** The boxes and the groups' boxes once more a moment later, when more waits than one answer held: once, however many answers say so. */
		QTimer more_timer;
		QTimer more_groups_timer;
		QTimer status_timer;
		QString folder;
		QString secret_name;
		/** What seals the file, from when it was read or first written on: the password store is not asked again. */
		coplay::friends::Key32 file_key{};
		bool have_file_key = false;
		QString server;
		bool enabled = false;
		bool online = false;
		bool background = false;
		QString problem;
		QString my_state = QStringLiteral("online");
		QString my_free;
		QString activity;
		QVariantMap room;
		QString profile_name;
		QByteArray profile_avatar;
		QJsonObject profile_pad;
		QString profile_plate;
		/** Which of these two ("pad", "plate") were set since the app started: a change is told to the friends once it is on the card. */
		QSet<QString> look_set;
		/** What this app owns (SetOwned): {items, all}; empty until it is known. */
		QJsonObject owned_now;
		/** The note of what one owns for a friend ({t: owned, ...}); empty while nothing is known. */
		QJsonObject OwnedPayload() const;
		void TellOwned();
		QString profile_invite;
		QVariantMap invite_state;
		/** New to ControlTogether: friends came on here lately, and no friend yet but maybe `fp`. */
		bool IsNew(const QString &fp) const;
		QJsonObject state;
		/** Friends' statuses, as last read (fp -> status object); not kept. */
		QHash<QString, QJsonObject> statuses;
		/** Cards CardOf read before (base64url -> the card, null for none that is valid); not kept. */
		mutable QHash<QString, std::shared_ptr<coplay::friends::Card>> decoded;
		/** When each card was last fetched (fp -> ms); not kept. */
		QHash<QString, qint64> card_fetched;
		/** By when each card may be asked for as at first again (fp -> ms, MayAsk); not kept. */
		QHash<QString, qint64> card_asks;
		// ---- linking, while it runs
		QTimer link_timer;
		QString link_state;
		QString link_code;
		QString link_text;
		coplay::friends::Id16 link_secret{};
		coplay::friends::KeyPair link_ek;
		coplay::friends::Key32 link_key{};
		/** On the new device: the hash the other side committed to before seeing this side's key. */
		coplay::friends::Key32 link_commit{};
		/** 1 the device that has the friends, 2 the new one. */
		int link_side = 0;
		bool link_busy = false;
		/** When the new device joined a link: a box that stays empty after that has run out. */
		qint64 link_joined_ms = 0;
		qint64 link_started_ms = 0;
		/** Sender keys taken, counted: a batch of group notes tries again what waited if one came in it. */
		int sender_keys_taken = 0;
		/** The own sender keys on their way ("group|member"), each with the one that goes after it. */
		QHash<QString, QJsonObject> handing_out;
		/** Who is to be taken out of a group, and whether for good (gid -> them), one after the other. */
		QHash<QString, QList<std::pair<QString, bool>>> removals;
		/** When a device that asked for sender keys was last answered ("group|fp:device" -> ms). */
		QHash<QString, qint64> keys_answered;
		/** Counts up with every switch on or off: a late clean-up never touches a newer identity. */
		int generation = 0;
		/** Switched off, and the server is still being told: what is here goes once it knows. */
		bool switching_off = false;
		bool link_previews = true;
		int pending_calls = 0;
		/** How often the card was to be put, and up to which of them the server has it (or refused it for good); how many are under way. */
		int card_asked = 0;
		int card_done = 0;
		int publishing = 0;
		/** Seconds this computer's clock is behind the server's, once the server said so. */
		qint64 clock_offset = 0;
		/** One status note on its way at a time: two could arrive the wrong way round. */
		bool status_in_flight = false;
		bool status_again = false;
		/** The status note was taken away (invisible, or shown to nobody). */
		bool status_hidden = false;
		/** The own friend code's alias on its way to the server. */
		bool code_busy = false;
		/** Friend codes looked up, and the links they stand for (digits -> link); not kept. */
		QHash<QString, QString> code_links;
		qint64 last_status_put = 0;
};

#endif // CHIAKI_FRIENDS_H
