// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Play Together settings as seen by the QML side.

#include "qmlsettings.h"
#include "pcsource.h"
#include "automation.h"
#include "supporterlinks.h"
#include "coplayrooms.h"
#include "coplayrecent.h"

#include <coplay/web.h>
#include <coplay/invite.h>
#include <coplay/relay.h>
#include <coplay/socket.h>

#include "overlayserver.h"
#include "coplayaddress.h"
#include "coplaymeet.h"
#include "coplaycamera.h"

#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

bool QmlSettings::coplayHostEnabled() const
{
    return settings->GetCoPlayHostEnabled();
}

void QmlSettings::setCoplayHostEnabled(bool enabled)
{
    settings->SetCoPlayHostEnabled(enabled);
    emit coplayChanged();
    // Whoever switches sharing on will want the invite for friends elsewhere next
    if (enabled)
        coplayLookupPublicAddress();
}

int QmlSettings::coplayPort() const
{
    return settings->GetCoPlayPort();
}

void QmlSettings::setCoplayPort(int port)
{
    if (port < 1 || port > 65535)
        return;
    settings->SetCoPlayPort(port);
    emit coplayChanged();
}

QString QmlSettings::coplayAddress() const
{
    return settings->GetCoPlayAddress();
}

void QmlSettings::setCoplayAddress(const QString &address)
{
    settings->SetCoPlayAddress(address.trimmed());
    emit coplayChanged();
}

/** The relay that is chosen in the settings (the project's or the user's own), if it can be used. */
static bool RelayInSettings(Settings *settings, coplay::RelayLink &key, QString *problem = nullptr)
{
    const QString link = settings->GetCoPlayRelayLink(nullptr, problem);
    return !link.isEmpty() && coplay::DecodeRelayLink(link.toStdString(), key, nullptr);
}

QString QmlSettings::coplayRelay() const
{
    return settings->GetCoPlayRelay();
}

void QmlSettings::setCoplayRelay(const QString &relay)
{
    // Spaces and line breaks come along when a key is copied out of a terminal
    QString text = relay;
    text.remove(QLatin1Char(' ')).remove(QLatin1Char('\n')).remove(QLatin1Char('\r')).remove(QLatin1Char('\t'));
    if (text == settings->GetCoPlayRelay())
        return;
    settings->SetCoPlayRelay(text);
    emit coplayChanged();
}

int QmlSettings::coplayRelayMode() const
{
    const int mode = settings->GetCoPlayRelayMode();
    // A build without the project's relay never shows it chosen
    return mode == 1 && !CoPlayProjectRelayOffered() ? 0 : mode;
}

void QmlSettings::setCoplayRelayMode(int mode)
{
    if (mode == settings->GetCoPlayRelayMode())
        return;
    settings->SetCoPlayRelayMode(mode);
    emit coplayChanged();
}

QString QmlSettings::coplayRelayKey() const
{
    return settings->GetCoPlayRelayKey();
}

void QmlSettings::setCoplayRelayKey(const QString &key)
{
    QString text = key;
    text.remove(QLatin1Char(' ')).remove(QLatin1Char('\n')).remove(QLatin1Char('\r')).remove(QLatin1Char('\t'));
    if (text == settings->GetCoPlayRelayKey())
        return;
    settings->SetCoPlayRelayKey(text);
    emit coplayChanged();
}

bool QmlSettings::coplayProjectRelayOffered() const
{
    return CoPlayProjectRelayOffered();
}

QString QmlSettings::coplayRelayProblem() const
{
    coplay::RelayLink key;
    QString problem;
    if (RelayInSettings(settings, key, &problem))
        return QString();
    const int mode = coplayRelayMode();
    if (mode == 1)
        return settings->GetCoPlayRelayKey().trimmed().isEmpty() && settings->GetSupporterKey().trimmed().isEmpty()
            ? tr("Paste your supporter key (here or under Settings › Supporter). Until then, friends join this computer directly.")
            : tr("This is not a supporter key. Copy the whole key you were given. Until then, friends join this computer directly.");
    if (mode == 2 && !settings->GetCoPlayRelay().trimmed().isEmpty())
        return tr("This is not a relay's link (%1). Copy the whole link the relay printed, starting with psrpt-relay://. Until then, friends join this computer directly.").arg(problem);
    return QString();
}

QString QmlSettings::coplayRelayAddress() const
{
    coplay::RelayLink key;
    if (!RelayInSettings(settings, key))
        return QString();
    const QString host = QString::fromStdString(key.host);
    return (host.contains(QLatin1Char(':')) ? QStringLiteral("[%1]").arg(host) : host) + QLatin1Char(':') + QString::number(key.port);
}

QString QmlSettings::coplayName() const
{
    return settings->GetCoPlayName();
}

void QmlSettings::setCoplayName(const QString &name)
{
    settings->SetCoPlayName(name.trimmed().left(static_cast<int>(coplay::kMaxNameLength)));
    emit coplayChanged();
}

bool QmlSettings::coplayPcKeyMouse() const
{
    return settings->GetCoPlayPcKeyMouse();
}

void QmlSettings::setCoplayPcKeyMouse(bool on)
{
    if (on == settings->GetCoPlayPcKeyMouse())
        return;
    settings->SetCoPlayPcKeyMouse(on);
    emit coplayChanged();
}

bool QmlSettings::coplayCard() const
{
    return settings->GetCoPlayCard();
}

void QmlSettings::setCoplayCard(bool on)
{
    if (on == settings->GetCoPlayCard())
        return;
    settings->SetCoPlayCard(on);
    emit coplayChanged();
}

QVariantMap QmlSettings::coplayCardTarget() const
{
    return settings->GetCoPlayCardTarget();
}

void QmlSettings::setCoplayCardTarget(const QVariantMap &target)
{
    if (target == settings->GetCoPlayCardTarget())
        return;
    settings->SetCoPlayCardTarget(target);
    emit coplayChanged();
}

int QmlSettings::coplayPcHeight() const
{
    return settings->GetCoPlayPcHeight();
}

void QmlSettings::setCoplayPcHeight(int height)
{
    if (height == settings->GetCoPlayPcHeight())
        return;
    settings->SetCoPlayPcHeight(height);
    emit coplayChanged();
}

int QmlSettings::coplayMixMode() const
{
    return settings->GetCoPlayMixMode();
}

void QmlSettings::setCoplayMixMode(int mode)
{
    settings->SetCoPlayMixMode(mode);
    emit coplayChanged();
}

bool QmlSettings::supporterAvailable() const
{
    return supporter::Available();
}

QString QmlSettings::supporterKey() const
{
    return settings->GetSupporterKey();
}

void QmlSettings::setSupporterKey(const QString &key)
{
    const QString k = key.trimmed();
    // The code from the e-mail of a membership goes where the key goes: it is redeemed for the key
    if (!supporter::CodeIn(k).isEmpty()) {
        redeemCode(k, QStringLiteral("supporter"));
        return;
    }
    if (k == settings->GetSupporterKey())
        return;
    // A key typed in by hand is the user's own: never renewed, never replaced by itself
    settings->SetSupporterKey(k);
    settings->SetSupporterFromCode(false);
    settings->SetSupporterEnded(false);
    emit supporterChanged();
    if (code_where == QLatin1String("supporter") && !code_note.isEmpty()) {
        code_note.clear();
        emit codeChanged();
    }
}

QVariantMap QmlSettings::supporterStatus() const
{
    QVariantMap m = supporter::Status(settings->GetSupporterKey());
    const bool from_code = settings->GetSupporterFromCode() && !settings->GetSupporterKey().trimmed().isEmpty();
    const bool ended = from_code && settings->GetSupporterEnded();
    const QString state = m.value(QStringLiteral("state")).toString();
    const QString until = m.value(QStringLiteral("until")).toString();
    m[QStringLiteral("fromCode")] = from_code;
    m[QStringLiteral("ended")] = ended;
    m[QStringLiteral("renews")] = from_code && !ended;
    if (from_code && state == QLatin1String("valid"))
        m[QStringLiteral("text")] = ended
            ? tr("Your membership has ended: thank you for your support! The key works until %1.").arg(until)
            : tr("Thank you! You are a supporter until %1. The key renews by itself while your membership runs.").arg(until);
    else if (from_code && state == QLatin1String("expired"))
        m[QStringLiteral("text")] = ended
            ? tr("This key ran out on %1, after your membership ended. Support the project again on Ko-fi, and your next key comes by itself.").arg(until)
            : tr("This key ran out on %1. While your membership runs, the next one comes by itself within a day.").arg(until);
    return m;
}

bool QmlSettings::isShopCode(const QString &text) const
{
    return !supporter::CodeIn(text).isEmpty();
}

ShopCodes *QmlSettings::Shop()
{
    if (!shop_codes)
        shop_codes = new ShopCodes(this);
    return shop_codes;
}

void QmlSettings::redeemCode(const QString &text, const QString &where)
{
    if (code_busy)
        return;
    code_where = where;
    const QString code = supporter::CodeIn(text);
    if (code.isEmpty()) {
        code_failed = true;
        code_note = tr("That is not a code. A code has 16 letters and digits, like ABCD-EFGH-JKLM-NPQR in the e-mail of your order.");
        emit codeChanged();
        return;
    }
    code_busy = true;
    code_note.clear();
    emit codeChanged();
    const bool replace_own = where == QLatin1String("supporter");
    Shop()->Redeem(code, supporter::OwnerToken(settings), [this, replace_own](const ShopCodes::Answer &a) {
        code_busy = false;
        if (!a.ok) {
            code_failed = true;
            code_note = tr("The code could not be redeemed: %1").arg(a.error);
            emit codeChanged();
            return;
        }
        QStringList said;
        // Its looks stay installable here, also once removed (Settings › Stream scenes › Look)
        if (!a.looks.isEmpty()) {
            QStringList redeemed = settings->GetLooksRedeemed();
            for (const QString &id : a.looks)
                if (!redeemed.contains(id))
                    redeemed.append(id);
            settings->SetLooksRedeemed(redeemed);
            said << tr("Your looks wait under Settings › Stream scenes › Look › From the project.");
            emit codeRedeemed();
        }
        // A membership's key: in Settings › Supporter, renewed by itself. A valid key of one's own stays
        // unless the code was typed in its place.
        const bool own_key = supporter::Valid(settings->GetSupporterKey()) && !settings->GetSupporterFromCode();
        if (a.member == QLatin1String("active") && supporter::Valid(a.key)) {
            if (own_key && !replace_own) {
                said << tr("The code also holds a supporter key; yours stays. To use the membership's key instead, enter the code under Settings › Supporter.");
            } else {
                settings->SetSupporterKey(a.key);
                settings->SetSupporterFromCode(true);
                settings->SetSupporterEnded(false);
                said << tr("Your supporter key is in place, and renews by itself while your membership runs.");
                emit supporterChanged();
            }
        } else if (a.member == QLatin1String("waiting")) {
            if (!own_key) {
                settings->SetSupporterFromCode(true);
                settings->SetSupporterEnded(false);
                renew_asked_ms = 0;
                emit supporterChanged();
            }
            said << tr("Your supporter key is being prepared: the app fetches it by itself within a day.");
        } else if (a.member == QLatin1String("ended")) {
            said << tr("The membership of this code has ended.");
        } else if (a.member == QLatin1String("full")) {
            said << tr("Its supporter key is in use on as many computers as the membership has.");
        }
        code_failed = said.isEmpty();
        code_note = said.isEmpty() ? tr("The code brought nothing new.") : tr("Redeemed. %1").arg(said.join(QLatin1Char(' ')));
        emit codeChanged();
    });
}

void QmlSettings::StartSupporterRenewal()
{
    renew_timer = new QTimer(this);
    renew_timer->setInterval(60 * 60 * 1000);
    connect(renew_timer, &QTimer::timeout, this, &QmlSettings::RenewSupporterKeyIfDue);
    renew_timer->start();
    // At start, once the app is up
    QTimer::singleShot(20000, this, &QmlSettings::RenewSupporterKeyIfDue);
    // A key runs out at a moment of its own, also while the app is open: checked every minute
    QTimer *validity_timer = new QTimer(this);
    validity_timer->setInterval(60 * 1000);
    connect(validity_timer, &QTimer::timeout, this, &QmlSettings::CheckSupporterValidity);
    validity_timer->start();
    CheckSupporterValidity();
}

void QmlSettings::CheckSupporterValidity()
{
    const int valid = supporter::Valid(settings->GetSupporterKey()) ? 1 : 0;
    const bool changed = supporter_valid_seen >= 0 && valid != supporter_valid_seen;
    supporter_valid_seen = valid;
    // The Supporter and Look pages, and the looks of a membership (LiveScenes::CheckSupporter)
    if (changed)
        emit supporterChanged();
}

void QmlSettings::RenewSupporterKeyIfDue()
{
    // Only a key from a membership's code, never one typed in by hand; once a day while it runs out
    // within 10 days (or has none yet), and not for a key that ran out long ago
    if (!settings->GetSupporterFromCode() || !supporter::Available())
        return;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const QVariantMap status = supporter::Status(settings->GetSupporterKey());
    const qint64 expires = status.value(QStringLiteral("expires")).toLongLong();
    const bool none = settings->GetSupporterKey().trimmed().isEmpty() || status.value(QStringLiteral("state")).toString() == QLatin1String("invalid");
    if (!none && (expires - now > 10 * 86400 || now - expires > 100 * 86400))
        return;
    const qint64 now_ms = QDateTime::currentMSecsSinceEpoch();
    if (renew_asked_ms && now_ms - renew_asked_ms < 20 * 3600 * 1000LL)
        return;
    renew_asked_ms = now_ms;
    Shop()->Renew(supporter::OwnerToken(settings), [this, expires](const ShopCodes::Answer &a) {
        if (!a.ok || !settings->GetSupporterFromCode())
            return;
        if (a.member == QLatin1String("active") && supporter::Valid(a.key)) {
            const qint64 next = supporter::Status(a.key).value(QStringLiteral("expires")).toLongLong();
            if (a.key != settings->GetSupporterKey() && next >= expires) {
                settings->SetSupporterKey(a.key);
                settings->SetSupporterEnded(false);
                emit supporterChanged();
            }
        } else if (a.member == QLatin1String("ended") && !settings->GetSupporterEnded()) {
            // The app keeps its key until it runs out
            settings->SetSupporterEnded(true);
            emit supporterChanged();
        }
    });
}

QString QmlSettings::supporterRoomName() const
{
    return settings->GetSupporterRoomName();
}

void QmlSettings::setSupporterRoomName(const QString &name)
{
    const QString n = name.trimmed().toLower();
    if (n == settings->GetSupporterRoomName() || (!n.isEmpty() && !supporter::ValidName(n)))
        return;
    settings->SetSupporterRoomName(n);
    emit supporterChanged();
}

QString QmlSettings::supporterRoomLink() const
{
    const QString n = settings->GetSupporterRoomName();
    return supporter::ValidName(n) ? supporter::LinkUrl(n) : QString();
}

void QmlSettings::copySupporterRoomLink()
{
    if (!supporterRoomLink().isEmpty())
        QGuiApplication::clipboard()->setText(supporterRoomLink());
}

void QmlSettings::checkSupporterRoomName(const QString &name)
{
    const QString n = name.trimmed().toLower();
    if (!supporter::ValidName(n)) {
        emit supporterRoomChecked(n, false, false, tr("3 to 24 of a–z, 0–9 and -, starting and ending with a letter or digit."));
        return;
    }
    if (!supporter::Valid(settings->GetSupporterKey())) {
        emit supporterRoomChecked(n, false, false, tr("A room link needs a valid supporter key."));
        return;
    }
    if (!room_links)
        room_links = new RoomLinks(this);
    room_links->Check(n, settings->GetSupporterKey(), [this, n](const RoomLinks::Answer &a) {
        emit supporterRoomChecked(n, a.ok && a.free, a.ok && a.yours, a.ok ? QString() : a.error);
    });
}

bool QmlSettings::automationEnabled() const
{
    return settings->GetAutomationEnabled();
}

void QmlSettings::setAutomationEnabled(bool on)
{
    if (on == settings->GetAutomationEnabled())
        return;
    // The first time on: a key of its own
    if (on && settings->GetAutomationToken().isEmpty())
        settings->SetAutomationToken(AutomationServer::NewToken());
    settings->SetAutomationEnabled(on);
    emit automationChanged();
}

int QmlSettings::automationPort() const
{
    return settings->GetAutomationPort();
}

void QmlSettings::setAutomationPort(int port)
{
    if (port < 1024 || port > 65535 || port == settings->GetAutomationPort())
        return;
    settings->SetAutomationPort(port);
    emit automationChanged();
}

QString QmlSettings::automationToken() const
{
    return settings->GetAutomationToken();
}

void QmlSettings::copyAutomationToken()
{
    QGuiApplication::clipboard()->setText(settings->GetAutomationToken());
}

void QmlSettings::newAutomationToken()
{
    settings->SetAutomationToken(AutomationServer::NewToken());
    emit automationChanged();
}

QVariantMap QmlSettings::coplayControl() const
{
    return settings->GetCoPlayControl();
}

void QmlSettings::setCoplayControl(const QVariantMap &control)
{
    if (control == settings->GetCoPlayControl())
        return;
    settings->SetCoPlayControl(control);
    emit coplayChanged();
}

QString QmlSettings::coplayLastInvite() const
{
    return settings->GetCoPlayLastInvite();
}

void QmlSettings::setCoplayLastInvite(const QString &invite)
{
    settings->SetCoPlayLastInvite(invite.trimmed());
    emit coplayChanged();
}

bool QmlSettings::coplayControllerOnly() const
{
    return settings->GetCoPlayControllerOnly();
}

void QmlSettings::setCoplayControllerOnly(bool enabled)
{
    settings->SetCoPlayControllerOnly(enabled);
    emit coplayChanged();
}

bool QmlSettings::coplayAutoReconnect() const
{
    return settings->GetCoPlayAutoReconnect();
}

void QmlSettings::setCoplayAutoReconnect(bool enabled)
{
    settings->SetCoPlayAutoReconnect(enabled);
    emit coplayChanged();
}

QString QmlSettings::coplayLocalAddress() const
{
    return QString::fromStdString(coplay::GuessLocalAddress());
}

/**
 * The invite that leads to this computer under the given address. Without an
 * address there is none, unless a meeting point is asked: then the invite says so.
 */
QString QmlSettings::coplayInviteFor(const QString &host, int port) const
{
    const bool meet = coplayMeetOn();
    if (host.isEmpty() && !meet)
        return QString();
    coplay::Invite invite;
    invite.secret = coplayHostSecret();
    invite.host = host.toStdString();
    if (port <= 0)
        port = settings->GetCoPlayPort();
    invite.port = static_cast<uint16_t>(port > 0 && port < 65536 ? port : coplay::kDefaultPort);
    if (meet)
        invite.meet = CoPlayMeet::InviteValue(settings->GetCoPlayMeetServer());
    return QString::fromStdString(coplay::EncodeInvite(invite));
}

static QString LocalAddressOrLoopback()
{
    QString address = QString::fromStdString(coplay::GuessLocalAddress());
    return address.isEmpty() ? QStringLiteral("127.0.0.1") : address;
}

QString QmlSettings::coplayRelayInvite(bool *relay) const
{
    coplay::RelayLink key;
    *relay = RelayInSettings(settings, key);
    return *relay ? coplayInviteFor(QString::fromStdString(key.host), key.port) : QString();
}

QString QmlSettings::coplayInvite() const
{
    bool relay = false;
    const QString via_relay = coplayRelayInvite(&relay);
    if (relay)
        return via_relay;
    QString address = settings->GetCoPlayAddress();
    return coplayInviteFor(address.isEmpty() ? LocalAddressOrLoopback() : address);
}

// ------------------------------------------------------------------ one invite per way in

QString QmlSettings::coplayInviteLan() const
{
    bool relay = false;
    const QString via_relay = coplayRelayInvite(&relay);
    if (relay)
        return via_relay;
    return coplayInviteFor(LocalAddressOrLoopback());
}

QString QmlSettings::coplayPublicAddress() const
{
    // An address the user wrote down, such as a name that follows the connection
    // around, is the one friends elsewhere reach: there is nothing to look up then
    QString address = settings->GetCoPlayAddress().trimmed();
    if (!address.isEmpty())
        return address;
    return CoPlayPublicAddress::Instance()->Address();
}

int QmlSettings::coplayPublicLookupState() const
{
    if (!settings->GetCoPlayAddress().trimmed().isEmpty())
        return CoPlayPublicAddress::Found;
    return CoPlayPublicAddress::Instance()->GetState();
}

QString QmlSettings::coplayPublicLookupError() const
{
    if (!settings->GetCoPlayAddress().trimmed().isEmpty())
        return QString();
    return CoPlayPublicAddress::Instance()->Error();
}

QString QmlSettings::coplayInvitePublic() const
{
    bool relay = false;
    const QString via_relay = coplayRelayInvite(&relay);
    if (relay)
        return via_relay;
    return coplayInviteFor(coplayPublicAddress());
}

QString QmlSettings::coplayIPv6Address() const
{
    return QString::fromStdString(coplay::GuessGlobalIPv6Address());
}

QString QmlSettings::coplayInviteIPv6() const
{
    // With a relay, this computer's own addresses lead nowhere
    coplay::RelayLink key;
    if (RelayInSettings(settings, key))
        return QString();
    // Without an IPv6 address there is no IPv6 invite, meeting point or not
    const QString address = coplayIPv6Address();
    return address.isEmpty() ? QString() : coplayInviteFor(address);
}

QString QmlSettings::coplayMeetServer() const
{
    return settings->GetCoPlayMeetServer();
}

/** "off" in a server field: that one is switched off. */
static bool IsOffSetting(const QString &s)
{
    return s.trimmed().compare(QLatin1String("off"), Qt::CaseInsensitive) == 0;
}

void QmlSettings::setCoplayMeetServer(const QString &server)
{
    const QString text = server.trimmed();
    const QString current = settings->GetCoPlayMeetServer();
    if (text == current)
        return;
    // Switched off: an own address waits for the switch to come on again
    if (IsOffSetting(text) && !IsOffSetting(current))
        settings->SetCoPlayMeetServerKept(current);
    settings->SetCoPlayMeetServer(text);
    emit coplayChanged();
}

QString QmlSettings::coplayMeetServerKept() const
{
    return settings->GetCoPlayMeetServerKept();
}

bool QmlSettings::coplayMeetOn() const
{
    return CoPlayMeet::ForHost(settings->GetCoPlayMeetServer(), QStringLiteral("off")).Enabled();
}

QString QmlSettings::coplayMeetDefault() const
{
    QString url = QString::fromStdString(CoPlayMeet::DefaultUrl());
    return url.startsWith(QLatin1String("https://")) ? url.mid(8) : url;
}

QString QmlSettings::coplayStunServer() const
{
    return settings->GetCoPlayStunServer();
}

void QmlSettings::setCoplayStunServer(const QString &server)
{
    if (server.trimmed() == settings->GetCoPlayStunServer())
        return;
    settings->SetCoPlayStunServer(server.trimmed());
    // What another server said does not count any more, and "off" means off
    CoPlayPublicAddress::Instance()->Reset();
    emit coplayChanged();
}

void QmlSettings::coplayLookupPublicAddress()
{
    if (!settings->GetCoPlayAddress().trimmed().isEmpty())
        return;
    CoPlayPublicAddress::Instance()->LookupIfStale(settings->GetCoPlayStunServer());
}

void QmlSettings::coplayRefreshPublicAddress()
{
    if (!settings->GetCoPlayAddress().trimmed().isEmpty())
        return;
    CoPlayPublicAddress::Instance()->Lookup(settings->GetCoPlayStunServer());
}

static void CopyUnlessEmpty(const QString &text)
{
    if (!text.isEmpty())
        QGuiApplication::clipboard()->setText(text);
}

void QmlSettings::coplayCopyInviteLan()
{
    CopyUnlessEmpty(coplayInviteLan());
}

void QmlSettings::coplayCopyInvitePublic()
{
    CopyUnlessEmpty(coplayInvitePublic());
}

void QmlSettings::coplayCopyInviteIPv6()
{
    CopyUnlessEmpty(coplayInviteIPv6());
}

// ------------------------------------------------------------------ friends in a web browser

bool QmlSettings::coplayWebSupported() const
{
    return coplay::WebGuestsSupported();
}

// ------------------------------------------------------------------ public rooms

coplay::Secret QmlSettings::coplayHostSecret() const
{
    // A public room has a key of its own: strangers who had it cannot come back to a private session
    const bool pub = settings->GetCoPlayPublic();
    coplay::Secret secret;
    const QString stored = pub ? settings->GetCoPlayPublicSecret() : settings->GetCoPlaySecret();
    if (!coplay::SecretFromString(stored.toStdString(), secret)) {
        // First use: there is no key yet
        secret = coplay::GenerateSecret();
        const QString text = QString::fromStdString(coplay::SecretToString(secret));
        if (pub)
            settings->SetCoPlayPublicSecret(text);
        else
            settings->SetCoPlaySecret(text);
    }
    return secret;
}

bool QmlSettings::coplayHostPublic() const
{
    return settings->GetCoPlayPublic();
}

void QmlSettings::setCoplayHostPublic(bool on)
{
    if (on == settings->GetCoPlayPublic())
        return;
    settings->SetCoPlayPublic(on);
    emit coplayChanged();
}

bool QmlSettings::coplayRoomPreview() const
{
    return settings->GetCoPlayRoomPreview();
}

void QmlSettings::setCoplayRoomPreview(bool on)
{
    if (on == settings->GetCoPlayRoomPreview())
        return;
    settings->SetCoPlayRoomPreview(on);
    emit coplayChanged();
}

QString QmlSettings::coplayRoomTitle() const
{
    return settings->GetCoPlayRoomTitle();
}

void QmlSettings::setCoplayRoomTitle(const QString &title)
{
    const QString clean = title.simplified().left(60);
    if (clean == settings->GetCoPlayRoomTitle())
        return;
    settings->SetCoPlayRoomTitle(clean);
    emit coplayChanged();
}

QString QmlSettings::coplayRoomLanguage() const
{
    return settings->GetCoPlayRoomLanguage();
}

void QmlSettings::setCoplayRoomLanguage(const QString &lang)
{
    if (lang == settings->GetCoPlayRoomLanguage())
        return;
    settings->SetCoPlayRoomLanguage(lang.left(2).toLower());
    emit coplayChanged();
}

int QmlSettings::coplayJoinPolicy() const
{
    return settings->GetCoPlayJoinPolicy();
}

void QmlSettings::setCoplayJoinPolicy(int policy)
{
    if (policy == settings->GetCoPlayJoinPolicy())
        return;
    settings->SetCoPlayJoinPolicy(policy);
    emit coplayChanged();
}

QString QmlSettings::coplayRoomsServer() const
{
    return settings->GetCoPlayRoomsServer();
}

void QmlSettings::setCoplayRoomsServer(const QString &server)
{
    const QString text = server.trimmed();
    const QString current = settings->GetCoPlayRoomsServer();
    if (text == current)
        return;
    // Switched off: an own address waits for the switch to come on again
    if (IsOffSetting(text) && !IsOffSetting(current))
        settings->SetCoPlayRoomsServerKept(current);
    settings->SetCoPlayRoomsServer(text);
    emit coplayChanged();
}

QString QmlSettings::coplayRoomsServerKept() const
{
    return settings->GetCoPlayRoomsServerKept();
}

QString QmlSettings::coplayRoomsDefault() const
{
    QString url = CoPlayRooms::DefaultUrl();
    return url.startsWith(QLatin1String("https://")) ? url.mid(8) : url;
}

bool QmlSettings::coplayRoomsOn() const
{
    return !CoPlayRooms::UrlFromSetting(settings->GetCoPlayRoomsServer()).isEmpty();
}

bool QmlSettings::coplayRoomsProject() const
{
    return CoPlayRooms::IsProjectList(CoPlayRooms::UrlFromSetting(settings->GetCoPlayRoomsServer()));
}

QVariantList QmlSettings::coplayLanguages() const
{
    return CoPlayRooms::Languages();
}

QVariantList QmlSettings::coplayRooms() const
{
    return CoPlayRoomList::Instance()->Rooms();
}

int QmlSettings::coplayRoomsState() const
{
    return CoPlayRoomList::Instance()->GetState();
}

QString QmlSettings::coplayRoomsError() const
{
    return CoPlayRoomList::Instance()->Error();
}

void QmlSettings::coplayRefreshRooms()
{
    CoPlayRoomList::Instance()->Refresh(settings->GetCoPlayRoomsServer());
}

QVariantList QmlSettings::coplayRecent() const
{
    return coplay_recent->List();
}

void QmlSettings::coplayLookRecent()
{
    coplay_recent->Look(settings->GetCoPlayMeetServer());
}

void QmlSettings::coplayForgetRecent(const QString &key)
{
    coplay_recent->Forget(key);
}

int QmlSettings::coplayMaxGuests() const
{
    return settings->GetCoPlayMaxGuests();
}

void QmlSettings::setCoplayMaxGuests(int n)
{
    if (n == settings->GetCoPlayMaxGuests())
        return;
    settings->SetCoPlayMaxGuests(n);
    emit coplayChanged();
}

bool QmlSettings::coplayKeepRoomAsleep() const
{
    return settings->GetCoPlayKeepRoomAsleep();
}

void QmlSettings::setCoplayKeepRoomAsleep(bool on)
{
    if (on == settings->GetCoPlayKeepRoomAsleep())
        return;
    settings->SetCoPlayKeepRoomAsleep(on);
    emit coplayChanged();
}

bool QmlSettings::coplayGuestsMaySleep() const
{
    return settings->GetCoPlayGuestsMaySleep();
}

void QmlSettings::setCoplayGuestsMaySleep(bool allowed)
{
    if (allowed == settings->GetCoPlayGuestsMaySleep())
        return;
    settings->SetCoPlayGuestsMaySleep(allowed);
    emit coplayChanged();
}

bool QmlSettings::coplayWebGuests() const
{
    return settings->GetCoPlayWebGuests();
}

void QmlSettings::setCoplayWebGuests(bool enabled)
{
    if (enabled == settings->GetCoPlayWebGuests())
        return;
    settings->SetCoPlayWebGuests(enabled);
    emit coplayChanged();
}

int QmlSettings::coplayPicture() const
{
    return settings->GetCoPlayPicture();
}

void QmlSettings::setCoplayPicture(int choice)
{
    if (choice == settings->GetCoPlayPicture())
        return;
    settings->SetCoPlayPicture(choice);
    emit coplayChanged();
}

bool QmlSettings::coplayOfferSmaller() const
{
    // Until the host chooses: on where the graphics card has an encoder, off where it would cost the processor
    return settings->GetCoPlayOfferSmaller(!PcSource::HardwareEncoder().empty());
}

void QmlSettings::setCoplayOfferSmaller(bool offer)
{
    if (settings->HasCoPlayOfferSmaller() && offer == coplayOfferSmaller())
        return;
    settings->SetCoPlayOfferSmaller(offer);
    emit coplayChanged();
}

QString QmlSettings::coplayPictureEncoder() const
{
    return QString::fromStdString(PcSource::HardwareEncoder());
}

QString QmlSettings::coplayWebUrl() const
{
    return settings->GetCoPlayWebUrl();
}

void QmlSettings::setCoplayWebUrl(const QString &url)
{
    if (url.trimmed() == settings->GetCoPlayWebUrl())
        return;
    settings->SetCoPlayWebUrl(url.trimmed());
    emit coplayChanged();
}

int QmlSettings::coplayWebPort() const
{
    return settings->GetCoPlayWebPort();
}

void QmlSettings::setCoplayWebPort(int port)
{
    if (port < -1 || port > 65535)
        port = 0;
    if (port == settings->GetCoPlayWebPort())
        return;
    settings->SetCoPlayWebPort(port);
    emit coplayChanged();
}

bool QmlSettings::coplayUpnp() const
{
    return settings->GetCoPlayUpnp();
}

void QmlSettings::setCoplayUpnp(bool on)
{
    if (on == settings->GetCoPlayUpnp())
        return;
    settings->SetCoPlayUpnp(on);
    emit coplayChanged();
}

QString QmlSettings::coplayWebDefault() const
{
    QString url = QString::fromLatin1(coplay::kDefaultWebUrl);
    return url.startsWith(QLatin1String("https://")) ? url.mid(8) : url;
}

QString QmlSettings::coplayInviteWeb() const
{
    // With a relay, the relay takes the browsers: this build needs no WebRTC of its own
    coplay::RelayLink key;
    if ((!coplay::WebGuestsSupported() && !RelayInSettings(settings, key)) || !settings->GetCoPlayWebGuests() || !coplayMeetOn())
        return QString();
    const coplay::Secret secret = coplayHostSecret();
    return QString::fromStdString(coplay::WebInviteLink(coplay::WebUrlFromText(settings->GetCoPlayWebUrl().toStdString()),
        secret, CoPlayMeet::InviteValue(settings->GetCoPlayMeetServer()),
        coplay::WebStunForLink(settings->GetCoPlayStunServer().toStdString())));
}

void QmlSettings::coplayCopyInviteWeb()
{
    CopyUnlessEmpty(coplayInviteWeb());
}

void QmlSettings::coplayNewKey()
{
    settings->SetCoPlaySecret(QString::fromStdString(coplay::SecretToString(coplay::GenerateSecret())));
    emit coplayChanged();
}

void QmlSettings::coplayCopyInvite()
{
    QGuiApplication::clipboard()->setText(coplayInvite());
}

// ------------------------------------------------------------------ profile picture

QString QmlSettings::coplayAvatarUrl() const
{
    QString path = settings->GetCoPlayAvatar();
    QFileInfo info(path);
    if (path.isEmpty() || !info.exists())
        return QString();
    // The time stamp makes the view load the new picture when the file is replaced
    return QUrl::fromLocalFile(path).toString() + "?t=" + QString::number(info.lastModified().toMSecsSinceEpoch());
}

void QmlSettings::coplayChooseAvatar()
{
    QString file = QFileDialog::getOpenFileName(QApplication::focusWidget(), tr("Choose Your Picture"),
                                                QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                                                tr("Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"),
                                                nullptr,
                                                QFileDialog::DontUseNativeDialog);
    if (file.isEmpty())
        return;
    QImageReader reader(file);
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull())
        return;

    // A square from the middle, small enough to send to the other players in an instant
    int side = qMin(image.width(), image.height());
    image = image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side)
                .scaled(160, 160, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                .convertToFormat(QImage::Format_RGB32);
    QByteArray bytes;
    for (int quality = 88; quality >= 40; quality -= 12) {
        bytes.clear();
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "JPEG", quality);
        if (bytes.size() <= static_cast<int>(coplay::kMaxAvatarSize))
            break;
    }
    if (bytes.isEmpty() || bytes.size() > static_cast<int>(coplay::kMaxAvatarSize))
        return;

    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    QString path = dir + "/player-picture.jpg";
    QFile out(path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    out.write(bytes);
    out.close();
    settings->SetCoPlayAvatar(path);
    emit coplayChanged();
}

void QmlSettings::coplayClearAvatar()
{
    settings->SetCoPlayAvatar(QString());
    emit coplayChanged();
}

// ------------------------------------------------------------------ stream overlay

bool QmlSettings::overlayEnabled() const
{
    return settings->GetOverlayEnabled();
}

void QmlSettings::setOverlayEnabled(bool enabled)
{
    settings->SetOverlayEnabled(enabled);
    emit overlayChanged();
}

int QmlSettings::overlayPort() const
{
    return settings->GetOverlayPort();
}

void QmlSettings::setOverlayPort(int port)
{
    if (port < 1 || port > 65535)
        return;
    settings->SetOverlayPort(port);
    emit overlayChanged();
}

bool QmlSettings::overlayPlayers() const
{
    return settings->GetOverlayPlayers();
}

void QmlSettings::setOverlayPlayers(bool on)
{
    settings->SetOverlayPlayers(on);
    emit overlayChanged();
}

bool QmlSettings::overlayPads() const
{
    return settings->GetOverlayPads();
}

void QmlSettings::setOverlayPads(bool on)
{
    settings->SetOverlayPads(on);
    emit overlayChanged();
}

bool QmlSettings::overlayCombined() const
{
    return settings->GetOverlayCombined();
}

void QmlSettings::setOverlayCombined(bool on)
{
    settings->SetOverlayCombined(on);
    emit overlayChanged();
}

QString QmlSettings::overlaySkin() const
{
    return settings->GetOverlaySkin();
}

void QmlSettings::setOverlaySkin(const QString &skin)
{
    settings->SetOverlaySkin(skin);
    emit overlayChanged();
}

int QmlSettings::overlayScale() const
{
    return settings->GetOverlayScale();
}

void QmlSettings::setOverlayScale(int percent)
{
    settings->SetOverlayScale(qBound(10, percent, 100));
    emit overlayChanged();
}

QString QmlSettings::overlayLayout() const
{
    return settings->GetOverlayLayout();
}

void QmlSettings::setOverlayLayout(const QString &layout)
{
    settings->SetOverlayLayout(layout == "column" ? "column" : "row");
    emit overlayChanged();
}

QStringList QmlSettings::overlaySkins() const
{
    return OverlayServer::Skins();
}

// ------------------------------------------------------------------ voice and webcam

bool QmlSettings::coplayVoiceEnabled() const
{
    return settings->GetCoPlayVoiceEnabled();
}

void QmlSettings::setCoplayVoiceEnabled(bool on)
{
    settings->SetCoPlayVoiceEnabled(on);
    emit coplayChanged();
}

bool QmlSettings::coplayVoiceStartMuted() const
{
    return settings->GetCoPlayVoiceStartMuted();
}

void QmlSettings::setCoplayVoiceStartMuted(bool on)
{
    settings->SetCoPlayVoiceStartMuted(on);
    emit coplayChanged();
}

int QmlSettings::coplayVoiceVolume() const
{
    return qBound(0, settings->GetCoPlayVoiceVolume(), 200);
}

void QmlSettings::setCoplayVoiceVolume(int percent)
{
    settings->SetCoPlayVoiceVolume(qBound(0, percent, 200));
    emit coplayChanged();
}

QString QmlSettings::coplayCameraDevice() const
{
    return settings->GetCoPlayCameraDevice();
}

void QmlSettings::setCoplayCameraDevice(const QString &device)
{
    settings->SetCoPlayCameraDevice(device);
    emit coplayChanged();
}

int QmlSettings::coplayCameraQuality() const
{
    return qBound(0, settings->GetCoPlayCameraQuality(), 2);
}

void QmlSettings::setCoplayCameraQuality(int quality)
{
    settings->SetCoPlayCameraQuality(qBound(0, quality, 2));
    emit coplayChanged();
}

bool QmlSettings::coplayCameraOnStart() const
{
    return settings->GetCoPlayCameraOnStart();
}

void QmlSettings::setCoplayCameraOnStart(bool on)
{
    settings->SetCoPlayCameraOnStart(on);
    emit coplayChanged();
}

bool QmlSettings::coplayChatPreviews() const
{
    return settings->GetCoPlayChatPreviews();
}

void QmlSettings::setCoplayChatPreviews(bool on)
{
    settings->SetCoPlayChatPreviews(on);
    emit coplayChanged();
}

bool QmlSettings::coplayShowCams() const
{
    return settings->GetCoPlayShowCams();
}

void QmlSettings::setCoplayShowCams(bool on)
{
    settings->SetCoPlayShowCams(on);
    emit coplayChanged();
}

bool QmlSettings::coplayCamsOnStream() const
{
    return settings->GetCoPlayCamsOnStream();
}

void QmlSettings::setCoplayCamsOnStream(bool on)
{
    settings->SetCoPlayCamsOnStream(on);
    emit coplayChanged();
}

bool QmlSettings::coplayCameraSupported() const
{
    return CoPlayCamera::Supported();
}

QStringList QmlSettings::coplayCameraDevices() const
{
    return CoPlayCamera::Devices();
}

bool QmlSettings::overlayWebcams() const
{
    return settings->GetOverlayWebcams();
}

void QmlSettings::setOverlayWebcams(bool on)
{
    settings->SetOverlayWebcams(on);
    emit overlayChanged();
}

bool QmlSettings::overlayVoice() const
{
    return settings->GetOverlayVoice();
}

void QmlSettings::setOverlayVoice(bool on)
{
    settings->SetOverlayVoice(on);
    emit overlayChanged();
}

bool QmlSettings::overlayOwnVoice() const
{
    return settings->GetOverlayOwnVoice();
}

void QmlSettings::setOverlayOwnVoice(bool on)
{
    settings->SetOverlayOwnVoice(on);
    emit overlayChanged();
}
