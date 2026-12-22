// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_CHATVOICE_H
#define CHIAKI_CHATVOICE_H

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>

/**
 * The voice that reads the viewers' chat out loud (Settings › Chat): this computer's own, macOS' say, Windows' speech
 * interface, espeak-ng on Linux. Its words are made into sound here instead of being played by the system, so that the
 * live stream gets them too. What is read, and in what order, chat.js decides (ReadAloud). Main thread.
 */
class ChatVoice : public QObject
{
	Q_OBJECT

	public:
		struct Speech
		{
			/** 16 bit stereo. */
			std::vector<int16_t> pcm;
			int rate = 0;
		};
		/** Makes a text into sound, however long that takes (it has a thread of its own); `cancel`: give up. */
		using Maker = std::function<bool(const QString &text, const std::atomic<bool> &cancel, Speech *out, QString *problem)>;
		/** The next text, empty for none. */
		using Next = std::function<QString()>;
		/** What it says, in pieces of about 40 ms at the pace it is heard: 16 bit stereo. */
		using Sink = std::function<void(const int16_t *pcm, size_t frames, int rate)>;

		ChatVoice(Next next, Sink sink, QObject *parent = nullptr);
		~ChatVoice() override;

		/** There may be something to read. */
		void Look();
		/** Leaves off in the middle of a word, and goes on with the next text. */
		void Skip();
		/** It is saying something, or about to. */
		bool Busy() const { return making || !speech.pcm.empty(); }
		/** Why it cannot speak here; empty when it can, or has not tried. */
		QString problem() const { return last_problem; }
		/** For tests: another one than the computer's. */
		void SetMaker(Maker maker) { this->maker = std::move(maker); }

		/** The computer's own voice (a Maker). */
		static bool System(const QString &text, const std::atomic<bool> &cancel, Speech *out, QString *problem);
		/** A WAV file's sound, 16 bit with one or two channels; false when it is something else. */
		static bool ReadWav(const QByteArray &file, Speech *out);

	signals:
		void problemChanged();

	private:
		void Made(bool good, const Speech &made, const QString &problem);
		void Feed();

		Next next;
		Sink sink;
		Maker maker;
		/** What the thread's work happens on. */
		QObject *worker;
		QThread thread;
		std::atomic<bool> cancel{ false };
		bool making = false;
		Speech speech;
		size_t fed = 0;
		QElapsedTimer since;
		QTimer feed_timer;
		QTimer pause;
		QString last_problem;
};

#endif // CHIAKI_CHATVOICE_H
