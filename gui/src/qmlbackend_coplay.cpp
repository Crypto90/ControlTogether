// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Play Together: joining a session that somebody else shares.

#include "qmlbackend.h"
#include "qmlmainwindow.h"
#include "overlayserver.h"
#include "livescenes.h"
#include "liveskins.h"
#include "livealerts.h"

#include <coplay/client.h>
#include <coplay/friends_crypto.h>
#include <coplay/invite.h>
#include <coplay/ownership.h>

#include "coplaymeet.h"
#include "coplayrecent.h"
#include "coplayrooms.h"
#include "friends.h"
#include "supporterlinks.h"
#include "viewerqueuehost.h"

#include <QClipboard>
#include <QFile>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QtConcurrentRun>

Q_DECLARE_LOGGING_CATEGORY(chiakiGui)

void QmlBackend::joinCoPlay(const QString &invite_text, const QString &name, bool controller_only, const QVariantMap &known_room)
{
    if (coplay_joining)
        return;
    if (session) {
        emit coplayJoinFinished(false, tr("Another session is already running."));
        return;
    }

    // Our turn from a viewer queue: what it hands us is an invite, and taken as nothing else
    const bool turn = !coplay_join_ticket.isEmpty();

    // A streamer's viewer queue without a room link ("…/#q=<16 hex>"): get in line there
    if (!turn) {
        static const QRegularExpression queue_link(QStringLiteral("#q=([0-9a-f]{16})\\b"));
        const QRegularExpressionMatch m = queue_link.match(invite_text.trimmed());
        if (m.hasMatch()) {
            coplayQueueJoin(m.captured(1), name, controller_only);
            return;
        }
    }

    // A room code: what the list of rooms says it stands for, then joined as that invite
    std::string code_digits;
    const int code = turn ? 0 : coplay::friends::ParseFriendCode(invite_text.trimmed().toStdString(), code_digits);
    if (code != 0) {
        if (code != 2) {
            emit coplayJoinFinished(false, tr("A room code has 12 digits, like 1234 5678 9012."));
            return;
        }
        coplay_joining = true;
        emit coplayJoiningChanged();
        CoPlayRooms::ResolveCode(CoPlayRooms::UrlFromSetting(settings->GetCoPlayRoomsServer()), QString::fromStdString(code_digits), this,
            [this, name, controller_only, known_room](const QString &invite, const QString &, const QString &error) {
                coplay_joining = false;
                emit coplayJoiningChanged();
                if (!error.isEmpty()) {
                    emit coplayJoinFinished(false, error);
                    return;
                }
                joinCoPlay(invite, name, controller_only, known_room);
            });
        return;
    }

    // A supporter's room link: where it leads right now, then joined as that invite
    const QString room = turn ? QString() : supporter::NameInLink(invite_text);
    if (!room.isEmpty()) {
        if (!room_links)
            room_links = new RoomLinks(this);
        coplay_joining = true;
        emit coplayJoiningChanged();
        room_links->Resolve(room, [this, room, name, controller_only, known_room, link = invite_text.trimmed()](const RoomLinks::Answer &a) {
            coplay_joining = false;
            emit coplayJoiningChanged();
            if (!a.ok) {
                emit coplayJoinFinished(false, a.error);
                return;
            }
            // Its streamer's viewer queue is on: in line first, the room with a ticket when it is our turn
            if (!a.queue.isEmpty()) {
                coplay_room_link_text = link;
                coplayQueueJoin(a.queue, name, controller_only);
                return;
            }
            if (!a.live || a.invite.isEmpty()) {
                emit coplayJoinFinished(false, tr("Nobody hosts on the room link \"%1\" right now. Try again when they have started.").arg(room));
                return;
            }
            // Joining again later goes by the room link, which leads to whatever its owner hosts then
            coplay_room_link_text = link;
            joinCoPlay(a.invite, name, controller_only, known_room);
            coplay_room_link_text.clear();
        });
        return;
    }

    coplay::ClientConfig config;
    std::string error;
    if (!coplay::DecodeInvite(invite_text.toStdString(), config.invite, &error)) {
        coplay_join_ticket.clear();
        emit coplayJoinFinished(false, turn ? tr("The queue sent an invite this app does not know. The streamer's app may be newer than this one.")
            : QString::fromStdString(error));
        return;
    }
    QString player = name.trimmed().left(static_cast<int>(coplay::kMaxNameLength));
    // By a room link, or as a viewer of a streamer's queue: that link is kept. What it led to is for this once
    coplay_join_text = coplay_room_link_text.isEmpty() ? invite_text.trimmed() : coplay_room_link_text;
    settings->SetCoPlayLastInvite(coplay_join_text);
    settings->SetCoPlayName(player);
    settings->SetCoPlayControllerOnly(controller_only);

    config.name = player.toStdString();
    // Controller only: no picture and no sound, but rumble, haptics and triggers still work
    config.want = controller_only ? coplay::kWantHaptics : coplay::kWantAll;
    // The overlay shows what everybody presses
    if (settings->GetOverlayEnabled())
        config.want |= coplay::kWantInputs;
    // Talking to and seeing the others works with and without the console's picture
    if (settings->GetCoPlayVoiceEnabled())
        config.want |= coplay::kWantVoice;
    if (settings->GetCoPlayShowCams())
        config.want |= coplay::kWantCams;
    // The session corrects this as soon as it has opened the controllers
    config.controller = coplay::ControllerKind::None;
    for (QmlController *controller : qmlControllers()) {
        // As the session counts them: with several, a DualSense wins
        const coplay::ControllerKind kind = coplay::ControllerKindFromWire(static_cast<uint8_t>(controller->kind()));
        if (config.controller == coplay::ControllerKind::None || kind == coplay::ControllerKind::DualSense)
            config.controller = kind;
    }
    // Controller shape (Settings → Controller skins): the others draw it as the one chosen there
    if (config.controller != coplay::ControllerKind::None && LiveSkins::OwnShapeKind(settings))
        config.controller = coplay::ControllerKindFromWire(static_cast<uint8_t>(LiveSkins::OwnShapeKind(settings)));
    QFile avatar_file(settings->GetCoPlayAvatar());
    if (!settings->GetCoPlayAvatar().isEmpty() && avatar_file.open(QIODevice::ReadOnly)) {
        QByteArray avatar = avatar_file.read(static_cast<qint64>(coplay::kMaxAvatarSize) + 1);
        if (avatar.size() <= static_cast<int>(coplay::kMaxAvatarSize))
            config.avatar.assign(avatar.constBegin(), avatar.constEnd());
    }

    // Who we are to the host, the same for as long as the app runs: joining again after a
    // connection loss gets us our place back instead of a second one
    while (!coplay_player_id)
        coplay_player_id = QRandomGenerator::system()->generate64();
    config.player_id = coplay_player_id;
    // Called by a streamer's viewer queue: its one-time ticket lets us in (once, for this join)
    config.ticket = coplay_join_ticket.toStdString();
    coplay_join_ticket.clear();
    // The picture we ask for: the console's, a smaller one the host makes, or the host decides
    config.picture.choice = static_cast<coplay::PictureChoice>(settings->GetCoPlayPicture());
    // Supporters: the host shows a heart next to our name. It gets the looks server's proof, bound to
    // this installation and signed for the Hello, never the key: that opens the relay, room links and looks
    if (supporter::Valid(settings->GetSupporterKey())) {
        const QString proof = supporter::ProofFor(settings, QStringLiteral("supporter"), QString::fromLatin1(coplay::kSupporterProofId));
        if (!proof.isEmpty() && !supporter::InstallationKey(settings, &config.installation_key).isEmpty()) {
            config.supporter_proof = proof.toStdString();
            config.has_installation_key = true;
        }
    }
    // How our controller looks to everybody: a free colour, or a skin (the host checks its file)
    {
        QString colour, colour_ds4, colour_xb, proof;
        QByteArray skin;
        const int look = LiveSkins::OwnLook(settings, &colour, &skin, &colour_ds4, &colour_xb, &proof);
        config.look.kind = static_cast<coplay::LookKind>(look);
        config.look.colour = colour.toStdString();
        config.look.colour_ds4 = colour_ds4.toStdString();
        config.look.colour_xb = colour_xb.toStdString();
        config.skin.assign(skin.constBegin(), skin.constEnd());
        // A skin bought: its ownership proof, signed for the Hello with this installation's key
        if (look == 2 && !proof.isEmpty()) {
            config.ownership_proof = proof.toStdString();
            config.has_installation_key = !supporter::InstallationKey(settings, &config.installation_key).isEmpty() || config.has_installation_key;
        }
    }

    // Our nameplate and our entrance: everybody sees them once the host has checked their proofs (a
    // supporter's need none, the supporter's proof covers them; never Kindred's). The nameplate first:
    // what does not fit the Hello goes, the last first
    {
        const auto wearOwn = [&](const char *kind, const QString &id, const QString &proof) {
            if (id.isEmpty() || (proof.isEmpty() && config.supporter_proof.empty()))
                return;
            coplay::Wear wear;
            wear.item = std::string(kind) + ":" + id.toStdString();
            wear.proof = proof.toStdString();
            if (!proof.isEmpty())
                config.has_installation_key = !supporter::InstallationKey(settings, &config.installation_key).isEmpty() || config.has_installation_key;
            config.wears.push_back(wear);
        };
        QString plate_proof, entrance_proof;
        const QString plate = LiveSkins::OwnPlate(settings, &plate_proof);
        const QString entrance = LiveSkins::OwnEntrance(settings, &entrance_proof);
        wearOwn("plate", plate, plate_proof);
        wearOwn("entrance", entrance, entrance_proof);
    }

    // A host that lets its friends control its computer asks whether we are one of them: our
    // friends identity answers, only a host on our friends list, and only it reads who we are
    // (docs/remote-desktop.md). The friends as they are now, for this session and its rejoins.
    if (friends_client) {
        coplay::friends::Identity identity;
        std::vector<coplay::friends::KnownFriend> known = friends_client->SessionFriends();
        if (!known.empty() && friends_client->SessionIdentity(identity)) {
            config.has_friends_identity = true;
            config.friends_identity = identity;
            config.friends = std::move(known);
        }
    }

    // A host without a forwarded port is met at the meeting point. The address in the
    // invite is tried all the same, and first.
    config.meet = CoPlayMeet::ForGuest(settings->GetCoPlayMeetServer(), settings->GetCoPlayStunServer(), config.invite);
    // A public room whose host lets each newcomer in: say that we wait for an answer
    config.on_waiting = [this]() {
        QMetaObject::invokeMethod(this, [this] {
            if (!coplay_joining)
                return;
            coplay_join_waiting = true;
            emit coplayJoiningChanged();
        }, Qt::QueuedConnection);
    };
    // Somebody else answers first who has the invite: say that their host is still looked for
    config.on_looking = [this]() {
        QMetaObject::invokeMethod(this, [this] {
            if (!coplay_joining)
                return;
            coplay_join_looking = true;
            emit coplayJoiningChanged();
        }, Qt::QueuedConnection);
    };

    auto client = std::make_shared<coplay::Client>(config);
    coplay_join_client = client;
    // Kept with the session, which joins again by itself when it loses the host
    auto client_config = std::make_shared<const coplay::ClientConfig>(config);
    QString host_address = QString::fromStdString(config.invite.host);

    coplay_joining = true;
    emit coplayJoiningChanged();

    // Looking up the host and waiting for its answer can take seconds: not on this thread
    auto watcher = new QFutureWatcher<QString>(this);
    const QString joined_invite = invite_text.trimmed();
    // What the connecting screen may say of the room; a picture only from Sony's image server
    QVariantMap joined_room;
    for (const char *key : { "title", "game" })
        joined_room[QLatin1String(key)] = known_room.value(QLatin1String(key)).toString().simplified().left(120);
    const QString cover = known_room.value(QStringLiteral("cover")).toString();
    joined_room[QStringLiteral("cover")] = CoPlayRooms::IsCover(cover) ? cover : QString();
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, client, client_config, host_address, joined_invite, joined_room]() {
        QString failure = watcher->result();
        watcher->deleteLater();
        coplay_joining = false;
        coplay_join_waiting = false;
        coplay_join_looking = false;
        coplay_join_client.reset();
        emit coplayJoiningChanged();
        if (failure == QLatin1String("Cancelled")) {
            emit coplayJoinFinished(false, QString());
            return;
        }
        if (!failure.isEmpty()) {
            emit coplayJoinFinished(false, failure);
            return;
        }
        if (session) {
            client->Stop();
            emit coplayJoinFinished(false, tr("Another session is already running."));
            return;
        }

        const coplay::WelcomePayload &welcome = client->Welcome();
        // An invite may name no address: then the session is known by the one the host answered from
        const QString session_host = host_address.isEmpty() ? QString::fromStdString(client->HostAddress()) : host_address;
        qCInfo(chiakiGui) << "Play Together: joined" << (client->ViaMeetingPoint() ? "through the meeting point" : "under the address in the invite");

        bool fullscreen = false, zoom = false, stretch = false;
        switch (settings->GetWindowType()) {
        case WindowType::Fullscreen:
            fullscreen = true;
            break;
        case WindowType::Zoom:
            zoom = true;
            break;
        case WindowType::Stretch:
            stretch = true;
            break;
        default:
            break;
        }
        emit windowTypeUpdated(settings->GetWindowType());

        window->setWindowAdjustable(false);
        wakeup_nickname.clear();
        resume_session = false;

        StreamSessionConnectInfo info(
                settings,
                welcome.stream.ps5 ? CHIAKI_TARGET_PS5_1 : CHIAKI_TARGET_PS4_10,
                session_host,
                QString::fromStdString(welcome.host_name),
                QByteArray(),
                QByteArray(),
                QString(),
                QString(),
                false,
                fullscreen,
                zoom,
                stretch);
        // What we decode is whatever the host's console session produces
        if (welcome.stream.width && welcome.stream.height) {
            info.video_profile.width = welcome.stream.width;
            info.video_profile.height = welcome.stream.height;
        }
        if (welcome.stream.fps)
            info.video_profile.max_fps = welcome.stream.fps;
        info.video_profile.codec = static_cast<ChiakiCodec>(welcome.stream.codec);
        info.enable_dualsense = welcome.stream.dualsense;
        // A guest is never a host at the same time, nor shares a capture card
        info.coplay_host_enabled = false;
        info.coplay_card.clear();
        info.coplay_client = client;
        info.coplay_client_config = client_config;
        info.coplay_joined_room = joined_room;

        // For the list of sessions joined before: who hosted it, and on what (not a turn of a viewer queue: its
        // ticket lets in once)
        if (client_config->ticket.empty())
            settings_qml->recent()->Joined(joined_invite, QString::fromStdString(welcome.host_name),
                CoPlayRecent::ConsoleOf(welcome.stream.ps5, static_cast<int>(welcome.stream.source)));
        emit coplayJoinFinished(true, QString());
        createSession(info);
    });
    watcher->setFuture(QtConcurrent::run([client]() {
        std::string failure;
        if (client->Connect(&failure))
            return QString();
        return QString::fromStdString(failure.empty() ? "Could not connect" : failure);
    }));
}

void QmlBackend::coplayNewInvite(const QString &fp, const QString &name)
{
    // Also a room that waits for its console: it comes back with the new one
    const bool in_room = session && session->CoPlayHasRoom() && !session->GetCoPlayPublic();
    if (in_room && !fp.isEmpty())
        session->CoPlayNewInviteWithout(fp, name);
    else if (in_room)
        session->coplayNewInvite();
    // The session's is the private one (CoPlayNewKey), but in a room that was public before
    if (!in_room || session->CoPlayUsesPublicKey())
        settings_qml->coplayNewKey();
    // The computer's nap is over and the way to the console not there yet: the room goes on as it is remembered
    if (!session && (resume_session || psn_reconnect_timer->isActive()) && session_info.coplay_memory && !session_info.coplay_public) {
        session_info.coplay_secret = session_info.coplay_was_public
            ? QString::fromStdString(coplay::SecretToString(coplay::GenerateSecret())) : settings->GetCoPlaySecret();
        if (session_info.coplay_memory->had_friend)
            emit error(tr("Play Together"), StreamSession::CoPlayInviteForThoseWhoWereIn());
    }
}

void QmlBackend::coplayCancelJoin()
{
    if (auto client = coplay_join_client.lock())
        client->CancelConnect();
}

// ------------------------------------------------------------------ stream overlay

void QmlBackend::initOverlay()
{
    overlay = new OverlayServer(settings, this);
    overlay->SetEmotes(live_emotes);
    overlay->SetEntrances(live_entrances);
    overlay->SetScenes(live_scenes);
    overlay->SetAlerts(live_alerts);
    overlay->SetTwitchElements(twitch_elements);
    connect(overlay, &OverlayServer::StateChanged, this, &QmlBackend::overlayStateChanged);
    connect(overlay, &OverlayServer::StateChanged, this, [this]() { live_scenes->SetOverlayUrl(overlay->Url()); });
    connect(settings_qml, &QmlSettings::overlayChanged, overlay, &OverlayServer::ApplySettings);
    connect(this, &QmlBackend::sessionChanged, overlay, [this](StreamSession *s) {
        overlay->SetSession(s);
    });
    // Demo (Settings › Controller skins): one's controller plays by itself in OBS while no session runs
    auto demo = [this]() {
        QJsonObject player;
        player["name"] = settings->GetCoPlayName().isEmpty() ? tr("You") : settings->GetCoPlayName();
        const int shape = LiveSkins::OwnShapeKind(settings);
        player["controller"] = shape ? shape : 1;
        const QVariantMap shown = live_skins->shown();
        const QString kind = shown.value(QStringLiteral("kind")).toString();
        player["look"] = kind == QLatin1String("none") ? QString() : kind;
        player["lookColour"] = shown.value(QStringLiteral("colour")).toString();
        player["lookColourDs4"] = shown.value(QStringLiteral("colourDs4")).toString();
        player["lookColourXb"] = shown.value(QStringLiteral("colourXb")).toString();
        player["skin"] = shown.value(QStringLiteral("store")).toString();
        overlay->SetDemo(live_skins->demo(), player);
    };
    connect(live_skins, &LiveSkins::demoChanged, overlay, demo);
    connect(live_skins, &LiveSkins::changed, overlay, demo);
    demo();
    overlay->ApplySettings();
    // The controller press sounds' switch and level reach the overlay as they change (its "config")
    connect(settings_qml, &QmlSettings::coplayChanged, overlay, &OverlayServer::ApplySettings);
    live_scenes->SetOverlayUrl(overlay->Url());
    initDisplays();
}

QString QmlBackend::overlayUrl() const
{
    return overlay ? overlay->Url() : QString();
}

QString QmlBackend::overlayError() const
{
    return overlay ? overlay->LastError() : QString();
}

void QmlBackend::copyOverlayUrl()
{
    if (!overlayUrl().isEmpty())
        QGuiApplication::clipboard()->setText(overlayUrl());
}

// ------------------------------------------------------------------ a streamer's viewer queue

void QmlBackend::coplayQueueJoin(const QString &queue, const QString &name, bool controller_only)
{
    if (!coplay_queue) {
        coplay_queue = new ViewerQueueGuest(this);
        connect(coplay_queue, &ViewerQueueGuest::Changed, this, &QmlBackend::coplayQueueChanged);
        connect(coplay_queue, &ViewerQueueGuest::Called, this, [this](const QString &invite, const QString &ticket) {
            if (session || coplay_joining) {
                coplay_queue->NotYet();
                return;
            }
            // Our turn: into the room with the ticket. Joining again later goes by the link, which leads to the queue
            coplay_join_ticket = ticket;
            coplay_room_link_text = coplay_queue_link;
            joinCoPlay(invite, coplay_queue_name, coplay_queue_controller_only);
            coplay_room_link_text.clear();
        });
    }
    coplay_queue_name = name.trimmed().left(static_cast<int>(coplay::kMaxNameLength));
    coplay_queue_controller_only = controller_only;
    coplay_queue_link = coplay_room_link_text.isEmpty() ? ViewerQueueHost::QueueLink(queue) : coplay_room_link_text;
    coplay_room_link_text.clear();
    coplay_queue->Join(queue, coplay_queue_name, !qmlControllers().isEmpty());
    emit coplayQueueChanged();
}

QVariantMap QmlBackend::coplayQueue() const
{
    if (!coplay_queue || !coplay_queue->Waiting())
        return QVariantMap();
    QVariantMap m = coplay_queue->State();
    m[QStringLiteral("link")] = coplay_queue_link;
    return m;
}

void QmlBackend::coplayQueueNewCode()
{
    if (coplay_queue)
        coplay_queue->NewCode();
}

void QmlBackend::coplayQueueLeave()
{
    if (coplay_queue)
        coplay_queue->Leave();
    emit coplayQueueChanged();
}

void QmlBackend::playTurnSound(bool now)
{
    if (live_alerts)
        live_alerts->PlayHere(now ? QStringLiteral(":/sounds/turn-now.flac") : QStringLiteral(":/sounds/turn-soon.flac"), 80);
}
