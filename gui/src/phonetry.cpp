// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "phonetry.h"

#include "coplaymeet.h"
#include "coplayupnp.h"
#include "livescenes.h"
#include "settings.h"

#include <coplay/relay.h>
#include <coplay/tryroom.h>
#include <coplay/web.h>

#include <QClipboard>
#include <QGuiApplication>

PhoneTry::PhoneTry(QObject *parent) : QObject(parent)
{
	// The router closes the ports again also when the app ends with the box open
	connect(qApp, &QCoreApplication::aboutToQuit, this, &PhoneTry::stop);
}

PhoneTry::~PhoneTry() = default;

void PhoneTry::SetSettings(Settings *now)
{
	stop();
	settings = now;
	connect(settings, &QObject::destroyed, this, [this, now] {
		if(settings == now)
			settings = nullptr;
	});
	emit changed();
}

/** The relay a session would use, or one that is not Valid(). */
static coplay::RelayLink RelayOf(const Settings *settings, bool *project)
{
	coplay::RelayLink link;
	const QString text = settings->GetCoPlayRelayLink(project);
	if(text.isEmpty() || !coplay::DecodeRelayLink(text.toStdString(), link, nullptr))
		return coplay::RelayLink();
	return link;
}

bool PhoneTry::possible() const
{
	bool project = false;
	return settings && settings->GetCoPlayWebGuests() && CoPlayMeet::Allowed(settings->GetCoPlayMeetServer())
		&& (coplay::WebGuestsSupported() || RelayOf(settings, &project).Valid());
}

QString PhoneTry::link() const
{
	return link_text;
}

void PhoneTry::start()
{
	if(room || !settings)
		return;
	problem_text.clear();
	link_text.clear();
	qr_rows.clear();
	coplay::TryConfig config;
	config.name = settings->GetCoPlayName().trimmed().toStdString();
	config.meet = CoPlayMeet::ForHost(settings->GetCoPlayMeetServer(), settings->GetCoPlayStunServer());
	config.link_meet = CoPlayMeet::InviteValue(settings->GetCoPlayMeetServer());
	config.link_stun = coplay::WebStunForLink(settings->GetCoPlayStunServer().toStdString());
	config.page_url = coplay::WebUrlFromText(settings->GetCoPlayWebUrl().toStdString());
	const int port = settings->GetCoPlayPort();
	config.port = static_cast<uint16_t>(port > 0 && port < 65536 ? port : coplay::kDefaultPort);
	const int web = settings->GetCoPlayWebPort();
	config.web_port = static_cast<uint16_t>(web > 0 && web < 65536 ? web : config.port < 65535 ? config.port + 1 : 0);
	bool project = false;
	config.relay = RelayOf(settings, &project);
	config.relay_fallback = project;

	const quint64 mine = ++generation;
	auto news = [this, mine] {
		QMetaObject::invokeMethod(this, [this, mine] {
			if(mine == generation)
				Refresh();
		}, Qt::QueuedConnection);
	};
	auto next = std::make_unique<coplay::TryRoom>(config, news);
	std::string error;
	if(!next->Start(&error))
	{
		problem_text = QString::fromStdString(error);
		emit changed();
		return;
	}
	room = std::move(next);
	// As a session does; with a relay this computer needs no open port
	if(settings->GetCoPlayUpnp() && !config.relay.Valid())
	{
		ports = std::make_unique<CoPlayPortMapping>(news);
		std::vector<uint16_t> wanted{ room->Port() };
		if(room->WebPort())
			wanted.push_back(room->WebPort());
		ports->Open(wanted);
	}
	Refresh();
}

void PhoneTry::stop()
{
	++generation;
	if(!room && problem_text.isEmpty())
		return;
	ports.reset();
	room.reset();
	link_text.clear();
	qr_rows.clear();
	card_map.clear();
	problem_text.clear();
	emit changed();
}

void PhoneTry::copyLink()
{
	if(!link_text.isEmpty())
		QGuiApplication::clipboard()->setText(link_text);
}

void PhoneTry::Refresh()
{
	if(!room)
		return;
	const coplay::TryState state = room->State();
	const QString link = QString::fromStdString(state.link);
	if(link != link_text)
	{
		link_text = link;
		qr_rows = link.isEmpty() ? QVariantList() : LiveScenes::QrRows(link);
	}
	coplay::ReachFacts facts;
	facts.port = room->Port();
	facts.web_port = room->WebPort();
	facts.supporter = settings && !settings->GetSupporterKey().isEmpty();
	if(ports)
	{
		const CoPlayPortMapping::Status s = ports->GetStatus();
		facts.no_public_address = s.problem == CoPlayPortMapping::Problem::NoPublicAddress;
		facts.router_did_not = s.state == CoPlayPortMapping::State::Done && !facts.no_public_address
			&& (s.problem == CoPlayPortMapping::Problem::NoRouter || std::any_of(s.ports.begin(), s.ports.end(), [](const CoPlayPortMapping::PortResult &p) {
				return p.outcome == CoPlayPortMapping::Outcome::Refused || p.outcome == CoPlayPortMapping::Outcome::Taken;
			}));
	}
	const coplay::TryCard card = coplay::TryCardFor(state, facts);
	QVariantList steps, checks;
	for(const coplay::HelpStep &s : card.steps)
		steps.append(QVariantMap{ { QStringLiteral("title"), QString::fromStdString(s.title) }, { QStringLiteral("text"), QString::fromStdString(s.text) } });
	for(const auto &c : card.checks)
		checks.append(QVariantMap{ { QStringLiteral("text"), QString::fromStdString(c.first) }, { QStringLiteral("done"), c.second } });
	card_map = QVariantMap{
		{ QStringLiteral("kind"), QString::fromStdString(card.kind) },
		{ QStringLiteral("title"), QString::fromStdString(card.title) },
		{ QStringLiteral("text"), QString::fromStdString(card.text) },
		{ QStringLiteral("steps"), steps },
		{ QStringLiteral("checks"), checks },
	};
	emit changed();
}
