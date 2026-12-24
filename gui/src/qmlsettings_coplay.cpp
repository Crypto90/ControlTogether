// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Play Together settings as seen by the QML side.

#include "qmlsettings.h"
#include "pcsource.h"
#include "automation.h"
#include "supporterlinks.h"
#include "coplayrooms.h"
#include "coplayrecent.h"

#include <coplay/web.h>
#include <algorithm>
#include <coplay/invite.h>
#include <coplay/relay.h>
#include <coplay/roomcode.h>
#include <coplay/socket.h>

#include "overlayserver.h"
#include "coplayaddress.h"
#include "coplaymeet.h"
#include "coplaycamera.h"
#include "shownlink.h"

#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QRegularExpression>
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
    // As people see it ("controltogether-relay://…"); either kind may be pasted
    return ShownLink(settings->GetCoPlayRelay());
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
        return tr("This is not a relay's link (%1). Copy the whole link the relay printed, starting with controltogether-relay://. Until then, friends join this computer directly.").arg(problem);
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

int QmlSettings::coplayRelayMaxKbps() const
{
    return static_cast<int>(settings->GetCoPlayRelayMaxKbps());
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

bool QmlSettings::coplayPcFrame() const
{
    return settings->GetCoPlayPcFrame();
}

void QmlSettings::setCoplayPcFrame(bool on)
{
    if (on == settings->GetCoPlayPcFrame())
        return;
    settings->SetCoPlayPcFrame(on);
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

int QmlSettings::gameComputerCodec() const
{
    return settings->GetGameComputerCodec();
}

void QmlSettings::setGameComputerCodec(int codec)
{
    codec = std::clamp(codec, 0, 3);
    if (codec == settings->GetGameComputerCodec())
        return;
    settings->SetGameComputerCodec(codec);
    emit coplayChanged();
}

bool QmlSettings::gameComputerHdr() const
{
    return settings->GetGameComputerHdr();
}

void QmlSettings::setGameComputerHdr(bool on)
{
    if (on == settings->GetGameComputerHdr())
        return;
    settings->SetGameComputerHdr(on);
    emit coplayChanged();
}

bool QmlSettings::gameComputerMatchScreen() const
{
    return settings->GetGameComputerMatchScreen();
}

void QmlSettings::setGameComputerMatchScreen(bool on)
{
    if (on == settings->GetGameComputerMatchScreen())
        return;
    settings->SetGameComputerMatchScreen(on);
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

int QmlSettings::gameComputerHeight() const
{
    return settings->GetGameComputerHeight();
}

void QmlSettings::setGameComputerHeight(int height)
{
    if (height == settings->GetGameComputerHeight())
        return;
    settings->SetGameComputerHeight(height);
    emit gameComputerQualityChanged();
}

int QmlSettings::gameComputerFps() const
{
    return settings->GetGameComputerFps();
}

void QmlSettings::setGameComputerFps(int fps)
{
    fps = fps >= 120 ? 120 : fps >= 60 ? 60 : 30;
    if (fps == settings->GetGameComputerFps())
        return;
    settings->SetGameComputerFps(fps);
    emit gameComputerQualityChanged();
}

int QmlSettings::gameComputerBitrate() const
{
    return settings->GetGameComputerBitrate();
}

void QmlSettings::setGameComputerBitrate(int kbps)
{
    // 0 Auto, else 2 to 100 Mbit/s
    kbps = kbps <= 0 ? 0 : std::clamp(kbps, 2000, 100000);
    if (kbps == settings->GetGameComputerBitrate())
        return;
    settings->SetGameComputerBitrate(kbps);
    emit gameComputerQualityChanged();
}

QVariantMap QmlSettings::coplayPcSound() const
{
    return settings->GetCoPlayPcSound();
}

void QmlSettings::setCoplayPcSound(const QVariantMap &from)
{
    if (from == settings->GetCoPlayPcSound())
        return;
    settings->SetCoPlayPcSound(from);
    emit coplayChanged();
}

int QmlSettings::coplayPcBitrate() const
{
    return settings->GetCoPlayPcBitrate();
}

void QmlSettings::setCoplayPcBitrate(int kbps)
{
    kbps = std::max(0, kbps);
    if (kbps == settings->GetCoPlayPcBitrate())
        return;
    settings->SetCoPlayPcBitrate(kbps);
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
    // A key typed in by hand ends what a code typed there before said, and an offer to move it
    if (code_where == QLatin1String("supporter")) {
        code_note.clear();
        code_movable = false;
        move_sent = false;
        move_note.clear();
    }
    // Whether this computer has purchases (hasPurchases) may have changed with it
    emit codeChanged();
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
        shop_codes = new ShopCodes(settings, this);
    return shop_codes;
}

void QmlSettings::redeemCode(const QString &text, const QString &where)
{
    if (code_busy || move_busy)
        return;
    code_where = where;
    // A new code starts over: no move of the one before
    code_movable = false;
    move_sent = false;
    move_note.clear();
    const QString code = supporter::CodeIn(text);
    if (code.isEmpty()) {
        code_failed = true;
        code_note = tr("That is not a code. A code has 16 letters and digits, like ABCD-EFGH-JKLM-NPQR in the e-mail of your order.");
        emit codeChanged();
        return;
    }
    code_last = code;
    code_busy = true;
    code_note.clear();
    emit codeChanged();
    const bool replace_own = where == QLatin1String("supporter");
    Shop()->Redeem(code, supporter::OwnerToken(settings), [this, replace_own](const ShopCodes::Answer &a) {
        code_busy = false;
        if (!a.ok) {
            code_failed = true;
            if (a.reason == QLatin1String("full")) {
                // In use on all its computers: moved here with the e-mail address of the order, where the server can
                code_movable = a.movable;
                code_note = a.movable
                    ? tr("This code is in use on all its computers. To use it here instead of on the one you used longest ago, move it with the e-mail address of your order.")
                    : tr("This code is in use on all its computers. On one you no longer use, choose Settings › Supporter › Bought on Ko-fi › Remove this computer from my purchases; then redeem it here again.");
            } else if (a.reason == QLatin1String("replaced")) {
                code_note = tr("This code was replaced by a new one, which came by e-mail. Enter the newest code.");
            } else {
                code_note = tr("The code could not be redeemed: %1").arg(a.error);
            }
            emit codeChanged();
            return;
        }
        TakeRedeemed(a.looks, a.member, a.key, replace_own, tr("Redeemed."), code_last, a.skins, a.skin_credits,
            int(a.plates.size() + a.emotes.size() + a.entrances.size()));
    });
}

void QmlSettings::TakeRedeemed(const QStringList &looks, const QString &member, const QString &key, bool replace_own, const QString &lead,
    const QString &code, const QStringList &skins, int skin_credits, int pieces)
{
    QStringList said;
    // Nameplates, emote packs and entrances: theirs by the proofs that came with the answer
    if (pieces > 0) {
        said << tr("Its nameplates, emotes and entrances are yours: the nameplate under Settings › Controller skins, emotes and entrances in every session.");
        emit piecesRedeemed();
    }
    // Controller skins: those it covers are this computer's for good; skins it may still choose wait there
    if (!skins.isEmpty() || skin_credits > 0) {
        emit skinsRedeemed(code, skins, skin_credits);
        if (skin_credits > 0)
            said << tr("You may choose %n controller skin(s) under Settings › Controller skins.", nullptr, skin_credits);
        else
            said << tr("Your controller skins wait under Settings › Controller skins.");
    }
    // Its looks stay installable here, also once removed (Settings › Stream scenes › Look)
    if (!looks.isEmpty()) {
        QStringList redeemed = settings->GetLooksRedeemed();
        for (const QString &id : looks)
            if (!redeemed.contains(id))
                redeemed.append(id);
        settings->SetLooksRedeemed(redeemed);
        said << tr("Your looks wait under Settings › Stream scenes › Look › From the project.");
        emit codeRedeemed();
    }
    // A membership's key: in Settings › Supporter, renewed by itself. A valid key of one's own stays
    // unless the code was typed in its place.
    const bool own_key = supporter::Valid(settings->GetSupporterKey()) && !settings->GetSupporterFromCode();
    if (member == QLatin1String("active") && supporter::Valid(key)) {
        if (own_key && !replace_own) {
            said << tr("The code also holds a supporter key; yours stays. To use the membership's key instead, enter the code under Settings › Supporter.");
        } else {
            settings->SetSupporterKey(key);
            settings->SetSupporterFromCode(true);
            settings->SetSupporterEnded(false);
            said << tr("Your supporter key is in place, and renews by itself while your membership runs.");
            emit supporterChanged();
        }
    } else if (member == QLatin1String("waiting")) {
        if (!own_key) {
            settings->SetSupporterFromCode(true);
            settings->SetSupporterEnded(false);
            renew_asked_ms = 0;
            emit supporterChanged();
        }
        said << tr("Your supporter key is being prepared: the app fetches it by itself within a day.");
    } else if (member == QLatin1String("ended")) {
        said << tr("The membership of this code has ended.");
    } else if (member == QLatin1String("full")) {
        said << tr("Its supporter key is in use on as many computers as the membership has.");
    }
    code_failed = said.isEmpty();
    code_note = said.isEmpty() ? tr("The code brought nothing new.") : lead + QLatin1Char(' ') + said.join(QLatin1Char(' '));
    release_note.clear();
    emit codeChanged();
}

/** An e-mail address as typed, trimmed, or "" when it cannot be one (the server checks it again). */
static QString AddressIn(const QString &text)
{
    const QString address = text.trimmed();
    static const QRegularExpression re(QStringLiteral("^[^\\s@]+@[^\\s@.][^\\s@]*\\.[^\\s@]+$"));
    return address.length() <= 254 && re.match(address).hasMatch() ? address : QString();
}

bool QmlSettings::hasPurchases() const
{
    return !settings->GetLooksRedeemed().isEmpty() || !settings->GetSkinsOwned().isEmpty() || !settings->GetSkinCredits().isEmpty()
        || (settings->GetSupporterFromCode() && !settings->GetSupporterKey().trimmed().isEmpty());
}

bool QmlSettings::looksTellMe() const
{
    return settings->GetLooksTellMe();
}

void QmlSettings::setLooksTellMe(bool on)
{
    if (on == settings->GetLooksTellMe())
        return;
    settings->SetLooksTellMe(on);
    emit looksWeeklyChanged();
}

bool QmlSettings::looksAutoInstall() const
{
    return settings->GetLooksAutoInstall();
}

void QmlSettings::setLooksAutoInstall(bool on)
{
    if (on == settings->GetLooksAutoInstall())
        return;
    settings->SetLooksAutoInstall(on);
    emit looksWeeklyChanged();
}

void QmlSettings::askMoveNumber(const QString &email)
{
    if (move_busy || code_busy || code_last.isEmpty())
        return;
    const QString address = AddressIn(email);
    if (address.isEmpty()) {
        move_failed = true;
        move_note = tr("That is not an e-mail address. Type the one you paid with on Ko-fi.");
        emit codeChanged();
        return;
    }
    move_busy = true;
    move_note.clear();
    emit codeChanged();
    Shop()->Move(code_last, supporter::OwnerToken(settings), address, [this, address](const ShopCodes::Answer &a) {
        move_busy = false;
        move_failed = !a.ok;
        if (!a.ok) {
            move_note = a.reason == QLatin1String("unavailable")
                ? tr("The project's server cannot move codes yet. On a computer you no longer use, remove it from your purchases instead.")
                : tr("No number could be sent: %1").arg(a.error);
        } else {
            // The same answer whether or not it is the order's address: the server never says which addresses bought
            move_sent = true;
            move_note = tr("If %1 is the address of your order, a number is on its way to it. Type it here within an hour.").arg(address);
        }
        emit codeChanged();
    });
}

void QmlSettings::confirmMove(const QString &number)
{
    if (move_busy || code_busy || code_last.isEmpty())
        return;
    QString digits = number;
    static const QRegularExpression space(QStringLiteral("\\s"));
    digits.remove(space);
    static const QRegularExpression six(QStringLiteral("^[0-9]{6}$"));
    if (!six.match(digits).hasMatch()) {
        move_failed = true;
        move_note = tr("The number in the e-mail has 6 digits.");
        emit codeChanged();
        return;
    }
    move_busy = true;
    move_note.clear();
    emit codeChanged();
    const bool replace_own = code_where == QLatin1String("supporter");
    Shop()->MoveConfirm(code_last, supporter::OwnerToken(settings), digits, [this, replace_own](const ShopCodes::Answer &a) {
        move_busy = false;
        if (a.ok) {
            code_movable = false;
            move_sent = false;
            move_failed = false;
            move_note.clear();
            TakeRedeemed(a.looks, a.member, a.key, replace_own, tr("Moved to this computer."), code_last, a.skins, a.skin_credits,
            int(a.plates.size() + a.emotes.size() + a.entrances.size()));
            return;
        }
        move_failed = true;
        if (a.reason == QLatin1String("wrong")) {
            move_note = a.left == 1 ? tr("That is not the number in the e-mail. One more try.")
                                    : tr("That is not the number in the e-mail. %1 more tries.").arg(qMax(0, a.left));
        } else if (a.reason == QLatin1String("tries")) {
            move_sent = false;
            move_note = tr("That was the fifth wrong number, so this one no longer works. Send a new one.");
        } else if (a.reason == QLatin1String("expired")) {
            move_sent = false;
            move_note = tr("This number has run out: it works for an hour. Send a new one.");
        } else if (a.reason == QLatin1String("none")) {
            move_sent = false;
            move_note = tr("No number is waiting for this computer. Send a new one.");
        } else {
            move_note = tr("The code could not be moved: %1").arg(a.error);
        }
        emit codeChanged();
    });
}

void QmlSettings::newMoveNumber()
{
    if (move_busy)
        return;
    move_sent = false;
    move_failed = false;
    move_note.clear();
    emit codeChanged();
}

void QmlSettings::sendLostCode(const QString &email)
{
    if (lost_busy)
        return;
    const QString address = AddressIn(email);
    if (address.isEmpty()) {
        lost_note = tr("That is not an e-mail address. Type the one you paid with on Ko-fi.");
        emit codeChanged();
        return;
    }
    lost_busy = true;
    lost_note.clear();
    emit codeChanged();
    Shop()->Lost(address, [this](const ShopCodes::Answer &a) {
        lost_busy = false;
        if (!a.ok) {
            lost_note = a.reason == QLatin1String("unavailable")
                ? tr("The project's server cannot send new codes yet. Write to the project on Ko-fi with your order, and you get your code.")
                : tr("Nothing could be sent: %1").arg(a.error);
        } else {
            // The same answer whether or not the address bought: the server never says which did
            lost_note = tr("If this address bought looks or a membership on Ko-fi, a new code is on its way to it. Your computers keep working with it.");
        }
        emit codeChanged();
    });
}

void QmlSettings::releasePurchases()
{
    if (release_busy)
        return;
    release_busy = true;
    release_note.clear();
    emit codeChanged();
    Shop()->Release(supporter::OwnerToken(settings), [this](const ShopCodes::Answer &a) {
        release_busy = false;
        if (!a.ok) {
            release_note = tr("This computer could not be removed: %1").arg(a.error);
            emit codeChanged();
            return;
        }
        // The looks stay installed and usable, but are no longer this computer's to install or update;
        // a membership's key goes with its place
        settings->SetLooksRedeemed(QStringList());
        // Its skins go with its places, and so does choosing more of them here
        settings->SetSkinsOwned(QStringList());
        settings->SetSkinCredits(QVariantMap());
        emit skinsRedeemed(QString(), QStringList(), 0);
        if (settings->GetSupporterFromCode()) {
            settings->SetSupporterKey(QString());
            settings->SetSupporterFromCode(false);
            settings->SetSupporterEnded(false);
            emit supporterChanged();
        }
        code_note.clear();
        code_movable = false;
        move_sent = false;
        move_note.clear();
        release_note = tr("Done: this computer is no longer on your purchases. Its looks stay installed, without updates. To take a place here again, redeem your code.");
        emit codeRedeemed();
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

// ------------------------------------------------------------------ purchases linked by e-mail (docs/kofi-link.md)

void QmlSettings::linkKofi(const QString &email, const QString &gift)
{
    if (kofi_busy)
        return;
    // Nothing typed: start again with another address
    if (email.trimmed().isEmpty()) {
        kofi_waiting = false;
        kofi_failed = false;
        kofi_keeping.clear();
        kofi_note.clear();
        emit kofiChanged();
        return;
    }
    const QString address = AddressIn(email);
    const QString keeping = supporter::CodeIn(gift);
    if (address.isEmpty()) {
        kofi_failed = true;
        kofi_note = keeping.isEmpty() ? tr("That is not an e-mail address. Type the one you pay with on Ko-fi.")
                                      : tr("That is not an e-mail address. Type one of yours.");
        emit kofiChanged();
        return;
    }
    kofi_busy = true;
    kofi_note.clear();
    emit kofiChanged();
    Shop()->Link(supporter::OwnerToken(settings), address, keeping, [this, address, keeping](const ShopCodes::Answer &a) {
        kofi_busy = false;
        kofi_failed = !a.ok;
        if (!a.ok) {
            kofi_note = a.reason == QLatin1String("unavailable") ? tr("The project's server cannot link purchases yet.")
                                                                 : tr("Nothing could be sent: %1").arg(a.error);
        } else {
            // The same answer whether or not the address bought: the server never says which did
            settings->SetKofiEmail(address);
            kofi_waiting = true;
            kofi_keeping = keeping;
            kofi_note = keeping.isEmpty() ? tr("If this address bought something on Ko-fi, or you have a gift here to keep safe, a number is on its way to it. Type it here within an hour.")
                                          : tr("A number is on its way to this address. Type it here within an hour.");
        }
        emit kofiChanged();
    });
}

static QString RefOfCode(const QString &code)
{
    return QString::fromLatin1(QCryptographicHash::hash(code.toUtf8(), QCryptographicHash::Sha256).toHex().left(16));
}

void QmlSettings::NoteKept(const QString &code)
{
    QStringList kept = settings->GetKofiKept();
    const QString ref = RefOfCode(code);
    if (!kept.contains(ref))
        kept << ref;
    settings->SetKofiKept(kept.mid(std::max<qsizetype>(0, kept.size() - 300)));
}

bool QmlSettings::giftIsKept(const QString &code) const
{
    const QString normal = supporter::CodeIn(code);
    if (normal.isEmpty() || !settings->GetKofiLinked())
        return false;
    const QString ref = RefOfCode(normal);
    if (settings->GetKofiKept().contains(ref))
        return true;
    for (const QVariant &v : kofi_purchases) {
        const QVariantMap p = v.toMap();
        if (p.value(QStringLiteral("ref")).toString() == ref && !p.value(QStringLiteral("given")).toBool())
            return true;
    }
    return false;
}

void QmlSettings::keepGift(const QString &code)
{
    const QString normal = supporter::CodeIn(code);
    if (normal.isEmpty())
        return;
    if (!settings->GetKofiLinked()) {
        emit giftKept(normal, false, QStringLiteral("not_linked"));
        return;
    }
    Shop()->Keep(supporter::OwnerToken(settings), normal, [this, normal](const ShopCodes::Answer &a) {
        if (a.reason == QLatin1String("not_linked")) {
            // Unlinked elsewhere (Remove this computer): so it is here
            settings->SetKofiLinked(false);
            kofi_purchases.clear();
            emit kofiChanged();
        }
        const bool kept = a.ok && a.kept;
        if (kept)
            NoteKept(normal);
        emit giftKept(normal, kept, a.ok ? (kept ? QString() : QStringLiteral("not_here")) : a.reason);
        emit kofiChanged();
    });
}

void QmlSettings::confirmKofi(const QString &number)
{
    QString digits = number;
    digits.remove(QRegularExpression(QStringLiteral("\\s+")));
    if (kofi_busy)
        return;
    if (!QRegularExpression(QStringLiteral("^[0-9]{6}$")).match(digits).hasMatch()) {
        kofi_failed = true;
        kofi_note = tr("The number from the e-mail has 6 digits.");
        emit kofiChanged();
        return;
    }
    kofi_busy = true;
    emit kofiChanged();
    Shop()->LinkConfirm(supporter::OwnerToken(settings), digits, [this](const ShopCodes::Answer &a) {
        kofi_busy = false;
        kofi_failed = !a.ok;
        if (!a.ok) {
            kofi_note = a.reason == QLatin1String("wrong") ? tr("That is not the number from the e-mail (%n more tries).", nullptr, std::max(0, a.left))
                      : a.reason == QLatin1String("tries") || a.reason == QLatin1String("expired") || a.reason == QLatin1String("none")
                          ? tr("This number no longer works. Ask for a new one.")
                          : tr("It could not be linked: %1").arg(a.error);
            if (a.reason != QLatin1String("wrong"))
                kofi_waiting = false;
            emit kofiChanged();
            return;
        }
        kofi_waiting = false;
        settings->SetKofiLinked(true);
        // The gift a number was asked for (Keep it safe) is kept with the address now, as the list says
        const QString keeping = kofi_keeping;
        kofi_keeping.clear();
        if (!keeping.isEmpty()) {
            bool listed = false;
            for (const QVariant &v : a.purchases)
                listed = listed || v.toMap().value(QStringLiteral("ref")).toString() == RefOfCode(keeping);
            if (listed)
                NoteKept(keeping);
            emit giftKept(keeping, listed, listed ? QString() : QStringLiteral("not_here"));
        }
        // What was there before linking is not new: only what is bought from now on gets the banner
        QStringList seen;
        for (const QVariant &v : a.purchases)
            seen << v.toMap().value(QStringLiteral("ref")).toString();
        settings->SetKofiSeen(seen);
        TakePurchases(a.purchases);
        kofi_note = a.purchases.isEmpty() ? tr("Linked. What you buy on Ko-fi with this address shows up here.")
                                          : tr("Linked: %n purchase(s) found.", nullptr, a.purchases.size());
        emit kofiChanged();
    });
}

void QmlSettings::TakePurchases(const QVariantList &list)
{
    kofi_purchases = list;
    kofi_asked_ms = QDateTime::currentMSecsSinceEpoch();
    emit kofiChanged();
}

void QmlSettings::noteGiven(const QString &code, const QString &name)
{
    const QString normal = supporter::CodeIn(code);
    if (normal.isEmpty())
        return;
    QVariantMap given = settings->GetKofiGiven();
    given[QString::fromLatin1(QCryptographicHash::hash(normal.toUtf8(), QCryptographicHash::Sha256).toHex().left(16))] = name.left(80);
    // The newest 300 are enough to tell
    while (given.size() > 300)
        given.erase(given.begin());
    settings->SetKofiGiven(given);
    emit kofiChanged();
}

QVariantList QmlSettings::kofiPurchases() const
{
    const QStringList seen = settings->GetKofiSeen();
    const QVariantMap given = settings->GetKofiGiven();
    QVariantList out;
    for (const QVariant &v : kofi_purchases) {
        QVariantMap p = v.toMap();
        const QString ref = p.value(QStringLiteral("ref")).toString();
        if (given.contains(ref)) {
            p[QStringLiteral("givenTo")] = given.value(ref).toString();
            p[QStringLiteral("given")] = true;
        }
        p[QStringLiteral("isNew")] = !seen.contains(p.value(QStringLiteral("ref")).toString()) && !p.value(QStringLiteral("here")).toBool()
            && !p.value(QStringLiteral("given")).toBool() && p.value(QStringLiteral("used")).toInt() == 0;
        out.append(p);
    }
    return out;
}

int QmlSettings::kofiNew() const
{
    int n = 0;
    for (const QVariant &v : kofiPurchases())
        n += v.toMap().value(QStringLiteral("isNew")).toBool() ? 1 : 0;
    return n;
}

void QmlSettings::seenPurchases()
{
    QStringList seen = settings->GetKofiSeen();
    for (const QVariant &v : kofi_purchases) {
        const QString ref = v.toMap().value(QStringLiteral("ref")).toString();
        if (!seen.contains(ref))
            seen << ref;
    }
    settings->SetKofiSeen(seen.mid(std::max<qsizetype>(0, seen.size() - 500)));
    emit kofiChanged();
}

void QmlSettings::refreshPurchases()
{
    if (!settings->GetKofiLinked() || kofi_busy)
        return;
    kofi_asked_ms = QDateTime::currentMSecsSinceEpoch();
    Shop()->Purchases(supporter::OwnerToken(settings), [this](const ShopCodes::Answer &a) {
        if (a.ok && a.has_purchases)
            TakePurchases(a.purchases);
        else if (a.reason == QLatin1String("not_linked")) {
            // Unlinked elsewhere (Remove this computer): so it is here
            settings->SetKofiLinked(false);
            kofi_purchases.clear();
            emit kofiChanged();
        }
    });
}

void QmlSettings::RefreshPurchasesIfDue()
{
    if (settings->GetKofiLinked() && QDateTime::currentMSecsSinceEpoch() - kofi_asked_ms > 20 * 3600 * 1000LL)
        refreshPurchases();
}

void QmlSettings::usePurchase(const QString &ref)
{
    if (code_busy || move_busy)
        return;
    code_where = QStringLiteral("purchase");
    code_busy = true;
    code_note.clear();
    emit codeChanged();
    Shop()->Use(supporter::OwnerToken(settings), ref, [this, ref](const ShopCodes::Answer &a) {
        code_busy = false;
        if (!a.ok) {
            code_failed = true;
            code_note = a.reason == QLatin1String("full") ? tr("This purchase is in use on as many computers as it may be. Remove one of them from your purchases first.")
                                                          : tr("It could not be used here: %1").arg(a.error);
            emit codeChanged();
            return;
        }
        // Skins to choose are chosen by the purchase's ref: there is no code here
        TakeRedeemed(a.looks, a.member, a.key, false, tr("It's yours here."), QStringLiteral("ref:") + ref, a.skins, a.skin_credits,
            int(a.plates.size() + a.emotes.size() + a.entrances.size()));
        refreshPurchases();
    });
}

void QmlSettings::givePurchase(const QString &ref, bool again)
{
    Shop()->Give(supporter::OwnerToken(settings), ref, again, [this, ref](const ShopCodes::Answer &a) {
        emit purchaseGiven(ref, a.ok ? a.code : QString(), a.ok ? QString() : a.error, a.reason);
        refreshPurchases();
    });
}

void QmlSettings::unlinkKofi()
{
    Shop()->Unlink(supporter::OwnerToken(settings), nullptr);
    settings->SetKofiLinked(false);
    settings->SetKofiSeen(QStringList());
    settings->SetKofiKept(QStringList());
    kofi_purchases.clear();
    kofi_waiting = false;
    kofi_failed = false;
    kofi_note = tr("Unlinked. What you use here stays.");
    emit kofiChanged();
}

void QmlSettings::RenewSupporterKeyIfDue()
{
    RefreshPurchasesIfDue();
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
    // As one wrote it ("Nico"): the link itself is in small letters (supporterRoomLink)
    const QString name = settings->GetSupporterRoomName();
    const QString spelling = settings->GetSupporterRoomSpelling();
    return supporter::ValidSpelling(spelling, name) ? spelling : name;
}

void QmlSettings::setSupporterRoomName(const QString &name)
{
    const QString typed = name.trimmed();
    const QString n = typed.toLower();
    if ((n == settings->GetSupporterRoomName() && typed == supporterRoomName()) || (!n.isEmpty() && !supporter::ValidName(n)))
        return;
    settings->SetSupporterRoomName(n);
    settings->SetSupporterRoomSpelling(supporter::ValidSpelling(typed, n) && typed != n ? typed : QString());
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
        emit supporterRoomChecked(n, false, false, tr("3 to 24 of a–z, A–Z, 0–9 and -, starting and ending with a letter or digit."));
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
    return ShownLink(settings->GetCoPlayLastInvite());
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
    // Only shown and copied (the Host page's invites): "controltogether://…", which apps from 0.9.0 read
    return ShownLink(QString::fromStdString(coplay::EncodeInvite(invite)));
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

int QmlSettings::coplayPrivateJoinPolicy() const
{
    return settings->GetCoPlayPrivateJoinPolicy();
}

void QmlSettings::setCoplayPrivateJoinPolicy(int policy)
{
    if (policy == settings->GetCoPlayPrivateJoinPolicy())
        return;
    settings->SetCoPlayPrivateJoinPolicy(policy);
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

int QmlSettings::coplayRoomsPoll() const
{
    return CoPlayRoomList::Instance()->PollMs();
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
    // Who invites, for the page to say before joining; the console is only known once a session is shared
    return QString::fromStdString(coplay::WebInviteLink(coplay::WebUrlFromText(settings->GetCoPlayWebUrl().toStdString()),
        secret, CoPlayMeet::InviteValue(settings->GetCoPlayMeetServer()),
        coplay::WebStunForLink(settings->GetCoPlayStunServer().toStdString()),
        settings->GetCoPlayName().trimmed().toStdString()));
}

QString QmlSettings::coplayRoomCode() const
{
    // Kept on the list of rooms while a session is shared: none without the list
    if (CoPlayRooms::UrlFromSetting(settings->GetCoPlayRoomsServer()).isEmpty())
        return QString();
    return QString::fromStdString(coplay::friends::FormatFriendCode(coplay::RoomCode(coplayHostSecret())));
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

bool QmlSettings::coplayRenewKeyAfterStrangers()
{
    const QString before = settings->GetCoPlaySecret();
    const bool renewed = settings->RenewCoPlaySecretAfterStrangers();
    // (another one of the app on this computer may have made it new)
    if (settings->GetCoPlaySecret() != before)
        emit coplayChanged();
    return renewed;
}

bool QmlSettings::coplayNewInviteUnsaid() const
{
    return settings->GetCoPlayNewInviteUnsaid();
}

void QmlSettings::coplayNewInviteSaid()
{
    settings->SetCoPlayNewInviteUnsaid(false);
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
    QString file = QFileDialog::getOpenFileName(QApplication::focusWidget(), tr("Choose your picture"),
                                                QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                                                tr("Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"));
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

int QmlSettings::coplayMusicVolume() const
{
    return qBound(0, settings->GetCoPlayMusicVolume(), 100);
}

void QmlSettings::setCoplayMusicVolume(int percent)
{
    settings->SetCoPlayMusicVolume(qBound(0, percent, 100));
    emit coplayChanged();
    emit coplayMusicChanged();
}

bool QmlSettings::coplayEmoteSounds() const
{
    return settings->GetCoPlayEmoteSounds();
}

void QmlSettings::setCoplayEmoteSounds(bool on)
{
    if (on == settings->GetCoPlayEmoteSounds())
        return;
    settings->SetCoPlayEmoteSounds(on);
    emit coplayChanged();
}

bool QmlSettings::coplayPressSounds() const
{
    return settings->GetCoPlayPressSounds();
}

void QmlSettings::setCoplayPressSounds(bool on)
{
    if (on == settings->GetCoPlayPressSounds())
        return;
    settings->SetCoPlayPressSounds(on);
    emit coplayChanged();
}

int QmlSettings::coplayPressVolume() const
{
    return settings->GetCoPlayPressVolume();
}

void QmlSettings::setCoplayPressVolume(int volume)
{
    volume = std::clamp(volume, 0, 100);
    if (volume == settings->GetCoPlayPressVolume())
        return;
    settings->SetCoPlayPressVolume(volume);
    emit coplayChanged();
}

bool QmlSettings::coplayEmoteCombo() const
{
    return settings->GetCoPlayEmoteCombo();
}

void QmlSettings::setCoplayEmoteCombo(bool on)
{
    if (on == settings->GetCoPlayEmoteCombo())
        return;
    settings->SetCoPlayEmoteCombo(on);
    emit coplayChanged();
}

QString QmlSettings::coplayEmotePack() const
{
    return settings->GetCoPlayEmotePack();
}

void QmlSettings::setCoplayEmotePack(const QString &pack)
{
    if (pack == settings->GetCoPlayEmotePack() || pack.isEmpty() || pack.size() > 32)
        return;
    settings->SetCoPlayEmotePack(pack);
    emit coplayChanged();
}

bool QmlSettings::coplayMusicMuted() const
{
    return settings->GetCoPlayMusicMuted();
}

void QmlSettings::setCoplayMusicMuted(bool on)
{
    settings->SetCoPlayMusicMuted(on);
    emit coplayChanged();
    emit coplayMusicChanged();
}

bool QmlSettings::coplayMusicDuck() const
{
    return settings->GetCoPlayMusicDuck();
}

void QmlSettings::setCoplayMusicDuck(bool on)
{
    settings->SetCoPlayMusicDuck(on);
    emit coplayChanged();
    emit coplayMusicChanged();
}

bool QmlSettings::coplayGuestsSwitchModes() const
{
    return settings->GetCoPlayGuestsSwitchModes();
}

void QmlSettings::setCoplayGuestsSwitchModes(bool on)
{
    settings->SetCoPlayGuestsSwitchModes(on);
    emit coplayChanged();
}

bool QmlSettings::coplayMusicInStreams() const
{
    return settings->GetCoPlayMusicInStreams();
}

void QmlSettings::setCoplayMusicInStreams(bool on)
{
    settings->SetCoPlayMusicInStreams(on);
    emit coplayChanged();
    emit coplayMusicChanged();
}

bool QmlSettings::coplayGuestsControlMusic() const
{
    return settings->GetCoPlayGuestsControlMusic();
}

void QmlSettings::setCoplayGuestsControlMusic(bool on)
{
    settings->SetCoPlayGuestsControlMusic(on);
    emit coplayChanged();
    // A session that runs tells the room at once
    emit coplayMusicChanged();
}

bool QmlSettings::coplayGuestsPlayMusic() const
{
    return settings->GetCoPlayGuestsPlayMusic();
}

void QmlSettings::setCoplayGuestsPlayMusic(bool on)
{
    settings->SetCoPlayGuestsPlayMusic(on);
    emit coplayChanged();
    emit coplayMusicChanged();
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
