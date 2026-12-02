// This is part of MediaTok Desktop.
#include "ayu/features/mediatok/mediatok_features.h"

#include "apiwrap.h"
#include "api/api_sending.h"
#include "ayu/ayu_settings.h"
#include "ayu/features/mediatok/mediatok_fonts.h"
#include "ayu/features/mediatok/mediatok_langs.h"
#include "ayu/features/mediatok/mediatok_process.h"
#include "ayu/features/mediatok/mediatok_voicemod.h"
#include "ayu/features/mediatok/mediatok_waves.h"
#include "ayu/features/mediatok/mediatok_win_build.h"
#include "ayu/utils/telegram_helpers.h"
#include "base/call_delayed.h"
#include "base/random.h"
#include "base/unixtime.h"
#include "base/weak_ptr.h"
#include "core/application.h"
#include "core/file_utilities.h"
#include "data/data_changes.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_emoji_statuses.h"
#include "data/data_file_origin.h"
#include "data/data_folder.h"
#include "data/data_histories.h"
#include "data/data_media_types.h"
#include "data/data_peer.h"
#include "data/data_photo.h"
#include "data/data_photo_media.h"
#include "data/data_search_controller.h"
#include "data/data_session.h"
#include "data/data_types.h"
#include "data/data_user.h"
#include "data/data_web_page.h"
#include "data/stickers/data_custom_emoji.h"
#include "data/stickers/data_stickers.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_main_list.h"
#include "dialogs/dialogs_row.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "history/view/history_view_element.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "media/media_video_frames.h"
#include "storage/localimageloader.h"
#include "storage/storage_media_prepare.h"
#include "styles/style_boxes.h"
#include "styles/style_info.h"
#include "styles/style_layers.h"
#include "styles/style_passcode_box.h"
#include "styles/style_settings.h"
#include "ui/boxes/confirm_box.h"
#include "ui/chat/attach/attach_prepare.h"
#include "ui/image/image.h"
#include "ui/image/image_location_factory.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "ui/text/text_utilities.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_adaptive.h"
#include "window/window_session_controller.h"

#include <QtCore/QBuffer>
#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QSet>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QFont>
#include <QtGui/QGuiApplication>
#include <QtGui/QImageReader>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QHostInfo>
#include <QtNetwork/QHttpMultiPart>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace MediaTok {
namespace {

QNetworkAccessManager &NetworkManager() {
	static QPointer<QNetworkAccessManager> nam;
	if (!nam) {
		nam = new QNetworkAccessManager(QCoreApplication::instance());
	}
	return *nam;
}

QString FindToolExecutable(const QString &name) {
	const auto appDirExe = QCoreApplication::applicationDirPath() + u"/"_q + name;
	if (QFileInfo::exists(appDirExe)) {
		return QFileInfo(appDirExe).absoluteFilePath();
	}
	const auto tdataExe = cWorkingDir() + u"tdata/"_q + name;
	if (QFileInfo::exists(tdataExe)) {
		return QFileInfo(tdataExe).absoluteFilePath();
	}
	return QString();
}

void CleanupOldVideoTempDirs() {
	const auto baseDirPath = cWorkingDir() + u"tdata/MediaTok_Videos"_q;
	QDir baseDir(baseDirPath);
	if (!baseDir.exists()) {
		return;
	}
	const auto now = QDateTime::currentDateTimeUtc();
	const auto entries = baseDir.entryInfoList(
		QDir::Dirs | QDir::NoDotAndDotDot);
	for (const auto &entry : entries) {
		if (entry.lastModified().toUTC().secsTo(now) > 12 * 3600) {
			QDir(entry.absoluteFilePath()).removeRecursively();
		}
	}
}

void DownloadBinaryTool(
		const QString &url,
		const QString &fileName,
		qint64 minBytes,
		int timeoutMs,
		Fn<void(QString exePath, QString error)> done) {
	const auto targetPath = QFileInfo(
		cWorkingDir() + u"tdata/"_q + fileName).absoluteFilePath();
	const auto tmpPath = targetPath + u".tmp"_q;
	QDir().mkpath(QFileInfo(targetPath).absolutePath());

	QNetworkRequest req((QUrl(url)));
	req.setAttribute(
		QNetworkRequest::RedirectPolicyAttribute,
		QNetworkRequest::NoLessSafeRedirectPolicy);
	req.setHeader(
		QNetworkRequest::UserAgentHeader,
		u"MediaTokDesktop/1.0"_q);

	QPointer<QNetworkReply> reply = NetworkManager().get(req);
	auto timer = new QTimer(reply);
	timer->setSingleShot(true);
	timer->setInterval(timeoutMs);
	QObject::connect(timer, &QTimer::timeout, reply, [=] {
		if (reply) {
			reply->abort();
		}
	});
	timer->start();

	QObject::connect(reply, &QNetworkReply::finished, [=] {
		if (!reply) {
			done(QString(), u"Загрузка %1 отменена"_q.arg(fileName));
			return;
		}
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			done(QString(), reply->errorString());
			return;
		}
		const auto bytes = reply->readAll();
		if (bytes.size() < minBytes) {
			done(QString(), u"Некорректный файл %1"_q.arg(fileName));
			return;
		}
		QFile::remove(tmpPath);
		QFile f(tmpPath);
		if (!f.open(QIODevice::WriteOnly)) {
			done(QString(), u"Не удалось сохранить %1"_q.arg(fileName));
			return;
		}
		f.write(bytes);
		f.close();
		QFile::remove(targetPath);
		if (!QFile::rename(tmpPath, targetPath)) {
			QFile::remove(tmpPath);
			done(QString(), u"Не удалось переименовать %1"_q.arg(fileName));
			return;
		}
		done(targetPath, QString());
	});
}

void EnsureVideoTools(
		not_null<Window::SessionController*> controller,
		bool needYtDlp,
		bool needFfmpeg,
		Fn<void(QString ytDlpExe, QString ffmpegExe, QString error)> done) {
	struct State {
		QString ytDlp;
		QString ffmpeg;
		QString error;
		int pending = 0;
	};
	auto state = std::make_shared<State>();
	state->ytDlp = FindToolExecutable(u"yt-dlp.exe"_q);
	state->ffmpeg = FindToolExecutable(u"ffmpeg.exe"_q);

	const bool dlYt = needYtDlp && state->ytDlp.isEmpty();
	const bool dlFf = needFfmpeg && state->ffmpeg.isEmpty();
	if (!dlYt && !dlFf) {
		done(state->ytDlp, state->ffmpeg, QString());
		return;
	}

	if (dlYt && dlFf) {
		controller->showToast(u"MediaTok: скачиваю yt-dlp.exe и ffmpeg.exe (один раз)..."_q);
	} else if (dlYt) {
		controller->showToast(u"MediaTok: скачиваю yt-dlp.exe (один раз)..."_q);
	} else {
		controller->showToast(u"MediaTok: скачиваю ffmpeg.exe (~79 МБ, один раз)..."_q);
	}

	state->pending = (dlYt ? 1 : 0) + (dlFf ? 1 : 0);
	const auto finishOne = [=] {
		if (--state->pending == 0) {
			done(state->ytDlp, state->ffmpeg, state->error);
		}
	};

	if (dlYt) {
		DownloadBinaryTool(
			u"https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe"_q,
			u"yt-dlp.exe"_q,
			1024 * 1024,
			120000,
			[=](QString path, QString err) {
				if (path.isEmpty() && state->error.isEmpty()) {
					state->error = err;
				}
				state->ytDlp = path;
				finishOne();
			});
	}
	if (dlFf) {
		DownloadBinaryTool(
			u"https://github.com/eugeneware/ffmpeg-static/releases/latest/download/ffmpeg-win32-x64"_q,
			u"ffmpeg.exe"_q,
			10 * 1024 * 1024,
			240000,
			[=](QString path, QString err) {
				if (path.isEmpty() && state->error.isEmpty()) {
					state->error = err;
				}
				state->ffmpeg = path;
				finishOne();
			});
	}
}

enum class MediaOutputMode {
	Video,
	Circle,
	AudioMp3,
	VoiceOgg,
	GifAnimation,
};

struct MediaDownloadOptions {
	QString url;
	QString ytdlpSection;
	std::optional<double> startSec;
	std::optional<double> endSec;
	double speed = 1.0;
};

[[nodiscard]] std::optional<double> ParseTimestampSeconds(const QString &raw) {
	const auto parts = raw.trimmed().split(':');
	if (parts.isEmpty() || parts.size() > 3) {
		return std::nullopt;
	}
	double total = 0.0;
	for (const auto &p : parts) {
		bool ok = false;
		const double val = p.toDouble(&ok);
		if (!ok || val < 0.0) {
			return std::nullopt;
		}
		total = total * 60.0 + val;
	}
	return total;
}

[[nodiscard]] MediaDownloadOptions ParseMediaDownloadOptions(const QString &raw) {
	MediaDownloadOptions opts;
	static const QRegularExpression kSpeedRe(
		uR"(^(\d+(?:[.,]\d+)?)[xх]$)"_q,
		QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression kRangeRe(
		uR"(^((?:\d{1,2}:)?\d{1,2}(?::\d{2})?)-((?:\d{1,2}:)?\d{1,2}(?::\d{2})?)$)"_q);

	const auto tokens = raw.trimmed().split(
		QRegularExpression(u"\\s+"_q),
		Qt::SkipEmptyParts);
	for (const auto &tok : tokens) {
		if (tok.startsWith(u"http://"_q, Qt::CaseInsensitive)
			|| tok.startsWith(u"https://"_q, Qt::CaseInsensitive)) {
			opts.url = tok;
			continue;
		}
		if (const auto sm = kSpeedRe.match(tok); sm.hasMatch()) {
			auto valStr = sm.captured(1);
			valStr.replace(',', '.');
			bool ok = false;
			const double s = valStr.toDouble(&ok);
			if (ok && s >= 0.5 && s <= 3.0) {
				opts.speed = s;
			}
			continue;
		}
		if (const auto rm = kRangeRe.match(tok); rm.hasMatch()) {
			const auto s1 = ParseTimestampSeconds(rm.captured(1));
			const auto s2 = ParseTimestampSeconds(rm.captured(2));
			if (s1 && s2 && *s2 > *s1) {
				opts.startSec = *s1;
				opts.endSec = *s2;
				opts.ytdlpSection = u"*%1-%2"_q.arg(rm.captured(1), rm.captured(2));
			}
		}
	}
	return opts;
}

[[nodiscard]] QString BuildAtempoFilterChain(double speed) {
	QStringList parts;
	double rem = std::clamp(speed, 0.5, 3.0);
	while (rem > 2.0 + 1e-4) {
		parts << u"atempo=2.0"_q;
		rem /= 2.0;
	}
	while (rem < 0.5 - 1e-4) {
		parts << u"atempo=0.5"_q;
		rem /= 0.5;
	}
	parts << u"atempo=%1"_q.arg(rem, 0, 'f', 3);
	return parts.join(',');
}

[[nodiscard]] VoiceWaveform ComputeVoiceWaveformAndMs(
		const QByteArray &pcmBytes,
		int &outDurationMs) {
	const int totalSamples = int(pcmBytes.size() / 2);
	outDurationMs = std::clamp(
		int((int64(totalSamples) * 1000) / 48000),
		1000,
		3600000);
	VoiceWaveform wf;
	if (totalSamples <= 0) {
		return wf;
	}
	const auto *samples = reinterpret_cast<const int16_t*>(pcmBytes.constData());
	const int bars = std::min(100, std::max(16, totalSamples / 480));
	wf.reserve(bars);
	for (int i = 0; i < bars; ++i) {
		const int start = int((int64(i) * totalSamples) / bars);
		const int end = std::max(
			start + 1,
			int((int64(i + 1) * totalSamples) / bars));
		int peak = 0;
		for (int s = start; s < end && s < totalSamples; ++s) {
			const int v = std::abs(int(samples[s]));
			if (v > peak) {
				peak = v;
			}
		}
		wf.push_back(static_cast<signed char>(
			std::clamp((peak * 31) / 24000, 1, 31)));
	}
	return wf;
}

void ConvertLocalFileAndSend(
		not_null<Window::SessionController*> controller,
		not_null<History*> history,
		const Api::SendAction &baseAction,
		const QString &sourcePath,
		const QString &cleanupDir,
		MediaOutputMode mode,
		const MediaDownloadOptions &opts,
		bool applyTimeRange = false) {
	const auto weak = base::make_weak(controller);
	const auto weakSession = base::make_weak(&history->session());
	const auto peerId = history->peer->id;

	EnsureVideoTools(controller, false, true, [=](
			QString,
			QString ffmpegExe,
			QString error) {
		const auto strong = weak.get();
		if (!weakSession.get()) {
			if (!cleanupDir.isEmpty()) {
				QDir(cleanupDir).removeRecursively();
			}
			return;
		}
		if (ffmpegExe.isEmpty()) {
			if (!cleanupDir.isEmpty()) {
				QDir(cleanupDir).removeRecursively();
			}
			if (strong) {
				strong->showToast(u"MediaTok ffmpeg: %1"_q.arg(error));
			}
			return;
		}
		if (strong) {
			const auto statusMsg = [&] {
				switch (mode) {
				case MediaOutputMode::Circle: return u"MediaTok: делаю кружок..."_q;
				case MediaOutputMode::AudioMp3: return u"MediaTok: извлекаю MP3..."_q;
				case MediaOutputMode::VoiceOgg: return u"MediaTok: готовлю голосовое..."_q;
				case MediaOutputMode::GifAnimation: return u"MediaTok: конвертирую в GIF..."_q;
				default: return u"MediaTok: обрабатываю видео..."_q;
				}
			}();
			strong->showToast(statusMsg);
		}

		CleanupOldVideoTempDirs();
		const auto workDir = QFileInfo(
			cWorkingDir()
			+ u"tdata/MediaTok_Videos/conv_%1_%2"_q
				.arg(QDateTime::currentMSecsSinceEpoch())
				.arg(base::RandomValue<uint32>())
		).absoluteFilePath();
		QDir().mkpath(workDir);

		const bool hasSpeed = (std::abs(opts.speed - 1.0) > 0.02);
		const int voicemodPreset = AyuSettings::getInstance().voicemodPreset();
		const auto savedReplyTo = baseAction.replyTo;
		const auto savedOptions = baseAction.options;

		crl::async([=] {
			auto appendTrimArgs = [&](QStringList &args) {
				if (applyTimeRange && opts.startSec && opts.endSec) {
					args << u"-ss"_q << QString::number(*opts.startSec, 'f', 2)
						<< u"-to"_q << QString::number(*opts.endSec, 'f', 2);
				}
			};
			const auto makeSafeSendAction = [&](not_null<Main::Session*> sess) {
				auto act = Api::SendAction(sess->data().history(peerId));
				act.replyTo = savedReplyTo;
				act.options = savedOptions;
				act.clearDraft = false;
				act.generateLocal = true;
				return act;
			};

			if (mode == MediaOutputMode::AudioMp3) {
				const auto outMp3 = workDir + u"/audio.mp3"_q;
				QStringList args;
				args << u"-y"_q;
				appendTrimArgs(args);
				args << u"-i"_q << sourcePath << u"-vn"_q;
				if (hasSpeed) {
					args << u"-af"_q << BuildAtempoFilterChain(opts.speed);
				}
				args << u"-c:a"_q << u"libmp3lame"_q << u"-q:a"_q << u"2"_q << outMp3;

				int code = -1;
				const bool ok = RunHiddenProcess(ffmpegExe, args, workDir, 180000, &code);
				const bool valid = ok && QFileInfo(outMp3).size() > 0;
				if (!cleanupDir.isEmpty()) {
					QDir(cleanupDir).removeRecursively();
				}
				crl::on_main(weakSession, [=] {
					const auto session = weakSession.get();
					if (!session || !valid) {
						QDir(workDir).removeRecursively();
						if (!valid) {
							if (const auto s = weak.get()) {
								s->showToast(u"MediaTok: не удалось извлечь MP3"_q);
							}
						}
						return;
					}
					const auto premium = session->user()->isPremium();
					auto list = Storage::PrepareMediaList(
						QStringList{ outMp3 },
						st::sendMediaPreviewSize,
						premium);
					if (list.error != Ui::PreparedList::Error::None || list.files.empty()) {
						QDir(workDir).removeRecursively();
						if (const auto s = weak.get()) {
							s->showToast(u"MediaTok: не удалось подготовить MP3"_q);
						}
						return;
					}
					const auto sendAction = makeSafeSendAction(session);
					session->api().sendFiles(
						std::move(list),
						SendMediaType::File,
						nullptr,
						sendAction);
				});
				return;
			}

			if (mode == MediaOutputMode::VoiceOgg) {
				const auto pcmPath = workDir + u"/clip.pcm"_q;
				const auto oggPath = workDir + u"/voice.ogg"_q;
				QStringList pcmArgs;
				pcmArgs << u"-y"_q;
				appendTrimArgs(pcmArgs);
				pcmArgs << u"-i"_q << sourcePath << u"-t"_q << u"300"_q << u"-vn"_q;
				if (hasSpeed) {
					pcmArgs << u"-af"_q << BuildAtempoFilterChain(opts.speed);
				}
				pcmArgs << u"-ac"_q << u"1"_q
					<< u"-ar"_q << u"48000"_q
					<< u"-f"_q << u"s16le"_q
					<< pcmPath;

				int code = -1;
				const bool pcmOk = RunHiddenProcess(ffmpegExe, pcmArgs, workDir, 180000, &code);
				QByteArray pcmBytes;
				if (pcmOk) {
					QFile f(pcmPath);
					if (f.open(QIODevice::ReadOnly)) {
						pcmBytes = f.readAll();
						f.close();
					}
				}
				int durationMs = 0;
				VoiceWaveform wf;
				QByteArray oggBytes;
				if (pcmBytes.size() >= 2) {
					const int totalSamples = int(pcmBytes.size() / 2);
					if (voicemodPreset != 0) {
						Voicemod::State vmState;
						Voicemod::ProcessSamples(
							reinterpret_cast<short*>(pcmBytes.data()),
							totalSamples,
							48000,
							vmState);
						QFile fw(pcmPath);
						if (fw.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
							fw.write(pcmBytes);
							fw.close();
						}
					}
					wf = ComputeVoiceWaveformAndMs(pcmBytes, durationMs);
					QStringList oggArgs;
					oggArgs << u"-y"_q
						<< u"-f"_q << u"s16le"_q
						<< u"-ar"_q << u"48000"_q
						<< u"-ac"_q << u"1"_q
						<< u"-i"_q << pcmPath
						<< u"-c:a"_q << u"libopus"_q
						<< u"-b:a"_q << u"64k"_q
						<< u"-vbr"_q << u"on"_q
						<< u"-application"_q << u"voip"_q
						<< oggPath;
					if (RunHiddenProcess(ffmpegExe, oggArgs, workDir, 120000, &code)) {
						QFile fo(oggPath);
						if (fo.open(QIODevice::ReadOnly) && fo.size() > 0 && fo.size() <= 50 * 1024 * 1024) {
							oggBytes = fo.readAll();
						}
					}
				}
				QDir(workDir).removeRecursively();
				if (!cleanupDir.isEmpty()) {
					QDir(cleanupDir).removeRecursively();
				}
				crl::on_main(weakSession, [=] {
					const auto session = weakSession.get();
					if (!session) {
						return;
					}
					if (oggBytes.isEmpty()) {
						if (const auto s = weak.get()) {
							s->showToast(u"MediaTok: не удалось сконвертировать в голосовое"_q);
						}
						return;
					}
					const auto sendAction = makeSafeSendAction(session);
					session->api().sendVoiceMessage(
						oggBytes,
						wf,
						durationMs,
						false,
						sendAction);
				});
				return;
			}

			if (mode == MediaOutputMode::GifAnimation) {
				const auto outGif = workDir + u"/anim.mp4"_q;
				const auto vf = hasSpeed
					? u"setpts=PTS/%1,scale='min(640,iw)':-2:flags=lanczos"_q.arg(opts.speed, 0, 'f', 3)
					: u"scale='min(640,iw)':-2:flags=lanczos"_q;
				QStringList args;
				args << u"-y"_q;
				appendTrimArgs(args);
				args << u"-i"_q << sourcePath
					<< u"-t"_q << u"30"_q
					<< u"-an"_q
					<< u"-vf"_q << vf
					<< u"-c:v"_q << u"libx264"_q
					<< u"-preset"_q << u"veryfast"_q
					<< u"-crf"_q << u"24"_q
					<< u"-pix_fmt"_q << u"yuv420p"_q
					<< u"-movflags"_q << u"+faststart"_q
					<< outGif;
				int code = -1;
				const bool ok = RunHiddenProcess(ffmpegExe, args, workDir, 180000, &code);
				const bool valid = ok && QFileInfo(outGif).size() > 0 && QFileInfo(outGif).size() <= 50 * 1024 * 1024;
				if (!cleanupDir.isEmpty()) {
					QDir(cleanupDir).removeRecursively();
				}
				crl::on_main(weakSession, [=] {
					const auto session = weakSession.get();
					if (!session || !valid) {
						QDir(workDir).removeRecursively();
						if (!valid) {
							if (const auto s = weak.get()) {
								s->showToast(u"MediaTok: не удалось сделать GIF"_q);
							}
						}
						return;
					}
					const auto premium = session->user()->isPremium();
					auto list = Storage::PrepareMediaList(
						QStringList{ outGif },
						st::sendMediaPreviewSize,
						premium);
					if (list.error != Ui::PreparedList::Error::None || list.files.empty()) {
						QDir(workDir).removeRecursively();
						if (const auto s = weak.get()) {
							s->showToast(u"MediaTok: не удалось подготовить GIF"_q);
						}
						return;
					}
					if (list.files.front().information) {
						if (auto video = std::get_if<Ui::PreparedFileInformation::Video>(
								&list.files.front().information->media)) {
							video->modifications.gif = true;
						}
					}
					const auto sendAction = makeSafeSendAction(session);
					session->api().sendFiles(
						std::move(list),
						SendMediaType::Photo,
						nullptr,
						sendAction);
				});
				return;
			}

			if (mode == MediaOutputMode::Video) {
				const auto outVideo = workDir + u"/video_proc.mp4"_q;
				const auto vf = u"setpts=PTS/%1"_q.arg(opts.speed, 0, 'f', 3);
				QStringList args;
				args << u"-y"_q;
				appendTrimArgs(args);
				args << u"-i"_q << sourcePath
					<< u"-vf"_q << vf
					<< u"-af"_q << BuildAtempoFilterChain(opts.speed)
					<< u"-c:v"_q << u"libx264"_q
					<< u"-preset"_q << u"veryfast"_q
					<< u"-crf"_q << u"23"_q
					<< u"-pix_fmt"_q << u"yuv420p"_q
					<< u"-c:a"_q << u"aac"_q
					<< u"-b:a"_q << u"128k"_q
					<< u"-movflags"_q << u"+faststart"_q
					<< outVideo;
				int code = -1;
				const bool ok = RunHiddenProcess(ffmpegExe, args, workDir, 240000, &code);
				const bool valid = ok && QFileInfo(outVideo).size() > 0;
				if (!cleanupDir.isEmpty()) {
					QDir(cleanupDir).removeRecursively();
				}
				crl::on_main(weakSession, [=] {
					const auto session = weakSession.get();
					if (!session || !valid) {
						QDir(workDir).removeRecursively();
						if (!valid) {
							if (const auto s = weak.get()) {
								s->showToast(u"MediaTok: ошибка обработки видео"_q);
							}
						}
						return;
					}
					const auto premium = session->user()->isPremium();
					auto list = Storage::PrepareMediaList(
						QStringList{ outVideo },
						st::sendMediaPreviewSize,
						premium);
					if (list.error != Ui::PreparedList::Error::None || list.files.empty()) {
						QDir(workDir).removeRecursively();
						return;
					}
					const auto sendAction = makeSafeSendAction(session);
					session->api().sendFiles(
						std::move(list),
						SendMediaType::Photo,
						nullptr,
						sendAction);
				});
				return;
			}

			// MediaOutputMode::Circle
			const auto outPath = workDir + u"/circle.mp4"_q;
			const auto baseVf = u"crop='min(iw,ih)':'min(iw,ih)',scale=384:384:flags=lanczos,setsar=1"_q;
			const auto vf = hasSpeed
				? u"setpts=PTS/%1,%2"_q.arg(opts.speed, 0, 'f', 3).arg(baseVf)
				: baseVf;
			QStringList args;
			args << u"-y"_q;
			appendTrimArgs(args);
			args << u"-i"_q << sourcePath
				<< u"-t"_q << u"60"_q
				<< u"-vf"_q << vf;
			if (hasSpeed) {
				args << u"-af"_q << BuildAtempoFilterChain(opts.speed);
			}
			args << u"-c:v"_q << u"libx264"_q
				<< u"-profile:v"_q << u"baseline"_q
				<< u"-level"_q << u"3.1"_q
				<< u"-preset"_q << u"veryfast"_q
				<< u"-crf"_q << u"23"_q
				<< u"-pix_fmt"_q << u"yuv420p"_q
				<< u"-c:a"_q << u"aac"_q
				<< u"-b:a"_q << u"96k"_q
				<< u"-ac"_q << u"1"_q
				<< u"-ar"_q << u"48000"_q
				<< u"-movflags"_q << u"+faststart"_q
				<< outPath;

			int code = -1;
			const bool ok = RunHiddenProcess(ffmpegExe, args, workDir, 180000, &code);
			QByteArray mp4Bytes;
			if (ok) {
				QFile f(outPath);
				if (f.open(QIODevice::ReadOnly)) {
					if (f.size() > 0 && f.size() <= 50 * 1024 * 1024) {
						mp4Bytes = f.readAll();
					}
					f.close();
				}
			}
			QDir(workDir).removeRecursively();
			if (!cleanupDir.isEmpty()) {
				QDir(cleanupDir).removeRecursively();
			}

			crl::on_main(weakSession, [=] {
				const auto session = weakSession.get();
				if (!session) {
					return;
				}
				if (mp4Bytes.isEmpty()) {
					if (const auto s = weak.get()) {
						s->showToast(u"MediaTok: не удалось сконвертировать видео в кружок"_q);
					}
					return;
				}
				const auto sendAction = makeSafeSendAction(session);
				session->api().sendVoiceMessage(
					mp4Bytes,
					{},
					0,
					true,
					sendAction);
			});
		});
	});
}

void RunYtDlpDownload(
		not_null<Window::SessionController*> controller,
		not_null<History*> history,
		const Api::SendAction &baseAction,
		const QString &ytDlpExe,
		const QString &ffmpegExe,
		const MediaDownloadOptions &opts,
		MediaOutputMode mode,
		std::optional<Api::MessageToSend> fallbackMessage) {
	const auto weak = base::make_weak(controller);
	const auto weakSession = base::make_weak(&history->session());
	const auto peerId = history->peer->id;
	const auto savedReplyTo = baseAction.replyTo;
	const auto savedOptions = baseAction.options;

	CleanupOldVideoTempDirs();
	const auto jobDir = QFileInfo(
		cWorkingDir()
		+ u"tdata/MediaTok_Videos/dl_%1_%2"_q
			.arg(QDateTime::currentMSecsSinceEpoch())
			.arg(base::RandomValue<uint32>())
	).absoluteFilePath();
	QDir().mkpath(jobDir);

	const auto fallbackHolder = std::make_shared<std::optional<Api::MessageToSend>>(
		std::move(fallbackMessage));

	const auto showErrorOrFallback = [=](const QString &err) {
		const auto session = weakSession.get();
		if (!session) {
			fallbackHolder->reset();
			return;
		}
		if (fallbackHolder->has_value()) {
			auto msg = std::move(**fallbackHolder);
			fallbackHolder->reset();
			msg.action.history = session->data().history(peerId);
			msg.action.generateLocal = true;
			session->api().sendMessage(std::move(msg));
			return;
		}
		if (const auto strong = weak.get()) {
			strong->showToast(u"MediaTok: %1"_q.arg(err));
		}
	};

	const bool hasSection = !opts.ytdlpSection.isEmpty();
	const bool hasSpeed = (std::abs(opts.speed - 1.0) > 0.02);

	crl::async([=] {
		QStringList args;
		args << u"--no-playlist"_q
			<< u"--no-warnings"_q
			<< u"--socket-timeout"_q << u"15"_q
			<< u"--max-filesize"_q << u"1950M"_q;

		if (!ffmpegExe.isEmpty()) {
			args << u"--ffmpeg-location"_q << ffmpegExe;
			if (hasSection) {
				args << u"--download-sections"_q << opts.ytdlpSection
					<< u"--force-keyframes-at-cuts"_q;
			}
		}

		if (mode == MediaOutputMode::AudioMp3 && !hasSpeed) {
			args << u"-x"_q << u"--audio-format"_q << u"mp3"_q << u"--audio-quality"_q << u"0"_q
				<< u"-o"_q << u"audio.%(ext)s"_q << opts.url;
		} else if (mode == MediaOutputMode::AudioMp3 || mode == MediaOutputMode::VoiceOgg) {
			args << u"-f"_q << u"ba/b"_q << u"-o"_q << u"media.%(ext)s"_q << opts.url;
		} else {
			if (!ffmpegExe.isEmpty()) {
				args << u"-f"_q << u"bv*[vcodec^=avc1][filesize<1900M]+ba[ext=m4a]/b[ext=mp4]/b"_q
					<< u"--merge-output-format"_q << u"mp4"_q;
			} else {
				args << u"-f"_q << u"best[ext=mp4][vcodec!=none][acodec!=none]/best[ext=mp4]/best"_q;
			}
			args << u"-o"_q << u"video.%(ext)s"_q << opts.url;
		}

		int code = -1;
		const bool ok = RunHiddenProcess(ytDlpExe, args, jobDir, 180000, &code);

		QString downloadedPath;
		QDir outDir(jobDir);
		const auto files = outDir.entryInfoList(
			QDir::Files | QDir::NoDotAndDotDot,
			QDir::Size | QDir::Reversed);
		for (const auto &fi : files) {
			const auto name = fi.fileName().toLower();
			if (!name.endsWith(u".part"_q)
				&& !name.endsWith(u".ytdl"_q)
				&& fi.size() > 0) {
				downloadedPath = fi.absoluteFilePath();
				break;
			}
		}

		crl::on_main(weakSession, [=] {
			const auto session = weakSession.get();
			if (!session) {
				QDir(jobDir).removeRecursively();
				return;
			}
			if (!ok || downloadedPath.isEmpty()) {
				QDir(jobDir).removeRecursively();
				showErrorOrFallback(u"не удалось скачать медиа по ссылке"_q);
				return;
			}
			const auto safeHistory = session->data().history(peerId);
			auto safeBaseAction = Api::SendAction(safeHistory);
			safeBaseAction.replyTo = savedReplyTo;
			safeBaseAction.options = savedOptions;
			safeBaseAction.clearDraft = false;
			safeBaseAction.generateLocal = true;

			const bool needFfmpegStep = (mode == MediaOutputMode::Circle)
				|| (mode == MediaOutputMode::VoiceOgg)
				|| (mode == MediaOutputMode::GifAnimation)
				|| (mode == MediaOutputMode::AudioMp3 && hasSpeed)
				|| (mode == MediaOutputMode::Video && hasSpeed);

			if (needFfmpegStep) {
				if (const auto s = weak.get()) {
					ConvertLocalFileAndSend(
						s,
						safeHistory,
						safeBaseAction,
						downloadedPath,
						jobDir,
						mode,
						opts,
						false);
				} else {
					QDir(jobDir).removeRecursively();
				}
				return;
			}

			const auto premium = session->user()->isPremium();
			auto list = Storage::PrepareMediaList(
				QStringList{ downloadedPath },
				st::sendMediaPreviewSize,
				premium);
			if (list.error != Ui::PreparedList::Error::None
				|| list.files.empty()) {
				QDir(jobDir).removeRecursively();
				showErrorOrFallback(
					u"не удалось подготовить скачанный файл"_q);
				return;
			}
			session->api().sendFiles(
				std::move(list),
				(mode == MediaOutputMode::AudioMp3)
					? SendMediaType::File
					: SendMediaType::Photo,
				nullptr,
				safeBaseAction);
		});
	});
}

void DownloadMediaFromUrl(
		not_null<Window::SessionController*> controller,
		not_null<History*> history,
		const Api::SendAction &baseAction,
		const MediaDownloadOptions &opts,
		MediaOutputMode mode,
		std::optional<Api::MessageToSend> fallbackMessage) {
	const auto weak = base::make_weak(controller);
	const auto weakSession = base::make_weak(&history->session());
	const auto peerId = history->peer->id;
	const auto fallbackHolder = std::make_shared<std::optional<Api::MessageToSend>>(
		std::move(fallbackMessage));
	const bool needFfmpeg = (mode != MediaOutputMode::Video)
		|| !opts.ytdlpSection.isEmpty()
		|| (std::abs(opts.speed - 1.0) > 0.02);

	EnsureVideoTools(controller, true, needFfmpeg, [=](
			QString ytDlpExe,
			QString ffmpegExe,
			QString error) {
		const auto strong = weak.get();
		const auto session = weakSession.get();
		if (!session) {
			fallbackHolder->reset();
			return;
		}
		if (ytDlpExe.isEmpty() || (needFfmpeg && ffmpegExe.isEmpty())) {
			if (fallbackHolder->has_value()) {
				auto msg = std::move(**fallbackHolder);
				fallbackHolder->reset();
				msg.action.history = session->data().history(peerId);
				msg.action.generateLocal = true;
				session->api().sendMessage(std::move(msg));
			} else if (strong) {
				strong->showToast(u"MediaTok: %1"_q.arg(error));
			}
			return;
		}
		if (strong) {
			const auto toast = [&] {
				switch (mode) {
				case MediaOutputMode::Circle: return u"MediaTok: скачиваю видео для кружка..."_q;
				case MediaOutputMode::AudioMp3: return u"MediaTok: скачиваю аудио (MP3)..."_q;
				case MediaOutputMode::VoiceOgg: return u"MediaTok: скачиваю для голосового..."_q;
				case MediaOutputMode::GifAnimation: return u"MediaTok: скачиваю видео для GIF..."_q;
				default:
					return fallbackHolder->has_value()
						? u"MediaTok: загружаю видео по ссылке..."_q
						: u"MediaTok: скачиваю видео..."_q;
				}
			}();
			strong->showToast(toast);
			auto nextFallback = std::move(*fallbackHolder);
			fallbackHolder->reset();
			RunYtDlpDownload(
				strong,
				history,
				baseAction,
				ytDlpExe,
				ffmpegExe,
				opts,
				mode,
				std::move(nextFallback));
		}
	});
}

void WithLocalDocumentMediaPath(
		not_null<Window::SessionController*> controller,
		not_null<HistoryItem*> item,
		Fn<void(QString path, QString cleanupDir)> ready) {
	const auto media = item->media();
	const auto doc = media ? media->document() : nullptr;
	if (!doc) {
		controller->showToast(u"MediaTok: у сообщения нет медиафайла"_q);
		return;
	}
	const auto path = doc->filepath(true);
	if (!path.isEmpty() && QFileInfo::exists(path)) {
		ready(path, QString());
		return;
	}
	if (const auto view = doc->createMediaView()) {
		const auto bytes = view->bytes();
		if (!bytes.isEmpty()) {
			const auto tempDir = QFileInfo(
				cWorkingDir()
				+ u"tdata/MediaTok_Videos/src_%1_%2"_q
					.arg(QDateTime::currentMSecsSinceEpoch())
					.arg(base::RandomValue<uint32>())
			).absoluteFilePath();
			QDir().mkpath(tempDir);
			const auto ext = doc->isVoiceMessage()
				? u".ogg"_q
				: (doc->isAudioFile() || doc->isSong())
					? u".mp3"_q
					: u".mp4"_q;
			const auto tmpPath = tempDir + u"/source"_q + ext;
			QFile f(tmpPath);
			if (f.open(QIODevice::WriteOnly)) {
				f.write(bytes);
				f.close();
				ready(tmpPath, tempDir);
				return;
			}
			QDir(tempDir).removeRecursively();
		}
	}
	controller->showToast(u"MediaTok: сначала загрузи/прослушай медиа в чате"_q);
}

QByteArray ExtractPhotoJpeg(HistoryItem *item) {
	if (!item) {
		return {};
	}
	const auto media = item->media();
	if (!media) {
		return {};
	}
	const auto photo = media->photo();
	if (!photo || photo->isNull()) {
		return {};
	}
	const auto view = photo->createMediaView();
	view->wanted(Data::PhotoSize::Large, item->fullId());
	auto bytes = view->imageBytes(Data::PhotoSize::Large);
	if (!bytes.isEmpty()) {
		return bytes;
	}
	const auto img = view->image(Data::PhotoSize::Large)
		? view->image(Data::PhotoSize::Large)
		: view->image(Data::PhotoSize::Thumbnail);
	if (img && !img->original().isNull()) {
		QBuffer buf(&bytes);
		buf.open(QIODevice::WriteOnly);
		img->original().save(&buf, "JPEG", 85);
	}
	return bytes;
}

struct GeminiMediaBlob {
	QByteArray bytes;
	QString mimeType;
};

[[nodiscard]] GeminiMediaBlob ExtractItemMediaForGemini(
		HistoryItem *item,
		qint64 maxBytes = 16 * 1024 * 1024) {
	if (!item) {
		return {};
	}
	if (auto photoBytes = ExtractPhotoJpeg(item); !photoBytes.isEmpty()) {
		if (photoBytes.size() <= maxBytes) {
			return { std::move(photoBytes), u"image/jpeg"_q };
		}
	}
	const auto media = item->media();
	const auto doc = media ? media->document() : nullptr;
	if (!doc || doc->size <= 0 || doc->size > maxBytes) {
		return {};
	}
	QString mime;
	if (doc->isVoiceMessage()) {
		mime = u"audio/ogg"_q;
	} else if (doc->isVideoMessage() || doc->isVideoFile()) {
		mime = u"video/mp4"_q;
	} else if (doc->isAudioFile() || doc->isSong()) {
		const auto docMime = doc->mimeString().trimmed();
		mime = docMime.isEmpty() ? u"audio/mpeg"_q : docMime;
	} else {
		return {};
	}
	QByteArray bytes;
	const auto path = doc->filepath(true);
	if (!path.isEmpty() && QFileInfo::exists(path)) {
		QFile f(path);
		if (f.open(QIODevice::ReadOnly)) {
			bytes = f.readAll();
		}
	} else if (const auto view = doc->createMediaView()) {
		bytes = view->bytes();
	}
	if (bytes.isEmpty() || bytes.size() > maxBytes) {
		return {};
	}
	return { std::move(bytes), mime };
}

[[nodiscard]] QString CollectReplyChainText(
		not_null<History*> history,
		FullMsgId replyId) {
	QStringList chain;
	auto curId = replyId;
	for (int depth = 0; depth < 5 && curId; ++depth) {
		const auto cur = history->owner().message(curId);
		if (!cur) {
			break;
		}
		auto txt = cur->originalText().text.trimmed();
		if (txt.isEmpty()) {
			if (const auto m = cur->media()) {
				if (m->photo()) txt = u"[Фото]"_q;
				else if (const auto d = m->document()) {
					if (d->isVoiceMessage()) txt = u"[Голосовое]"_q;
					else if (d->isVideoMessage()) txt = u"[Кружок]"_q;
					else if (d->isVideoFile()) txt = u"[Видео]"_q;
				}
			}
		}
		if (!txt.isEmpty()) {
			if (txt.size() > 800) {
				txt = txt.left(800) + u"..."_q;
			}
			const auto sender = cur->from()->name().trimmed();
			chain.push_back(u"[%1]: %2"_q.arg(
				sender.isEmpty() ? u"User"_q : sender,
				txt));
		}
		curId = cur->replyToFullId();
	}
	std::reverse(chain.begin(), chain.end());
	return chain.join(u"\n"_q);
}

[[nodiscard]] QString CollectRecentChatText(
		not_null<History*> history,
		int limit) {
	QStringList lines;
	lines.reserve(limit);
	for (const auto &blockPtr : ranges::views::reverse(history->blocks)) {
		for (const auto &viewPtr : ranges::views::reverse(blockPtr->messages)) {
			const auto item = viewPtr->data();
			if (!item->isRegular() || item->isService() || item->isLocal()) {
				continue;
			}
			auto body = item->originalText().text.trimmed();
			if (body.isEmpty()) {
				if (const auto m = item->media()) {
					if (m->photo()) body = u"[Фото]"_q;
					else if (const auto d = m->document()) {
						if (d->isVoiceMessage()) body = u"[Голосовое]"_q;
						else if (d->isVideoMessage()) body = u"[Кружок]"_q;
					}
				}
			}
			if (body.isEmpty()) {
				continue;
			}
			if (body.size() > 450) {
				body = body.left(450) + u"..."_q;
			}
			const auto sender = item->from()->name().trimmed();
			lines.push_back(u"%1: %2"_q.arg(
				sender.isEmpty() ? u"User"_q : sender,
				body));
			if (int(lines.size()) >= limit) {
				break;
			}
		}
		if (int(lines.size()) >= limit) {
			break;
		}
	}
	std::reverse(lines.begin(), lines.end());
	return lines.join(u"\n"_q);
}

std::vector<QString> SplitMessageChunks(const QString &text, int maxLen = 4000) {
	std::vector<QString> chunks;
	int pos = 0;
	const int len = text.size();
	while (pos < len) {
		if (len - pos <= maxLen) {
			chunks.push_back(text.mid(pos));
			break;
		}
		int splitAt = text.lastIndexOf('\n', pos + maxLen);
		if (splitAt <= pos + maxLen / 2) {
			splitAt = text.lastIndexOf(' ', pos + maxLen);
		}
		if (splitAt <= pos) {
			splitAt = pos + maxLen;
		}
		const auto chunk = text.mid(pos, splitAt - pos).trimmed();
		if (!chunk.isEmpty()) {
			chunks.push_back(chunk);
		}
		pos = splitAt;
		while (pos < len && (text[pos] == '\n' || text[pos] == ' ')) {
			++pos;
		}
	}
	return chunks;
}

void SendGeminiTextReply(
		not_null<Window::SessionController*> controller,
		not_null<History*> history,
		const Api::SendAction &savedAction,
		const QString &prompt,
		bool isPrivate,
		const QByteArray &mediaBytes = {},
		const QString &mimeType = u"image/jpeg"_q) {
	const auto weak = base::make_weak(controller);
	const auto weakSession = base::make_weak(&history->session());
	const auto peerId = history->peer->id;
	const auto savedReplyTo = savedAction.replyTo;
	const auto savedOptions = savedAction.options;
	controller->showToast(
		u"Gemini (%1) думает..."_q.arg(AyuSettings::getInstance().geminiModel()));
	AskGemini(&history->session(), prompt, [=](QString answer, QString error) {
		const auto strong = weak.get();
		const auto session = weakSession.get();
		if (!error.isEmpty()) {
			if (strong) {
				strong->showToast(u"Gemini: %1"_q.arg(error));
			}
			return;
		}
		if (isPrivate) {
			if (strong) {
				strong->show(Ui::MakeInformBox(answer));
			}
			return;
		}
		if (!session) {
			return;
		}
		const auto safeHistory = session->data().history(peerId);
		const auto chunks = SplitMessageChunks(answer, 4000);
		for (int i = 0; i < int(chunks.size()); ++i) {
			auto act = Api::SendAction(safeHistory);
			act.options = savedOptions;
			if (i == 0) {
				act.replyTo = savedReplyTo;
			}
			act.clearDraft = false;
			act.generateLocal = true;
			auto outMsg = Api::MessageToSend(act);
			outMsg.textWithTags = { chunks[i], {} };
			if (i == 0) {
				session->api().sendMessage(std::move(outMsg));
			} else {
				const auto delayedMsg = std::make_shared<Api::MessageToSend>(
					std::move(outMsg));
				base::call_delayed(
					crl::time(i * 350),
					session,
					[=] {
						if (const auto s = weakSession.get()) {
							delayedMsg->action.history = s->data().history(peerId);
							s->api().sendMessage(std::move(*delayedMsg));
						}
					});
			}
		}
	}, mediaBytes, mimeType);
}

bool IsStandaloneHttpUrl(const QString &text) {
	if (text.isEmpty() || text.contains(QRegularExpression(u"\\s"_q))) {
		return false;
	}
	if (!text.startsWith(u"http://"_q, Qt::CaseInsensitive)
		&& !text.startsWith(u"https://"_q, Qt::CaseInsensitive)) {
		return false;
	}
	const QUrl url(text);
	if (!url.isValid() || url.host().isEmpty()) {
		return false;
	}
	const auto host = url.host().toLower();
	if (host == u"t.me"_q
		|| host.endsWith(u".t.me"_q)
		|| host == u"telegram.me"_q
		|| host == u"telegram.dog"_q) {
		return false;
	}
	return true;
}

std::optional<int> ParseVoicemodArg(const QString &arg) {
	const auto k = arg.trimmed().toLower();
	if (k == u"0"_q || k == u"off"_q || k == u"выкл"_q || k == u"normal"_q) {
		return 0;
	} else if (k == u"1"_q || k == u"deep"_q || k == u"demon"_q || k == u"бас"_q || k == u"демон"_q) {
		return 1;
	} else if (k == u"2"_q || k == u"helium"_q || k == u"high"_q || k == u"гелий"_q) {
		return 2;
	} else if (k == u"3"_q || k == u"robot"_q || k == u"робот"_q) {
		return 3;
	} else if (k == u"4"_q || k == u"radio"_q || k == u"megaphone"_q || k == u"рация"_q || k == u"мегафон"_q) {
		return 4;
	} else if (k == u"5"_q || k == u"echo"_q || k == u"эхо"_q) {
		return 5;
	} else if (k == u"6"_q || k == u"anon"_q || k == u"whisper"_q || k == u"аноним"_q || k == u"шёпот"_q || k == u"шепот"_q) {
		return 6;
	} else if (k == u"7"_q || k == u"bass"_q || k == u"studio"_q || k == u"студия"_q) {
		return 7;
	}
	return std::nullopt;
}

} // namespace

QString VoicemodPresetName(int preset) {
	switch (preset) {
	case 1: return u"Демон (Глубокий бас)"_q;
	case 2: return u"Гелий (Высокий голос)"_q;
	case 3: return u"Робот"_q;
	case 4: return u"Рация / Мегафон"_q;
	case 5: return u"Эхо"_q;
	case 6: return u"Аноним (Шёпот)"_q;
	case 7: return u"Студийный бас"_q;
	default: return u"Выкл (Обычный)"_q;
	}
}

void AskGemini(
		not_null<Main::Session*> session,
		const QString &prompt,
		Fn<void(QString answer, QString error)> callback,
		const QByteArray &mediaBytes,
		const QString &mimeType) {
	const auto &settings = AyuSettings::getInstance();
	const auto apiKey = settings.geminiApiKey().trimmed();
	if (apiKey.isEmpty()) {
		callback(
			QString(),
			u"Не указан Gemini API Key! Задайте его в Настройки -> MediaTok."_q);
		return;
	}
	auto model = settings.geminiModel().trimmed();
	if (model.startsWith(u"models/"_q, Qt::CaseInsensitive)) {
		model = model.mid(7);
	}
	if (model.isEmpty() || model.compare(u"gemini-4-hydrogen"_q, Qt::CaseInsensitive) == 0) {
		model = u"gemini-2.5-flash"_q;
	}

	const auto endpoint = u"https://generativelanguage.googleapis.com/v1beta/models/%1:generateContent"_q
		.arg(QString::fromLatin1(QUrl::toPercentEncoding(model, "-._")));

	QJsonArray parts;
	if (!mediaBytes.isEmpty()) {
		QJsonObject inlineData;
		inlineData.insert(
			u"mime_type"_q,
			mimeType.trimmed().isEmpty() ? u"image/jpeg"_q : mimeType);
		inlineData.insert(u"data"_q, QString::fromLatin1(mediaBytes.toBase64()));
		QJsonObject mediaPart;
		mediaPart.insert(u"inline_data"_q, inlineData);
		parts.append(mediaPart);
	}
	QJsonObject textPart;
	textPart.insert(u"text"_q, prompt);
	parts.append(textPart);

	QJsonObject content;
	content.insert(u"parts"_q, parts);
	QJsonArray contents;
	contents.append(content);
	QJsonObject root;
	root.insert(u"contents"_q, contents);

	const auto systemPrompt = settings.geminiSystemPrompt().trimmed();
	if (!systemPrompt.isEmpty()) {
		QJsonObject sysPart;
		sysPart.insert(u"text"_q, systemPrompt);
		QJsonArray sysParts;
		sysParts.append(sysPart);
		QJsonObject sysObj;
		sysObj.insert(u"parts"_q, sysParts);
		root.insert(u"system_instruction"_q, sysObj);
	}

	const auto body = QJsonDocument(root).toJson(QJsonDocument::Compact);

	QNetworkRequest req{ QUrl(endpoint) };
	req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	req.setRawHeader("x-goog-api-key", apiKey.toUtf8());

	QPointer<QNetworkReply> reply = NetworkManager().post(req, body);
	auto timer = new QTimer(reply);
	timer->setSingleShot(true);
	timer->setInterval(60000);
	QObject::connect(timer, &QTimer::timeout, reply, [=] {
		if (reply) {
			reply->abort();
		}
	});
	timer->start();

	QObject::connect(reply, &QNetworkReply::finished, [=] {
		if (!reply) {
			callback(QString(), u"Запрос к Gemini прерван"_q);
			return;
		}
		reply->deleteLater();
		const auto raw = reply->readAll();
		const auto doc = QJsonDocument::fromJson(raw);
		if (doc.isObject()) {
			const auto obj = doc.object();
			if (obj.contains(u"error"_q)) {
				const auto errMsg = obj.value(u"error"_q).toObject().value(u"message"_q).toString();
				callback(QString(), errMsg.isEmpty() ? u"Ошибка Gemini API"_q : errMsg);
				return;
			}
			const auto candidates = obj.value(u"candidates"_q).toArray();
			if (!candidates.isEmpty()) {
				const auto cParts = candidates.at(0).toObject()
					.value(u"content"_q).toObject()
					.value(u"parts"_q).toArray();
				QStringList outParts;
				for (const auto &p : cParts) {
					const auto txt = p.toObject().value(u"text"_q).toString();
					if (!txt.isEmpty()) {
						outParts.push_back(txt);
					}
				}
				const auto finalStr = outParts.join(u"\n"_q).trimmed();
				if (!finalStr.isEmpty()) {
					callback(finalStr, QString());
					return;
				}
			}
		}
		if (reply->error() != QNetworkReply::NoError) {
			callback(QString(), reply->errorString());
			return;
		}
		callback(QString(), u"Пустой ответ от Gemini"_q);
	});
}

void TestGeminiApi(not_null<Window::SessionController*> controller) {
	const auto weak = base::make_weak(controller);
	const auto session = &controller->session();
	auto model = AyuSettings::getInstance().geminiModel().trimmed();
	if (model.isEmpty() || model.compare(u"gemini-4-hydrogen"_q, Qt::CaseInsensitive) == 0) {
		model = u"gemini-2.5-flash"_q;
	}
	controller->showToast(u"Gemini (%1): проверяю ключ..."_q.arg(model));
	AskGemini(session, u"Ответь ровно одним словом: OK"_q, [=](QString answer, QString error) {
		const auto strong = weak.get();
		if (!strong) {
			return;
		}
		if (!error.isEmpty()) {
			strong->showToast(u"Gemini ошибка: %1"_q.arg(error));
			return;
		}
		strong->showToast(u"Gemini (%1) работает: %2"_q.arg(model, answer.left(80)));
	});
}

void FetchGeminiModels(
		not_null<Window::SessionController*> controller,
		Fn<void(std::vector<QString> models, QString error)> callback) {
	const auto apiKey = AyuSettings::getInstance().geminiApiKey().trimmed();
	if (apiKey.isEmpty()) {
		callback({}, u"Сначала введите Gemini API Key!"_q);
		return;
	}
	const auto weak = base::make_weak(controller);
	const auto endpoint = u"https://generativelanguage.googleapis.com/v1beta/models?pageSize=200"_q;

	QNetworkRequest req{ QUrl(endpoint) };
	req.setRawHeader("x-goog-api-key", apiKey.toUtf8());
	QPointer<QNetworkReply> reply = NetworkManager().get(req);
	auto timer = new QTimer(reply);
	timer->setSingleShot(true);
	timer->setInterval(20000);
	QObject::connect(timer, &QTimer::timeout, reply, [=] {
		if (reply) {
			reply->abort();
		}
	});
	timer->start();

	QObject::connect(reply, &QNetworkReply::finished, [=] {
		if (!weak.get()) {
			if (reply) {
				reply->deleteLater();
			}
			return;
		}
		if (!reply) {
			callback({}, u"Запрос списка моделей прерван"_q);
			return;
		}
		reply->deleteLater();
		const auto raw = reply->readAll();
		const auto doc = QJsonDocument::fromJson(raw);
		if (doc.isObject()) {
			const auto obj = doc.object();
			if (obj.contains(u"error"_q)) {
				const auto errMsg = obj.value(u"error"_q).toObject().value(u"message"_q).toString();
				callback({}, errMsg.isEmpty() ? u"Ошибка Gemini API"_q : errMsg);
				return;
			}
			std::vector<QString> result;
			const auto arr = obj.value(u"models"_q).toArray();
			for (const auto &entry : arr) {
				const auto m = entry.toObject();
				const auto methods = m.value(u"supportedGenerationMethods"_q).toArray();
				bool supportsGenerate = false;
				for (const auto &method : methods) {
					if (method.toString() == u"generateContent"_q) {
						supportsGenerate = true;
						break;
					}
				}
				if (!supportsGenerate) {
					continue;
				}
				auto name = m.value(u"name"_q).toString().trimmed();
				if (name.startsWith(u"models/"_q, Qt::CaseInsensitive)) {
					name = name.mid(7);
				}
				if (name.isEmpty() || !name.startsWith(u"gemini"_q, Qt::CaseInsensitive)) {
					continue;
				}
				result.push_back(name);
			}
			if (result.empty()) {
				callback({}, u"API не вернул доступных Gemini-моделей"_q);
				return;
			}
			std::sort(result.begin(), result.end(), [](const QString &a, const QString &b) {
				return a > b;
			});
			callback(std::move(result), QString());
			return;
		}
		if (reply->error() != QNetworkReply::NoError) {
			callback({}, reply->errorString());
			return;
		}
		callback({}, u"Пустой ответ от Gemini API"_q);
	});
}

void AskGeminiAboutItem(
		not_null<Window::SessionController*> controller,
		not_null<HistoryItem*> item) {
	const auto weak = base::make_weak(controller);
	const auto session = &controller->session();
	const auto text = item->originalText().text.trimmed();
	const auto media = ExtractItemMediaForGemini(item);
	if (text.isEmpty() && media.bytes.isEmpty()) {
		controller->showToast(u"MediaTok: в этом сообщении нет текста или загруженного медиа"_q);
		return;
	}
	QString prompt;
	if (!media.bytes.isEmpty() && !text.isEmpty()) {
		if (media.mimeType.startsWith(u"audio/"_q) || media.mimeType.startsWith(u"video/"_q)) {
			prompt = u"Проанализируй аудио/видео и подпись к нему:\n\"%1\"\n\nДай понятный ответ или тезисы."_q.arg(text);
		} else {
			prompt = u"Проанализируй изображение и текст:\n\"%1\"\n\nДай понятный ответ или перевод."_q.arg(text);
		}
	} else if (!media.bytes.isEmpty()) {
		if (media.mimeType.startsWith(u"audio/"_q) || media.mimeType.startsWith(u"video/"_q)) {
			prompt = u"Расшифруй речь и кратко перескажи суть этого аудио/видеосообщения."_q;
		} else {
			prompt = u"Что на этом изображении? Опиши кратко и по сути (и переведи текст на нём, если он есть)."_q;
		}
	} else {
		prompt = u"Объясни или переведи это сообщение понятно и по сути:\n\n%1"_q.arg(text);
	}
	controller->showToast(
		u"Gemini (%1) анализирует..."_q.arg(AyuSettings::getInstance().geminiModel()));
	AskGemini(session, prompt, [=](QString answer, QString error) {
		const auto strong = weak.get();
		if (!strong) {
			return;
		}
		if (!error.isEmpty()) {
			strong->showToast(u"Gemini: %1"_q.arg(error));
			return;
		}
		strong->show(Ui::MakeInformBox(answer));
	}, media.bytes, media.mimeType);
}

bool CanTranscribeMedia(HistoryItem *item) {
	if (!item || !item->isRegular() || item->isLocal()) {
		return false;
	}
	const auto media = item->media();
	const auto doc = media ? media->document() : nullptr;
	return doc && (doc->isVoiceMessage() || doc->isVideoMessage());
}

void TranscribeMediaWithGemini(
		not_null<Window::SessionController*> controller,
		not_null<HistoryItem*> item) {
	if (!CanTranscribeMedia(item)) {
		return;
	}
	const auto media = ExtractItemMediaForGemini(item, 18 * 1024 * 1024);
	if (media.bytes.isEmpty()) {
		controller->showToast(
			u"MediaTok: сначала нажми play / загрузи голосовое или кружок (до 18 МБ)"_q);
		return;
	}
	const auto weak = base::make_weak(controller);
	const auto session = &controller->session();
	controller->showToast(
		u"Gemini (%1) расшифровывает..."_q.arg(AyuSettings::getInstance().geminiModel()));
	const auto prompt = u"Сделай точную дословную расшифровку речи из этого аудио/видеосообщения (на языке оригинала). Если сообщение длиннее пары фраз, в конце добавь короткое резюме в 1-2 пунктах."_q;
	AskGemini(session, prompt, [=](QString answer, QString error) {
		const auto strong = weak.get();
		if (!strong) {
			return;
		}
		if (!error.isEmpty()) {
			strong->showToast(u"Gemini: %1"_q.arg(error));
			return;
		}
		strong->show(Ui::MakeInformBox(answer));
	}, media.bytes, media.mimeType);
}

void ShowHelpBox(not_null<Window::SessionController*> controller) {
	controller->show(Ui::MakeInformBox(
		u"Команды MediaTok:\n\n"
		"ИИ (Gemini):\n"
		"• .ai <запрос> / .ai! <запрос> — спросить Gemini (в чат / скрытно), видит цепочку реплаев + фото/ГС/кружки\n"
		"• .tldr [N] / .tldr! [N] — выжимка последних N (по умолч. 60) сообщений чата\n"
		"• .tr <язык> <текст> / .tr! — AI-перевод (можно реплаем без текста)\n"
		"• .fix <текст> / .fix! — исправить ошибки и опечатки\n"
		"• .tone <стиль> <текст> / .tone! — переписать в нужном стиле (деловой, краткий, дерзкий...)\n"
		"• ПКМ на ГС или кружке -> «Расшифровать (AI)» — бесплатная расшифровка речи\n\n"
		"Медиа (поддерживают таймкод 0:45-1:15 и скорость 1.5x):\n"
		"• .circle <ссылка> — скачать видео и отправить КРУЖКОМ (или реплаем на видео/GIF)\n"
		"• .gif <ссылка> — сделать зацикленную GIF (или реплаем / ПКМ на видео)\n"
		"• .voice <ссылка> — отправить как голосовое (с активным Voicemod, или реплаем)\n"
		"• .mp3 <ссылка> — скачать аудио-треком MP3 (или реплаем из видео/кружка)\n"
		"• .dl <ссылка> / .raw <текст> — скачать видео / отправить текст без скачивания\n\n"
		"Приватность и очистка:\n"
		"• .delme [N | 30m | 2h | 7d] — удалить свои сообщения в чате (все, N последних или за период)\n"
		"• .delmeall — удалить все свои сообщения во всех чатах\n"
		"• .autodel <30s | 5m | 2h | off | status> — авто-удаление ВАШИХ новых сообщений у всех\n"
		"• .wipe / .wipe all / .unwipe — тихий снос входящих в ЛС у обоих\n"
		"• .vm <off|deep|helium|robot|radio|echo|anon|bass> — пресет Voicemod\n"
		"• .vis / .visuser / .visname / .visbio / .visphone / .visbadge / .visclear — визуал профиля + 4K ава (себе и любому!)\n"
		"• .font [стиль|off|list] — студия шрифтов (80+ клиента, редактор .ttf и 32 стиля чата)\n"
		"• .f <стиль> <текст> — отправить сообщение в выбранном стиле (видят все)\n"
		"• .color <neon|gold|fire|#HEX> <текст> — цветной прозрачный текст-стикер твоим шрифтом\n"
		"• .lang [edit] — каталог 66 языков ТГ + фулл-редактор ВСЕХ 8669 фраз клиента\n"
		"• .cmd — категоризированная палитра команд MediaTok\n"
		"• .upscale / .4k — бесплатный облачный Real-ESRGAN AI-апскейлер + iLoveIMG / Bigjpg\n"
		"• .afk [on <текст> | off] — фоновый автоответчик в ЛС (работает при закрытом чате)\n"
		"• .waves — хаб инструментов Waves 19–25 (Steam OpenID, TON, ELA, OTC, Макросы)\n\n"
		"Юзербот и безопасность (Wave 26):\n"
		"• .typewriter <текст> — плавная живая допечатка сообщения с курсором\n"
		"• .livemirror — авто-зеркалирование канала-донора с обходом noforwards и заменой @тегов\n"
		"• .hidetag @user <текст> — невидимый пинг участника через U+2060\n"
		"• .purge [N] — пакетный снос от процитированного сообщения до низа (или последних N)\n"
		"• .e <текст> / .editlast <текст> — мгновенная правка последнего своего сообщения\n"
		"• .cleanaccs — сканер и очистка удалённых аккаунтов («собачек») с галочками\n"
		"• .vip / .readpush / .phantom — VIP-маркер собеседника, алерт прочтения ЛС и лог фантомного набора\n"
		"• .adminlog / .lockdown / .killbio / .giveaways — вечный архив модераторов, защита 777000, блокировка паролем и розыгрыши\n\n"
		"Pro, Финансы, Скриншоты, Local AI и Webtoon (Wave 27):\n"
		"• .wallets / .gram / .send / .cryptobot / .xrocket — Визуал + Рил кошельки Gram, CryptoBot @send и xRocket (1:1 чеки via @bot + TonAPI / Pay API)\n"
		"• .pro / .godmode / .activate — MediaTok Pro, триал 72ч, выпуск и активация ключей MTPRO1 / mt-gift-pro://\n"
		"• .finance / .p2p / .stars [N] / .xray — финансы, курсы TON/USDT, пересчёт Stars Fragment vs магазин и рентген платного поста\n"
		"• .networth / .wishlist / .avatardate — оценка портфеля (NFT + +888 + @user), копилка в TON и дата аватарок до секунды + DC\n"
		"• .cropscreen / .blurpii / .smartdraft — авто-обрезка рамок скриншота, замазывание карт/реквизитов и деловые шаблоны\n"
		"• .localai [tldr | запрос] / .localai! — локальный Ollama (127.0.0.1:11434) без облака\n"
		"• .mindmap [тема] / .webtoon / .oled — генератор PNG+Markdown схем Mind-Map, непрерывная лента картинок и OLED-настройки\n"
		"• В профиле (кнопка ⋮) -> «MediaTok: Визуал и 4K ава» / «MediaTok Waves 26–27 & Pro»"_q));
}

bool HasYtDlpTool() {
	return !FindToolExecutable(u"yt-dlp.exe"_q).isEmpty();
}

bool HasFfmpegTool() {
	return !FindToolExecutable(u"ffmpeg.exe"_q).isEmpty();
}

void DownloadVideoTools(
		not_null<Window::SessionController*> controller,
		Fn<void()> onUpdated) {
	const auto weak = base::make_weak(controller);
	EnsureVideoTools(controller, true, true, [=](
			QString yt,
			QString ff,
			QString error) {
		if (const auto strong = weak.get()) {
			if (yt.isEmpty() || ff.isEmpty()) {
				strong->showToast(u"MediaTok инструменты: %1"_q.arg(error));
			} else {
				strong->showToast(u"MediaTok: yt-dlp.exe и ffmpeg.exe готовы!"_q);
			}
		}
		if (onUpdated) {
			onUpdated();
		}
	});
}

bool CanResendAsCircle(HistoryItem *item) {
	if (!item || !item->isRegular() || item->isLocal()) {
		return false;
	}
	const auto media = item->media();
	if (!media) {
		return false;
	}
	const auto doc = media->document();
	if (!doc || doc->isVideoMessage()) {
		return false;
	}
	return doc->isVideoFile() || doc->isAnimation() || doc->isGifv();
}

void ResendItemAsCircle(
		not_null<Window::SessionController*> controller,
		not_null<HistoryItem*> item) {
	if (!CanResendAsCircle(item)) {
		return;
	}
	const auto history = item->history();
	const auto action = Api::SendAction(history);
	const auto weak = base::make_weak(controller);
	WithLocalDocumentMediaPath(controller, item, [=](QString path, QString cleanupDir) {
		if (const auto s = weak.get()) {
			ConvertLocalFileAndSend(
				s,
				history,
				action,
				path,
				cleanupDir,
				MediaOutputMode::Circle,
				MediaDownloadOptions{});
		} else if (!cleanupDir.isEmpty()) {
			QDir(cleanupDir).removeRecursively();
		}
	});
}

void ResendItemAsGif(
		not_null<Window::SessionController*> controller,
		not_null<HistoryItem*> item) {
	if (!item || !item->isRegular() || item->isLocal()) {
		return;
	}
	const auto media = item->media();
	const auto doc = media ? media->document() : nullptr;
	if (!doc || (!doc->isVideoFile() && !doc->isVideoMessage() && !doc->isAnimation() && !doc->isGifv())) {
		return;
	}
	const auto history = item->history();
	const auto action = Api::SendAction(history);
	const auto weak = base::make_weak(controller);
	WithLocalDocumentMediaPath(controller, item, [=](QString path, QString cleanupDir) {
		if (const auto s = weak.get()) {
			ConvertLocalFileAndSend(
				s,
				history,
				action,
				path,
				cleanupDir,
				MediaOutputMode::GifAnimation,
				MediaDownloadOptions{});
		} else if (!cleanupDir.isEmpty()) {
			QDir(cleanupDir).removeRecursively();
		}
	});
}

void DeleteMyMessagesInPeer(
		not_null<PeerData*> peer,
		Window::SessionController *controller,
		Fn<void(int deletedCount)> onDone,
		int maxCount,
		TimeId sinceDate) {
	const auto session = &peer->session();
	const auto weakController = controller ? base::make_weak(controller) : nullptr;

	if (maxCount <= 0 && sinceDate <= 0) {
		if (const auto channel = peer->asChannel()) {
			if (channel->isMegagroup() && channel->canDeleteMessages()) {
				session->api().deleteAllFromParticipant(channel, session->user());
				if (const auto strong = weakController.get()) {
					if (!onDone) {
						strong->showToast(u"MediaTok: все ваши сообщения удалены у всех"_q);
					}
				}
				if (onDone) {
					onDone(0);
				}
				return;
			}
		}
	}

	auto collected = std::make_shared<std::vector<MsgId>>();
	auto seenIds = std::make_shared<std::unordered_set<int64>>();
	const auto removeNext = std::make_shared<Fn<void(int)>>();
	const auto requestNext = std::make_shared<Fn<void(MsgId)>>();
	const auto releaseLoop = [=] {
		// Defer breaking the shared_ptr->Fn self-cycle until after the active lambda returns.
		crl::on_main(session, [removeNext, requestNext] {
			*removeNext = nullptr;
			*requestNext = nullptr;
		});
	};

	*removeNext = [=](int index) {
		if (index >= int(collected->size())) {
			if (const auto strong = weakController.get()) {
				if (!onDone) {
					strong->showToast(collected->empty()
						? u"MediaTok: ваши сообщения в этом чате не найдены"_q
						: u"MediaTok: удалено %1 ваших сообщений у всех"_q
							.arg(collected->size()));
				}
			}
			if (onDone) {
				onDone(int(collected->size()));
			}
			releaseLoop();
			return;
		}

		QVector<MTPint> ids;
		ids.reserve(std::min<int>(100, collected->size() - index));
		for (auto i = 0; i < 100 && (index + i) < int(collected->size()); ++i) {
			ids.push_back(MTP_int((*collected)[index + i].bare));
		}

		const auto done = [=](const MTPmessages_AffectedMessages &result) {
			session->api().applyAffectedMessages(peer, result);
			if (peer->isChannel()) {
				session->data().processMessagesDeleted(peer->id, ids);
			} else {
				session->data().processNonChannelMessagesDeleted(ids);
			}
			const auto deleted = index + ids.size();
			const auto delay = crl::time(450 + base::RandomValue<int>() % 350);
			base::call_delayed(delay, session, [=] { (*removeNext)(deleted); });
		};
		const auto fail = [=](const MTP::Error &error) {
			const auto type = error.type();
			if (type.startsWith(u"FLOOD_WAIT_"_q)
				|| type.startsWith(u"FLOOD_PREMIUM_WAIT_"_q)) {
				const auto underscore = type.lastIndexOf('_');
				const auto seconds = (underscore >= 0)
					? type.mid(underscore + 1).toInt()
					: 1;
				base::call_delayed(
					crl::time(std::max(seconds, 1) * 1000),
					session,
					[=] { (*removeNext)(index); });
				return;
			}
			if (type == u"MESSAGE_DELETE_FORBIDDEN"_q
				|| type == u"MSG_ID_INVALID"_q
				|| type == u"MESSAGE_ID_INVALID"_q) {
				base::call_delayed(
					crl::time(450),
					session,
					[=] { (*removeNext)(index + ids.size()); });
				return;
			}
			if (onDone) {
				onDone(index);
			}
			releaseLoop();
		};

		if (const auto channel = peer->asChannel()) {
			session->api().request(MTPchannels_DeleteMessages(
				channel->inputChannel(),
				MTP_vector<MTPint>(ids)
			)).done(done).fail(fail).handleFloodErrors().send();
		} else {
			using Flag = MTPmessages_DeleteMessages::Flag;
			session->api().request(MTPmessages_DeleteMessages(
				MTP_flags(Flag::f_revoke),
				MTP_vector<MTPint>(ids)
			)).done(done).fail(fail).handleFloodErrors().send();
		}
	};

	*requestNext = [=](MsgId from) {
		const auto mtpOffsetId = int(std::clamp(
			from.bare,
			int64(0),
			int64(0x3FFFFFFF)));
		const auto onPage = [=](const Api::HistoryRequestResult &result) {
			auto parsed = Api::ParseHistoryResult(
				peer,
				from,
				Data::LoadDirection::Before,
				result);
			const auto rawCount = [&] {
				switch (result.type()) {
				case mtpc_messages_messages:
					return int(result.c_messages_messages().vmessages().v.size());
				case mtpc_messages_messagesSlice:
					return int(result.c_messages_messagesSlice().vmessages().v.size());
				case mtpc_messages_channelMessages:
					return int(result.c_messages_channelMessages().vmessages().v.size());
				default:
					return 0;
				}
			}();
			MsgId minId;
			bool stopPagination = false;
			for (const auto &id : parsed.messageIds) {
				if (!minId || id < minId) {
					minId = id;
				}
				if (const auto item = peer->owner().message(peer->id, id)) {
					if (sinceDate > 0 && item->date() < sinceDate) {
						stopPagination = true;
						continue;
					}
					if (item->out() && !item->isService()) {
						if (seenIds->insert(id.bare).second) {
							collected->push_back(id);
							if (maxCount > 0 && int(collected->size()) >= maxCount) {
								stopPagination = true;
								break;
							}
						}
					}
				} else if (!peer->isUser() && sinceDate <= 0) {
					if (seenIds->insert(id.bare).second) {
						collected->push_back(id);
						if (maxCount > 0 && int(collected->size()) >= maxCount) {
							stopPagination = true;
							break;
						}
					}
				}
			}
			if (!stopPagination && rawCount >= 100 && minId > MsgId(1) && (!from || minId < from)) {
				base::call_delayed(crl::time(250), session, [=] {
					(*requestNext)(minId);
				});
			} else {
				(*removeNext)(0);
			}
		};
		const auto onFail = [=](const MTP::Error &) {
			if (!collected->empty()) {
				(*removeNext)(0);
				return;
			}
			if (onDone) {
				onDone(0);
			}
			releaseLoop();
		};

		if (peer->isUser()) {
			session->api().request(MTPmessages_GetHistory(
				peer->input(),
				MTP_int(mtpOffsetId),
				MTP_int(0),
				MTP_int(0),
				MTP_int(100),
				MTP_int(0),
				MTP_int(0),
				MTP_long(0)
			)).done(onPage).fail(onFail).handleFloodErrors().send();
		} else {
			using Flag = MTPmessages_Search::Flag;
			session->api().request(MTPmessages_Search(
				MTP_flags(Flag::f_from_id),
				peer->input(),
				MTP_string(),
				MTP_inputPeerSelf(),
				MTPInputPeer(),
				MTPVector<MTPReaction>(),
				MTP_int(0),
				MTP_inputMessagesFilterEmpty(),
				MTP_int(0),
				MTP_int(0),
				MTP_int(mtpOffsetId),
				MTP_int(0),
				MTP_int(100),
				MTP_int(0),
				MTP_int(0),
				MTP_long(0)
			)).done(onPage).fail(onFail).handleFloodErrors().send();
		}
	};

	(*requestNext)(MsgId(0));
}

void DeleteMyMessagesEverywhere(not_null<Window::SessionController*> controller) {
	if (controller->showFrozenError()) {
		return;
	}
	const auto weak = base::make_weak(controller);
	controller->show(Ui::MakeConfirmBox({
		.text = u"Вы уверены, что хотите удалить ВСЕ ваши отправленные сообщения во ВСЕХ чатах и ЛС? (Избранное не трогается). Это действие необратимо!"_q,
		.confirmed = [=](Fn<void()> &&close) {
			close();
			const auto strong = weak.get();
			if (!strong) {
				return;
			}
			const auto session = &strong->session();
			auto peers = std::make_shared<std::vector<not_null<PeerData*>>>();
			auto seen = std::unordered_set<uint64>();

			const auto collectFrom = [&](not_null<Dialogs::IndexedList*> list) {
				for (const auto &row : list->all()) {
					if (const auto history = row->history()) {
						const auto peer = history->peer;
						if (peer->isSelf() || peer->isNotificationsUser()) {
							continue;
						}
						if (peer->isChannel() && !peer->isMegagroup()) {
							continue;
						}
						if (seen.insert(peer->id.value).second) {
							peers->push_back(peer);
						}
					}
				}
			};
			collectFrom(session->data().chatsList()->indexed());
			if (const auto archive = session->data().folderLoaded(Data::Folder::kId)) {
				collectFrom(archive->chatsList()->indexed());
			}

			if (peers->empty()) {
				strong->showToast(u"MediaTok: нет доступных чатов для очистки"_q);
				return;
			}
			strong->showToast(
				u"MediaTok: запускаю удаление ваших сообщений в %1 чатах..."_q.arg(peers->size()));

			auto totalDeleted = std::make_shared<int>(0);
			auto stepFn = std::make_shared<Fn<void(int)>>();
			*stepFn = [=](int idx) {
				if (idx >= int(peers->size())) {
					if (const auto s = weak.get()) {
						s->showToast(
							u"MediaTok: готово! Удалено %1 сообщений по всем чатам"_q.arg(*totalDeleted));
					}
					crl::on_main(session, [stepFn] {
						*stepFn = nullptr;
					});
					return;
				}
				const auto peer = (*peers)[idx];
				DeleteMyMessagesInPeer(peer, nullptr, [=](int deleted) {
					*totalDeleted += deleted;
					if ((idx + 1) % 5 == 0) {
						if (const auto s = weak.get()) {
							s->showToast(
								u"MediaTok: очищено чатов %1/%2 (удалено %3 сообщ.)"_q
									.arg(idx + 1)
									.arg(peers->size())
									.arg(*totalDeleted));
						}
					}
					base::call_delayed(crl::time(700), session, [=] {
						(*stepFn)(idx + 1);
					});
				});
			};
			(*stepFn)(0);
		},
		.confirmText = u"Удалить везде"_q,
		.cancelText = tr::lng_cancel(),
		.confirmStyle = &st::attentionBoxButton,
	}));
}

void WipeIncomingPeerHistory(not_null<PeerData*> peer) {
	if (!peer->isUser() || peer->isSelf()) {
		return;
	}
	const auto history = peer->owner().history(peer);
	peer->owner().histories().deleteAllMessages(history, 0, true, true);
}

void CheckAutoDeleteIncoming(not_null<HistoryItem*> item) {
	OnWavesIncomingMessage(item);
	if (item->out() || !item->isRegular() || item->id <= 0) {
		return;
	}
	const auto peer = item->history()->peer;
	if (!peer->isUser() || peer->isSelf()) {
		return;
	}
	const auto dialogId = getDialogIdFromPeer(peer);
	if (!AyuSettings::getInstance().isAutoDeleteIncomingPeer(dialogId)) {
		return;
	}

	const auto session = &peer->session();
	const auto fullId = item->fullId();
	const auto rawId = item->id.bare;

	crl::on_main(session, [=] {
		using Flag = MTPmessages_DeleteMessages::Flag;
		session->api().request(MTPmessages_DeleteMessages(
			MTP_flags(Flag::f_revoke),
			MTP_vector<MTPint>(1, MTP_int(rawId))
		)).done([=](const MTPmessages_AffectedMessages &result) {
			session->api().applyAffectedMessages(peer, result);
		}).handleFloodErrors().send();

		if (const auto msg = session->data().message(fullId)) {
			msg->destroy();
		}
	});
}

std::optional<int> ParseDurationSeconds(const QString &raw) {
	const auto k = raw.trimmed().toLower();
	if (k.isEmpty()) {
		return std::nullopt;
	}
	if (k == u"0"_q || k == u"off"_q || k == u"выкл"_q || k == u"stop"_q || k == u"disable"_q) {
		return 0;
	}
	static const QRegularExpression kRe(
		uR"(^(\d+)\s*(s|sec|сек|с|m|min|мин|м|h|hr|ч|d|д)?$)"_q,
		QRegularExpression::CaseInsensitiveOption);
	const auto m = kRe.match(k);
	if (!m.hasMatch()) {
		return std::nullopt;
	}
	bool ok = false;
	const int64 num = m.captured(1).toLongLong(&ok);
	if (!ok || num <= 0) {
		return std::nullopt;
	}
	const auto unit = m.captured(2).toLower();
	int64 mult = 1;
	if (unit == u"m"_q || unit == u"min"_q || unit == u"мин"_q || unit == u"м"_q) {
		mult = 60;
	} else if (unit == u"h"_q || unit == u"hr"_q || unit == u"ч"_q) {
		mult = 3600;
	} else if (unit == u"d"_q || unit == u"д"_q) {
		mult = 86400;
	}
	const int64 secs = num * mult;
	return int(std::clamp<int64>(secs, 2, 604800));
}

QString FormatDurationShort(int seconds) {
	if (seconds <= 0) {
		return u"выкл"_q;
	}
	if (seconds % 86400 == 0) {
		return u"%1 д"_q.arg(seconds / 86400);
	}
	if (seconds % 3600 == 0) {
		return u"%1 ч"_q.arg(seconds / 3600);
	}
	if (seconds % 60 == 0) {
		return u"%1 мин"_q.arg(seconds / 60);
	}
	return u"%1 сек"_q.arg(seconds);
}

void CheckAutoDeleteOutgoing(not_null<HistoryItem*> item) {
	OnWavesOutgoingMessageSent(item);
	if (!item->out() || !item->isRegular() || item->id <= 0) {
		return;
	}
	const auto peer = item->history()->peer;
	const auto dialogId = getDialogIdFromPeer(peer);
	const int64 delayMs = AutoDeleteOutgoingMs(dialogId);
	if (delayMs <= 0) {
		return;
	}

	const auto session = &peer->session();
	const auto peerId = peer->id;
	const auto rawId = item->id.bare;

	struct DedupeKey {
		uint64 sessionUser;
		uint64 peerRaw;
		int64 msgId;
		bool operator==(const DedupeKey &other) const = default;
	};
	struct DedupeHash {
		size_t operator()(const DedupeKey &k) const noexcept {
			return size_t(k.sessionUser) ^ (size_t(k.peerRaw) * 1315423911ULL) ^ size_t(k.msgId);
		}
	};
	static std::unordered_set<DedupeKey, DedupeHash> scheduledSet;
	static std::deque<DedupeKey> scheduledQueue;
	const DedupeKey key{ session->userId().bare, peerId.value, rawId };
	if (!scheduledSet.insert(key).second) {
		return;
	}
	scheduledQueue.push_back(key);
	while (scheduledQueue.size() > 512) {
		scheduledSet.erase(scheduledQueue.front());
		scheduledQueue.pop_front();
	}

	base::call_delayed(crl::time(delayMs), session, [=] {
		const auto currentPeer = session->data().peerLoaded(peerId);
		if (!currentPeer) {
			return;
		}
		QVector<MTPint> ids(1, MTP_int(rawId));
		const auto done = [=](const MTPmessages_AffectedMessages &result) {
			session->api().applyAffectedMessages(currentPeer, result);
			if (currentPeer->isChannel()) {
				session->data().processMessagesDeleted(peerId, ids);
			} else {
				session->data().processNonChannelMessagesDeleted(ids);
			}
		};
		if (const auto channel = currentPeer->asChannel()) {
			session->api().request(MTPchannels_DeleteMessages(
				channel->inputChannel(),
				MTP_vector<MTPint>(ids)
			)).done(done).handleFloodErrors().send();
		} else {
			using Flag = MTPmessages_DeleteMessages::Flag;
			session->api().request(MTPmessages_DeleteMessages(
				MTP_flags(Flag::f_revoke),
				MTP_vector<MTPint>(ids)
			)).done(done).handleFloodErrors().send();
		}
	});
}

bool HandleOutgoingText(
		not_null<Window::SessionController*> controller,
		Api::MessageToSend &message) {
	const auto rawText = message.textWithTags.text;
	const auto trimmed = rawText.trimmed();
	if (trimmed.isEmpty()) {
		return false;
	}

	const auto history = message.action.history;
	const auto peer = history->peer;
	const auto session = &history->session();

	const auto firstSpace = trimmed.indexOf(QRegularExpression(u"\\s"_q));
	const auto cmd = (firstSpace < 0 ? trimmed : trimmed.left(firstSpace)).toLower();
	const auto rest = (firstSpace < 0 ? QString() : trimmed.mid(firstSpace).trimmed());

	if (cmd == u".mt"_q || cmd == u".help"_q) {
		ShowHelpBox(controller);
		return true;
	}

	if (HandleFontCommand(controller, message, cmd, rest)) {
		return true;
	}

	if (cmd == u".lang"_q || cmd == u".langs"_q) {
		ShowLanguageStudioBox(controller, rest.trimmed().compare(u"edit"_q, Qt::CaseInsensitive) == 0 ? 1 : 0);
		return true;
	}

	if (cmd == u".raw"_q) {
		if (rest.isEmpty()) {
			controller->showToast(u"Использование: .raw <текст или ссылка>"_q);
			return true;
		}
		auto plain = message;
		plain.textWithTags.text = rest;
		plain.textWithTags.tags.clear();
		plain.action.clearDraft = false;
		plain.action.generateLocal = true;
		session->api().sendMessage(std::move(plain));
		return true;
	}

	if (cmd == u".delme"_q) {
		if (rest.isEmpty()) {
			controller->showToast(u"MediaTok: удаляю все ваши сообщения в этом чате..."_q);
			DeleteMyMessagesInPeer(peer, controller);
			return true;
		}
		bool isCount = false;
		const int count = rest.toInt(&isCount);
		if (isCount && count > 0) {
			controller->showToast(
				u"MediaTok: удаляю последние %1 ваших сообщений..."_q.arg(count));
			DeleteMyMessagesInPeer(peer, controller, nullptr, count, 0);
			return true;
		}
		if (const auto secs = ParseDurationSeconds(rest); secs && *secs > 0) {
			controller->showToast(
				u"MediaTok: удаляю ваши сообщения за последние %1..."_q.arg(
					FormatDurationShort(*secs)));
			DeleteMyMessagesInPeer(
				peer,
				controller,
				nullptr,
				0,
				base::unixtime::now() - *secs);
			return true;
		}
		controller->showToast(u"Использование: .delme [число | 30m | 2h | 7d]"_q);
		return true;
	}

	if (cmd == u".delmeall"_q) {
		DeleteMyMessagesEverywhere(controller);
		return true;
	}

	if (cmd == u".wipe"_q) {
		const bool wipeAll = (rest.compare(u"all"_q, Qt::CaseInsensitive) == 0);
		if (!rest.isEmpty() && !wipeAll) {
			return false;
		}
		if (!peer->isUser() || peer->isSelf()) {
			controller->showToast(u"MediaTok: .wipe работает только в личных чатах (ЛС)"_q);
			return true;
		}
		AyuSettings::getInstance().addAutoDeleteIncomingPeer(getDialogIdFromPeer(peer));
		if (wipeAll) {
			WipeIncomingPeerHistory(peer);
			controller->showToast(u"MediaTok: ЛС очищено для обоих + авто-удаление входящих ВКЛ"_q);
		} else {
			controller->showToast(u"MediaTok: авто-удаление входящих от собеседника ВКЛ"_q);
		}
		return true;
	}

	if (cmd == u".unwipe"_q && rest.isEmpty()) {
		AyuSettings::getInstance().removeAutoDeleteIncomingPeer(getDialogIdFromPeer(peer));
		controller->showToast(u"MediaTok: авто-удаление входящих ВЫКЛ"_q);
		return true;
	}

	if (cmd == u".autodel"_q) {
		const auto dialogId = getDialogIdFromPeer(peer);
		if (rest.isEmpty() || rest.compare(u"ui"_q, Qt::CaseInsensitive) == 0 || rest.compare(u"box"_q, Qt::CaseInsensitive) == 0) {
			ShowAutoDeleteTimerBox(controller, peer);
			return true;
		}
		if (rest.compare(u"status"_q, Qt::CaseInsensitive) == 0) {
			const int64 currentMs = AutoDeleteOutgoingMs(dialogId);
			controller->showToast(
				currentMs > 0
					? u"MediaTok .autodel в этом чате: %1"_q.arg(FormatDurationMs(currentMs))
					: u"MediaTok .autodel в этом чате выкл (.autodel 500ms / 30s / 5m / 2h)"_q);
			return true;
		}
		if (const auto ms = ParseDurationMs(rest)) {
			SetAutoDeleteOutgoingMs(dialogId, *ms);
			controller->showToast(
				*ms > 0
					? u"MediaTok: ваши новые сообщения в чате будут сноситься через %1"_q.arg(
						FormatDurationMs(*ms))
					: u"MediaTok: авто-удаление исходящих ВЫКЛ"_q);
		} else {
			controller->showToast(u"Формат: .autodel <500ms|10s|5m|2h|1d|off>"_q);
		}
		return true;
	}

	if (cmd == u".checkmarks"_q || cmd == u".checks"_q) {
		ShowCheckmarkStudioBox(controller);
		return true;
	}

	if (cmd == u".icons"_q || cmd == u".sectionicons"_q) {
		ShowSectionIconStudioBox(controller);
		return true;
	}

	if (cmd == u".shadow"_q || cmd == u".shadowban"_q || cmd == u".ignore"_q) {
		ShowShadowIgnoreManagerBox(controller);
		return true;
	}

	if (cmd == u".vm"_q) {
		if (rest.isEmpty()) {
			const int nextPreset = (AyuSettings::getInstance().voicemodPreset() + 1) % kVoicemodPresetCount;
			AyuSettings::getInstance().setVoicemodPreset(nextPreset);
			controller->showToast(u"Voicemod: %1"_q.arg(VoicemodPresetName(nextPreset)));
			return true;
		}
		if (const auto parsed = ParseVoicemodArg(rest)) {
			AyuSettings::getInstance().setVoicemodPreset(*parsed);
			controller->showToast(u"Voicemod: %1"_q.arg(VoicemodPresetName(*parsed)));
		} else {
			controller->showToast(
				u"Режимы Voicemod: off, deep, helium, robot, radio, echo, anon, bass (0..7)"_q);
		}
		return true;
	}

	if (cmd == u".vis"_q) {
		ShowVisualProfileBox(controller, peer);
		return true;
	}

	if (cmd == u".integrations"_q || cmd == u".steam"_q || cmd == u".spotify"_q || cmd == u".connections"_q) {
		ShowIntegrationsManagerBox(controller, peer);
		return true;
	}

	if (cmd == u".tonpay"_q || cmd == u".tonkeeper"_q || cmd == u".xrocket"_q) {
		const auto prefill = rest.trimmed();
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Перевод TON (Tonkeeper / xRocket)"_q));
			const auto addrField = box->addRow(object_ptr<Ui::InputField>(
				box, st::defaultInputField, rpl::single(u"Адрес TON (EQ... / UQ... / name.ton)"_q), prefill));
			const auto amountField = box->addRow(object_ptr<Ui::InputField>(
				box, st::defaultInputField, rpl::single(u"Сумма в TON (напр. 1.5)"_q)));
			const auto memoField = box->addRow(object_ptr<Ui::InputField>(
				box, st::defaultInputField, rpl::single(u"Комментарий / Memo"_q)));
			box->addButton(rpl::single(u"Tonkeeper"_q), [=] {
				const auto addr = addrField->getLastText().trimmed();
				if (addr.isEmpty()) {
					controller->showToast(u"Укажите TON-адрес получателя"_q);
					return;
				}
				const auto amtStr = amountField->getLastText().trimmed().replace(',', '.');
				const auto memo = memoField->getLastText().trimmed();
				bool ok = false;
				const double tonVal = amtStr.toDouble(&ok);
				const auto nano = (ok && tonVal > 0.0) ? qint64(std::llround(tonVal * 1000000000.0)) : qint64(0);
				QUrl url(u"https://app.tonkeeper.com/transfer/%1"_q.arg(addr));
				QUrlQuery q;
				if (nano > 0) q.addQueryItem(u"amount"_q, QString::number(nano));
				if (!memo.isEmpty()) q.addQueryItem(u"text"_q, memo);
				url.setQuery(q);
				QDesktopServices::openUrl(url);
				box->closeBox();
			});
			box->addButton(rpl::single(u"xRocket"_q), [=] {
				const auto addr = addrField->getLastText().trimmed();
				const auto amt = amountField->getLastText().trimmed();
				const auto memo = memoField->getLastText().trimmed();
				QStringList parts;
				if (!addr.isEmpty()) parts << addr;
				if (!amt.isEmpty()) parts << u"%1 TON"_q.arg(amt);
				if (!memo.isEmpty()) parts << u"Комментарий: %1"_q.arg(memo);
				if (auto *cb = QGuiApplication::clipboard(); cb && !parts.isEmpty()) {
					cb->setText(parts.join(u" | "_q));
				}
				controller->showToast(u"Реквизиты скопированы — открываю @xrocket"_q);
				QDesktopServices::openUrl(QUrl(u"https://t.me/xrocket"_q));
				box->closeBox();
			});
			box->addLeftButton(rpl::single(u"Отмена"_q), [=] { box->closeBox(); });
		}));
		return true;
	}

	if (cmd == u".bincheck"_q) {
		auto digits = QString();
		const auto src = rest.isEmpty() ? (QGuiApplication::clipboard() ? QGuiApplication::clipboard()->text() : QString()) : rest;
		for (const auto ch : src) {
			if (ch.isDigit()) digits.append(ch);
		}
		if (digits.size() < 6) {
			controller->showToast(u"Укажите минимум 6 цифр карты (.bincheck <номер>)"_q);
			return true;
		}
		int sum = 0;
		bool alt = false;
		for (int i = digits.size() - 1; i >= 0; --i) {
			int n = digits[i].digitValue();
			if (alt) {
				n *= 2;
				if (n > 9) n -= 9;
			}
			sum += n;
			alt = !alt;
		}
		const bool luhnOk = (digits.size() >= 13 && digits.size() <= 19 && (sum % 10 == 0));
		QString net = u"Неизвестная сеть"_q;
		if (digits.startsWith(u"220"_q)) net = u"МИР"_q;
		else if (digits.startsWith('4')) net = u"Visa"_q;
		else if (digits.startsWith('5') || digits.startsWith('2')) net = u"Mastercard"_q;
		else if (digits.startsWith(u"34"_q) || digits.startsWith(u"37"_q)) net = u"AmEx"_q;
		else if (digits.startsWith(u"62"_q)) net = u"UnionPay"_q;
		controller->showToast(u"BIN %1 · %2 · Luhn: %3"_q.arg(digits.left(6), net, luhnOk ? u"OK"_q : u"FAIL"_q));
		return true;
	}

	if (cmd == u".songlink"_q) {
		const auto target = rest.trimmed().isEmpty() ? (QGuiApplication::clipboard() ? QGuiApplication::clipboard()->text().trimmed() : QString()) : rest.trimmed();
		if (!target.startsWith(u"http"_q)) {
			controller->showToast(u"Укажите ссылку на трек (.songlink <url>)"_q);
			return true;
		}
		controller->showToast(u"Ищу трек на всех площадках..."_q);
		QUrl apiUrl(u"https://api.song.link/v1-alpha.1/links"_q);
		QUrlQuery q;
		q.addQueryItem(u"url"_q, target);
		apiUrl.setQuery(q);
		QNetworkRequest req(apiUrl);
		req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/Songlink"_q);
		const auto weakCtrl = base::make_weak(controller);
		QPointer<QNetworkReply> reply = NetworkManager().get(req);
		QObject::connect(reply, &QNetworkReply::finished, [=] {
			if (!reply) return;
			reply->deleteLater();
			const auto ctrl = weakCtrl.get();
			if (!ctrl || reply->error() != QNetworkReply::NoError) return;
			const auto obj = QJsonDocument::fromJson(reply->readAll()).object();
			const auto pageUrl = obj.value(u"pageUrl"_q).toString();
			const auto links = obj.value(u"linksByPlatform"_q).toObject();
			QStringList lines;
			if (!pageUrl.isEmpty()) lines << u"Songlink: %1"_q.arg(pageUrl);
			for (const auto &[k, label] : std::vector<std::pair<QString, QString>>{
				{ u"spotify"_q, u"Spotify"_q },
				{ u"appleMusic"_q, u"Apple Music"_q },
				{ u"youtubeMusic"_q, u"YouTube Music"_q },
				{ u"yandex"_q, u"Яндекс Музыка"_q }
			}) {
				const auto u = links.value(k).toObject().value(u"url"_q).toString();
				if (!u.isEmpty()) lines << u"%1: %2"_q.arg(label, u);
			}
			const auto out = lines.join('\n');
			if (out.isEmpty()) {
				ctrl->showToast(u"Трек не найден в Songlink"_q);
				return;
			}
			if (auto *cb = QGuiApplication::clipboard()) cb->setText(out);
			ctrl->showToast(u"Ссылки скопированы в буфер (%1)"_q.arg(lines.size()));
		});
		return true;
	}

	if (cmd == u".spin"_q) {
		if (rest.isEmpty()) {
			controller->showToast(u"Формат: .spin {Привет|Здарова} {друг|бро}!"_q);
			return true;
		}
		auto out = rest;
		const QRegularExpression re(u"\\{([^{}]+)\\}"_q);
		for (int guard = 0; guard < 12; ++guard) {
			const auto m = re.match(out);
			if (!m.hasMatch()) break;
			const auto opts = m.captured(1).split('|');
			const auto pick = opts.isEmpty() ? QString() : opts.at(int(base::RandomValue<uint32>() % uint32(opts.size())));
			out.replace(m.capturedStart(), m.capturedLength(), pick);
		}
		message.textWithTags = { out, {} };
		return false;
	}

	if (cmd == u".prostore"_q || cmd == u".tribute"_q) {
		QDesktopServices::openUrl(QUrl(u"https://t.me/tribute"_q));
		return true;
	}

	if (HandleWavesOutgoingText(controller, message)) {
		return true;
	}

	if (cmd == u".visclear"_q) {
		const auto id = VisualDialogId(peer);
		if (const auto existing = AyuSettings::getInstance().visualProfile(id)) {
			if (!existing->avatarPath.isEmpty()) {
				QFile::remove(existing->avatarPath);
			}
		}
		AyuSettings::getInstance().clearVisualProfile(id);
		peer->session().changes().peerUpdated(
			peer,
			Data::PeerUpdate::Flag::Name
				| Data::PeerUpdate::Flag::Username
				| Data::PeerUpdate::Flag::Usernames
				| Data::PeerUpdate::Flag::Photo
				| Data::PeerUpdate::Flag::About
				| Data::PeerUpdate::Flag::PhoneNumber
				| Data::PeerUpdate::Flag::EmojiStatus
				| Data::PeerUpdate::Flag::VerifyInfo
				| Data::PeerUpdate::Flag::FullInfo);
		controller->showToast(u"MediaTok: визуал и 4K ава для чата сброшены"_q);
		return true;
	}

	if (cmd == u".visname"_q || cmd == u".visbio"_q || cmd == u".visphone"_q || cmd == u".visuser"_q || cmd == u".visbadge"_q) {
		const auto id = VisualDialogId(peer);
		auto ov = AyuSettings::getInstance().visualProfile(id).value_or(VisualPeerOverride{});
		const bool turnOff = rest.isEmpty() || rest.compare(u"off"_q, Qt::CaseInsensitive) == 0;
		if (cmd == u".visname"_q) {
			ov.name = turnOff ? QString() : rest.trimmed();
		} else if (cmd == u".visbio"_q) {
			ov.bio = turnOff ? QString() : rest.trimmed();
		} else if (cmd == u".visphone"_q) {
			ov.phone = turnOff ? QString() : rest.trimmed();
		} else if (cmd == u".visbadge"_q) {
			const auto low = rest.trimmed().toLower();
			if (turnOff || low == u"default"_q) {
				ov.badgeMode = 0;
			} else if (low == u"v"_q || low == u"verified"_q) {
				ov.badgeMode = 1;
			} else if (low == u"p"_q || low == u"premium"_q) {
				ov.badgeMode = 2;
			} else if (low == u"scam"_q) {
				ov.badgeMode = 3;
			} else if (low == u"fake"_q) {
				ov.badgeMode = 4;
			} else if (low == u"hide"_q || low == u"none"_q) {
				ov.badgeMode = 5;
			} else {
				controller->showToast(u"Формат: .visbadge <verified|premium|scam|fake|hide|off>"_q);
				return true;
			}
		} else if (cmd == u".visuser"_q) {
			if (turnOff) {
				ov.username.clear();
				ov.alsoUsernames.clear();
			} else if (rest.startsWith('+')) {
				ov.alsoUsernames = rest.mid(1).trimmed();
			} else if (rest.contains('|')) {
				const auto idx = rest.indexOf('|');
				ov.username = rest.left(idx).trimmed();
				ov.alsoUsernames = rest.mid(idx + 1).trimmed();
			} else {
				const auto parts = rest.split(QRegularExpression(u"[,;\\s]+"_q), Qt::SkipEmptyParts);
				if (parts.size() >= 2) {
					ov.username = parts.front();
					ov.alsoUsernames = parts.mid(1).join(u", "_q);
				} else if (rest.startsWith('=')) {
					ov.username = rest.mid(1).trimmed();
				} else {
					ov.alsoUsernames = rest.trimmed();
				}
			}
		}
		AyuSettings::getInstance().setVisualProfile(id, ov);
		peer->session().changes().peerUpdated(
			peer,
			Data::PeerUpdate::Flag::Name
				| Data::PeerUpdate::Flag::Username
				| Data::PeerUpdate::Flag::Usernames
				| Data::PeerUpdate::Flag::Photo
				| Data::PeerUpdate::Flag::About
				| Data::PeerUpdate::Flag::PhoneNumber
				| Data::PeerUpdate::Flag::EmojiStatus
				| Data::PeerUpdate::Flag::VerifyInfo
				| Data::PeerUpdate::Flag::FullInfo);
		controller->showToast(u"MediaTok: визуал обновлён (.vis для полного редактора)"_q);
		return true;
	}

	if (cmd == u".ai"_q || cmd == u".ai!"_q) {
		const bool isPrivate = (cmd == u".ai!"_q);
		auto prompt = rest;
		GeminiMediaBlob replyMedia;
		if (const auto replyId = message.action.replyTo.messageId) {
			if (const auto replyItem = history->owner().message(replyId)) {
				replyMedia = ExtractItemMediaForGemini(replyItem, 12 * 1024 * 1024);
			}
			const auto chainText = CollectReplyChainText(history, replyId);
			if (!chainText.isEmpty()) {
				prompt = prompt.isEmpty()
					? chainText
					: u"Контекст переписки:\n%1\n\nЗапрос:\n%2"_q.arg(chainText, prompt);
			}
		}
		if (prompt.isEmpty() && !replyMedia.bytes.isEmpty()) {
			if (replyMedia.mimeType.startsWith(u"audio/"_q) || replyMedia.mimeType.startsWith(u"video/"_q)) {
				prompt = u"Расшифруй речь и кратко опиши суть этого сообщения."_q;
			} else {
				prompt = u"Что изображено на этом фото? Опиши понятно и по сути."_q;
			}
		}
		if (prompt.isEmpty()) {
			controller->showToast(u"Напиши запрос после .ai или ответь на сообщение/медиа"_q);
			return true;
		}
		SendGeminiTextReply(
			controller,
			history,
			message.action,
			prompt,
			isPrivate,
			replyMedia.bytes,
			replyMedia.mimeType);
		return true;
	}

	if (cmd == u".tldr"_q || cmd == u".tldr!"_q) {
		const bool isPrivate = (cmd == u".tldr!"_q);
		int count = 60;
		if (!rest.isEmpty()) {
			bool ok = false;
			const int parsed = rest.toInt(&ok);
			if (!ok || parsed <= 0) {
				controller->showToast(u"Использование: .tldr [число_сообщений, напр. 50]"_q);
				return true;
			}
			count = std::clamp(parsed, 10, 120);
		}
		const auto transcript = CollectRecentChatText(history, count);
		if (transcript.isEmpty()) {
			controller->showToast(u"MediaTok: нет загруженных текстовых сообщений для анализа"_q);
			return true;
		}
		const auto prompt = u"Сделай сжатую, структурированную выжимку переписки на русском (ключевые темы, решения, вопросы). Кратко буллетами:\n\n%1"_q
			.arg(transcript);
		SendGeminiTextReply(controller, history, message.action, prompt, isPrivate);
		return true;
	}

	if (cmd == u".tr"_q || cmd == u".tr!"_q) {
		const bool isPrivate = (cmd == u".tr!"_q);
		const auto space2 = rest.indexOf(QRegularExpression(u"\\s"_q));
		const auto targetLang = (space2 < 0 ? rest : rest.left(space2)).trimmed();
		auto textToTranslate = (space2 < 0 ? QString() : rest.mid(space2).trimmed());
		if (textToTranslate.isEmpty() && message.action.replyTo.messageId) {
			if (const auto replyItem = history->owner().message(message.action.replyTo.messageId)) {
				textToTranslate = replyItem->originalText().text.trimmed();
			}
		}
		if (targetLang.isEmpty() || textToTranslate.isEmpty()) {
			controller->showToast(u"Использование: .tr <язык> <текст> (или ответом на сообщение)"_q);
			return true;
		}
		const auto prompt = u"Переведи следующий текст на язык '%1'. Выведи ТОЛЬКО готовый естественный перевод без пояснений и кавычек:\n\n%2"_q
			.arg(targetLang, textToTranslate);
		SendGeminiTextReply(controller, history, message.action, prompt, isPrivate);
		return true;
	}

	if (cmd == u".fix"_q || cmd == u".fix!"_q) {
		const bool isPrivate = (cmd == u".fix!"_q);
		auto sourceText = rest;
		if (sourceText.isEmpty() && message.action.replyTo.messageId) {
			if (const auto replyItem = history->owner().message(message.action.replyTo.messageId)) {
				sourceText = replyItem->originalText().text.trimmed();
			}
		}
		if (sourceText.isEmpty()) {
			controller->showToast(u"Использование: .fix <текст> (или ответом на сообщение)"_q);
			return true;
		}
		const auto prompt = u"Исправь орфографию, пунктуацию и опечатки в тексте, сохранив исходный язык, смысл и стиль. Выведи ТОЛЬКО исправленный текст:\n\n%1"_q
			.arg(sourceText);
		SendGeminiTextReply(controller, history, message.action, prompt, isPrivate);
		return true;
	}

	if (cmd == u".tone"_q || cmd == u".tone!"_q) {
		const bool isPrivate = (cmd == u".tone!"_q);
		const auto space2 = rest.indexOf(QRegularExpression(u"\\s"_q));
		const auto style = (space2 < 0 ? rest : rest.left(space2)).trimmed();
		auto sourceText = (space2 < 0 ? QString() : rest.mid(space2).trimmed());
		if (sourceText.isEmpty() && message.action.replyTo.messageId) {
			if (const auto replyItem = history->owner().message(message.action.replyTo.messageId)) {
				sourceText = replyItem->originalText().text.trimmed();
			}
		}
		if (style.isEmpty() || sourceText.isEmpty()) {
			controller->showToast(u"Использование: .tone <стиль> <текст> (или ответом на сообщение)"_q);
			return true;
		}
		const auto prompt = u"Перепиши следующий текст в стиле '%1', сохраняя исходный язык и суть. Выведи ТОЛЬКО готовый вариант:\n\n%2"_q
			.arg(style, sourceText);
		SendGeminiTextReply(controller, history, message.action, prompt, isPrivate);
		return true;
	}

	const auto resolveMediaMode = [&]() -> std::optional<MediaOutputMode> {
		if (cmd == u".circle"_q) return MediaOutputMode::Circle;
		if (cmd == u".dl"_q) return MediaOutputMode::Video;
		if (cmd == u".mp3"_q) return MediaOutputMode::AudioMp3;
		if (cmd == u".voice"_q) return MediaOutputMode::VoiceOgg;
		if (cmd == u".gif"_q) return MediaOutputMode::GifAnimation;
		return std::nullopt;
	};
	if (const auto mode = resolveMediaMode()) {
		const auto opts = ParseMediaDownloadOptions(rest);
		if (!opts.url.isEmpty()) {
			DownloadMediaFromUrl(
				controller,
				history,
				message.action,
				opts,
				*mode,
				std::nullopt);
			return true;
		}
		if (const auto replyId = message.action.replyTo.messageId) {
			if (const auto replyItem = history->owner().message(replyId)) {
				const auto replyMedia = replyItem->media();
				const auto doc = replyMedia ? replyMedia->document() : nullptr;
				const bool canUseReply = doc && (
					(*mode == MediaOutputMode::Circle || *mode == MediaOutputMode::GifAnimation)
						? (doc->isVideoFile() || doc->isVideoMessage() || doc->isAnimation() || doc->isGifv())
						: (doc->isVideoFile() || doc->isVideoMessage() || doc->isVoiceMessage() || doc->isAudioFile() || doc->isSong()));
				if (canUseReply) {
					const auto weak = base::make_weak(controller);
					const auto action = Api::SendAction(history);
					WithLocalDocumentMediaPath(controller, replyItem, [=](QString path, QString cleanupDir) {
						if (const auto s = weak.get()) {
							ConvertLocalFileAndSend(
								s,
								history,
								action,
								path,
								cleanupDir,
								*mode,
								opts,
								opts.startSec && opts.endSec);
						} else if (!cleanupDir.isEmpty()) {
							QDir(cleanupDir).removeRecursively();
						}
					});
					return true;
				}
			}
		}
		controller->showToast(
			u"Укажи ссылку (%1 https://... [0:10-0:30] [1.5x]) или ответь на медиа в чате"_q.arg(cmd));
		return true;
	}

	if (AyuSettings::getInstance().autoVideoFromLinks()
		&& IsStandaloneHttpUrl(trimmed)) {
		MediaDownloadOptions opts;
		opts.url = trimmed;
		DownloadMediaFromUrl(
			controller,
			history,
			message.action,
			opts,
			MediaOutputMode::Video,
			message);
		return true;
	}

	TransformOutgoingMessage(message);
	const auto hasRealPremium = (history->session().user()->flags() & UserDataFlag::Premium);
	if (!hasRealPremium && !message.textWithTags.tags.empty()) {
		constexpr auto kTagLen = 35;
		const QChar digits[4] = { QChar(0x200B), QChar(0x200C), QChar(0x200D), QChar(0x2060) };
		struct PendingCustomEmoji {
			int insertPos = 0;
			uint64 docId = 0;
		};
		std::vector<PendingCustomEmoji> pending;
		TextWithTags::Tags kept;
		kept.reserve(message.textWithTags.tags.size());
		for (const auto &tag : message.textWithTags.tags) {
			if (Ui::InputField::IsCustomEmojiLink(tag.id)) {
				const auto data = Ui::InputField::CustomEmojiEntityData(tag.id);
				const auto docId = Data::ParseCustomEmojiData(data);
				if (docId != 0
					&& tag.offset >= 0
					&& tag.length > 0
					&& tag.offset + tag.length <= message.textWithTags.text.size()) {
					pending.push_back({ tag.offset + tag.length, uint64(docId) });
					continue;
				}
			}
			kept.push_back(tag);
		}
		if (!pending.empty()) {
			std::sort(pending.begin(), pending.end(), [](const PendingCustomEmoji &a, const PendingCustomEmoji &b) {
				return a.insertPos > b.insertPos;
			});
			for (const auto &item : pending) {
				QString encoded;
				encoded.reserve(kTagLen);
				encoded.append(QChar(0x2063));
				encoded.append(QChar(0x2062));
				for (int shift = 62; shift >= 0; shift -= 2) {
					encoded.append(digits[(item.docId >> shift) & 0x3ULL]);
				}
				encoded.append(QChar(0x2063));
				message.textWithTags.text.insert(item.insertPos, encoded);
				for (auto &t : kept) {
					if (t.offset >= item.insertPos) {
						t.offset += kTagLen;
					} else if (t.offset + t.length > item.insertPos) {
						t.length += kTagLen;
					}
				}
			}
			message.textWithTags.tags = std::move(kept);
		}
	}
	return false;
}

bool CanSearchUserMessagesInChat(
		const Dialogs::Key &chat,
		not_null<PeerData*> targetUser) {
	const auto chatPeer = chat.peer();
	if (!chatPeer || chatPeer == targetUser || chatPeer->isSelf()) {
		return false;
	}
	if (chatPeer->isUser() || chatPeer->isChat()) {
		return true;
	}
	if (chatPeer->isMegagroup()) {
		return !chatPeer->isForum() || (chat.topic() != nullptr);
	}
	return false;
}

void SearchUserMessagesInChat(
		not_null<Window::SessionController*> controller,
		const Dialogs::Key &chat,
		not_null<PeerData*> targetUser) {
	if (!CanSearchUserMessagesInChat(chat, targetUser)) {
		return;
	}
	if (controller->adaptive().isOneColumn()) {
		if (const auto thread = chat.thread()) {
			controller->showThread(thread);
		}
	}
	controller->hideLayer();
	controller->hideSpecialLayer();
	controller->searchInChat(chat, targetUser);
}

namespace {

constexpr auto kVisualAvatarPhotoIdMax = PhotoId(-900000000000000LL);
constexpr auto kVisualAvatarPhotoIdMin = PhotoId(-900999999999999LL);
constexpr auto kVisualAvatarMaxSide = 3840;
constexpr auto kVisualThumbSide = 512;

struct CachedVisualThumb {
	QString path;
	qint64 mtimeMs = -1;
	std::shared_ptr<QImage> thumb;
	uint64 cacheKey = 0;
};

struct CachedVisualNameState {
	int revision = -1;
	std::map<int64, QString> names;
};

[[nodiscard]] QString NormalizeUsernameToken(QString token) {
	token = token.trimmed();
	if (token.startsWith(u"https://t.me/"_q, Qt::CaseInsensitive)) {
		token = token.mid(13);
	} else if (token.startsWith(u"http://t.me/"_q, Qt::CaseInsensitive)) {
		token = token.mid(12);
	} else if (token.startsWith(u"t.me/"_q, Qt::CaseInsensitive)) {
		token = token.mid(5);
	}
	while (token.startsWith('@')) {
		token = token.mid(1);
	}
	const auto slash = token.indexOf('/');
	if (slash >= 0) {
		token = token.left(slash);
	}
	return token.trimmed();
}

[[nodiscard]] std::vector<QString> ParseUsernameTokens(const QString &raw) {
	std::vector<QString> result;
	const auto parts = raw.split(
		QRegularExpression(u"[,;\\s|\\r\\n]+"_q),
		Qt::SkipEmptyParts);
	for (const auto &part : parts) {
		const auto clean = NormalizeUsernameToken(part);
		if (clean.isEmpty()) {
			continue;
		}
		const auto exists = std::any_of(
			result.begin(),
			result.end(),
			[&](const QString &u) {
				return u.compare(clean, Qt::CaseInsensitive) == 0;
			});
		if (!exists) {
			result.push_back(clean);
		}
	}
	return result;
}

[[nodiscard]] QImage SquareCrop512(const QImage &src) {
	if (src.isNull()) {
		return {};
	}
	const auto side = std::min(src.width(), src.height());
	const auto x = (src.width() - side) / 2;
	const auto y = (src.height() - side) / 2;
	auto cropped = (src.width() == src.height())
		? src
		: src.copy(x, y, side, side);
	if (cropped.width() > kVisualThumbSide || cropped.height() > kVisualThumbSide) {
		cropped = cropped.scaled(
			kVisualThumbSide,
			kVisualThumbSide,
			Qt::KeepAspectRatio,
			Qt::SmoothTransformation);
	}
	return cropped.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

[[nodiscard]] std::map<int64, CachedVisualThumb> &VisualThumbCache() {
	static std::map<int64, CachedVisualThumb> cache;
	return cache;
}

[[nodiscard]] const CachedVisualThumb *EnsureVisualThumb(not_null<const PeerData*> peer) {
	const auto id = VisualDialogId(peer);
	const auto ov = AyuSettings::getInstance().visualProfilePtr(id);
	auto &cache = VisualThumbCache();
	if (!ov || ov->avatarPath.isEmpty()) {
		cache.erase(id);
		return nullptr;
	}
	const QFileInfo info(ov->avatarPath);
	if (!info.exists() || !info.isFile()) {
		cache.erase(id);
		return nullptr;
	}
	const auto mtime = info.lastModified().toMSecsSinceEpoch();
	auto &entry = cache[id];
	if (entry.path == ov->avatarPath
		&& entry.mtimeMs == mtime
		&& entry.thumb
		&& !entry.thumb->isNull()) {
		return &entry;
	}
	QImageReader reader(ov->avatarPath);
	reader.setAutoTransform(true);
	const auto loaded = reader.read();
	if (loaded.isNull()) {
		cache.erase(id);
		return nullptr;
	}
	auto squared = SquareCrop512(loaded);
	if (squared.isNull()) {
		cache.erase(id);
		return nullptr;
	}
	static uint64 nextThumbKey = 1;
	entry.path = ov->avatarPath;
	entry.mtimeMs = mtime;
	entry.thumb = std::make_shared<QImage>(std::move(squared));
	entry.cacheKey = (uint64(uint32(id)) << 32) | (++nextThumbKey & 0xFFFFFFFFULL);
	return &entry;
}

[[nodiscard]] std::vector<QString> RealPeerUsernames(not_null<const PeerData*> peer) {
	if (const auto user = peer->asUser()) {
		return user->usernames();
	} else if (const auto channel = peer->asChannel()) {
		return channel->usernames();
	}
	return {};
}

[[nodiscard]] QString RealMainUsername(not_null<const PeerData*> peer) {
	if (const auto user = peer->asUser()) {
		return user->username();
	} else if (const auto channel = peer->asChannel()) {
		return channel->username();
	}
	return QString();
}

struct CachedVisualVideoPhoto {
	Main::Session *session = nullptr;
	QString path;
	qint64 mtimeMs = -1;
	PhotoData *photo = nullptr;
	std::shared_ptr<Data::PhotoMedia> media;
};

[[nodiscard]] std::map<int64, CachedVisualVideoPhoto> &VisualVideoCache() {
	static std::map<int64, CachedVisualVideoPhoto> cache;
	return cache;
}

[[nodiscard]] QString VisualAvatarsDirPath() {
	return cWorkingDir() + u"tdata/MediaTok_Avatars"_q;
}

[[nodiscard]] QString VisualAvatarVideoFilePath(int64 dialogId) {
	return VisualAvatarsDirPath() + u"/avatar_video_%1.mp4"_q.arg(dialogId);
}

[[nodiscard]] QString SyncStateFilePath() {
	return VisualAvatarsDirPath() + u"/sync_state.json"_q;
}

[[nodiscard]] int64 LoadSyncTimestamp(int64 dialogId) {
	QFile f(SyncStateFilePath());
	if (!f.open(QIODevice::ReadOnly)) {
		return 0;
	}
	const auto doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject()) {
		return 0;
	}
	return doc.object().value(QString::number(dialogId)).toInteger(0);
}

void SaveSyncTimestamp(int64 dialogId, int64 ts) {
	QDir().mkpath(VisualAvatarsDirPath());
	QJsonObject obj;
	QFile readF(SyncStateFilePath());
	if (readF.open(QIODevice::ReadOnly)) {
		const auto doc = QJsonDocument::fromJson(readF.readAll());
		if (doc.isObject()) {
			obj = doc.object();
		}
		readF.close();
	}
	obj.insert(QString::number(dialogId), qint64(ts));
	QFile writeF(SyncStateFilePath());
	if (writeF.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		writeF.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
	}
}

bool IsSafeCatboxMediaUrl(const QString &url) {
	const QUrl parsed(url.trimmed());
	if (!parsed.isValid()
		|| parsed.scheme().compare(u"https"_q, Qt::CaseInsensitive) != 0
		|| !parsed.userInfo().isEmpty()
		|| (parsed.port() != -1 && parsed.port() != 443)) {
		return false;
	}
	const auto host = parsed.host().toLower();
	if (host != u"files.catbox.moe"_q && host != u"qu.ax"_q) {
		return false;
	}
	const auto path = parsed.path();
	return path.startsWith('/') && path.size() > 2 && !path.contains(u".."_q) && !path.contains('\\');
}

void UploadFileToQuAxFallbackAsync(const QString &filePath, Fn<void(QString)> done) {
	auto file = new QFile(filePath);
	if (!file->open(QIODevice::ReadOnly)) {
		delete file;
		done(QString());
		return;
	}
	auto multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
	file->setParent(multiPart);

	QHttpPart filePart;
	filePart.setHeader(
		QNetworkRequest::ContentDispositionHeader,
		QVariant(u"form-data; name=\"files[]\"; filename=\"%1\""_q
			.arg(QFileInfo(filePath).fileName())));
	filePart.setHeader(
		QNetworkRequest::ContentTypeHeader,
		QVariant(u"application/octet-stream"_q));
	filePart.setBodyDevice(file);
	multiPart->append(filePart);

	QNetworkRequest req(QUrl(u"https://qu.ax/upload.php"_q));
	req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/4K"_q);
	QPointer<QNetworkReply> reply = NetworkManager().post(req, multiPart);
	multiPart->setParent(reply);

	auto timer = new QTimer(reply);
	timer->setSingleShot(true);
	timer->setInterval(35000);
	QObject::connect(timer, &QTimer::timeout, reply, [=] {
		if (reply) {
			reply->abort();
		}
	});
	timer->start();

	QObject::connect(reply, &QNetworkReply::finished, [=] {
		if (!reply) {
			done(QString());
			return;
		}
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			done(QString());
			return;
		}
		const auto raw = reply->readAll();
		const auto doc = QJsonDocument::fromJson(raw);
		if (doc.isObject()) {
			const auto files = doc.object().value(u"files"_q).toArray();
			for (const auto &entry : files) {
				const auto candidate = entry.toObject().value(u"url"_q).toString().trimmed();
				if (IsSafeCatboxMediaUrl(candidate)) {
					done(candidate);
					return;
				}
			}
		}
		done(QString());
	});
}

void UploadFileToCatboxAsync(const QString &filePath, Fn<void(QString)> done) {
	if (filePath.isEmpty() || !QFileInfo::exists(filePath)) {
		done(QString());
		return;
	}
	auto file = new QFile(filePath);
	if (!file->open(QIODevice::ReadOnly)) {
		delete file;
		done(QString());
		return;
	}
	auto multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
	file->setParent(multiPart);

	QHttpPart reqTypePart;
	reqTypePart.setHeader(
		QNetworkRequest::ContentDispositionHeader,
		QVariant(u"form-data; name=\"reqtype\""_q));
	reqTypePart.setBody("fileupload");
	multiPart->append(reqTypePart);

	QHttpPart filePart;
	filePart.setHeader(
		QNetworkRequest::ContentDispositionHeader,
		QVariant(u"form-data; name=\"fileToUpload\"; filename=\"%1\""_q
			.arg(QFileInfo(filePath).fileName())));
	filePart.setHeader(
		QNetworkRequest::ContentTypeHeader,
		QVariant(u"application/octet-stream"_q));
	filePart.setBodyDevice(file);
	multiPart->append(filePart);

	QNetworkRequest req(QUrl(u"https://catbox.moe/user/api.php"_q));
	req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/4K"_q);
	QPointer<QNetworkReply> reply = NetworkManager().post(req, multiPart);
	multiPart->setParent(reply);

	auto timer = new QTimer(reply);
	timer->setSingleShot(true);
	timer->setInterval(18000);
	QObject::connect(timer, &QTimer::timeout, reply, [=] {
		if (reply) {
			reply->abort();
		}
	});
	timer->start();

	QObject::connect(reply, &QNetworkReply::finished, [=] {
		if (!reply) {
			done(QString());
			return;
		}
		reply->deleteLater();
		if (reply->error() == QNetworkReply::NoError) {
			const auto res = QString::fromUtf8(reply->readAll()).trimmed();
			if (IsSafeCatboxMediaUrl(res)) {
				done(res);
				return;
			}
		}
		UploadFileToQuAxFallbackAsync(filePath, done);
	});
}

void DownloadUrlToFileAsync(
		const QString &url,
		const QString &dstPath,
		Fn<void(bool)> done,
		qint64 maxBytes = 15 * 1024 * 1024) {
	if (!IsSafeCatboxMediaUrl(url)) {
		done(false);
		return;
	}
	QNetworkRequest req{ QUrl(url) };
	req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/4K"_q);
	QPointer<QNetworkReply> reply = NetworkManager().get(req);
	auto timer = new QTimer(reply);
	timer->setSingleShot(true);
	timer->setInterval(45000);
	QObject::connect(timer, &QTimer::timeout, reply, [=] {
		if (reply) {
			reply->abort();
		}
	});
	timer->start();
	QObject::connect(reply, &QNetworkReply::downloadProgress, reply, [=](qint64 received, qint64 total) {
		if ((received > maxBytes || total > maxBytes) && reply) {
			reply->abort();
		}
	});

	QObject::connect(reply, &QNetworkReply::finished, [=] {
		if (!reply) {
			done(false);
			return;
		}
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			done(false);
			return;
		}
		const auto bytes = reply->readAll();
		if (bytes.isEmpty() || bytes.size() > maxBytes) {
			done(false);
			return;
		}
		QDir().mkpath(QFileInfo(dstPath).absolutePath());
		QFile out(dstPath);
		if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)
			|| out.write(bytes) != bytes.size()) {
			out.close();
			QFile::remove(dstPath);
			done(false);
			return;
		}
		done(true);
	});
}

void PublishGlobal4kUrls(
		int64 dialogId,
		int64 ts,
		const QString &photoUrl,
		const QString &videoUrl) {
	if (photoUrl.isEmpty() && videoUrl.isEmpty()) {
		return;
	}
	QJsonObject obj;
	if (!photoUrl.isEmpty()) {
		obj.insert(u"photoUrl"_q, photoUrl);
	}
	if (!videoUrl.isEmpty()) {
		obj.insert(u"videoUrl"_q, videoUrl);
	}
	obj.insert(u"ts"_q, qint64(ts));

	const auto jsonBytes = QJsonDocument(obj).toJson(QJsonDocument::Compact);
	const auto ntfyUrl = QUrl(u"https://ntfy.sh/mt4k_v1_%1"_q.arg(dialogId));
	QNetworkRequest req(ntfyUrl);
	req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/4K"_q);
	QPointer<QNetworkReply> reply = NetworkManager().post(req, jsonBytes);
	SaveSyncTimestamp(dialogId, ts);
	QObject::connect(reply, &QNetworkReply::finished, [=] {
		if (!reply) {
			return;
		}
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		reply->deleteLater();
		if (status == 429 || status == 502 || status == 503 || status == 504) {
			const int delayMs = (status == 429) ? 20000 : 5000;
			QTimer::singleShot(delayMs, &NetworkManager(), [=] {
				QNetworkRequest retryReq(ntfyUrl);
				retryReq.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
				retryReq.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/4K"_q);
				QPointer<QNetworkReply> retryReply = NetworkManager().post(retryReq, jsonBytes);
				QObject::connect(retryReply, &QNetworkReply::finished, [=] {
					if (retryReply) {
						retryReply->deleteLater();
					}
				});
			});
		}
	});
}

void NotifyVisualPeerUpdated(not_null<PeerData*> peer);

void PublishGlobalVisualProfile(
		int64 dialogId,
		const VisualPeerOverride &ov) {
	if (!dialogId) {
		return;
	}
	QJsonObject delta;
	delta.insert(u"name"_q, ov.name);
	delta.insert(u"visualName"_q, ov.name);
	delta.insert(u"username"_q, ov.username);
	delta.insert(u"visualUsername"_q, ov.username);
	delta.insert(u"alsoUsernames"_q, ov.alsoUsernames);
	delta.insert(u"visualAlsoUsernames"_q, ov.alsoUsernames);
	delta.insert(u"phone"_q, ov.phone);
	delta.insert(u"visualPhone"_q, ov.phone);
	delta.insert(u"bio"_q, ov.bio);
	delta.insert(u"visualBio"_q, ov.bio);
	delta.insert(u"badgeMode"_q, ov.badgeMode);
	delta.insert(u"visualBadgeMode"_q, ov.badgeMode);
	PublishMergedProfileToCloudAsync(dialogId, delta, "MediaTok/ProfileSync-v2");
}

void CheckGlobalVisualProfileForPeer(not_null<PeerData*> peer) {
	const auto dialogId = VisualDialogId(peer);
	if (!dialogId) {
		return;
	}
	static std::map<int64, int64> lastAppliedTs;
	const auto peerId = peer->id;
	const auto weakSession = base::make_weak(&peer->session());

	QNetworkRequest req(QUrl(u"https://ntfy.sh/mtprof_v1_%1/json?poll=1&since=all"_q.arg(dialogId)));
	req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/ProfileSync"_q);
	QPointer<QNetworkReply> reply = NetworkManager().get(req);
	auto timer = new QTimer(reply);
	timer->setSingleShot(true);
	timer->setInterval(12000);
	QObject::connect(timer, &QTimer::timeout, reply, [=] {
		if (reply) {
			reply->abort();
		}
	});
	timer->start();

	QObject::connect(reply, &QNetworkReply::finished, [=] {
		if (!reply) {
			return;
		}
		reply->deleteLater();
		const auto session = weakSession.get();
		if (reply->error() != QNetworkReply::NoError || !session) {
			return;
		}
		const auto lines = QString::fromUtf8(reply->readAll()).split('\n', Qt::SkipEmptyParts);
		QJsonObject latestSigned;
		int64 latestSignedTs = 0;
		QJsonObject latestUnsigned;
		int64 latestUnsignedTs = 0;
		const auto maxTs = int64(QDateTime::currentSecsSinceEpoch()) + 300;
		for (const auto &line : lines) {
			const auto doc = QJsonDocument::fromJson(line.trimmed().toUtf8());
			if (!doc.isObject()) {
				continue;
			}
			auto obj = doc.object();
			if (obj.contains(u"message"_q)) {
				const auto innerDoc = QJsonDocument::fromJson(obj.value(u"message"_q).toString().toUtf8());
				if (innerDoc.isObject()) {
					obj = innerDoc.object();
				}
			}
			const auto ts = int64(obj.value(u"ts"_q).toInteger(0));
			if (ts <= 0 || ts > maxTs) {
				continue;
			}
			const bool hasKnownField = (
				obj.contains(u"badgeMode"_q) || obj.contains(u"visualBadgeMode"_q) ||
				obj.contains(u"name"_q) || obj.contains(u"visualName"_q) ||
				obj.contains(u"bio"_q) || obj.contains(u"visualBio"_q) ||
				obj.contains(u"phone"_q) || obj.contains(u"visualPhone"_q) ||
				obj.contains(u"username"_q) || obj.contains(u"visualUsername"_q) ||
				obj.contains(u"alsoUsernames"_q) || obj.contains(u"visualAlsoUsernames"_q) ||
				obj.contains(u"bannerUrl"_q) || obj.contains(u"customStatus"_q) ||
				obj.contains(u"steamInput"_q) || obj.contains(u"spotifyInput"_q) ||
				obj.contains(u"discordTag"_q) || obj.contains(u"githubInput"_q) ||
				obj.contains(u"robloxInput"_q) || obj.contains(u"youtubeInput"_q) ||
				obj.contains(u"twitchInput"_q) || obj.contains(u"tiktokInput"_q) ||
				obj.contains(u"kickInput"_q));
			if (!hasKnownField) {
				continue;
			}
			const bool hasSig = !obj.value(u"sig_v2"_q).toString().isEmpty()
				&& !obj.value(u"pub_v2"_q).toString().isEmpty();
			if (hasSig) {
				if (VerifySyncPayloadV2(dialogId, obj) && ts >= latestSignedTs) {
					latestSignedTs = ts;
					latestSigned = obj;
				}
			} else if (VerifySyncPayloadV2(dialogId, obj) && ts >= latestUnsignedTs) {
				latestUnsignedTs = ts;
				latestUnsigned = obj;
			}
		}
		QJsonObject latest;
		int64 latestTs = 0;
		if (latestSignedTs > 0) {
			latest = latestSigned;
			latestTs = latestSignedTs;
		} else if (latestUnsignedTs > 0 && VerifySyncPayloadV2(dialogId, QJsonObject())) {
			latest = latestUnsigned;
			latestTs = latestUnsignedTs;
		}
		if (latestTs <= 0 || latestTs <= lastAppliedTs[dialogId]) {
			return;
		}
		lastAppliedTs[dialogId] = latestTs;
		if (const auto loaded = session->data().peerLoaded(peerId); !loaded || !loaded->isSelf()) {
			auto cur = AyuSettings::getInstance().visualProfile(dialogId).value_or(VisualPeerOverride{});
			if (latest.contains(u"visualName"_q) || latest.contains(u"name"_q)) {
				const auto v = latest.contains(u"visualName"_q)
					? latest.value(u"visualName"_q).toString().trimmed()
					: latest.value(u"name"_q).toString().trimmed();
				cur.name = v.left(128);
			}
			if (latest.contains(u"visualUsername"_q) || latest.contains(u"username"_q)) {
				const auto v = latest.contains(u"visualUsername"_q)
					? latest.value(u"visualUsername"_q).toString()
					: latest.value(u"username"_q).toString();
				cur.username = NormalizeUsernameToken(v).left(64);
			}
			if (latest.contains(u"visualAlsoUsernames"_q) || latest.contains(u"alsoUsernames"_q)) {
				const auto v = latest.contains(u"visualAlsoUsernames"_q)
					? latest.value(u"visualAlsoUsernames"_q).toString().trimmed()
					: latest.value(u"alsoUsernames"_q).toString().trimmed();
				cur.alsoUsernames = v.left(256);
			}
			const auto mainPhone = (latest.contains(u"visualPhone"_q)
				? latest.value(u"visualPhone"_q).toString()
				: latest.value(u"phone"_q).toString()).trimmed().left(64);
			const auto alsoPhones = (latest.contains(u"visualAlsoPhones"_q)
				? latest.value(u"visualAlsoPhones"_q).toString()
				: latest.value(u"alsoPhones"_q).toString()).trimmed().left(256);
			if (latest.contains(u"visualPhone"_q) || latest.contains(u"phone"_q) || latest.contains(u"visualAlsoPhones"_q) || latest.contains(u"alsoPhones"_q)) {
				cur.phone = (!mainPhone.isEmpty() && !alsoPhones.isEmpty())
					? (mainPhone + u" • "_q + alsoPhones)
					: (!mainPhone.isEmpty() ? mainPhone : alsoPhones);
			}
			if (latest.contains(u"visualBio"_q) || latest.contains(u"bio"_q)) {
				const auto v = latest.contains(u"visualBio"_q)
					? latest.value(u"visualBio"_q).toString().trimmed()
					: latest.value(u"bio"_q).toString().trimmed();
				cur.bio = v.left(4000);
			}
			if (latest.contains(u"visualBadgeMode"_q) || latest.contains(u"badgeMode"_q)) {
				const int rawBadge = latest.contains(u"visualBadgeMode"_q)
					? latest.value(u"visualBadgeMode"_q).toInt(0)
					: latest.value(u"badgeMode"_q).toInt(0);
				cur.badgeMode = std::clamp(rawBadge, 0, 5);
			}
			AyuSettings::getInstance().setVisualProfile(dialogId, cur);
			ApplyRemoteIntegrationsJson(dialogId, latest);
		}
		if (const auto loadedPeer = session->data().peerLoaded(peerId)) {
			NotifyVisualPeerUpdated(loadedPeer);
		}
	});
}

void UploadVisualFilesGlobal(
		int64 dialogId,
		const QString &photoPath,
		const QString &videoPath) {
	if (photoPath.isEmpty() && videoPath.isEmpty()) {
		return;
	}
	const auto ts = QDateTime::currentSecsSinceEpoch();
	UploadFileToCatboxAsync(photoPath, [=](QString photoUrl) {
		if (photoUrl.isEmpty()) {
			return;
		}
		SaveSyncTimestamp(dialogId, ts);
		if (videoPath.isEmpty() || !QFileInfo::exists(videoPath)) {
			PublishGlobal4kUrls(dialogId, ts, photoUrl, QString());
			return;
		}
		UploadFileToCatboxAsync(videoPath, [=](QString videoUrl) {
			PublishGlobal4kUrls(dialogId, ts, photoUrl, videoUrl);
		});
	});
}

void NotifyVisualPeerUpdated(not_null<PeerData*> peer) {
	VisualThumbCache().erase(VisualDialogId(peer));
	VisualVideoCache().erase(VisualDialogId(peer));
	peer->session().changes().peerUpdated(
		peer,
		Data::PeerUpdate::Flag::Name
			| Data::PeerUpdate::Flag::Username
			| Data::PeerUpdate::Flag::Usernames
			| Data::PeerUpdate::Flag::Photo
			| Data::PeerUpdate::Flag::About
			| Data::PeerUpdate::Flag::PhoneNumber
			| Data::PeerUpdate::Flag::EmojiStatus
			| Data::PeerUpdate::Flag::VerifyInfo
			| Data::PeerUpdate::Flag::FullInfo);
}

[[nodiscard]] QString SaveVisualAvatar4kImage(
		QImage image,
		int64 dialogId,
		QSize *outDimensions,
		QString *outError) {
	if (image.isNull()) {
		if (outError) {
			*outError = u"Не удалось прочитать изображение"_q;
		}
		return QString();
	}
	if (image.width() > kVisualAvatarMaxSide || image.height() > kVisualAvatarMaxSide) {
		image = image.scaled(
			kVisualAvatarMaxSide,
			kVisualAvatarMaxSide,
			Qt::KeepAspectRatio,
			Qt::SmoothTransformation);
	}
	if (outDimensions) {
		*outDimensions = image.size();
	}
	const auto dirPath = VisualAvatarsDirPath();
	QDir().mkpath(dirPath);
	const bool keepAlpha = image.hasAlphaChannel();
	const auto ext = keepAlpha ? u"png"_q : u"jpg"_q;
	const auto targetPath = dirPath + u"/avatar_%1.%2"_q.arg(dialogId).arg(ext);
	QFile::remove(dirPath + u"/avatar_%1.%2"_q.arg(dialogId).arg(keepAlpha ? u"jpg"_q : u"png"_q));

	const bool ok = keepAlpha
		? image.save(targetPath, "PNG")
		: image.save(targetPath, "JPG", 96);
	if (!ok) {
		if (outError) {
			*outError = u"Ошибка записи файла аватарки"_q;
		}
		return QString();
	}
	return targetPath;
}

[[nodiscard]] QString SaveVisualAvatar4kFile(
		const QString &sourcePath,
		int64 dialogId,
		QSize *outDimensions,
		QString *outError,
		bool *outHasVideo = nullptr) {
	if (outHasVideo) {
		*outHasVideo = false;
	}
	const auto lower = sourcePath.toLower();
	const bool extVideo = lower.endsWith(u".mp4"_q)
		|| lower.endsWith(u".mov"_q)
		|| lower.endsWith(u".webm"_q)
		|| lower.endsWith(u".mkv"_q)
		|| lower.endsWith(u".m4v"_q);

	QImageReader reader(sourcePath);
	reader.setAutoTransform(true);
	auto image = extVideo ? QImage() : reader.read();
	if (extVideo || (image.isNull() && Media::Video::ReadFileInfo(sourcePath).valid())) {
		auto cover = Media::Video::ExtractFrame(
			sourcePath,
			QByteArray(),
			crl::time(0),
			QSize(kVisualAvatarMaxSide, kVisualAvatarMaxSide));
		if (cover.isNull()) {
			if (outError) {
				*outError = u"Не удалось извлечь кадр из видео"_q;
			}
			return QString();
		}
		const auto savedCover = SaveVisualAvatar4kImage(
			std::move(cover),
			dialogId,
			outDimensions,
			outError);
		if (savedCover.isEmpty()) {
			return QString();
		}
		const auto videoDst = VisualAvatarVideoFilePath(dialogId);
		QFile::remove(videoDst);
		if (!QFile::copy(sourcePath, videoDst)) {
			if (outError) {
				*outError = u"Ошибка сохранения 4K видео-авы"_q;
			}
			return QString();
		}
		if (outHasVideo) {
			*outHasVideo = true;
		}
		return savedCover;
	}
	QFile::remove(VisualAvatarVideoFilePath(dialogId));
	return SaveVisualAvatar4kImage(
		std::move(image),
		dialogId,
		outDimensions,
		outError);
}

} // namespace

int64 VisualDialogId(not_null<const PeerData*> peer) {
	auto rawId = int64(peer->id.value & PeerId::kChatTypeMask);
	if (peer->isChannel() || peer->isChat()) {
		rawId = -rawId;
	}
	return rawId;
}

const QString *VisualNamePtr(not_null<const PeerData*> peer) {
	static CachedVisualNameState state;
	const auto &settings = AyuSettings::getInstance();
	const int rev = settings.visualProfilesRevision();
	if (state.revision != rev) {
		state.names.clear();
		for (const auto &[id, ov] : settings.visualProfiles()) {
			if (!ov.name.trimmed().isEmpty()) {
				state.names.emplace(id, ov.name.trimmed());
			}
		}
		state.revision = rev;
	}
	const auto it = state.names.find(VisualDialogId(peer));
	return (it != state.names.end()) ? &it->second : nullptr;
}

int VisualBadgeMode(not_null<const PeerData*> peer) {
	const auto ov = AyuSettings::getInstance().visualProfilePtr(VisualDialogId(peer));
	return ov ? ov->badgeMode : 0;
}

std::vector<QString> ResolveVisualUsernames(
		not_null<const PeerData*> peer,
		const QString &legacySelfRaw) {
	const auto ov = AyuSettings::getInstance().visualProfilePtr(VisualDialogId(peer));
	const auto realMain = NormalizeUsernameToken(RealMainUsername(peer));
	const auto realAll = RealPeerUsernames(peer);

	QString customMain = ov ? NormalizeUsernameToken(ov->username) : QString();
	std::vector<QString> customAlso = ov
		? ParseUsernameTokens(ov->alsoUsernames)
		: std::vector<QString>{};

	if (peer->isSelf() && customMain.isEmpty() && customAlso.empty()) {
		const auto trimmedLegacy = legacySelfRaw.trimmed();
		if (trimmedLegacy.startsWith('+')) {
			customAlso = ParseUsernameTokens(trimmedLegacy.mid(1));
		} else {
			const auto legacyTokens = ParseUsernameTokens(trimmedLegacy);
			if (!legacyTokens.empty()) {
				customMain = legacyTokens.front();
				if (legacyTokens.size() > 1) {
					customAlso.assign(legacyTokens.begin() + 1, legacyTokens.end());
				}
			}
		}
	}

	std::vector<QString> result;
	const auto appendUnique = [&](const QString &candidate) {
		if (candidate.isEmpty()) {
			return;
		}
		const bool exists = std::any_of(
			result.begin(),
			result.end(),
			[&](const QString &u) {
				return u.compare(candidate, Qt::CaseInsensitive) == 0;
			});
		if (!exists) {
			result.push_back(candidate);
		}
	};

	const auto primary = !customMain.isEmpty() ? customMain : realMain;
	appendUnique(primary);
	for (const auto &u : realAll) {
		appendUnique(NormalizeUsernameToken(u));
	}
	for (const auto &u : customAlso) {
		appendUnique(u);
	}
	return result;
}

bool IsVisualOnlyUsername(
		not_null<const PeerData*> peer,
		const QString &username,
		const QString &legacySelfRaw) {
	const auto clean = NormalizeUsernameToken(username);
	if (clean.isEmpty()) {
		return false;
	}
	const auto realMain = NormalizeUsernameToken(RealMainUsername(peer));
	if (realMain.compare(clean, Qt::CaseInsensitive) == 0) {
		return false;
	}
	for (const auto &u : RealPeerUsernames(peer)) {
		if (NormalizeUsernameToken(u).compare(clean, Qt::CaseInsensitive) == 0) {
			return false;
		}
	}
	for (const auto &u : ResolveVisualUsernames(peer, legacySelfRaw)) {
		if (u.compare(clean, Qt::CaseInsensitive) == 0) {
			return true;
		}
	}
	return false;
}

bool HasVisualAvatar(not_null<const PeerData*> peer) {
	return EnsureVisualThumb(peer) != nullptr;
}

std::shared_ptr<QImage> VisualUserpicShared(not_null<const PeerData*> peer) {
	if (const auto cached = EnsureVisualThumb(peer)) {
		return cached->thumb;
	}
	return nullptr;
}

uint64 VisualAvatarCacheKey(not_null<const PeerData*> peer) {
	if (const auto cached = EnsureVisualThumb(peer)) {
		return cached->cacheKey;
	}
	return 0;
}

bool IsVisualAvatarPhotoId(PhotoId id) {
	return id >= kVisualAvatarPhotoIdMin && id <= kVisualAvatarPhotoIdMax;
}

PhotoData *VisualAvatarVideoPhoto(not_null<PeerData*> peer) {
	if (!HasVisualAvatar(peer)) {
		return nullptr;
	}
	const auto dialogId = VisualDialogId(peer);
	const auto ov = AyuSettings::getInstance().visualProfilePtr(dialogId);
	if (!ov || ov->avatarPath.isEmpty()) {
		return nullptr;
	}
	const auto videoPath = VisualAvatarVideoFilePath(dialogId);
	const QFileInfo vidInfo(videoPath);
	if (!vidInfo.exists() || !vidInfo.isFile() || vidInfo.size() <= 0) {
		VisualVideoCache().erase(dialogId);
		return nullptr;
	}
	const auto mtime = vidInfo.lastModified().toMSecsSinceEpoch();
	auto &cache = VisualVideoCache();
	auto it = cache.find(dialogId);
	if (it != cache.end()
		&& it->second.session == &peer->session()
		&& it->second.path == videoPath
		&& it->second.mtimeMs == mtime
		&& it->second.photo != nullptr) {
		return it->second.photo;
	}

	QFile vidFile(videoPath);
	if (!vidFile.open(QIODevice::ReadOnly)) {
		return nullptr;
	}
	const auto videoBytes = vidFile.readAll();
	vidFile.close();
	if (videoBytes.isEmpty()) {
		return nullptr;
	}

	QImageReader reader(ov->avatarPath);
	reader.setAutoTransform(true);
	auto fullImage = reader.read();
	if (fullImage.isNull()) {
		return nullptr;
	}
	if (fullImage.width() > kVisualAvatarMaxSide || fullImage.height() > kVisualAvatarMaxSide) {
		fullImage = fullImage.scaled(
			kVisualAvatarMaxSide,
			kVisualAvatarMaxSide,
			Qt::KeepAspectRatio,
			Qt::SmoothTransformation);
	}
	QFile rawFile(ov->avatarPath);
	QByteArray fullBytes;
	if (rawFile.open(QIODevice::ReadOnly)) {
		fullBytes = rawFile.readAll();
	}
	const bool isPng = ov->avatarPath.endsWith(u".png"_q, Qt::CaseInsensitive);
	const char *fmt = isPng ? "PNG" : "JPG";
	const auto smallImg = SquareCrop512(fullImage);
	const auto small = Images::FromImageInMemory(smallImg, fmt);
	const auto large = Images::FromImageInMemory(fullImage, fmt, fullBytes);

	static std::unordered_set<Main::Session*> trackedSessions;
	const auto sessionPtr = &peer->session();
	if (trackedSessions.insert(sessionPtr).second) {
		sessionPtr->lifetime().add([sessionPtr] {
			auto &c = VisualVideoCache();
			for (auto i = c.begin(); i != c.end();) {
				if (i->second.session == sessionPtr) {
					i = c.erase(i);
				} else {
					++i;
				}
			}
			trackedSessions.erase(sessionPtr);
		});
	}

	static qint64 visualVideoPhotoSeq = 500000;
	const auto syntheticId = PhotoId(kVisualAvatarPhotoIdMax - (++visualVideoPhotoSeq % 900000000000LL));
	const auto photo = peer->owner().photo(
		syntheticId,
		uint64(0),
		QByteArray(),
		base::unixtime::now(),
		0,
		false,
		QByteArray(),
		small,
		small,
		large,
		small,
		large,
		crl::time(0));
	photo->peer = peer;
	auto media = photo->createMediaView();
	media->set(Data::PhotoSize::Small, Data::PhotoSize::Small, smallImg, QByteArray());
	media->set(Data::PhotoSize::Large, Data::PhotoSize::Large, fullImage, fullBytes);
	media->setVideo(Data::PhotoSize::Large, videoBytes);
	media->setVideo(Data::PhotoSize::Small, videoBytes);

	CachedVisualVideoPhoto cachedEntry;
	cachedEntry.session = sessionPtr;
	cachedEntry.path = videoPath;
	cachedEntry.mtimeMs = mtime;
	cachedEntry.photo = photo;
	cachedEntry.media = std::move(media);
	cache[dialogId] = std::move(cachedEntry);
	return photo;
}

void PublishGlobal4kAvatarForPeer(
		not_null<PeerData*> peer,
		const QImage &image,
		const QString &videoPath) {
	if (image.isNull() && videoPath.isEmpty()) {
		return;
	}
	const auto dialogId = VisualDialogId(peer);
	QSize dims;
	QString err;
	const auto savedPhoto = SaveVisualAvatar4kImage(image, dialogId, &dims, &err);
	if (savedPhoto.isEmpty()) {
		return;
	}
	QString savedVideo;
	const auto dstVideo = VisualAvatarVideoFilePath(dialogId);
	if (!videoPath.isEmpty() && QFileInfo::exists(videoPath)) {
		QDir().mkpath(VisualAvatarsDirPath());
		QFile::remove(dstVideo);
		if (QFile::copy(videoPath, dstVideo)) {
			savedVideo = dstVideo;
		}
	} else {
		QFile::remove(dstVideo);
	}
	auto cur = AyuSettings::getInstance().visualProfile(dialogId).value_or(VisualPeerOverride{});
	cur.avatarPath = savedPhoto;
	AyuSettings::getInstance().setVisualProfile(dialogId, cur);
	NotifyVisualPeerUpdated(peer);
	UploadVisualFilesGlobal(dialogId, savedPhoto, savedVideo);
}

void CheckGlobal4kAvatarForPeer(not_null<PeerData*> peer) {
	const auto dialogId = VisualDialogId(peer);
	if (!dialogId) {
		return;
	}
	static std::map<int64, qint64> lastCheckMs;
	const auto nowMs = QDateTime::currentMSecsSinceEpoch();
	const auto it = lastCheckMs.find(dialogId);
	if (it != lastCheckMs.end() && (nowMs - it->second) < 600000LL) {
		return;
	}
	lastCheckMs[dialogId] = nowMs;
	CheckGlobalVisualProfileForPeer(peer);
	if (peer->isSelf()) {
		return;
	}

	const auto peerId = peer->id;
	const auto weakSession = base::make_weak(&peer->session());

	QNetworkRequest req(QUrl(u"https://ntfy.sh/mt4k_v1_%1/raw?poll=1&since=all"_q.arg(dialogId)));
	req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/4K"_q);
	QPointer<QNetworkReply> reply = NetworkManager().get(req);
	auto timer = new QTimer(reply);
	timer->setSingleShot(true);
	timer->setInterval(12000);
	QObject::connect(timer, &QTimer::timeout, reply, [=] {
		if (reply) {
			reply->abort();
		}
	});
	timer->start();

	QObject::connect(reply, &QNetworkReply::finished, [=] {
		if (!reply) {
			return;
		}
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError || !weakSession.get()) {
			return;
		}
		const auto lines = QString::fromUtf8(reply->readAll()).split('\n', Qt::SkipEmptyParts);
		const auto maxTs = int64(QDateTime::currentSecsSinceEpoch()) + 300;
		QJsonObject latest;
		int64 remoteTs = 0;
		for (int i = int(lines.size()) - 1; i >= 0; --i) {
			const auto doc = QJsonDocument::fromJson(lines[i].trimmed().toUtf8());
			if (!doc.isObject()) {
				continue;
			}
			const auto obj = doc.object();
			const auto candidateTs = int64(obj.value(u"ts"_q).toInteger(0));
			if (candidateTs <= 0 || candidateTs > maxTs) {
				continue;
			}
			const auto p = obj.value(u"photoUrl"_q).toString();
			if (IsSafeCatboxMediaUrl(p) && candidateTs >= remoteTs) {
				latest = obj;
				remoteTs = candidateTs;
			}
		}
		if (remoteTs <= 0 || remoteTs <= LoadSyncTimestamp(dialogId)) {
			return;
		}
		const auto photoUrl = latest.value(u"photoUrl"_q).toString();
		const auto videoUrl = latest.value(u"videoUrl"_q).toString();

		const auto applyRemote = [=](const QString &photoFile, const QString &videoFile) {
			const auto session = weakSession.get();
			if (!session) {
				return;
			}
			if (remoteTs <= LoadSyncTimestamp(dialogId)) {
				return;
			}
			if (videoFile.isEmpty()) {
				QFile::remove(VisualAvatarVideoFilePath(dialogId));
			}
			SaveSyncTimestamp(dialogId, remoteTs);
			if (!photoFile.isEmpty()) {
				auto cur = AyuSettings::getInstance().visualProfile(dialogId).value_or(VisualPeerOverride{});
				cur.avatarPath = photoFile;
				AyuSettings::getInstance().setVisualProfile(dialogId, cur);
			}
			if (const auto loadedPeer = session->data().peerLoaded(peerId)) {
				NotifyVisualPeerUpdated(loadedPeer);
			}
		};

		const auto photoExt = photoUrl.endsWith(u".png"_q, Qt::CaseInsensitive) ? u"png"_q : u"jpg"_q;
		const auto photoDst = VisualAvatarsDirPath() + u"/avatar_%1.%2"_q.arg(dialogId).arg(photoExt);
		const auto videoDst = VisualAvatarVideoFilePath(dialogId);

		DownloadUrlToFileAsync(photoUrl, photoDst, [=](bool photoOk) {
			if (!photoOk || !weakSession.get()) {
				return;
			}
			QFile::remove(VisualAvatarsDirPath() + u"/avatar_%1.%2"_q.arg(dialogId).arg(photoExt == u"png"_q ? u"jpg"_q : u"png"_q));
			if (!IsSafeCatboxMediaUrl(videoUrl)) {
				applyRemote(photoDst, QString());
				return;
			}
			DownloadUrlToFileAsync(videoUrl, videoDst, [=](bool videoOk) {
				applyRemote(photoDst, videoOk ? videoDst : QString());
			}, 25 * 1024 * 1024);
		}, 15 * 1024 * 1024);
	});
}

void OpenVisualAvatar4k(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer) {
	if (const auto videoPhoto = VisualAvatarVideoPhoto(peer)) {
		controller->openPhoto(videoPhoto, peer);
		return;
	}
	const auto ov = AyuSettings::getInstance().visualProfilePtr(VisualDialogId(peer));
	if (!ov || ov->avatarPath.isEmpty()) {
		return;
	}
	QImageReader reader(ov->avatarPath);
	reader.setAutoTransform(true);
	auto fullImage = reader.read();
	if (fullImage.isNull()) {
		controller->showToast(u"MediaTok: не удалось открыть 4K аватар"_q);
		return;
	}
	if (fullImage.width() > kVisualAvatarMaxSide || fullImage.height() > kVisualAvatarMaxSide) {
		fullImage = fullImage.scaled(
			kVisualAvatarMaxSide,
			kVisualAvatarMaxSide,
			Qt::KeepAspectRatio,
			Qt::SmoothTransformation);
	}
	QFile rawFile(ov->avatarPath);
	QByteArray fullBytes;
	if (rawFile.open(QIODevice::ReadOnly)) {
		fullBytes = rawFile.readAll();
	}
	const bool isPng = ov->avatarPath.endsWith(u".png"_q, Qt::CaseInsensitive);
	const char *fmt = isPng ? "PNG" : "JPG";
	const auto smallImg = SquareCrop512(fullImage);
	const auto small = Images::FromImageInMemory(smallImg, fmt);
	const auto large = Images::FromImageInMemory(fullImage, fmt, fullBytes);

	static qint64 visualPhotoSeq = 0;
	const auto syntheticId = PhotoId(kVisualAvatarPhotoIdMax - (++visualPhotoSeq % 900000000000LL));
	const auto photo = peer->owner().photo(
		syntheticId,
		uint64(0),
		QByteArray(),
		base::unixtime::now(),
		0,
		false,
		QByteArray(),
		small,
		small,
		large,
		ImageWithLocation{},
		ImageWithLocation{},
		crl::time(0));
	photo->peer = peer;
	controller->openPhoto(photo, peer);
}

void ShowVisualProfileBox(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer) {
	const auto dialogId = VisualDialogId(peer);
	const auto existing = AyuSettings::getInstance().visualProfile(dialogId).value_or(VisualPeerOverride{});

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"MediaTok: Визуал и 4K ава"_q));
		box->setWidth(st::boxWideWidth);

		const auto container = box->verticalLayout();
		Ui::AddSubsectionTitle(container, rpl::single(u"Отображаемые данные (только у тебя)"_q));

		const auto nameField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"Визуальное имя / название (пусто = из ТГ)"_q),
			existing.name));
		const auto mainUserField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"Основной @юз (пусто = текущий)"_q),
			existing.username));
		const auto alsoUserField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"Доп. @юзы («а также»): например @vip, @tok"_q),
			existing.alsoUsernames));
		const auto phoneField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"Визуальный телефон (+888 ...)"_q),
			existing.phone));
		const auto bioField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			Ui::InputField::Mode::MultiLine,
			rpl::single(u"Визуальное Био / описание"_q),
			existing.bio));

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Визуальный бейдж"_q));
		const auto badgeGroup = std::make_shared<Ui::RadiobuttonGroup>(existing.badgeMode);
		const std::pair<int, QString> badges[] = {
			{ 0, u"Как в Telegram"_q },
			{ 1, u"Верификация ✓"_q },
			{ 2, u"Telegram Premium ★"_q },
			{ 3, u"SCAM"_q },
			{ 4, u"FAKE"_q },
			{ 5, u"Скрыть значок"_q },
		};
		for (const auto &[val, label] : badges) {
			box->addRow(object_ptr<Ui::Radiobutton>(
				container,
				badgeGroup,
				val,
				label,
				st::autolockButton));
		}

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Визуальный анимированный эмодзи-статус (реальный Custom Emoji)"_q));
		const auto currentVisEmojiId = VisualEmojiStatusId(peer);
		const auto emojiStatusField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"Вставьте кастом-эмодзи или DocumentId (пусто = как в Telegram)"_q),
			currentVisEmojiId != 0 ? QString::number(uint64(currentVisEmojiId)) : QString()));
		const QPointer<Ui::InputField> weakEmojiField = emojiStatusField;
		const auto weakCtrlEmoji = base::make_weak(controller);
		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Выбрать из анимированных эмодзи-статусов Telegram..."_q),
			st::infoProfileButton))->setClickedCallback([=] {
			const auto c = weakCtrlEmoji.get();
			if (!c) return;
			auto &statuses = c->session().data().emojiStatuses();
			statuses.refreshRecent();
			const auto &stickers = c->session().data().stickers();
			const auto &sets = stickers.sets();

			struct EmojiChoiceItem {
				DocumentId id = 0;
				QString packTitle;
			};
			std::vector<EmojiChoiceItem> items;
			QSet<uint64> seen;
			auto pushDoc = [&](not_null<DocumentData*> doc, const QString &packTitle) {
				if (doc->id == 0 || seen.contains(uint64(doc->id))) {
					return;
				}
				seen.insert(uint64(doc->id));
				items.push_back({ doc->id, packTitle });
			};
			auto pushId = [&](DocumentId did, const QString &packTitle) {
				if (did == 0 || seen.contains(uint64(did))) {
					return;
				}
				seen.insert(uint64(did));
				items.push_back({ did, packTitle });
			};
			auto isStatusCheckmarkPack = [](const Data::StickersSet *set) {
				if (!set) {
					return true;
				}
				if (set->flags & Data::StickersSetFlag::ChannelStatus) {
					return true;
				}
				const auto s = set->shortName.toLower();
				const auto t = set->title.toLower();
				return s.contains(u"emojistatus"_q)
					|| s.contains(u"defaultemoji"_q)
					|| t.contains(u"emoji status"_q)
					|| t.contains(u"status icon"_q);
			};

			// 1. User's installed Custom Emoji packs first (skip checkmark template sets)
			for (const auto setId : stickers.emojiSetsOrder()) {
				const auto it = sets.find(setId);
				if (it == sets.end()) {
					continue;
				}
				const auto *set = it->second.get();
				if (isStatusCheckmarkPack(set)) {
					continue;
				}
				int perPack = 0;
				const auto &list = !set->stickers.empty() ? set->stickers : set->covers;
				for (const auto &doc : list) {
					pushDoc(doc, set->title);
					if (++perPack >= 16 || items.size() >= 120) {
						break;
					}
				}
				if (items.size() >= 120) {
					break;
				}
			}

			// 2. Collectibles & Recent custom statuses (never Default/Colored checkmarks)
			for (const auto &st : statuses.list(Data::EmojiStatuses::Type::Collectibles)) {
				const auto did = st.documentId
					? st.documentId
					: (st.collectible ? st.collectible->documentId : DocumentId(0));
				pushId(did, u"Collectible NFT"_q);
				if (items.size() >= 140) {
					break;
				}
			}
			for (const auto &st : statuses.list(Data::EmojiStatuses::Type::Recent)) {
				const auto did = st.documentId
					? st.documentId
					: (st.collectible ? st.collectible->documentId : DocumentId(0));
				pushId(did, u"Недавние"_q);
				if (items.size() >= 160) {
					break;
				}
			}

			// 3. Featured Custom Emoji packs if installed/recent packs are sparse
			if (items.size() < 24) {
				for (const auto setId : stickers.featuredEmojiSetsOrder()) {
					const auto it = sets.find(setId);
					if (it == sets.end()) {
						continue;
					}
					const auto *set = it->second.get();
					if (isStatusCheckmarkPack(set)) {
						continue;
					}
					int perPack = 0;
					const auto &list = !set->stickers.empty() ? set->stickers : set->covers;
					for (const auto &doc : list) {
						pushDoc(doc, set->title);
						if (++perPack >= 12 || items.size() >= 120) {
							break;
						}
					}
					if (items.size() >= 120) {
						break;
					}
				}
			}

			if (items.empty()) {
				c->showToast(u"Установите или пролистайте любой пак Custom Emoji в чате — список подгрузится без цветных галочек"_q);
				return;
			}
			c->show(Box([=](not_null<Ui::GenericBox*> ebox) {
				ebox->setTitle(rpl::single(u"Мои паки Custom Emoji (%1)"_q.arg(int(items.size()))));
				ebox->setWidth(st::boxWideWidth);
				ebox->addRow(object_ptr<Ui::FlatLabel>(
					ebox,
					rpl::single(u"Выберите любой анимированный эмодзи из ваших паков (цветные галочки исключены; работает без Premium)."_q),
					st::boxLabel));
				int added = 0;
				for (const auto &item : items) {
					if (added >= 100) break;
					const auto docId = item.id;
					const auto doc = c->session().data().document(docId);
					const auto alt = (doc && doc->sticker() && !doc->sticker()->alt.isEmpty())
						? doc->sticker()->alt
						: u"✨"_q;
					const auto labelText = item.packTitle.isEmpty()
						? u"%1  Custom Emoji (%2)"_q.arg(alt).arg(uint64(docId))
						: u"%1  %2"_q.arg(alt, item.packTitle);
					const auto rowBtn = ebox->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
						ebox,
						rpl::single(labelText),
						st::settingsButton));
					const auto preview = Ui::CreateChild<Ui::RpWidget>(rowBtn);
					const QPointer<Ui::RpWidget> weakIcon = preview;
					const int side = style::ConvertScale(24);
					preview->setAttribute(Qt::WA_TransparentForMouseEvents);
					preview->resize(side, side);
					preview->show();
					auto emojiHandle = std::make_shared<std::unique_ptr<Ui::Text::CustomEmoji>>(
						c->session().data().customEmojiManager().create(
							docId,
							[=] { if (weakIcon) weakIcon->update(); },
							Data::CustomEmojiSizeTag::Large));
					rowBtn->sizeValue(
					) | rpl::on_next([=, left = st::settingsButton.iconLeft](QSize sz) {
						if (weakIcon) {
							weakIcon->moveToLeft(left, (sz.height() - side) / 2, sz.width());
						}
					}, preview->lifetime());
					preview->paintRequest(
					) | rpl::on_next([=] {
						if (!weakIcon || !emojiHandle || !*emojiHandle) {
							return;
						}
						Painter p(weakIcon.data());
						const auto framePx = std::max(
							1,
							Data::FrameSizeFromTag(Data::CustomEmojiSizeTag::Large) / style::DevicePixelRatio());
						const double sc = double(side) / double(framePx);
						p.save();
						p.scale(sc, sc);
						auto args = Ui::Text::CustomEmoji::Context{
							.textColor = st::windowFg->c,
							.now = crl::now(),
							.paused = false,
						};
						(*emojiHandle)->paint(p, args);
						p.restore();
					}, preview->lifetime());
					rowBtn->setClickedCallback([=] {
						if (weakEmojiField) {
							weakEmojiField->setText(QString::number(uint64(docId)));
						}
						ebox->closeBox();
						if (const auto cNow = weakCtrlEmoji.get()) {
							cNow->showToast(u"Выбран анимированный эмодзи-статус %1 — нажмите «Сохранить»"_q.arg(alt));
						}
					});
					++added;
				}
				ebox->addButton(tr::lng_cancel(), [=] { ebox->closeBox(); });
			}));
		});

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Локальная и глобальная 4K аватарка / видео (до 3840×3840)"_q));

		const auto avatarState = std::make_shared<QString>(existing.avatarPath);
		const auto avatarChangedState = std::make_shared<bool>(false);
		const auto avatarLabelText = [=](const QString &path) -> QString {
			if (path.isEmpty() || !QFileInfo::exists(path)) {
				return u"Сейчас: стандартная из Telegram"_q;
			}
			QImageReader r(path);
			const auto sz = r.size();
			const bool hasVid = QFileInfo::exists(VisualAvatarVideoFilePath(dialogId));
			const auto base = sz.isValid()
				? u"4K ава: %1×%2"_q.arg(sz.width()).arg(sz.height())
				: u"Установлена 4K ава"_q;
			return hasVid ? (base + u" • 4K видео"_q) : base;
		};
		const auto avatarStatusVar = std::make_shared<rpl::variable<QString>>(
			avatarLabelText(*avatarState));
		box->addRow(object_ptr<Ui::FlatLabel>(
			container,
			avatarStatusVar->value(),
			st::boxDividerLabel));

		const auto weakCtrl = base::make_weak(controller);
		const QPointer<Ui::GenericBox> weakBox = box.get();
		const auto pickBtn = container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Выбрать 4K фото или видео (PNG/JPG/MP4/MOV)..."_q),
			st::infoProfileButton));
		pickBtn->setClickedCallback([=] {
			if (!weakBox) {
				return;
			}
			FileDialog::GetOpenPath(
				weakBox.data(),
				u"Выбери фото или видео в 4K для аватара"_q,
				FileDialog::PhotoVideoFilesFilter(),
				[=](FileDialog::OpenResult &&res) {
					if (res.paths.isEmpty()) {
						return;
					}
					QSize dims;
					QString err;
					bool hasVid = false;
					const auto savedPath = SaveVisualAvatar4kFile(
						res.paths.front(),
						dialogId,
						&dims,
						&err,
						&hasVid);
					if (savedPath.isEmpty()) {
						if (const auto c = weakCtrl.get()) {
							c->showToast(err);
						}
						return;
					}
					if (!weakBox) {
						return;
					}
					*avatarState = savedPath;
					*avatarChangedState = true;
					*avatarStatusVar = avatarLabelText(savedPath);
				});
		});

		const auto clearAvaBtn = container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Убрать 4K аву / видео"_q),
			st::infoBlockButton));
		clearAvaBtn->setClickedCallback([=] {
			*avatarState = QString();
			*avatarChangedState = false;
			QFile::remove(VisualAvatarVideoFilePath(dialogId));
			*avatarStatusVar = avatarLabelText(QString());
		});

		Ui::AddDividerText(
			container,
			rpl::single(u"Дополнительные @юзы отображаются строкой «а также». Клик по ним копирует ссылку без ошибок. 4K фото и видео-авы открываются в полном качестве и синхронизируются между пользователями MediaTok."_q));

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Интеграции и подарки Telegram"_q));
		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(peer->isSelf()
				? u"Мои интеграции (Steam, Spotify, Discord, YouTube...)"_q
				: u"Открыть интеграции пользователя"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			box->closeBox();
			ShowIntegrationsManagerBox(controller, peer);
		});
		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Отправить нативный подарок / NFT в этот чат (.gift)"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			box->closeBox();
			ShowVisualGiftSenderBox(controller, peer);
		});

		box->setFocusCallback([=] { nameField->setFocusFast(); });

		box->addLeftButton(rpl::single(u"Сбросить всё"_q), [=] {
			if (!avatarState->isEmpty()) {
				QFile::remove(*avatarState);
			}
			QFile::remove(VisualAvatarVideoFilePath(dialogId));
			SetVisualEmojiStatusId(dialogId, 0);
			AyuSettings::getInstance().clearVisualProfile(dialogId);
			NotifyVisualPeerUpdated(peer);
			controller->showToast(u"Визуал сброшен к оригиналу Telegram"_q);
			box->closeBox();
		});

		box->addButton(tr::lng_settings_save(), [=] {
			VisualPeerOverride updated;
			updated.name = nameField->getLastText().trimmed();
			updated.username = NormalizeUsernameToken(mainUserField->getLastText());
			updated.alsoUsernames = alsoUserField->getLastText().trimmed();
			updated.phone = phoneField->getLastText().trimmed();
			updated.bio = bioField->getLastText().trimmed();
			updated.badgeMode = badgeGroup->current();
			updated.avatarPath = avatarState->trimmed();

			DocumentId parsedEmojiId = 0;
			const auto emojiTags = emojiStatusField->getTextWithTags();
			for (const auto &tag : emojiTags.tags) {
				if (Ui::InputField::IsCustomEmojiLink(tag.id)) {
					const auto data = Ui::InputField::CustomEmojiEntityData(tag.id);
					if (const auto id = Data::ParseCustomEmojiData(data); id != 0) {
						parsedEmojiId = id;
						break;
					}
				}
			}
			if (parsedEmojiId == 0) {
				bool okNum = false;
				const auto rawNum = emojiStatusField->getLastText().trimmed().toULongLong(&okNum);
				if (okNum && rawNum != 0) {
					parsedEmojiId = DocumentId(rawNum);
				}
			}
			SetVisualEmojiStatusId(dialogId, parsedEmojiId);

			AyuSettings::getInstance().setVisualProfile(dialogId, updated);
			if (peer->isSelf()) {
				PublishGlobalVisualProfile(dialogId, updated);
			}
			NotifyVisualPeerUpdated(peer);
			if (peer->isSelf() && *avatarChangedState && !updated.avatarPath.isEmpty()) {
				const auto vid = VisualAvatarVideoFilePath(dialogId);
				UploadVisualFilesGlobal(
					dialogId,
					updated.avatarPath,
					QFileInfo::exists(vid) ? vid : QString());
			}
			controller->showToast(u"MediaTok: визуал и 4K ава сохранены!"_q);
			box->closeBox();
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void DecodeIncomingPremiumEmojis(TextWithEntities &text) {
	constexpr auto kTagLen = 35;
	static const QString kPrefix = QString(QChar(0x2063)) + QString(QChar(0x2062));
	if (!text.text.contains(kPrefix)) {
		return;
	}
	auto decodeTagAt = [](const QString &s, int start) -> std::optional<uint64> {
		if (start < 0 || start + kTagLen > s.size()) {
			return std::nullopt;
		}
		if (s[start] != QChar(0x2063) || s[start + 1] != QChar(0x2062) || s[start + 34] != QChar(0x2063)) {
			return std::nullopt;
		}
		uint64 bits = 0;
		for (int i = 0; i < 32; ++i) {
			const auto ch = s[start + 2 + i].unicode();
			uint64 d = 0;
			if (ch == 0x200B) d = 0;
			else if (ch == 0x200C) d = 1;
			else if (ch == 0x200D) d = 2;
			else if (ch == 0x2060) d = 3;
			else return std::nullopt;
			bits = (bits << 2) | d;
		}
		return bits;
	};
	auto findPrecedingEmoji = [](const QString &s, int endExclusive) -> std::pair<int, int> {
		if (endExclusive <= 0 || endExclusive > s.size()) {
			return { -1, 0 };
		}
		int idx = endExclusive - 1;
		while (idx > 0) {
			const auto u = s[idx].unicode();
			if (u == 0xFE0F || u == 0xFE0E || u == 0x200D) {
				--idx;
				continue;
			}
			if (s[idx].isLowSurrogate() && idx - 1 >= 0 && s[idx - 1].isHighSurrogate()) {
				const uint32 cp = QChar::surrogateToUcs4(s[idx - 1], s[idx]);
				if (cp >= 0x1F3FB && cp <= 0x1F3FF) {
					idx -= 2;
					continue;
				}
				--idx;
				if (idx > 0 && s[idx - 1].unicode() == 0x200D) {
					idx -= 2;
					continue;
				}
				break;
			} else {
				if (idx > 0 && s[idx - 1].unicode() == 0x200D) {
					idx -= 2;
					continue;
				}
				break;
			}
		}
		if (idx < 0) idx = 0;
		return { idx, endExclusive - idx };
	};

	int searchEnd = int(text.text.size());
	while (searchEnd >= kTagLen) {
		const int found = int(text.text.lastIndexOf(kPrefix, searchEnd - kTagLen));
		if (found < 0) {
			break;
		}
		if (const auto docId = decodeTagAt(text.text, found); docId && *docId != 0) {
			text.text.remove(found, kTagLen);
			for (auto &entity : text.entities) {
				if (entity.offset() >= found + kTagLen) {
					entity.shiftLeft(kTagLen);
				} else if (entity.offset() < found && entity.offset() + entity.length() > found) {
					entity.shrinkFromRight(kTagLen);
				}
			}
			const auto [start, len] = findPrecedingEmoji(text.text, found);
			if (start >= 0 && len > 0) {
				const bool exists = std::any_of(
					text.entities.begin(),
					text.entities.end(),
					[&](const EntityInText &e) {
						return e.type() == EntityType::CustomEmoji
							&& e.offset() == start
							&& e.length() == len;
					});
				if (!exists) {
					text.entities.push_back(EntityInText(
						EntityType::CustomEmoji,
						start,
						len,
						Data::SerializeCustomEmojiId(DocumentId(*docId))));
				}
			}
		}
		searchEnd = found;
	}
}

namespace {

[[nodiscard]] QString UpdaterConfigPath() {
	return cWorkingDir() + u"tdata/MediaTok_Avatars/updater.json"_q;
}

[[nodiscard]] int ParseWinReleaseNumber(const QString &tag) {
	static const QRegularExpression re(uR"(win-release-(\d+))"_q);
	const auto m = re.match(tag.trimmed());
	if (!m.hasMatch()) {
		return 0;
	}
	bool ok = false;
	const int val = m.captured(1).toInt(&ok);
	return ok ? val : 0;
}

[[nodiscard]] QString EscapePsSingleQuoted(const QString &s) {
	auto copy = s;
	copy.replace(u"'"_q, u"''"_q);
	return copy;
}

void StartWindowsSelfUpdateDownload(
		not_null<Window::SessionController*> controller,
		const QString &tag,
		const QString &downloadUrl,
		const QString &expectedSha256Hex) {
	static bool downloading = false;
	if (downloading) {
		controller->showToast(u"MediaTok: загрузка обновления уже идёт..."_q);
		return;
	}
	downloading = true;

	const auto weak = base::make_weak(controller);
	const auto tempBase = QDir(
		QStandardPaths::writableLocation(QStandardPaths::TempLocation))
		.filePath(u"MediaTok_Update"_q);
	QDir().mkpath(tempBase);
	const auto zipPath = QDir(tempBase).filePath(tag + u".zip"_q);
	QFile::remove(zipPath);

	auto file = std::make_shared<QFile>(zipPath);
	if (!file->open(QIODevice::WriteOnly)) {
		downloading = false;
		controller->showToast(u"MediaTok: не удалось создать временный файл обновления"_q);
		return;
	}
	auto hasher = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
	auto lastPctBucket = std::make_shared<int>(0);

	controller->showToast(u"MediaTok: скачиваю обновление %1..."_q.arg(tag));

	QNetworkRequest req((QUrl(downloadUrl)));
	req.setAttribute(
		QNetworkRequest::RedirectPolicyAttribute,
		QNetworkRequest::NoLessSafeRedirectPolicy);
	req.setHeader(
		QNetworkRequest::UserAgentHeader,
		u"MediaTokDesktop/%1"_q.arg(CurrentWindowsBuildNumber()));

	QPointer<QNetworkReply> reply = NetworkManager().get(req);
	auto timer = new QTimer(reply);
	timer->setSingleShot(true);
	timer->setInterval(300000);
	QObject::connect(timer, &QTimer::timeout, reply, [=] {
		if (reply) {
			reply->abort();
		}
	});
	timer->start();

	QObject::connect(reply, &QNetworkReply::readyRead, [=] {
		if (!reply || !file->isOpen()) {
			return;
		}
		const auto chunk = reply->readAll();
		if (!chunk.isEmpty()) {
			file->write(chunk);
			hasher->addData(chunk);
		}
	});

	QObject::connect(
		reply,
		&QNetworkReply::downloadProgress,
		[=](qint64 received, qint64 total) {
			if (total <= 0) {
				return;
			}
			const int pct = int((received * 100) / total);
			const int bucket = (pct / 25) * 25;
			if (bucket >= 25 && bucket < 100 && bucket > *lastPctBucket) {
				*lastPctBucket = bucket;
				if (const auto strong = weak.get()) {
					strong->showToast(
						u"MediaTok: загрузка %1 — %2%"_q.arg(tag).arg(bucket));
				}
			}
		});

	QObject::connect(reply, &QNetworkReply::finished, [=] {
		downloading = false;
		if (!reply) {
			file->close();
			QFile::remove(zipPath);
			return;
		}
		const auto tail = reply->readAll();
		if (!tail.isEmpty() && file->isOpen()) {
			file->write(tail);
			hasher->addData(tail);
		}
		file->flush();
		file->close();
		const auto err = reply->error();
		const auto errText = reply->errorString();
		reply->deleteLater();

		const auto strong = weak.get();
		if (err != QNetworkReply::NoError) {
			QFile::remove(zipPath);
			if (strong) {
				strong->showToast(u"MediaTok: ошибка скачивания — %1"_q.arg(errText));
			}
			return;
		}

		QFile checkFile(zipPath);
		const qint64 fileSize = checkFile.size();
		QByteArray magic;
		if (checkFile.open(QIODevice::ReadOnly)) {
			magic = checkFile.read(4);
			checkFile.close();
		}
		if (fileSize < 10 * 1024 * 1024
			|| magic.size() < 4
			|| magic[0] != 'P'
			|| magic[1] != 'K') {
			QFile::remove(zipPath);
			if (strong) {
				strong->showToast(u"MediaTok: повреждённый архив обновления"_q);
			}
			return;
		}

		if (!expectedSha256Hex.isEmpty()) {
			const auto actualHex = QString::fromLatin1(
				hasher->result().toHex()).toLower();
			if (actualHex != expectedSha256Hex.toLower()) {
				QFile::remove(zipPath);
				if (strong) {
					strong->showToast(u"MediaTok: SHA-256 архива не совпал, обновление отменено"_q);
				}
				return;
			}
		}

#ifdef Q_OS_WIN
		const auto currentExe = QDir::toNativeSeparators(
			QCoreApplication::applicationFilePath());
		const auto appDir = QDir::toNativeSeparators(
			QCoreApplication::applicationDirPath());
		const auto nativeZip = QDir::toNativeSeparators(zipPath);
		const auto extractDir = QDir::toNativeSeparators(
			QDir(tempBase).filePath(u"extracted_"_q + tag));
		const auto scriptPath = QDir::toNativeSeparators(
			QDir(tempBase).filePath(u"apply_update.ps1"_q));
		const qint64 pid = QCoreApplication::applicationPid();

		const QString psScript = QStringLiteral(
			"$ErrorActionPreference = 'Stop'\n"
			"$pidToWait = %1\n"
			"$zipPath = '%2'\n"
			"$extractDir = '%3'\n"
			"$targetExe = '%4'\n"
			"$appDir = '%5'\n"
			"for ($i = 0; $i -lt 60; $i++) {\n"
			"  if (-not (Get-Process -Id $pidToWait -ErrorAction SilentlyContinue)) { break }\n"
			"  Start-Sleep -Milliseconds 500\n"
			"}\n"
			"if (Test-Path $extractDir) { Remove-Item -Recurse -Force $extractDir }\n"
			"Expand-Archive -Path $zipPath -DestinationPath $extractDir -Force\n"
			"$newExe = Get-ChildItem -Path $extractDir -Recurse -Filter 'MediaTok.exe' | Select-Object -First 1\n"
			"if (-not $newExe) { $newExe = Get-ChildItem -Path $extractDir -Recurse -Filter 'Telegram.exe' | Select-Object -First 1 }\n"
			"if (-not $newExe -or $newExe.Length -lt 20MB) { exit 2 }\n"
			"$bakExe = $targetExe + '.old'\n"
			"for ($r = 0; $r -lt 15; $r++) {\n"
			"  try {\n"
			"    if (Test-Path $bakExe) { Remove-Item -Force $bakExe -ErrorAction SilentlyContinue }\n"
			"    if (Test-Path $targetExe) { Move-Item -Force $targetExe $bakExe }\n"
			"    Copy-Item -Force $newExe.FullName $targetExe\n"
			"    break\n"
			"  } catch {\n"
			"    Start-Sleep -Milliseconds 500\n"
			"  }\n"
			"}\n"
			"$newUpdater = Get-ChildItem -Path $extractDir -Recurse -Filter 'Updater.exe' | Select-Object -First 1\n"
			"if ($newUpdater) { Copy-Item -Force $newUpdater.FullName (Join-Path $appDir 'Updater.exe') -ErrorAction SilentlyContinue }\n"
			"Start-Process -FilePath $targetExe -WorkingDirectory $appDir\n"
			"Start-Sleep -Seconds 2\n"
			"Remove-Item -Force $bakExe -ErrorAction SilentlyContinue\n"
			"Remove-Item -Force $zipPath -ErrorAction SilentlyContinue\n"
			"Remove-Item -Recurse -Force $extractDir -ErrorAction SilentlyContinue\n")
			.arg(pid)
			.arg(EscapePsSingleQuoted(nativeZip))
			.arg(EscapePsSingleQuoted(extractDir))
			.arg(EscapePsSingleQuoted(currentExe))
			.arg(EscapePsSingleQuoted(appDir));

		QFile sf(scriptPath);
		if (!sf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
			if (strong) {
				strong->showToast(u"MediaTok: не удалось записать скрипт установки"_q);
			}
			return;
		}
		sf.write("\xEF\xBB\xBF", 3);
		sf.write(psScript.toUtf8());
		sf.close();

		const bool launched = StartDetachedHiddenProcess(
			u"powershell.exe"_q,
			{
				u"-NoProfile"_q,
				u"-ExecutionPolicy"_q,
				u"Bypass"_q,
				u"-WindowStyle"_q,
				u"Hidden"_q,
				u"-File"_q,
				scriptPath,
			},
			tempBase);
		if (!launched) {
			if (strong) {
				strong->showToast(u"MediaTok: не удалось запустить установщик обновления"_q);
			}
			return;
		}
		if (strong) {
			strong->showToast(u"MediaTok: %1 проверен (SHA-256 OK), перезапускаюсь..."_q.arg(tag));
		}
		QTimer::singleShot(700, QCoreApplication::instance(), [] {
			Core::Quit();
		});
#else
		if (strong) {
			strong->showToast(u"MediaTok: обновление скачано в %1"_q.arg(zipPath));
		}
#endif
	});
}

} // namespace

int CurrentWindowsBuildNumber() {
	return MEDIATOK_WIN_BUILD_NUMBER;
}

bool AutoUpdateEnabled() {
	QFile f(UpdaterConfigPath());
	if (!f.open(QIODevice::ReadOnly)) {
		return true;
	}
	const auto doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject()) {
		return true;
	}
	const auto obj = doc.object();
	return obj.contains(u"autoUpdate"_q)
		? obj.value(u"autoUpdate"_q).toBool(true)
		: true;
}

bool SilentAutoUpdateEnabled() {
	QFile f(UpdaterConfigPath());
	if (!f.open(QIODevice::ReadOnly)) {
		return true;
	}
	const auto doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject()) {
		return true;
	}
	const auto obj = doc.object();
	return obj.contains(u"silentAutoUpdate"_q)
		? obj.value(u"silentAutoUpdate"_q).toBool(true)
		: true;
}

void SetAutoUpdateEnabled(bool enabled) {
	const auto path = UpdaterConfigPath();
	QDir().mkpath(QFileInfo(path).absolutePath());
	QJsonObject obj;
	{
		QFile rf(path);
		if (rf.open(QIODevice::ReadOnly)) {
			const auto doc = QJsonDocument::fromJson(rf.readAll());
			if (doc.isObject()) {
				obj = doc.object();
			}
		}
	}
	obj.insert(u"autoUpdate"_q, enabled);
	QSaveFile f(path);
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
		f.commit();
	}
}

void SetSilentAutoUpdateEnabled(bool enabled) {
	const auto path = UpdaterConfigPath();
	QDir().mkpath(QFileInfo(path).absolutePath());
	QJsonObject obj;
	{
		QFile rf(path);
		if (rf.open(QIODevice::ReadOnly)) {
			const auto doc = QJsonDocument::fromJson(rf.readAll());
			if (doc.isObject()) {
				obj = doc.object();
			}
		}
	}
	obj.insert(u"silentAutoUpdate"_q, enabled);
	QSaveFile f(path);
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
		f.commit();
	}
}

void ScheduleStartupUpdateCheck(
		not_null<Window::SessionController*> controller) {
	static bool scheduled = false;
	if (scheduled || !AutoUpdateEnabled()) {
		return;
	}
	scheduled = true;
	CheckForUpdates(controller, true);
}

void CheckForUpdates(
		not_null<Window::SessionController*> controller,
		bool silentIfUpToDate) {
	static bool checking = false;
	if (checking) {
		if (!silentIfUpToDate) {
			controller->showToast(u"MediaTok: уже проверяю обновления..."_q);
		}
		return;
	}
	checking = true;
	if (!silentIfUpToDate) {
		controller->showToast(u"MediaTok: проверяю свежий релиз на GitHub..."_q);
	}

	const auto weak = base::make_weak(controller);
	QNetworkRequest req((QUrl(
		u"https://api.github.com/repos/ownersavesociety/MediaTok-Windows/releases/latest"_q)));
	req.setAttribute(
		QNetworkRequest::RedirectPolicyAttribute,
		QNetworkRequest::NoLessSafeRedirectPolicy);
	req.setHeader(
		QNetworkRequest::UserAgentHeader,
		u"MediaTokDesktop/%1"_q.arg(CurrentWindowsBuildNumber()));
	req.setRawHeader("Accept", "application/vnd.github+json");

	QPointer<QNetworkReply> reply = NetworkManager().get(req);
	auto timer = new QTimer(reply);
	timer->setSingleShot(true);
	timer->setInterval(15000);
	QObject::connect(timer, &QTimer::timeout, reply, [=] {
		if (reply) {
			reply->abort();
		}
	});
	timer->start();

	QObject::connect(reply, &QNetworkReply::finished, [=] {
		checking = false;
		if (!reply) {
			return;
		}
		const auto err = reply->error();
		const auto bytes = reply->readAll();
		reply->deleteLater();

		const auto strong = weak.get();
		if (!strong) {
			return;
		}
		if (err != QNetworkReply::NoError) {
			if (!silentIfUpToDate) {
				strong->showToast(u"MediaTok: не удалось проверить обновления GitHub"_q);
			}
			return;
		}
		const auto doc = QJsonDocument::fromJson(bytes);
		if (!doc.isObject()) {
			if (!silentIfUpToDate) {
				strong->showToast(u"MediaTok: некорректный ответ GitHub API"_q);
			}
			return;
		}
		const auto obj = doc.object();
		const auto tag = obj.value(u"tag_name"_q).toString().trimmed();
		const int remoteBuild = ParseWinReleaseNumber(tag);
		const int localBuild = CurrentWindowsBuildNumber();

		QString downloadUrl;
		QString expectedSha;
		qint64 sizeBytes = 0;
		const auto assets = obj.value(u"assets"_q).toArray();
		for (const auto &v : assets) {
			const auto a = v.toObject();
			const auto name = a.value(u"name"_q).toString();
			if (name.endsWith(u".zip"_q, Qt::CaseInsensitive)) {
				downloadUrl = a.value(u"browser_download_url"_q).toString();
				sizeBytes = static_cast<qint64>(a.value(u"size"_q).toDouble(0.0));
				const auto digest = a.value(u"digest"_q).toString();
				if (digest.startsWith(u"sha256:"_q, Qt::CaseInsensitive)) {
					expectedSha = digest.mid(7).trimmed();
				}
				break;
			}
		}

		if (remoteBuild <= localBuild || downloadUrl.isEmpty()) {
			if (!silentIfUpToDate) {
				strong->showToast(
					u"MediaTok Windows: у вас актуальная сборка (win-release-%1)"_q
						.arg(localBuild));
			}
			return;
		}

		if (silentIfUpToDate && SilentAutoUpdateEnabled()) {
			strong->showToast(
				u"MediaTok: найдена новая сборка %1 — обновляю автоматически..."_q
					.arg(tag));
			StartWindowsSelfUpdateDownload(strong, tag, downloadUrl, expectedSha);
			return;
		}

		const auto sizeMb = sizeBytes > 0
			? QString::number(double(sizeBytes) / (1024.0 * 1024.0), 'f', 1) + u" МБ"_q
			: u"~85 МБ"_q;
		const auto prompt = u"Доступно обновление MediaTok Windows!\n\n"
			"Текущая сборка: win-release-%1\n"
			"Новая сборка: %2 (%3)\n\n"
			"Скачать архив, проверить SHA-256 и автоматически заменить MediaTok.exe? "
			"Все чаты и tdata останутся нетронутыми."_q
			.arg(localBuild)
			.arg(tag, sizeMb);

		strong->show(Ui::MakeConfirmBox({
			.text = prompt,
			.confirmed = [=](Fn<void()> close) {
				close();
				if (const auto s = weak.get()) {
					StartWindowsSelfUpdateDownload(s, tag, downloadUrl, expectedSha);
				}
			},
			.confirmText = u"Обновить"_q,
			.cancelText = u"Позже"_q,
		}));
	});
}

void ShowUpdateCenterBox(not_null<Window::SessionController*> controller) {
	const auto weak = base::make_weak(controller);
	const int localBuild = CurrentWindowsBuildNumber();

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Обновление MediaTok"_q));
		box->setWidth(st::boxWideWidth);

		auto statusVar = std::make_shared<rpl::variable<QString>>(
			u"Текущая сборка: #%1\nПроверяем наличие обновлений…"_q.arg(localBuild));
		auto notesVar = std::make_shared<rpl::variable<QString>>(
			u"Что нового:\n"
			"• Автоматические обновления в один клик\n"
			"• Нативный тёмный кошелёк Tonkeeper 1:1\n"
			"• 200 скоростей воспроизведения (0.5x – 100x со звуком)\n"
			"• Анти-Казино щит, фильтр слов, Lockdown вайтлист и встроенные прокси"_q);

		struct RemoteRelease {
			QString tag;
			QString downloadUrl;
			QString expectedSha;
			int build = 0;
			qint64 sizeBytes = 0;
		};
		auto remote = std::make_shared<RemoteRelease>();
		const auto boxGuard = QPointer<Ui::GenericBox>(box.get());

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			statusVar->value(),
			st::boxLabel));

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			notesVar->value(),
			st::boxDividerLabel));

		const auto autoChk = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Проверять обновления при запуске"_q,
			AutoUpdateEnabled(),
			st::defaultBoxCheckbox));
		autoChk->checkedChanges(
		) | rpl::on_next([](bool checked) {
			SetAutoUpdateEnabled(checked);
		}, autoChk->lifetime());

		const auto silentChk = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Устанавливать автоматически без запроса"_q,
			SilentAutoUpdateEnabled(),
			st::defaultBoxCheckbox));
		silentChk->checkedChanges(
		) | rpl::on_next([](bool checked) {
			SetSilentAutoUpdateEnabled(checked);
		}, silentChk->lifetime());

		box->addButton(rpl::single(u"Обновить"_q), [=] {
			const auto strong = weak.get();
			if (!strong) {
				return;
			}
			if (remote->build > localBuild && !remote->downloadUrl.isEmpty()) {
				box->closeBox();
				StartWindowsSelfUpdateDownload(
					strong,
					remote->tag,
					remote->downloadUrl,
					remote->expectedSha);
			} else {
				CheckForUpdates(strong, false);
			}
		});
		box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });

		QNetworkRequest req((QUrl(
			u"https://api.github.com/repos/ownersavesociety/MediaTok-Windows/releases/latest"_q)));
		req.setAttribute(
			QNetworkRequest::RedirectPolicyAttribute,
			QNetworkRequest::NoLessSafeRedirectPolicy);
		req.setHeader(
			QNetworkRequest::UserAgentHeader,
			u"MediaTokDesktop/%1"_q.arg(localBuild));
		req.setRawHeader("Accept", "application/vnd.github+json");
		QPointer<QNetworkReply> reply = NetworkManager().get(req);
		QObject::connect(reply, &QNetworkReply::finished, [=] {
			if (!reply) return;
			const auto err = reply->error();
			const auto bytes = reply->readAll();
			reply->deleteLater();
			if (!boxGuard || err != QNetworkReply::NoError) {
				if (boxGuard) {
					*statusVar = u"Текущая сборка: #%1\nНе удалось связаться с сервером обновлений."_q.arg(localBuild);
				}
				return;
			}
			const auto doc = QJsonDocument::fromJson(bytes);
			if (!doc.isObject()) return;
			const auto obj = doc.object();
			const auto tag = obj.value(u"tag_name"_q).toString().trimmed();
			const int remoteBuild = ParseWinReleaseNumber(tag);
			QString dlUrl;
			QString sha;
			qint64 sz = 0;
			for (const auto &v : obj.value(u"assets"_q).toArray()) {
				const auto a = v.toObject();
				if (a.value(u"name"_q).toString().endsWith(u".zip"_q, Qt::CaseInsensitive)) {
					dlUrl = a.value(u"browser_download_url"_q).toString();
					sz = static_cast<qint64>(a.value(u"size"_q).toDouble(0.0));
					const auto d = a.value(u"digest"_q).toString();
					if (d.startsWith(u"sha256:"_q, Qt::CaseInsensitive)) {
						sha = d.mid(7).trimmed();
					}
					break;
				}
			}
			remote->tag = tag;
			remote->downloadUrl = dlUrl;
			remote->expectedSha = sha;
			remote->build = remoteBuild;
			remote->sizeBytes = sz;

			if (remoteBuild > localBuild && !dlUrl.isEmpty()) {
				const auto mb = sz > 0
					? QString::number(double(sz) / (1024.0 * 1024.0), 'f', 1) + u" МБ"_q
					: u"~85 МБ"_q;
				*statusVar = u"Доступно обновление: #%1 → #%2 (%3)\nНажмите «Обновить» — установка пройдёт автоматически."_q
					.arg(localBuild).arg(remoteBuild).arg(mb);
			} else {
				*statusVar = u"Установлена актуальная версия (#%1).\nНовых обновлений пока нет."_q.arg(localBuild);
			}
		});
	}));
}

namespace {

bool WriteJsonAtomic(const QString &path, const QJsonObject &obj) {
	QDir().mkpath(QFileInfo(path).absolutePath());
	QSaveFile sf(path);
	if (!sf.open(QIODevice::WriteOnly)) {
		return false;
	}
	const auto data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
	if (sf.write(data) != data.size()) {
		sf.cancelWriting();
		return false;
	}
	return sf.commit();
}

QJsonObject ReadJsonObject(const QString &path) {
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return {};
	}
	const auto doc = QJsonDocument::fromJson(f.readAll());
	return doc.isObject() ? doc.object() : QJsonObject();
}

bool SaveNormalizedPngAtomic(
		const QString &srcPath,
		const QString &dstPath,
		int targetSide,
		bool centerCrop,
		QString *errorOut = nullptr) {
	QImageReader reader(srcPath);
	reader.setAutoTransform(true);
	QImage src = reader.read();
	if (src.isNull() || src.width() <= 0 || src.height() <= 0) {
		if (errorOut) {
			*errorOut = u"Не удалось прочитать изображение (проверьте PNG/JPG)"_q;
		}
		return false;
	}

	QImage canvas(targetSide, targetSide, QImage::Format_ARGB32_Premultiplied);
	canvas.fill(Qt::transparent);
	{
		QPainter p(&canvas);
		p.setRenderHints(
			QPainter::Antialiasing | QPainter::SmoothPixmapTransform,
			true);
		const double sw = double(src.width());
		const double sh = double(src.height());
		if (centerCrop) {
			const double side = std::min(sw, sh);
			const QRectF srcRect(
				(sw - side) * 0.5,
				(sh - side) * 0.5,
				side,
				side);
			p.drawImage(
				QRectF(0.0, 0.0, double(targetSide), double(targetSide)),
				src,
				srcRect);
		} else {
			const double scale = std::min(double(targetSide) / sw, double(targetSide) / sh);
			const double dw = sw * scale;
			const double dh = sh * scale;
			p.drawImage(
				QRectF(
					(double(targetSide) - dw) * 0.5,
					(double(targetSide) - dh) * 0.5,
					dw,
					dh),
				src);
		}
	}

	QDir().mkpath(QFileInfo(dstPath).absolutePath());
	QSaveFile sf(dstPath);
	if (!sf.open(QIODevice::WriteOnly)) {
		if (errorOut) {
			*errorOut = u"Не удалось открыть файл для записи PNG"_q;
		}
		return false;
	}
	if (!canvas.save(&sf, "PNG") || !sf.commit()) {
		sf.cancelWriting();
		if (errorOut) {
			*errorOut = u"Не удалось сохранить PNG на диск"_q;
		}
		return false;
	}
	return true;
}

void RepaintAllTopLevelWidgets() {
	for (auto *widget : QApplication::topLevelWidgets()) {
		if (widget && widget->isVisible()) {
			widget->update();
			for (auto *child : widget->findChildren<QWidget*>()) {
				if (child && child->isVisible()) {
					child->update();
				}
			}
		}
	}
}

[[nodiscard]] QString CheckmarksDirPath() {
	return cWorkingDir() + u"tdata/MediaTok_Avatars/checkmarks"_q;
}

[[nodiscard]] QString CheckmarksConfigPath() {
	return CheckmarksDirPath() + u"/config.json"_q;
}

[[nodiscard]] QString CheckmarkPngPath(bool isRead) {
	return CheckmarksDirPath() + (isRead ? u"/read.png"_q : u"/delivered.png"_q);
}

struct CheckmarkCacheState {
	bool loaded = false;
	int mode = 0; // 0 = default, 1 = minimal dot, 2 = custom_png, 3 = emoji
	QImage deliveredImg;
	QImage readImg;
	QString deliveredEmoji = u"✓"_q;
	QString readEmoji = u"🔥"_q;
};

CheckmarkCacheState &CheckmarksCache() {
	static CheckmarkCacheState state;
	return state;
}

void ReloadCheckmarksCache() {
	auto &s = CheckmarksCache();
	s.loaded = true;
	const auto obj = ReadJsonObject(CheckmarksConfigPath());
	const auto modeStr = obj.value(u"mode"_q).toString(u"default"_q);
	if (modeStr == u"minimal"_q) {
		s.mode = 1;
	} else if (modeStr == u"custom_png"_q) {
		s.mode = 2;
	} else if (modeStr == u"emoji"_q) {
		s.mode = 3;
	} else {
		s.mode = 0;
	}
	const auto dEmoji = obj.value(u"delivered_emoji"_q).toString().trimmed();
	const auto rEmoji = obj.value(u"read_emoji"_q).toString().trimmed();
	s.deliveredEmoji = dEmoji.isEmpty() ? u"✓"_q : dEmoji;
	s.readEmoji = rEmoji.isEmpty() ? u"🔥"_q : rEmoji;
	auto loadImg = [](const QString &path) -> QImage {
		if (!QFileInfo::exists(path)) {
			return {};
		}
		QImage img(path);
		return img.isNull()
			? QImage()
			: img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	};
	s.deliveredImg = loadImg(CheckmarkPngPath(false));
	s.readImg = loadImg(CheckmarkPngPath(true));
}

void EnsureCheckmarksLoaded() {
	if (!CheckmarksCache().loaded) {
		ReloadCheckmarksCache();
	}
}

void SaveCheckmarksConfig(int mode, const QString &deliveredEmoji, const QString &readEmoji) {
	EnsureCheckmarksLoaded();
	const int clamped = std::clamp(mode, 0, 3);
	auto &s = CheckmarksCache();
	s.mode = clamped;
	auto safeTruncate = [](const QString &raw, int maxUnits) -> QString {
		QString s = raw.trimmed();
		if (s.size() <= maxUnits) {
			return s;
		}
		int cut = maxUnits;
		if (cut > 0 && s.at(cut - 1).isHighSurrogate()) {
			--cut;
		}
		return s.left(cut);
	};
	if (!deliveredEmoji.trimmed().isEmpty()) {
		s.deliveredEmoji = safeTruncate(deliveredEmoji, 8);
	}
	if (!readEmoji.trimmed().isEmpty()) {
		s.readEmoji = safeTruncate(readEmoji, 8);
	}
	QJsonObject obj;
	obj.insert(
		u"mode"_q,
		clamped == 1 ? u"minimal"_q
		: clamped == 2 ? u"custom_png"_q
		: clamped == 3 ? u"emoji"_q
		: u"default"_q);
	obj.insert(u"delivered_emoji"_q, s.deliveredEmoji);
	obj.insert(u"read_emoji"_q, s.readEmoji);
	WriteJsonAtomic(CheckmarksConfigPath(), obj);
	RepaintAllTopLevelWidgets();
}

void SaveCheckmarksMode(int mode) {
	EnsureCheckmarksLoaded();
	const auto &s = CheckmarksCache();
	SaveCheckmarksConfig(mode, s.deliveredEmoji, s.readEmoji);
}

void DrawClassicCheckmarkPreview(
		QPainter &p,
		const QRect &rect,
		bool isRead,
		const QColor &color) {
	p.save();
	p.setRenderHint(QPainter::Antialiasing, true);
	QPen pen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
	p.setPen(pen);
	const double cx = rect.center().x();
	const double cy = rect.center().y();
	auto drawOne = [&](double dx) {
		QPainterPath path;
		path.moveTo(cx + dx - 4.5, cy + 0.5);
		path.lineTo(cx + dx - 1.5, cy + 3.5);
		path.lineTo(cx + dx + 4.5, cy - 3.5);
		p.drawPath(path);
	};
	if (isRead) {
		drawOne(-2.5);
		drawOne(2.5);
	} else {
		drawOne(0.0);
	}
	p.restore();
}

[[nodiscard]] QString SectionIconsDirPath() {
	return cWorkingDir() + u"tdata/MediaTok_Avatars/section_icons"_q;
}

[[nodiscard]] QString SectionIconsConfigPath() {
	return SectionIconsDirPath() + u"/config.json"_q;
}

struct SectionIconEntry {
	QString key;
	QString title;
};

const std::vector<SectionIconEntry> &SectionIconCatalog() {
	static const std::vector<SectionIconEntry> kCatalog = {
		{ u"section/mediatok"_q, u"MediaTok: AI, Видео, Войсмод"_q },
		{ u"section/ghost"_q, u"Режим призрака и скрытность"_q },
		{ u"section/filters"_q, u"Фильтры"_q },
		{ u"section/general"_q, u"Общие настройки"_q },
		{ u"section/appearance"_q, u"Внешний вид"_q },
		{ u"section/chats"_q, u"Чаты"_q },
		{ u"section/other"_q, u"Прочее"_q },
		{ u"mediatok/updateCenter"_q, u"Обновление"_q },
		{ u"mediatok/tonkeeperWallet"_q, u"Tonkeeper"_q },
		{ u"mediatok/checkmarks"_q, u"Галочки прочтения"_q },
		{ u"mediatok/sectionIcons"_q, u"Иконки разделов"_q },
		{ u"mediatok/autoDelete"_q, u"Таймеры автоудаления"_q },
		{ u"mediatok/shadowIgnore"_q, u"Теневой игнор"_q },
		{ u"mediatok/fontsStudio"_q, u"Студия шрифтов"_q },
		{ u"mediatok/antiCasinoKeywords"_q, u"Анти-Казино и Фильтр слов"_q },
		{ u"mediatok/builtInProxies"_q, u"Встроенные прокси"_q },
		{ u"mediatok/geminiApiKey"_q, u"Gemini API"_q },
		{ u"mediatok/voicemodPreset"_q, u"Voicemod"_q },
	};
	return kCatalog;
}

struct SectionIconsCacheState {
	bool loaded = false;
	std::map<QString, QString> keyToFile;
	std::map<QString, QImage> fileToImage;
};

SectionIconsCacheState &SectionIconsCache() {
	static SectionIconsCacheState state;
	return state;
}

rpl::event_stream<> &SectionIconsChangedStream() {
	static rpl::event_stream<> stream;
	return stream;
}

void EnsureSectionIconsLoaded() {
	auto &s = SectionIconsCache();
	if (s.loaded) {
		return;
	}
	s.loaded = true;
	s.keyToFile.clear();
	s.fileToImage.clear();
	const auto obj = ReadJsonObject(SectionIconsConfigPath());
	const auto iconsObj = obj.value(u"icons"_q).toObject();
	const auto dir = SectionIconsDirPath();
	for (auto it = iconsObj.begin(); it != iconsObj.end(); ++it) {
		const auto fileName = it.value().toString().trimmed();
		if (fileName.isEmpty() || fileName.contains('/') || fileName.contains('\\')) {
			continue;
		}
		const auto fullPath = dir + u"/"_q + fileName;
		if (!QFileInfo::exists(fullPath)) {
			continue;
		}
		s.keyToFile[it.key()] = fileName;
		if (s.fileToImage.find(fileName) == s.fileToImage.end()) {
			QImage img(fullPath);
			if (!img.isNull()) {
				s.fileToImage[fileName] = img.convertToFormat(
					QImage::Format_ARGB32_Premultiplied);
			}
		}
	}
}

void SaveSectionIconsConfig() {
	EnsureSectionIconsLoaded();
	QJsonObject iconsObj;
	for (const auto &[key, fileName] : SectionIconsCache().keyToFile) {
		iconsObj.insert(key, fileName);
	}
	QJsonObject root;
	root.insert(u"icons"_q, iconsObj);
	WriteJsonAtomic(SectionIconsConfigPath(), root);
}

QImage CachedSectionIconImage(const QString &sectionKey) {
	EnsureSectionIconsLoaded();
	const auto &s = SectionIconsCache();
	const auto it = s.keyToFile.find(sectionKey);
	if (it == s.keyToFile.end()) {
		return {};
	}
	const auto imgIt = s.fileToImage.find(it->second);
	return (imgIt != s.fileToImage.end()) ? imgIt->second : QImage();
}

bool HasCustomSectionIcon(const QString &sectionKey) {
	return !CachedSectionIconImage(sectionKey).isNull();
}

QString SafeSectionIconFileName(const QString &sectionKey) {
	QString clean = sectionKey;
	clean.replace('/', '_');
	clean.replace('\\', '_');
	clean.replace(':', '_');
	clean.replace(' ', '_');
	return clean + u".png"_q;
}

bool SetCustomSectionIconFromFile(
		const QString &sectionKey,
		const QString &srcPath,
		QString *errorOut = nullptr) {
	EnsureSectionIconsLoaded();
	const auto fileName = SafeSectionIconFileName(sectionKey);
	const auto dstPath = SectionIconsDirPath() + u"/"_q + fileName;
	if (!SaveNormalizedPngAtomic(srcPath, dstPath, 128, true, errorOut)) {
		return false;
	}
	QImage loaded(dstPath);
	if (loaded.isNull()) {
		return false;
	}
	auto &s = SectionIconsCache();
	s.keyToFile[sectionKey] = fileName;
	s.fileToImage[fileName] = loaded.convertToFormat(
		QImage::Format_ARGB32_Premultiplied);
	SaveSectionIconsConfig();
	SectionIconsChangedStream().fire({});
	RepaintAllTopLevelWidgets();
	return true;
}

bool SetAllSectionIconsFromFile(
		const QString &srcPath,
		QString *errorOut = nullptr) {
	EnsureSectionIconsLoaded();
	const auto fileName = u"all_sections.png"_q;
	const auto dstPath = SectionIconsDirPath() + u"/"_q + fileName;
	if (!SaveNormalizedPngAtomic(srcPath, dstPath, 128, true, errorOut)) {
		return false;
	}
	QImage loaded(dstPath);
	if (loaded.isNull()) {
		return false;
	}
	auto &s = SectionIconsCache();
	s.fileToImage[fileName] = loaded.convertToFormat(
		QImage::Format_ARGB32_Premultiplied);
	for (const auto &entry : SectionIconCatalog()) {
		s.keyToFile[entry.key] = fileName;
	}
	SaveSectionIconsConfig();
	SectionIconsChangedStream().fire({});
	RepaintAllTopLevelWidgets();
	return true;
}

void ResetSingleSectionIcon(const QString &sectionKey) {
	EnsureSectionIconsLoaded();
	auto &s = SectionIconsCache();
	const auto it = s.keyToFile.find(sectionKey);
	if (it == s.keyToFile.end()) {
		return;
	}
	const auto oldFile = it->second;
	s.keyToFile.erase(it);
	bool stillUsed = false;
	for (const auto &[k, f] : s.keyToFile) {
		if (f == oldFile) {
			stillUsed = true;
			break;
		}
	}
	if (!stillUsed) {
		s.fileToImage.erase(oldFile);
		QFile::remove(SectionIconsDirPath() + u"/"_q + oldFile);
	}
	SaveSectionIconsConfig();
	SectionIconsChangedStream().fire({});
	RepaintAllTopLevelWidgets();
}

void ResetAllSectionIcons() {
	EnsureSectionIconsLoaded();
	auto &s = SectionIconsCache();
	s.keyToFile.clear();
	s.fileToImage.clear();
	QDir dir(SectionIconsDirPath());
	if (dir.exists()) {
		for (const auto &fi : dir.entryInfoList(QStringList{ u"*.png"_q }, QDir::Files)) {
			QFile::remove(fi.absoluteFilePath());
		}
	}
	SaveSectionIconsConfig();
	SectionIconsChangedStream().fire({});
	RepaintAllTopLevelWidgets();
}

[[nodiscard]] QString AutoDelMsConfigPath() {
	return cWorkingDir() + u"tdata/MediaTok_Avatars/autodel_ms.json"_q;
}

struct AutoDelMsCacheState {
	bool loaded = false;
	std::map<int64, int64> peerMs;
};

AutoDelMsCacheState &AutoDelMsCache() {
	static AutoDelMsCacheState state;
	return state;
}

void EnsureAutoDelMsLoaded() {
	auto &s = AutoDelMsCache();
	if (s.loaded) {
		return;
	}
	s.loaded = true;
	s.peerMs.clear();
	const auto obj = ReadJsonObject(AutoDelMsConfigPath());
	const auto mapObj = obj.value(u"peers"_q).toObject();
	for (auto it = mapObj.begin(); it != mapObj.end(); ++it) {
		bool ok = false;
		const int64 id = it.key().toLongLong(&ok);
		const int64 ms = static_cast<int64>(it.value().toDouble(0.0));
		if (ok && id != 0 && ms > 0) {
			s.peerMs[id] = std::clamp<int64>(ms, 50, 604800000);
		}
	}
}

void SaveAutoDelMsConfig() {
	EnsureAutoDelMsLoaded();
	QJsonObject peersObj;
	for (const auto &[id, ms] : AutoDelMsCache().peerMs) {
		if (ms > 0) {
			peersObj.insert(QString::number(id), double(ms));
		}
	}
	QJsonObject root;
	root.insert(u"peers"_q, peersObj);
	WriteJsonAtomic(AutoDelMsConfigPath(), root);
}

QString FormatPeerDisplayName(int64 dialogId) {
	if (PeerData *peer = getPeerFromDialogId(dialogId)) {
		const auto name = peer->name().trimmed();
		const auto user = RealMainUsername(peer).trimmed();
		if (!name.isEmpty() && !user.isEmpty()) {
			return u"%1 (@%2) • %3"_q.arg(name, user).arg(dialogId);
		}
		if (!name.isEmpty()) {
			return u"%1 • %2"_q.arg(name).arg(dialogId);
		}
	}
	return u"ID %1"_q.arg(dialogId);
}

[[nodiscard]] QString VisualEmojiStatusConfigPath() {
	return cWorkingDir() + u"tdata/MediaTok_Avatars/visual_emoji_status.json"_q;
}

struct VisualEmojiStatusCacheState {
	bool loaded = false;
	std::unordered_map<int64, DocumentId> peerEmoji;
};

VisualEmojiStatusCacheState &VisualEmojiStatusCache() {
	static VisualEmojiStatusCacheState state;
	return state;
}

void EnsureVisualEmojiStatusLoaded() {
	auto &s = VisualEmojiStatusCache();
	if (s.loaded) {
		return;
	}
	s.loaded = true;
	s.peerEmoji.clear();
	const auto obj = ReadJsonObject(VisualEmojiStatusConfigPath());
	const auto mapObj = obj.value(u"peers"_q).toObject();
	for (auto it = mapObj.begin(); it != mapObj.end(); ++it) {
		bool okId = false;
		bool okDoc = false;
		const int64 did = it.key().toLongLong(&okId);
		const uint64 doc = it.value().toString().toULongLong(&okDoc);
		if (okId && okDoc && did != 0 && doc != 0) {
			s.peerEmoji[did] = DocumentId(doc);
		}
	}
}

} // namespace

DocumentId VisualEmojiStatusId(not_null<const PeerData*> peer) {
	if (VisualBadgeMode(peer) == 5) {
		return DocumentId(0);
	}
	EnsureVisualEmojiStatusLoaded();
	const auto &m = VisualEmojiStatusCache().peerEmoji;
	const auto it = m.find(VisualDialogId(peer));
	return (it != m.end()) ? it->second : DocumentId(0);
}

void SetVisualEmojiStatusId(int64 dialogId, DocumentId docId) {
	EnsureVisualEmojiStatusLoaded();
	auto &m = VisualEmojiStatusCache().peerEmoji;
	if (docId == 0) {
		m.erase(dialogId);
	} else {
		m[dialogId] = docId;
	}
	QJsonObject peersObj;
	for (const auto &[id, d] : m) {
		if (d != 0) {
			peersObj.insert(QString::number(id), QString::number(uint64(d)));
		}
	}
	QJsonObject root;
	root.insert(u"peers"_q, peersObj);
	WriteJsonAtomic(VisualEmojiStatusConfigPath(), root);
	RepaintAllTopLevelWidgets();
}

int CheckmarkStyleMode() {
	EnsureCheckmarksLoaded();
	return CheckmarksCache().mode;
}

QString CheckmarkStyleSummary() {
	EnsureCheckmarksLoaded();
	const auto &s = CheckmarksCache();
	if (s.mode == 1) {
		return u"Точка (●)"_q;
	}
	if (s.mode == 2) {
		return u"Свои PNG"_q;
	}
	if (s.mode == 3) {
		return u"Эмодзи (%1 / %2)"_q.arg(s.deliveredEmoji, s.readEmoji);
	}
	return u"Классика (✓✓)"_q;
}

bool PaintCustomCheckmark(
		QPainter &p,
		const QRect &rect,
		bool isRead,
		const QColor &color) {
	EnsureCheckmarksLoaded();
	const auto &s = CheckmarksCache();
	if (s.mode == 0) {
		return false;
	}
	if (s.mode == 1) {
		p.save();
		p.setRenderHint(QPainter::Antialiasing, true);
		const QPointF center(
			rect.x() + rect.width() * 0.5,
			rect.y() + rect.height() * 0.5);
		if (isRead) {
			p.setPen(Qt::NoPen);
			p.setBrush(color);
			p.drawEllipse(center, 3.5, 3.5);
		} else {
			QColor ringColor = color;
			ringColor.setAlphaF(std::min(1.0, ringColor.alphaF() * 0.85));
			p.setPen(QPen(ringColor, 1.4));
			p.setBrush(Qt::NoBrush);
			p.drawEllipse(center, 3.1, 3.1);
		}
		p.restore();
		return true;
	}
	if (s.mode == 2) {
		const QImage &img = isRead ? s.readImg : s.deliveredImg;
		if (img.isNull()) {
			return false;
		}
		const double side = double(std::clamp(
			std::min(rect.width(), rect.height()),
			12,
			16));
		const QRectF dst(
			rect.x() + (rect.width() - side) * 0.5,
			rect.y() + (rect.height() - side) * 0.5,
			side,
			side);
		p.save();
		p.setRenderHints(
			QPainter::Antialiasing | QPainter::SmoothPixmapTransform,
			true);
		p.drawImage(dst, img);
		p.restore();
		return true;
	}
	if (s.mode == 3) {
		const QString &glyph = isRead ? s.readEmoji : s.deliveredEmoji;
		if (glyph.isEmpty()) {
			return false;
		}
		p.save();
		p.setRenderHints(
			QPainter::Antialiasing | QPainter::TextAntialiasing,
			true);
		QFont emojiFont(u"Segoe UI Emoji"_q);
		emojiFont.setPixelSize(std::clamp(std::min(rect.width(), rect.height()) - 2, 10, 14));
		p.setFont(emojiFont);
		p.setPen(color);
		p.drawText(rect, Qt::AlignCenter, glyph);
		p.restore();
		return true;
	}
	return false;
}

void ShowCheckmarkStudioBox(not_null<Window::SessionController*> controller) {
	EnsureCheckmarksLoaded();
	const auto weakCtrl = base::make_weak(controller);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Галочки прочтения"_q));
		box->setWidth(st::boxWideWidth);

		const QPointer<Ui::GenericBox> weakBox = box.get();
		const auto container = box->verticalLayout();

		const auto preview = container->add(object_ptr<Ui::RpWidget>(container));
		preview->resize(st::boxWideWidth, 74);
		preview->setMinimumHeight(74);
		const QPointer<Ui::RpWidget> weakPreview = preview;
		preview->paintRequest(
		) | rpl::on_next([=] {
			if (!weakPreview) {
				return;
			}
			QPainter p(weakPreview.data());
			p.setRenderHints(
				QPainter::Antialiasing | QPainter::SmoothPixmapTransform,
				true);
			const int w = weakPreview->width();
			const int h = weakPreview->height();
			const int pad = 22;
			const int gap = 12;
			const int cardW = std::max(80, (w - pad * 2 - gap) / 2);
			const int cardH = h - 12;

			auto paintCard = [&](int x, const QString &caption, const QString &timeStr, bool isRead) {
				const QRect cardRect(x, 6, cardW, cardH);
				QPainterPath path;
				path.addRoundedRect(cardRect, 10, 10);
				p.fillPath(path, st::windowBgOver->c);

				p.setFont(st::semiboldFont);
				p.setPen(st::windowFg->c);
				p.drawText(
					QRect(x + 12, 12, cardW - 24, 20),
					Qt::AlignLeft | Qt::AlignVCenter,
					caption);

				p.setFont(st::normalFont);
				p.setPen(st::windowSubTextFg->c);
				const QRect timeRect(x + 12, 36, cardW - 44, 20);
				p.drawText(timeRect, Qt::AlignLeft | Qt::AlignVCenter, timeStr);

				const QRect iconRect(x + cardW - 30, 38, 18, 16);
				const QColor fg = st::windowActiveTextFg->c;
				if (!PaintCustomCheckmark(p, iconRect, isRead, fg)) {
					DrawClassicCheckmarkPreview(p, iconRect, isRead, fg);
				}
			};

			paintCard(pad, u"Доставлено"_q, u"12:00"_q, false);
			paintCard(pad + cardW + gap, u"Прочитано"_q, u"12:01"_q, true);
		}, preview->lifetime());

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Стиль галочек"_q));

		const auto modeGroup = std::make_shared<Ui::RadiobuttonGroup>(
			CheckmarkStyleMode());
		const std::pair<int, QString> modes[] = {
			{ 0, u"Классические (✓✓)"_q },
			{ 1, u"Минималистичная точка (●)"_q },
			{ 2, u"Свои PNG (доставлено / прочитано)"_q },
			{ 3, u"Эмодзи-галочки (👀 / 🔥, 💎 / 👑 и любые свои)"_q },
		};
		for (const auto &[val, label] : modes) {
			box->addRow(object_ptr<Ui::Radiobutton>(
				container,
				modeGroup,
				val,
				label,
				st::autolockButton));
		}

		modeGroup->setChangedCallback([=](int value) {
			SaveCheckmarksMode(value);
			if (weakPreview) {
				weakPreview->update();
			}
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Галочки прочтения: %1"_q.arg(CheckmarkStyleSummary()));
			}
		});

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Эмодзи вместо галочек (быстрые наборы и свои)"_q));
		const auto delivEmojiField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"Эмодзи «Доставлено» (напр. 👀)"_q),
			CheckmarksCache().deliveredEmoji));
		const auto readEmojiField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"Эмодзи «Прочитано» (напр. 🔥)"_q),
			CheckmarksCache().readEmoji));
		const QPointer<Ui::InputField> weakDelivField = delivEmojiField;
		const QPointer<Ui::InputField> weakReadField = readEmojiField;

		auto applyEmojiPair = [=](const QString &d, const QString &r) {
			if (weakDelivField) weakDelivField->setText(d);
			if (weakReadField) weakReadField->setText(r);
			SaveCheckmarksConfig(3, d, r);
			if (weakBox) {
				modeGroup->setValue(3);
				if (weakPreview) weakPreview->update();
			}
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Эмодзи-галочки применены: %1 / %2"_q.arg(d, r));
			}
		};

		const std::pair<QString, QString> presets[] = {
			{ u"👀"_q, u"🔥"_q },
			{ u"💎"_q, u"👑"_q },
			{ u"🤍"_q, u"💜"_q },
			{ u"🌙"_q, u"⭐"_q },
			{ u"🫧"_q, u"⚡"_q },
		};
		for (const auto &[d, r] : presets) {
			container->add(object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(u"Набор: %1 (доставлено)  →  %2 (прочитано)"_q.arg(d, r)),
				st::infoProfileButton))->setClickedCallback([=] {
				applyEmojiPair(d, r);
			});
		}
		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Применить свои эмодзи из полей выше"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			const auto d = weakDelivField ? weakDelivField->getLastText().trimmed() : u"👀"_q;
			const auto r = weakReadField ? weakReadField->getLastText().trimmed() : u"🔥"_q;
			applyEmojiPair(d.isEmpty() ? u"👀"_q : d, r.isEmpty() ? u"🔥"_q : r);
		});

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Свои PNG-файлы"_q));

		auto pngStatusText = [] {
			EnsureCheckmarksLoaded();
			const auto &s = CheckmarksCache();
			const auto d = s.deliveredImg.isNull() ? u"не задано"_q : u"задано"_q;
			const auto r = s.readImg.isNull() ? u"не задано"_q : u"задано"_q;
			return u"Доставлено: %1  •  Прочитано: %2"_q.arg(d, r);
		};
		const auto statusVar = std::make_shared<rpl::variable<QString>>(pngStatusText());
		box->addRow(object_ptr<Ui::FlatLabel>(
			container,
			statusVar->value(),
			st::boxDividerLabel));

		auto makePickHandler = [=](bool isRead) {
			return [=] {
				if (!weakBox) {
					return;
				}
				const auto title = isRead
					? u"Выберите PNG для статуса «Прочитано»"_q
					: u"Выберите PNG для статуса «Доставлено»"_q;
				FileDialog::GetOpenPath(
					weakBox.data(),
					title,
					FileDialog::ImagesFilter(),
					[=](FileDialog::OpenResult &&res) {
						if (res.paths.isEmpty()) {
							return;
						}
						QString err;
						if (!SaveNormalizedPngAtomic(
								res.paths.front(),
								CheckmarkPngPath(isRead),
								128,
								false,
								&err)) {
							if (const auto ctrl = weakCtrl.get()) {
								ctrl->showToast(err);
							}
							return;
						}
						ReloadCheckmarksCache();
						SaveCheckmarksMode(2);
						if (weakBox) {
							modeGroup->setValue(2);
							*statusVar = pngStatusText();
							if (weakPreview) {
								weakPreview->update();
							}
						}
						if (const auto ctrl = weakCtrl.get()) {
							ctrl->showToast(isRead
								? u"PNG для «Прочитано» сохранено и применено"_q
								: u"PNG для «Доставлено» сохранено и применено"_q);
						}
					});
			};
		};

		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Выбрать PNG для «Доставлено»..."_q),
			st::infoProfileButton))->setClickedCallback(makePickHandler(false));

		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Выбрать PNG для «Прочитано»..."_q),
			st::infoProfileButton))->setClickedCallback(makePickHandler(true));

		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Сбросить свои PNG и вернуть классику"_q),
			st::infoBlockButton))->setClickedCallback([=] {
			QFile::remove(CheckmarkPngPath(false));
			QFile::remove(CheckmarkPngPath(true));
			ReloadCheckmarksCache();
			SaveCheckmarksMode(0);
			if (weakBox) {
				modeGroup->setValue(0);
				*statusVar = pngStatusText();
				if (weakPreview) {
					weakPreview->update();
				}
			}
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Галочки сброшены к классическим (✓✓)"_q);
			}
		});

		box->addButton(rpl::single(u"Готово"_q), [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
		});
	}));
}

int CustomSectionIconCount() {
	EnsureSectionIconsLoaded();
	return int(SectionIconsCache().keyToFile.size());
}

void BindSectionCustomIcon(
		Ui::SettingsButton *button,
		const QString &sectionKey,
		const style::SettingsButton *stPtr) {
	if (!button || sectionKey.isEmpty()) {
		return;
	}
	const auto &st = stPtr ? *stPtr : st::settingsButton;

	const int maxIconSide = style::ConvertScale(56);
	QPointer<QWidget> defaultIcon;
	for (auto *obj : button->children()) {
		auto *w = qobject_cast<QWidget*>(obj);
		if (!w) {
			continue;
		}
		if (w->testAttribute(Qt::WA_TransparentForMouseEvents)
			&& !dynamic_cast<Ui::FlatLabel*>(w)
			&& w->width() > 0 && w->width() <= maxIconSide
			&& w->height() > 0 && w->height() <= maxIconSide) {
			defaultIcon = w;
			break;
		}
	}

	const auto overlay = Ui::CreateChild<Ui::RpWidget>(button);
	const QPointer<Ui::RpWidget> weakOverlay = overlay;
	const int side = (defaultIcon && defaultIcon->width() >= style::ConvertScale(18))
		? std::clamp(defaultIcon->width(), style::ConvertScale(20), style::ConvertScale(32))
		: style::ConvertScale(24);
	overlay->setAttribute(Qt::WA_TransparentForMouseEvents);
	overlay->resize(side, side);
	overlay->raise();

	button->sizeValue(
	) | rpl::on_next([=, left = st.iconLeft](QSize size) {
		if (weakOverlay) {
			const int x = (defaultIcon && defaultIcon->x() > 0) ? defaultIcon->x() : left;
			weakOverlay->moveToLeft(
				x,
				(size.height() - side) / 2,
				size.width());
		}
	}, overlay->lifetime());

	overlay->paintRequest(
	) | rpl::on_next([=] {
		if (!weakOverlay) {
			return;
		}
		const QImage img = CachedSectionIconImage(sectionKey);
		if (img.isNull()) {
			return;
		}
		QPainter p(weakOverlay.data());
		p.setRenderHints(
			QPainter::Antialiasing | QPainter::SmoothPixmapTransform,
			true);
		QPainterPath clip;
		const double radius = double(side) * 0.25;
		clip.addRoundedRect(QRectF(0.0, 0.0, double(side), double(side)), radius, radius);
		p.setClipPath(clip);
		p.drawImage(QRectF(0.0, 0.0, double(side), double(side)), img);
	}, overlay->lifetime());

	SectionIconsChangedStream().events_starting_with(
		{}
	) | rpl::on_next([=] {
		const bool has = HasCustomSectionIcon(sectionKey);
		if (defaultIcon) {
			defaultIcon->setVisible(!has);
		}
		if (weakOverlay) {
			weakOverlay->setVisible(has);
			if (has) {
				weakOverlay->update();
			}
		}
	}, overlay->lifetime());
}

void ShowSectionIconStudioBox(not_null<Window::SessionController*> controller) {
	EnsureSectionIconsLoaded();
	const auto weakCtrl = base::make_weak(controller);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Иконки разделов"_q));
		box->setWidth(st::boxWideWidth);

		const QPointer<Ui::GenericBox> weakBox = box.get();
		const auto container = box->verticalLayout();

		auto summaryProducer = SectionIconsChangedStream().events_starting_with(
			{}
		) | rpl::map([] {
			return u"Настроено кастомных иконок: %1 из %2. Выберите 1 фото сразу для всех разделов или настройте каждый раздел отдельно."_q
				.arg(CustomSectionIconCount())
				.arg(SectionIconCatalog().size());
		});
		box->addRow(object_ptr<Ui::FlatLabel>(
			container,
			std::move(summaryProducer),
			st::boxLabel));

		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"1 фото → на все разделы"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			if (!weakBox) {
				return;
			}
			FileDialog::GetOpenPath(
				weakBox.data(),
				u"Выберите фото или PNG для всех разделов"_q,
				FileDialog::ImagesFilter(),
				[=](FileDialog::OpenResult &&res) {
					if (res.paths.isEmpty()) {
						return;
					}
					QString err;
					if (!SetAllSectionIconsFromFile(res.paths.front(), &err)) {
						if (const auto ctrl = weakCtrl.get()) {
							ctrl->showToast(err);
						}
						return;
					}
					if (const auto ctrl = weakCtrl.get()) {
						ctrl->showToast(u"Иконка применена ко всем разделам настроек"_q);
					}
				});
		});

		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Сбросить все иконки"_q),
			st::infoBlockButton))->setClickedCallback([=] {
			ResetAllSectionIcons();
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Все иконки разделов сброшены к стандартным"_q);
			}
		});

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Отдельные разделы"_q));

		for (const auto &entry : SectionIconCatalog()) {
			const auto key = entry.key;
			const auto title = entry.title;

			auto rowTitle = SectionIconsChangedStream().events_starting_with(
				{}
			) | rpl::map([=] {
				return HasCustomSectionIcon(key)
					? (title + u"  •  Своя PNG"_q)
					: title;
			});

			const auto btn = container->add(object_ptr<Ui::SettingsButton>(
				container,
				std::move(rowTitle),
				st::settingsButton));
			const auto thumb = Ui::CreateChild<Ui::RpWidget>(btn);
			const QPointer<Ui::RpWidget> weakThumb = thumb;
			constexpr int kThumbSide = 24;
			thumb->setAttribute(Qt::WA_TransparentForMouseEvents);
			thumb->resize(kThumbSide, kThumbSide);
			thumb->show();
			btn->sizeValue(
			) | rpl::on_next([=](QSize sz) {
				if (weakThumb) {
					weakThumb->moveToLeft(
						st::settingsButton.iconLeft,
						(sz.height() - kThumbSide) / 2,
						sz.width());
				}
			}, thumb->lifetime());
			thumb->paintRequest(
			) | rpl::on_next([=] {
				if (!weakThumb) {
					return;
				}
				QPainter p(weakThumb.data());
				p.setRenderHints(
					QPainter::Antialiasing | QPainter::SmoothPixmapTransform,
					true);
				const QRectF r(0.0, 0.0, double(kThumbSide), double(kThumbSide));
				QPainterPath clip;
				clip.addRoundedRect(r, 6.0, 6.0);
				const QImage img = CachedSectionIconImage(key);
				if (!img.isNull()) {
					p.setClipPath(clip);
					p.drawImage(r, img);
				} else {
					p.fillPath(clip, st::windowBgOver->c);
					p.setPen(QPen(st::windowSubTextFg->c, 1.2));
					p.drawRoundedRect(r.adjusted(1.0, 1.0, -1.0, -1.0), 5.0, 5.0);
				}
			}, thumb->lifetime());
			SectionIconsChangedStream().events(
			) | rpl::on_next([=] {
				if (weakThumb) {
					weakThumb->update();
				}
			}, thumb->lifetime());

			btn->setClickedCallback([=] {
				auto openPicker = [=](QWidget *parentWidget) {
					if (!parentWidget) {
						return;
					}
					FileDialog::GetOpenPath(
						parentWidget,
						u"Выберите PNG-иконку для «%1»"_q.arg(title),
						FileDialog::ImagesFilter(),
						[=](FileDialog::OpenResult &&res) {
							if (res.paths.isEmpty()) {
								return;
							}
							QString err;
							if (!SetCustomSectionIconFromFile(key, res.paths.front(), &err)) {
								if (const auto ctrl = weakCtrl.get()) {
									ctrl->showToast(err);
								}
								return;
							}
							if (const auto ctrl = weakCtrl.get()) {
								ctrl->showToast(u"Иконка обновлена: %1"_q.arg(title));
							}
						});
				};

				if (!HasCustomSectionIcon(key)) {
					openPicker(weakBox.data());
					return;
				}

				const auto ctrl = weakCtrl.get();
				if (!ctrl) {
					return;
				}
				ctrl->show(Box([=](not_null<Ui::GenericBox*> actionBox) {
					actionBox->setTitle(rpl::single(title));
					const QPointer<Ui::GenericBox> weakActionBox = actionBox.get();
					const auto body = actionBox->verticalLayout();

					const auto bigPreview = body->add(object_ptr<Ui::RpWidget>(body));
					bigPreview->resize(st::boxWidth, 84);
					bigPreview->setMinimumHeight(84);
					const QPointer<Ui::RpWidget> weakBig = bigPreview;
					bigPreview->paintRequest(
					) | rpl::on_next([=] {
						if (!weakBig) {
							return;
						}
						const QImage img = CachedSectionIconImage(key);
						if (img.isNull()) {
							return;
						}
						QPainter p(weakBig.data());
						p.setRenderHints(
							QPainter::Antialiasing | QPainter::SmoothPixmapTransform,
							true);
						const double side = 64.0;
						const QRectF r(
							(weakBig->width() - side) * 0.5,
							10.0,
							side,
							side);
						QPainterPath clip;
						clip.addRoundedRect(r, 14.0, 14.0);
						p.setClipPath(clip);
						p.drawImage(r, img);
					}, bigPreview->lifetime());

					body->add(object_ptr<Ui::SettingsButton>(
						body,
						rpl::single(u"Заменить PNG-иконку..."_q),
						st::infoProfileButton))->setClickedCallback([=] {
						if (weakActionBox) {
							weakActionBox->closeBox();
						}
						openPicker(weakBox.data());
					});

					body->add(object_ptr<Ui::SettingsButton>(
						body,
						rpl::single(u"Сбросить этот раздел к стандартной"_q),
						st::infoBlockButton))->setClickedCallback([=] {
						ResetSingleSectionIcon(key);
						if (weakActionBox) {
							weakActionBox->closeBox();
						}
						if (const auto c = weakCtrl.get()) {
							c->showToast(u"Иконка раздела сброшена: %1"_q.arg(title));
						}
					});

					actionBox->addButton(rpl::single(u"Отмена"_q), [=] {
						if (weakActionBox) {
							weakActionBox->closeBox();
						}
					});
				}));
			});
		}

		box->addButton(rpl::single(u"Готово"_q), [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
		});
	}));
}

std::optional<int64> ParseDurationMs(const QString &raw) {
	const auto k = raw.trimmed().toLower();
	if (k.isEmpty()) {
		return std::nullopt;
	}
	if (k == u"0"_q || k == u"off"_q || k == u"выкл"_q || k == u"stop"_q || k == u"disable"_q) {
		return int64(0);
	}
	static const QRegularExpression kRe(
		uR"(^(\d+(?:[.,]\d+)?)\s*(ms|мс|s|sec|сек|с|m|min|мин|м|h|hr|ч|d|д)?$)"_q,
		QRegularExpression::CaseInsensitiveOption);
	const auto m = kRe.match(k);
	if (!m.hasMatch()) {
		return std::nullopt;
	}
	auto numStr = m.captured(1);
	numStr.replace(',', '.');
	bool ok = false;
	const double num = numStr.toDouble(&ok);
	if (!ok || num <= 0.0) {
		return std::nullopt;
	}
	const auto unit = m.captured(2).toLower();
	double mult = 1000.0;
	if (unit == u"ms"_q || unit == u"мс"_q) {
		mult = 1.0;
	} else if (unit == u"m"_q || unit == u"min"_q || unit == u"мин"_q || unit == u"м"_q) {
		mult = 60000.0;
	} else if (unit == u"h"_q || unit == u"hr"_q || unit == u"ч"_q) {
		mult = 3600000.0;
	} else if (unit == u"d"_q || unit == u"д"_q) {
		mult = 86400000.0;
	}
	const double rawMs = num * mult;
	if (!std::isfinite(rawMs)) {
		return std::nullopt;
	}
	const int64 ms = static_cast<int64>(std::llround(rawMs));
	return std::clamp<int64>(ms, 50, 604800000);
}

QString FormatDurationMs(int64 ms) {
	if (ms <= 0) {
		return u"выкл"_q;
	}
	if (ms < 1000 || (ms % 1000 != 0)) {
		return u"%1 мс"_q.arg(ms);
	}
	return FormatDurationShort(int(ms / 1000));
}

int64 AutoDeleteOutgoingMs(int64 dialogId) {
	EnsureAutoDelMsLoaded();
	const auto &msMap = AutoDelMsCache().peerMs;
	if (const auto it = msMap.find(dialogId); it != msMap.end() && it->second > 0) {
		return it->second;
	}
	const int legacySec = AyuSettings::getInstance().autoDeleteOutgoingSeconds(dialogId);
	return legacySec > 0 ? (int64(legacySec) * 1000) : int64(0);
}

void SetAutoDeleteOutgoingMs(int64 dialogId, int64 ms) {
	EnsureAutoDelMsLoaded();
	auto &msMap = AutoDelMsCache().peerMs;
	if (ms <= 0) {
		msMap.erase(dialogId);
		AyuSettings::getInstance().setAutoDeleteOutgoingSeconds(dialogId, 0);
	} else {
		const int64 clamped = std::clamp<int64>(ms, 50, 604800000);
		msMap[dialogId] = clamped;
		if (clamped >= 1000 && (clamped % 1000 == 0)) {
			AyuSettings::getInstance().setAutoDeleteOutgoingSeconds(
				dialogId,
				int(clamped / 1000));
		} else {
			AyuSettings::getInstance().setAutoDeleteOutgoingSeconds(dialogId, 0);
		}
	}
	SaveAutoDelMsConfig();
}

void ClearAllAutoDeleteOutgoingTimers() {
	EnsureAutoDelMsLoaded();
	AutoDelMsCache().peerMs.clear();
	SaveAutoDelMsConfig();
	AyuSettings::getInstance().clearAutoDeleteOutgoingPeers();
}

int ActiveAutoDeleteTimerCount() {
	EnsureAutoDelMsLoaded();
	std::set<int64> ids;
	for (const auto &[id, ms] : AutoDelMsCache().peerMs) {
		if (ms > 0) {
			ids.insert(id);
		}
	}
	for (const auto &[id, sec] : AyuSettings::getInstance().autoDeleteOutgoingPeers()) {
		if (sec > 0) {
			ids.insert(id);
		}
	}
	return int(ids.size());
}

void ShowAutoDeleteTimerBox(
		not_null<Window::SessionController*> controller,
		PeerData *targetPeer) {
	EnsureAutoDelMsLoaded();
	const auto weakCtrl = base::make_weak(controller);
	PeerData *activePeer = targetPeer ? targetPeer : controller->activeChatCurrent().peer();
	const int64 initialDialogId = activePeer ? getDialogIdFromPeer(activePeer) : int64(0);
	const QString activeChatCaption = activePeer
		? u"Текущий чат: %1 (таймер: %2)"_q.arg(
			FormatPeerDisplayName(initialDialogId),
			FormatDurationMs(AutoDeleteOutgoingMs(initialDialogId)))
		: u"Откройте чат или введите ID чата/пользователя ниже."_q;

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Таймеры автоудаления"_q));
		box->setWidth(st::boxWideWidth);

		const QPointer<Ui::GenericBox> weakBox = box.get();
		const auto container = box->verticalLayout();

		box->addRow(object_ptr<Ui::FlatLabel>(
			container,
			rpl::single(activeChatCaption),
			st::boxLabel));

		const auto peerIdField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"ID чата или пользователя"_q),
			initialDialogId != 0 ? QString::number(initialDialogId) : QString()));

		const int64 curMs = initialDialogId != 0 ? AutoDeleteOutgoingMs(initialDialogId) : 0;
		int initialUnit = 1; // 0 = ms, 1 = s, 2 = min, 3 = h
		QString initialValue = u"30"_q;
		if (curMs > 0) {
			if (curMs < 1000 || (curMs % 1000 != 0)) {
				initialUnit = 0;
				initialValue = QString::number(curMs);
			} else if (curMs % 3600000 == 0) {
				initialUnit = 3;
				initialValue = QString::number(curMs / 3600000);
			} else if (curMs % 60000 == 0) {
				initialUnit = 2;
				initialValue = QString::number(curMs / 60000);
			} else {
				initialUnit = 1;
				initialValue = QString::number(curMs / 1000);
			}
		}

		const auto valueField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"Значение времени (напр. 500 или 30)"_q),
			initialValue));

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Единицы измерения"_q));

		const auto unitGroup = std::make_shared<Ui::RadiobuttonGroup>(initialUnit);
		const std::pair<int, QString> units[] = {
			{ 0, u"Миллисекунды (мс)"_q },
			{ 1, u"Секунды (сек)"_q },
			{ 2, u"Минуты (мин)"_q },
			{ 3, u"Часы (ч)"_q },
		};
		for (const auto &[uVal, uLabel] : units) {
			box->addRow(object_ptr<Ui::Radiobutton>(
				container,
				unitGroup,
				uVal,
				uLabel,
				st::autolockButton));
		}

		auto resolveTargetId = [=]() -> int64 {
			bool ok = false;
			const int64 parsed = peerIdField->getLastText().trimmed().toLongLong(&ok);
			return (ok && parsed != 0) ? parsed : int64(0);
		};

		auto reopenBox = [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
			if (const auto ctrl = weakCtrl.get()) {
				ShowAutoDeleteTimerBox(ctrl, nullptr);
			}
		};

		Ui::AddSkip(container);
		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Применить таймер к этому чату"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			const int64 did = resolveTargetId();
			if (did == 0) {
				if (const auto ctrl = weakCtrl.get()) {
					ctrl->showToast(u"Укажите корректный ID чата или откройте нужный чат"_q);
				}
				return;
			}
			auto rawNum = valueField->getLastText().trimmed();
			rawNum.replace(',', '.');
			bool ok = false;
			const double num = rawNum.toDouble(&ok);
			if (!ok || num <= 0.0) {
				if (const auto ctrl = weakCtrl.get()) {
					ctrl->showToast(u"Введите положительное число"_q);
				}
				return;
			}
			const int u = unitGroup->current();
			const double mult = (u == 0) ? 1.0 : (u == 1) ? 1000.0 : (u == 2) ? 60000.0 : 3600000.0;
			const int64 ms = std::clamp<int64>(
				static_cast<int64>(std::llround(num * mult)),
				50,
				604800000);
			SetAutoDeleteOutgoingMs(did, ms);
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Таймер автоудаления задан: %1"_q.arg(FormatDurationMs(ms)));
			}
			reopenBox();
		});

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Быстрые пресеты"_q));
		const std::pair<QString, int64> presets[] = {
			{ u"200 мс"_q, 200 },
			{ u"500 мс"_q, 500 },
			{ u"5 сек"_q, 5000 },
			{ u"30 сек"_q, 30000 },
			{ u"5 мин"_q, 300000 },
			{ u"1 ч"_q, 3600000 },
		};
		for (const auto &[pLabel, pMs] : presets) {
			container->add(object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(u"Установить %1"_q.arg(pLabel)),
				st::infoProfileButton))->setClickedCallback([=] {
				const int64 did = resolveTargetId();
				if (did == 0) {
					if (const auto ctrl = weakCtrl.get()) {
						ctrl->showToast(u"Укажите ID чата или откройте чат"_q);
					}
					return;
				}
				SetAutoDeleteOutgoingMs(did, pMs);
				if (const auto ctrl = weakCtrl.get()) {
					ctrl->showToast(u"Таймер автоудаления: %1"_q.arg(FormatDurationMs(pMs)));
				}
				reopenBox();
			});
		}

		std::map<int64, int64> merged;
		for (const auto &[id, sec] : AyuSettings::getInstance().autoDeleteOutgoingPeers()) {
			if (sec > 0) {
				merged[id] = int64(sec) * 1000;
			}
		}
		for (const auto &[id, ms] : AutoDelMsCache().peerMs) {
			if (ms > 0) {
				merged[id] = ms;
			}
		}

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(
			container,
			rpl::single(u"Активные таймеры (%1)"_q.arg(merged.size())));

		if (merged.empty()) {
			box->addRow(object_ptr<Ui::FlatLabel>(
				container,
				rpl::single(u"Активных таймеров пока нет. Можно также писать .autodel 500ms / 10s / 5m / 1h в любом чате."_q),
				st::boxDividerLabel));
		} else {
			for (const auto &[id, ms] : merged) {
				const auto rowLabel = u"%1 — %2 (удалить)"_q.arg(
					FormatPeerDisplayName(id),
					FormatDurationMs(ms));
				container->add(object_ptr<Ui::SettingsButton>(
					container,
					rpl::single(rowLabel),
					st::infoProfileButton))->setClickedCallback([=] {
					SetAutoDeleteOutgoingMs(id, 0);
					if (const auto ctrl = weakCtrl.get()) {
						ctrl->showToast(u"Таймер удалён для ID %1"_q.arg(id));
					}
					reopenBox();
				});
			}

			container->add(object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(u"Сбросить все таймеры"_q),
				st::infoBlockButton))->setClickedCallback([=] {
				ClearAllAutoDeleteOutgoingTimers();
				if (const auto ctrl = weakCtrl.get()) {
					ctrl->showToast(u"Все таймеры автоудаления сброшены"_q);
				}
				reopenBox();
			});
		}

		box->addButton(rpl::single(u"Закрыть"_q), [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
		});
	}));
}

void ShowShadowIgnoreManagerBox(not_null<Window::SessionController*> controller) {
	const auto weakCtrl = base::make_weak(controller);
	PeerData *activePeer = controller->activeChatCurrent().peer();
	const int64 activeDialogId = (activePeer && !activePeer->isSelf())
		? getDialogIdFromPeer(activePeer)
		: int64(0);

	const auto &rawSet = AyuSettings::getInstance().shadowBanIds();
	std::vector<int64> ids(rawSet.begin(), rawSet.end());
	std::sort(ids.begin(), ids.end());

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Менеджер Теневого Игнора"_q));
		box->setWidth(st::boxWideWidth);

		const QPointer<Ui::GenericBox> weakBox = box.get();
		const auto container = box->verticalLayout();

		auto reopenBox = [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
			if (const auto ctrl = weakCtrl.get()) {
				ShowShadowIgnoreManagerBox(ctrl);
			}
		};

		box->addRow(object_ptr<Ui::FlatLabel>(
			container,
			rpl::single(
				u"Теневой игнор полностью скрывает сообщения выбранных пользователей и каналов локально без блокировки в Telegram.\nСейчас в списке: %1"_q
					.arg(ids.size())),
			st::boxLabel));

		if (activeDialogId != 0) {
			const bool alreadyBanned = AyuSettings::getInstance().isShadowBanned(activeDialogId);
			const auto btnText = alreadyBanned
				? u"Убрать текущий чат из игнора (%1)"_q.arg(FormatPeerDisplayName(activeDialogId))
				: u"Добавить текущий чат в игнор (%1)"_q.arg(FormatPeerDisplayName(activeDialogId));
			container->add(object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(btnText),
				alreadyBanned ? st::infoBlockButton : st::infoProfileButton))->setClickedCallback([=] {
				if (alreadyBanned) {
					AyuSettings::getInstance().removeShadowBan(activeDialogId);
					if (const auto ctrl = weakCtrl.get()) {
						ctrl->showToast(u"Убрано из Теневого Игнора: %1"_q.arg(activeDialogId));
					}
				} else {
					AyuSettings::getInstance().addShadowBan(activeDialogId);
					if (const auto ctrl = weakCtrl.get()) {
						ctrl->showToast(u"Добавлено в Теневой Игнор: %1"_q.arg(activeDialogId));
					}
				}
				reopenBox();
			});
		}

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Добавить по ID"_q));

		const auto idField = box->addRow(object_ptr<Ui::InputField>(
			container,
			st::defaultInputField,
			rpl::single(u"ID пользователя или канала (напр. 123456789)"_q)));

		container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(u"Добавить в Теневой Игнор"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			bool ok = false;
			const int64 parsedId = idField->getLastText().trimmed().toLongLong(&ok);
			if (!ok || parsedId == 0) {
				if (const auto ctrl = weakCtrl.get()) {
					ctrl->showToast(u"Введите корректный числовой ID"_q);
				}
				return;
			}
			AyuSettings::getInstance().addShadowBan(parsedId);
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Добавлено в Теневой Игнор: %1"_q.arg(parsedId));
			}
			reopenBox();
		});

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(
			container,
			rpl::single(u"Список Теневого Игнора (%1)"_q.arg(ids.size())));

		if (ids.empty()) {
			box->addRow(object_ptr<Ui::FlatLabel>(
				container,
				rpl::single(u"Список пуст. Вы можете добавить ID выше или выбрать «Теневой бан» в контекстном меню чата."_q),
				st::boxDividerLabel));
		} else {
			for (const int64 id : ids) {
				const auto rowText = u"%1 — убрать"_q.arg(FormatPeerDisplayName(id));
				container->add(object_ptr<Ui::SettingsButton>(
					container,
					rpl::single(rowText),
					st::infoProfileButton))->setClickedCallback([=] {
					AyuSettings::getInstance().removeShadowBan(id);
					if (const auto ctrl = weakCtrl.get()) {
						ctrl->showToast(u"Убрано из Теневого Игнора: %1"_q.arg(id));
					}
					reopenBox();
				});
			}

			container->add(object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(u"Очистить весь список Теневого Игнора"_q),
				st::infoBlockButton))->setClickedCallback([=] {
				const auto ctrl = weakCtrl.get();
				if (!ctrl) {
					return;
				}
				ctrl->show(Ui::MakeConfirmBox({
					.text = u"Убрать всех пользователей и каналы (%1) из Теневого Игнора?"_q.arg(ids.size()),
					.confirmed = [=](Fn<void()> close) {
						close();
						const auto copy = AyuSettings::getInstance().shadowBanIds();
						for (const int64 id : copy) {
							AyuSettings::getInstance().removeShadowBan(id);
						}
						if (const auto c = weakCtrl.get()) {
							c->showToast(u"Список Теневого Игнора полностью очищен"_q);
						}
						reopenBox();
					},
					.confirmText = u"Очистить"_q,
					.cancelText = u"Отмена"_q,
				}));
			});
		}

		box->addButton(rpl::single(u"Закрыть"_q), [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
		});
	}));
}

namespace {

struct PhishingExtractedLink {
	QString url;
	QString displayText;
	QString source;
};

[[nodiscard]] QString PhishingExtractHost(const QString &rawUrl) {
	const auto trimmed = rawUrl.trimmed();
	const QUrl parsed(trimmed);
	if (parsed.isValid() && !parsed.host().isEmpty()) {
		return parsed.host().toLower();
	}
	QString s = trimmed.toLower();
	const int schemePos = s.indexOf(u"://"_q);
	if (schemePos >= 0) {
		s = s.mid(schemePos + 3);
	}
	const int atPos = s.lastIndexOf('@');
	if (atPos >= 0) {
		s = s.mid(atPos + 1);
	}
	for (const QChar sep : { QChar('/'), QChar('?'), QChar('#'), QChar(':') }) {
		const int idx = s.indexOf(sep);
		if (idx >= 0) {
			s = s.left(idx);
		}
	}
	return s;
}

[[nodiscard]] QString PhishingRegistrableDomain(const QString &host) {
	QString clean = host.toLower();
	while (clean.endsWith('.')) {
		clean.chop(1);
	}
	const auto parts = clean.split('.', Qt::SkipEmptyParts);
	if (parts.size() < 2) {
		return clean;
	}
	static const QStringList kTwoLevel = {
		u"co.uk"_q, u"org.uk"_q, u"com.au"_q, u"com.br"_q, u"com.tr"_q,
		u"co.jp"_q, u"com.ua"_q, u"ru.com"_q, u"net.ru"_q, u"org.ru"_q, u"com.ru"_q,
	};
	const QString lastTwo = parts[parts.size() - 2] + u"."_q + parts[parts.size() - 1];
	if (kTwoLevel.contains(lastTwo) && parts.size() >= 3) {
		return parts[parts.size() - 3] + u"."_q + lastTwo;
	}
	return lastTwo;
}

[[nodiscard]] bool PhishingIsPrivateAddress(const QHostAddress &addr) {
	if (addr.isNull() || addr.isLoopback() || addr.isLinkLocal() || addr.isMulticast()) {
		return true;
	}
	bool okV4 = false;
	const quint32 ip4 = addr.toIPv4Address(&okV4);
	if (okV4) {
		const quint8 a = (ip4 >> 24) & 0xFF;
		const quint8 b = (ip4 >> 16) & 0xFF;
		if (a == 10 || a == 127 || a == 0
			|| (a == 172 && b >= 16 && b <= 31)
			|| (a == 192 && b == 168)
			|| (a == 169 && b == 254)
			|| (a == 100 && b >= 64 && b <= 127)) {
			return true;
		}
		return false;
	}
	if (addr.protocol() == QAbstractSocket::IPv6Protocol) {
		const Q_IPV6ADDR v6 = addr.toIPv6Address();
		// Block IPv6 ULA fc00::/7 (fc00..fdff) and site-local fec0::/10
		if ((v6[0] & 0xFE) == 0xFC || (v6[0] == 0xFE && (v6[1] & 0xC0) == 0xC0)) {
			return true;
		}
	}
	return false;
}

[[nodiscard]] bool PhishingIsPrivateOrLocalHost(const QString &host) {
	const QString h = host.toLower().trimmed();
	if (h.isEmpty() || h == u"localhost"_q || h.endsWith(u".localhost"_q) || h.endsWith(u".local"_q) || h.endsWith(u".internal"_q)) {
		return true;
	}
	QHostAddress addr;
	if (addr.setAddress(h)) {
		return PhishingIsPrivateAddress(addr);
	}
	return false;
}

[[nodiscard]] bool PhishingIsIpHost(const QString &host) {
	QHostAddress addr;
	return addr.setAddress(host.trimmed());
}

[[nodiscard]] QString PhishingDetectIpLogger(const QString &host) {
	static const QStringList kLoggers = {
		u"grabify.link"_q, u"iplogger.org"_q, u"iplogger.com"_q, u"iplogger.ru"_q,
		u"iplogger.co"_q, u"2no.co"_q, u"yip.su"_q, u"blasze.tk"_q, u"blasze.com"_q,
		u"ps3cfw.com"_q, u"bmwforum.co"_q, u"leancoding.co"_q, u"stopify.co"_q,
		u"lovebird.guru"_q, u"trulove.guru"_q, u"dateing.club"_q, u"shrekis.life"_q,
		u"headshot.monster"_q, u"gaming-at-my.best"_q, u"progaming.monster"_q,
		u"yourmy.monster"_q, u"imageshare.best"_q, u"screenshot.best"_q,
		u"gamingfun.me"_q, u"catsnthing.com"_q, u"curiouscat.club"_q, u"joinmy.site"_q,
		u"fortnitechat.site"_q, u"fortnight.space"_q, u"freegiftcards.co"_q,
		u"spottyfly.com"_q, u"maper.info"_q, u"wl.gl"_q, u"ed.tc"_q, u"bc.ax"_q,
	};
	const QString h = host.toLower();
	for (const auto &lg : kLoggers) {
		if (h == lg || h.endsWith(u"."_q + lg)) {
			return lg;
		}
	}
	return QString();
}

[[nodiscard]] QStringList ExtractPlainUrlsForPhishing(const QString &text) {
	static const QRegularExpression kUrlRx(
		u"(?:https?://[^\\s<>\"'()]+|(?:^|(?<=[\\s(\"'«]))(?:(?:[a-zA-Z0-9\\x{0400}-\\x{04FF}-]+\\.)+(?:com|org|net|ru|su|me|io|tg|ton|xyz|top|click|site|online|shop|app|dev|cc|gg|tv|co|info|biz|pro|vip|icu|cfd|sbs|tk|ml|ga|cf|gq|buzz|pw|uk|de|fr|ua|kz|by|uz|ai|ly|gd|to)(?:/[^\\s<>\"'()]*)?))"_q,
		QRegularExpression::CaseInsensitiveOption);
	QStringList out;
	auto it = kUrlRx.globalMatch(text);
	while (it.hasNext() && out.size() < 12) {
		QString raw = it.next().captured(0).trimmed();
		while (!raw.isEmpty() && QStringView(u"()[]<>\"'.,!?;:").contains(raw.back())) {
			raw.chop(1);
		}
		if (!raw.contains('.') || (raw.contains('@') && !raw.startsWith(u"http"_q, Qt::CaseInsensitive))) {
			continue;
		}
		const QString norm = (raw.startsWith(u"http://"_q, Qt::CaseInsensitive)
			|| raw.startsWith(u"https://"_q, Qt::CaseInsensitive))
			? raw
			: (u"https://"_q + raw);
		if (!out.contains(norm, Qt::CaseInsensitive)) {
			out.append(norm);
		}
	}
	return out;
}

[[nodiscard]] std::vector<PhishingExtractedLink> ExtractMessageLinksInternal(HistoryItem *item) {
	std::vector<PhishingExtractedLink> result;
	if (!item) {
		return result;
	}
	QSet<QString> seen;
	auto appendLink = [&](const QString &raw, const QString &displayText, const QString &source) {
		QString trimmed = raw.trimmed();
		while (!trimmed.isEmpty() && QStringView(u"()[]<>\"'.,!?;:").contains(trimmed.back())) {
			trimmed.chop(1);
		}
		if (trimmed.isEmpty() || trimmed.size() > 2048) {
			return;
		}
		QString norm = trimmed;
		const auto low = trimmed.toLower();
		if (!low.startsWith(u"http://"_q)
			&& !low.startsWith(u"https://"_q)
			&& !low.startsWith(u"tg://"_q)
			&& !low.startsWith(u"ton://"_q)
			&& !low.startsWith(u"javascript:"_q)
			&& !low.startsWith(u"data:"_q)
			&& !low.startsWith(u"file:"_q)
			&& !low.startsWith(u"vbscript:"_q)
			&& !low.startsWith(u"about:"_q)) {
			norm = u"https://"_q + trimmed;
		}
		const QString key = norm.toLower() + u"|"_q + displayText.toLower();
		if (seen.contains(key)) {
			return;
		}
		seen.insert(key);
		result.push_back({ norm, displayText, source });
	};

	const auto original = item->originalText();
	for (const auto &entity : original.entities) {
		if (entity.type() == EntityType::Url) {
			const auto snippet = original.text.mid(entity.offset(), entity.length());
			if (!snippet.isEmpty()) {
				appendLink(snippet, QString(), u"Текст"_q);
			}
		} else if (entity.type() == EntityType::CustomUrl) {
			const auto snippet = original.text.mid(entity.offset(), entity.length());
			if (!entity.data().isEmpty()) {
				appendLink(entity.data(), snippet, u"Скрытая ссылка"_q);
			}
		}
	}

	if (const auto media = item->media()) {
		if (const auto page = media->webpage()) {
			if (!page->url.isEmpty()) {
				appendLink(page->url, QString(), u"Превью"_q);
			}
		}
	}

	if (const auto markup = item->inlineReplyMarkup()) {
		for (const auto &row : markup->data.rows) {
			for (const auto &btn : row) {
				if ((btn.type == HistoryMessageMarkupButton::Type::Url
					|| btn.type == HistoryMessageMarkupButton::Type::Auth
					|| btn.type == HistoryMessageMarkupButton::Type::WebView
					|| btn.type == HistoryMessageMarkupButton::Type::SimpleWebView)
					&& !btn.data.isEmpty()) {
					appendLink(QString::fromUtf8(btn.data), btn.text, u"Кнопка"_q);
				}
			}
		}
	}

	if (!original.text.isEmpty()) {
		for (const auto &found : ExtractPlainUrlsForPhishing(original.text)) {
			bool exists = false;
			for (const auto &ex : result) {
				if (ex.url.compare(found, Qt::CaseInsensitive) == 0) {
					exists = true;
					break;
				}
			}
			if (!exists) {
				appendLink(found, QString(), u"Текст"_q);
			}
		}
	}

	return result;
}

struct PhishingLocalAnalysis {
	int score = 0;
	QStringList reasons;
	bool isIpLogger = false;
	bool isShortener = false;
};

[[nodiscard]] PhishingLocalAnalysis InspectSingleLinkLocalWin(
		const PhishingExtractedLink &link,
		const QString &overrideUrl = QString()) {
	PhishingLocalAnalysis out;
	const QString targetUrl = overrideUrl.isEmpty() ? link.url : overrideUrl;
	const QString host = PhishingExtractHost(targetUrl);
	const QString lowerUrl = targetUrl.toLower();

	auto add = [&](int pts, const QString &msg) {
		if (!out.reasons.contains(msg)) {
			out.score += pts;
			out.reasons.append(msg);
		}
	};

	if (lowerUrl.startsWith(u"javascript:"_q) || lowerUrl.startsWith(u"data:"_q) || lowerUrl.startsWith(u"file:"_q) || lowerUrl.startsWith(u"vbscript:"_q) || lowerUrl.startsWith(u"about:"_q)) {
		add(95, u"Опасная схема ссылки (%1)"_q.arg(lowerUrl.left(14)));
	}

	if (!link.displayText.trimmed().isEmpty()) {
		const QString disp = link.displayText.trimmed();
		const QString dispLow = disp.toLower();
		const QString realReg = PhishingRegistrableDomain(host);
		QStringList candHosts;
		if (dispLow.contains('.') && !dispLow.contains(' ')) {
			candHosts << PhishingExtractHost(dispLow.startsWith(u"http"_q) ? dispLow : (u"https://"_q + dispLow));
		} else {
			for (const auto &emb : ExtractPlainUrlsForPhishing(disp)) {
				candHosts << PhishingExtractHost(emb);
			}
		}
		for (const auto &dispHost : candHosts) {
			const QString dispReg = PhishingRegistrableDomain(dispHost);
			if (!dispReg.isEmpty() && !realReg.isEmpty() && dispReg != realReg) {
				add(85, u"Скрытая подмена ссылки: показано «%1», а ведёт на «%2»"_q.arg(dispHost, host));
				break;
			}
		}
	}

	if (const QString logger = PhishingDetectIpLogger(host); !logger.isEmpty()) {
		out.isIpLogger = true;
		add(90, u"Известный IP-логгер (%1) — может раскрыть ваш IP-адрес"_q.arg(logger));
	}

	bool hasLat = false;
	bool hasCyr = false;
	for (const QChar ch : host) {
		const ushort u = ch.unicode();
		if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z')) {
			hasLat = true;
		} else if (u >= 0x0400 && u <= 0x04FF) {
			hasCyr = true;
		}
	}
	if (hasLat && hasCyr) {
		add(85, u"Подмена символов (кириллица + латиница / гомоглиф) в домене %1"_q.arg(host));
	} else if (host.contains(u"xn--"_q)) {
		add(55, u"Punycode-домен (%1) — возможна маскировка под известный сайт"_q.arg(host));
	}

	const QUrl parsed(targetUrl);
	bool hasAtAuthority = parsed.isValid() && (!parsed.userName().isEmpty() || !parsed.password().isEmpty());
	if (!hasAtAuthority) {
		const int schemePos = lowerUrl.indexOf(u"://"_q);
		if (schemePos >= 0) {
			const QString afterScheme = lowerUrl.mid(schemePos + 3);
			int endAuth = afterScheme.size();
			for (const QChar sep : { QChar('/'), QChar('?'), QChar('#') }) {
				const int p = afterScheme.indexOf(sep);
				if (p >= 0 && p < endAuth) endAuth = p;
			}
			if (afterScheme.left(endAuth).contains('@')) {
				hasAtAuthority = true;
			}
		}
	}
	if (hasAtAuthority) {
		add(70, u"В адресе использован «@» для маскировки настоящего домена"_q);
	}

	if (!host.isEmpty() && PhishingIsIpHost(host)) {
		add(55, u"Ссылка ведёт напрямую на IP-адрес (%1) вместо домена"_q.arg(host));
	}

	struct BrandRule {
		QString keyword;
		QStringList official;
		QString name;
	};
	static const std::vector<BrandRule> kBrands = {
		{ u"telegram"_q, { u"telegram.org"_q, u"telegram.me"_q, u"t.me"_q, u"cdn-telegram.org"_q }, u"Telegram"_q },
		{ u"telegra"_q, { u"telegram.org"_q, u"telegram.me"_q, u"telegra.ph"_q }, u"Telegram"_q },
		{ u"fragment"_q, { u"fragment.com"_q }, u"Fragment"_q },
		{ u"tonkeeper"_q, { u"tonkeeper.com"_q }, u"Tonkeeper"_q },
		{ u"getgems"_q, { u"getgems.io"_q }, u"Getgems"_q },
		{ u"binance"_q, { u"binance.com"_q, u"binance.us"_q }, u"Binance"_q },
		{ u"bybit"_q, { u"bybit.com"_q }, u"Bybit"_q },
		{ u"okx"_q, { u"okx.com"_q }, u"OKX"_q },
		{ u"metamask"_q, { u"metamask.io"_q }, u"MetaMask"_q },
		{ u"phantom"_q, { u"phantom.app"_q, u"phantom.com"_q }, u"Phantom"_q },
		{ u"sberbank"_q, { u"sberbank.ru"_q, u"sberbank.com"_q, u"sber.ru"_q }, u"Сбербанк"_q },
		{ u"tinkoff"_q, { u"tinkoff.ru"_q, u"tbank.ru"_q }, u"Т-Банк"_q },
		{ u"tbank"_q, { u"tbank.ru"_q }, u"Т-Банк"_q },
		{ u"gosuslugi"_q, { u"gosuslugi.ru"_q }, u"Госуслуги"_q },
		{ u"steam"_q, { u"steampowered.com"_q, u"steamcommunity.com"_q, u"steamstatic.com"_q }, u"Steam"_q },
		{ u"discord"_q, { u"discord.com"_q, u"discord.gg"_q, u"discordapp.com"_q }, u"Discord"_q },
		{ u"appleid"_q, { u"apple.com"_q, u"icloud.com"_q }, u"Apple ID"_q },
		{ u"icloud"_q, { u"icloud.com"_q, u"apple.com"_q }, u"iCloud"_q },
	};
	if (!host.isEmpty()) {
		QString normHost = host;
		normHost.replace('0', 'o').replace('1', 'l').replace('3', 'e');
		for (const auto &b : kBrands) {
			if (host.contains(b.keyword) || normHost.contains(b.keyword)) {
				bool isOff = false;
				for (const auto &off : b.official) {
					if (host == off || host.endsWith(u"."_q + off)) {
						isOff = true;
						break;
					}
				}
				if (!isOff) {
					add(70, u"Похож на поддельный сайт %1 (домен %2)"_q.arg(b.name, host));
					break;
				}
			}
		}
	}

	static const QStringList kRiskyTlds = {
		u".xyz"_q, u".top"_q, u".click"_q, u".buzz"_q, u".tk"_q, u".ml"_q, u".ga"_q,
		u".cf"_q, u".gq"_q, u".cfd"_q, u".sbs"_q, u".icu"_q, u".vip"_q, u".cyou"_q,
		u".monster"_q, u".pw"_q, u".rest"_q, u".cam"_q, u".fit"_q, u".loan"_q, u".work"_q,
		u".zip"_q, u".mov"_q, u".link"_q, u".ph"_q, u".shop"_q, u".store"_q, u".live"_q, u".club"_q, u".ws"_q,
	};
	bool hasRiskyTld = false;
	for (const auto &tld : kRiskyTlds) {
		if (host.endsWith(tld)) {
			hasRiskyTld = true;
			add(35, u"Доменная зона повышенного риска (%1)"_q.arg(tld));
			break;
		}
	}

	static const std::vector<std::tuple<QString, QString, int>> kPathKeywords = {
		{ u"seed"_q, u"Ключевое слово seed в ссылке (риск кражи кошелька)"_q, 55 },
		{ u"mnemonic"_q, u"Ключевое слово mnemonic в ссылке (риск кражи кошелька)"_q, 55 },
		{ u"drainer"_q, u"Упоминание drainer в адресе"_q, 75 },
		{ u"airdrop"_q, u"Приманка airdrop в ссылке"_q, 35 },
		{ u"claim"_q, u"Приманка claim/получения приза в ссылке"_q, 30 },
		{ u"free-premium"_q, u"Приманка бесплатного Telegram Premium"_q, 60 },
		{ u"tg-premium"_q, u"Поддельный подарок Telegram Premium"_q, 60 },
		{ u"nitro"_q, u"Приманка бесплатного Nitro"_q, 45 },
		{ u"wallet-connect"_q, u"Подозрительное подключение кошелька"_q, 45 },
		{ u"connect-wallet"_q, u"Подозрительное подключение кошелька"_q, 45 },
		{ u"verify-account"_q, u"Запрос верификации аккаунта"_q, 50 },
		{ u"auth-code"_q, u"Запрос кода авторизации"_q, 55 },
		{ u"steam-gift"_q, u"Фейк-подарок Steam"_q, 55 },
	};
	bool hasLurePath = false;
	for (const auto &[kw, desc, pts] : kPathKeywords) {
		if (lowerUrl.contains(kw)) {
			hasLurePath = true;
			add(pts, desc);
		}
	}
	if (hasRiskyTld && hasLurePath) {
		add(25, u"Комбинация рискованного домена и фишингового пути"_q);
	}

	static const QStringList kShorteners = {
		u"bit.ly"_q, u"tinyurl.com"_q, u"t.co"_q, u"goo.gl"_q, u"clck.ru"_q, u"goo.su"_q, u"cutt.ly"_q,
		u"is.gd"_q, u"rb.gy"_q, u"rebrand.ly"_q, u"vk.cc"_q, u"ow.ly"_q, u"buff.ly"_q, u"shorturl.at"_q,
		u"u.to"_q, u"tiny.cc"_q, u"surl.li"_q, u"soo.gd"_q, u"lnkd.in"_q, u"shrtco.de"_q, u"cli.co"_q, u"qps.ru"_q,
	};
	const QString regDom = PhishingRegistrableDomain(host);
	if (kShorteners.contains(host) || kShorteners.contains(regDom)) {
		out.isShortener = true;
		if (overrideUrl.isEmpty()) {
			add(20, u"Сокращатель ссылок (%1) — скрывает конечный адрес"_q.arg(host));
		}
	}

	if (lowerUrl.startsWith(u"http://"_q)) {
		add(15, u"Незащищённое соединение HTTP (без шифрования HTTPS)"_q);
	}

	out.score = std::min(100, out.score);
	return out;
}

std::pair<QString, int> PhishingStripTrackers(const QString &urlString) {
	static const QSet<QString> kTrackers = {
		u"fbclid"_q, u"yclid"_q, u"gclid"_q, u"dclid"_q, u"msclkid"_q,
		u"ttclid"_q, u"twclid"_q, u"mc_cid"_q, u"mc_eid"_q, u"igshid"_q,
		u"igsh"_q, u"si"_q, u"_openstat"_q, u"ref_src"_q, u"ref"_q,
		u"share_id"_q, u"tt_from"_q, u"from_sp"_q, u"spm"_q, u"feature"_q,
	};
	QUrl u(urlString);
	if (!u.isValid() || !u.hasQuery()) {
		return { urlString, 0 };
	}
	QUrlQuery q(u);
	QList<std::pair<QString, QString>> kept;
	int removed = 0;
	for (const auto &p : q.queryItems(QUrl::FullyDecoded)) {
		const auto low = p.first.toLower();
		if (low.startsWith(u"utm_"_q) || kTrackers.contains(low)) {
			++removed;
		} else {
			kept.append(p);
		}
	}
	if (removed == 0) {
		return { urlString, 0 };
	}
	QUrlQuery nextQ;
	nextQ.setQueryItems(kept);
	u.setQuery(nextQ);
	return { u.toString(), removed };
}

void PhishingInspectTextAnomalies(const QString &text, int &score, QStringList &reasons) {
	int bidiCount = 0;
	int zwCount = 0;
	for (const QChar ch : text) {
		const ushort v = ch.unicode();
		if ((v >= 0x202A && v <= 0x202E) || (v >= 0x2066 && v <= 0x2069)) {
			++bidiCount;
		} else if (v == 0x200B || v == 0x200C || v == 0x200D || v == 0x2060 || v == 0xFEFF) {
			++zwCount;
		}
	}
	auto addUnique = [&](int pts, const QString &r) {
		if (!reasons.contains(r)) {
			score = std::min(100, score + pts);
			reasons.append(r);
		}
	};
	if (bidiCount > 0) {
		addUnique(85, u"Скрытое Bidi/RLO-переворачивание текста (%1 симв.) — маскировка .exe/.apk под фото/PDF"_q.arg(bidiCount));
	}
	if (zwCount >= 3) {
		addUnique(25, u"В тексте скрыты невидимые zero-width символы (%1 шт.) — возможная водяная метка утечки"_q.arg(zwCount));
	}
	const QString low = text.toLower();
	static const QStringList kDanger = { u".exe"_q, u".apk"_q, u".scr"_q, u".bat"_q, u".cmd"_q, u".vbs"_q, u".lnk"_q, u".msi"_q, u".ps1"_q, u".hta"_q };
	static const QStringList kDecoy = { u".pdf"_q, u".jpg"_q, u".jpeg"_q, u".png"_q, u".docx"_q, u".xlsx"_q, u".mp4"_q, u".mov"_q, u".txt"_q, u".zip"_q, u".rar"_q };
	for (const auto &decoy : kDecoy) {
		for (const auto &danger : kDanger) {
			if (low.contains(decoy + danger)) {
				addUnique(90, u"Опасное двойное расширение файла (%1%2) — маскировка исполняемого файла"_q.arg(decoy, danger));
				return;
			}
		}
	}
}

QString PhishingExtractTonAddress(const QString &text) {
	static const QRegularExpression kTonRe(uR"((?:^|[\s,;()\[\]<>\"'])((?:EQ|UQ)[A-Za-z0-9_-]{46})(?:$|[\s,;()\[\]<>\"']))"_q);
	const auto m = kTonRe.match(text);
	return m.hasMatch() ? m.captured(1) : QString();
}

} // namespace

bool MessageHasLinks(HistoryItem *item) {
	return !ExtractMessageLinksInternal(item).empty();
}

void ShowPhishingInspectorBox(
		not_null<Window::SessionController*> controller,
		HistoryItem *item) {
	const auto links = ExtractMessageLinksInternal(item);
	if (links.empty()) {
		controller->showToast(u"Ссылки в сообщении не найдены"_q);
		return;
	}

	const auto primary = links.front();
	const QString messageText = item ? item->originalText().text : QString();
	const auto localPrimary = InspectSingleLinkLocalWin(primary);

	int baseScore = localPrimary.score;
	QStringList baseReasons = localPrimary.reasons;

	// Social-engineering text phrases
	QString lowText = messageText.toLower();
	lowText.replace(u"ё"_q, u"е"_q);
	static const std::vector<std::tuple<QString, QString, int>> kPhrases = {
		{ u"сид-фраз"_q, u"Запрос сид-фразы (seed phrase) — 100% кража кошелька"_q, 80 },
		{ u"seed phrase"_q, u"Запрос seed phrase — кража кошелька"_q, 80 },
		{ u"12 слов"_q, u"Запрос 12 слов восстановления кошелька"_q, 70 },
		{ u"24 слова"_q, u"Запрос 24 слов восстановления кошелька"_q, 70 },
		{ u"проголосуй за"_q, u"Схема угона аккаунта («проголосуй по ссылке»)"_q, 65 },
		{ u"бесплатный premium"_q, u"Приманка «Бесплатный Telegram Premium»"_q, 55 },
		{ u"подарил вам telegram premium"_q, u"Фишинговый фейк-подарок Premium"_q, 65 },
		{ u"подключи кошелек"_q, u"Возможный TonConnect/WalletConnect дрейнер"_q, 45 },
		{ u"удвоим ton"_q, u"Скам-обещание удвоения крипты"_q, 75 },
		{ u"код из sms"_q, u"Попытка выманить код входа"_q, 70 },
	};
	for (const auto &[needle, reason, pts] : kPhrases) {
		if (lowText.contains(needle) && !baseReasons.contains(reason)) {
			baseScore = std::min(100, baseScore + pts);
			baseReasons.append(reason);
		}
	}
	PhishingInspectTextAnomalies(messageText + u" "_q + primary.url, baseScore, baseReasons);
	for (size_t i = 1; i < links.size() && i < 5; ++i) {
		const auto extra = InspectSingleLinkLocalWin(links[i]);
		baseScore = std::max(baseScore, extra.score);
		for (const auto &r : extra.reasons) {
			if (!baseReasons.contains(r)) {
				baseReasons.append(r);
			}
		}
	}

	struct LiveState {
		QString originalUrl;
		QString finalUrl;
		int redirectHops = 0;
		bool isChecking = true;
		QString cfStatus = u"Проверка…"_q;
		bool cfBlocked = false;
		QString rdapStatus = u"Проверка…"_q;
		int rdapPts = 0;
		QString rdapReason;
		QString tonAddress;
		QString tonStatus = u"Не найден"_q;
		bool tonScam = false;
		int baseScore = 0;
		QStringList baseReasons;
		int score = 0;
		QStringList reasons;
		int extraCount = 0;
		bool cfDone = false;
		bool rdapDone = false;
		bool tonDone = true;
	};

	const auto state = std::make_shared<LiveState>();
	state->originalUrl = primary.url;
	state->finalUrl = primary.url;
	state->isChecking = !localPrimary.isIpLogger;
	state->cfStatus = localPrimary.isIpLogger ? u"Пропущено (IP-логгер)"_q : u"Проверка…"_q;
	state->rdapStatus = localPrimary.isIpLogger ? u"Пропущено (IP-логгер)"_q : u"Проверка…"_q;
	if (localPrimary.isIpLogger) {
		state->cfDone = true;
		state->rdapDone = true;
	}
	state->tonAddress = PhishingExtractTonAddress(messageText + u" "_q + primary.url);
	if (!state->tonAddress.isEmpty()) {
		state->tonStatus = u"Проверка TON…"_q;
		state->tonDone = false;
		state->isChecking = true;
	}
	state->baseScore = std::min(100, baseScore);
	state->baseReasons = baseReasons;
	state->score = state->baseScore;
	state->reasons = baseReasons;
	state->extraCount = int(links.size()) - 1;

	const auto weakCtrl = base::make_weak(controller);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Проверка на фишинг"_q));
		box->setWidth(st::boxWideWidth);

		const QPointer<Ui::GenericBox> weakBox = box.get();
		const auto container = box->verticalLayout();
		auto *nam = new QNetworkAccessManager(box.get());

		const auto reportLabel = box->addRow(object_ptr<Ui::FlatLabel>(
			container,
			QString(),
			st::boxLabel));
		reportLabel->setSelectable(true);
		const QPointer<Ui::FlatLabel> weakLabel = reportLabel;

		auto buildReport = [=]() -> QString {
			QString verdict;
			if (state->score >= 55 || state->cfBlocked) {
				verdict = u"🔴 ОПАСНО: Фишинг / Скам (риск %1/100)"_q.arg(state->score);
			} else if (state->score >= 25) {
				verdict = u"🟡 Подозрительно (риск %1/100)"_q.arg(state->score);
			} else if (state->isChecking) {
				verdict = u"🛡️ Идёт проверка… (предварительно %1/100)"_q.arg(state->score);
			} else {
				verdict = u"🟢 Безопасно (риск %1/100)"_q.arg(state->score);
			}
			const QString host = PhishingExtractHost(state->finalUrl);
			const QString httpsLabel = state->finalUrl.startsWith(u"https://"_q, Qt::CaseInsensitive)
				? u"HTTPS (шифруется)"_q
				: (state->finalUrl.startsWith(u"http://"_q, Qt::CaseInsensitive)
					? u"HTTP (без шифрования)"_q
					: u"Спец-схема"_q);

			QStringList lines;
			lines << verdict;
			lines << u""_q;
			lines << u"Домен: %1"_q.arg(host.isEmpty() ? u"—"_q : host);
			lines << u"Ссылка: %1"_q.arg(state->originalUrl);
			if (state->finalUrl != state->originalUrl) {
				lines << u"Конечный адрес (%1 перех.): %2"_q.arg(state->redirectHops).arg(state->finalUrl);
			}
			if (state->extraCount > 0) {
				lines << u"Ещё ссылок в сообщении: %1 (проверены локально)"_q.arg(state->extraCount);
			}
			lines << u""_q;
			lines << u"Cloudflare Security (1.1.1.2): %1"_q.arg(state->cfStatus);
			lines << u"Возраст домена (RDAP): %1"_q.arg(state->rdapStatus);
			lines << u"Шифрование: %1"_q.arg(httpsLabel);
			if (!state->tonAddress.isEmpty()) {
				lines << u"TON (%1…%2): %3"_q.arg(state->tonAddress.left(6), state->tonAddress.right(4), state->tonStatus);
			}
			const auto cleanRes = PhishingStripTrackers(state->finalUrl);
			if (cleanRes.second > 0) {
				lines << u"Трекеры (-%1 UTM/ref): можно скопировать чистую ссылку"_q.arg(cleanRes.second);
			}
			lines << u""_q;
			if (state->reasons.isEmpty()) {
				lines << (state->isChecking
					? u"Локальных угроз не найдено. Проверяем DNS и возраст домена…"_q
					: u"Признаков фишинга, подмены символов, IP-логгеров и скама не найдено."_q);
			} else {
				lines << u"Факторы анализа:"_q;
				for (const auto &r : state->reasons) {
					lines << u"• "_q + r;
				}
			}
			return lines.join('\n');
		};

		auto refreshUi = [=] {
			if (!weakLabel) {
				return;
			}
			weakLabel->setText(buildReport());
		};
		refreshUi();

		auto finishOneProbe = [=] {
			if (state->cfDone && state->rdapDone && state->tonDone) {
				state->isChecking = false;
				int sc = state->score;
				if (state->cfBlocked) {
					sc = std::max(sc, 95);
					const QString r = u"Домен в базе фишинга/малвари Cloudflare Security (1.1.1.2)!"_q;
					if (!state->reasons.contains(r)) {
						state->reasons.prepend(r);
					}
				}
				if (state->tonScam) {
					sc = std::max(sc, 95);
					const QString r = u"TON-кошелёк помечен как SCAM в реестре TonAPI!"_q;
					if (!state->reasons.contains(r)) {
						state->reasons.prepend(r);
					}
				}
				if (state->rdapPts > 0) {
					sc = std::min(100, sc + state->rdapPts);
					if (!state->rdapReason.isEmpty() && !state->reasons.contains(state->rdapReason)) {
						state->reasons.append(state->rdapReason);
					}
				}
				state->score = std::min(100, sc);
			}
			refreshUi();
		};

		if (!state->tonAddress.isEmpty()) {
			QNetworkRequest tonReq(QUrl(
				u"https://tonapi.io/v2/accounts/%1"_q.arg(
					QString::fromUtf8(QUrl::toPercentEncoding(state->tonAddress)))));
			tonReq.setRawHeader("Accept", "application/json");
			tonReq.setRawHeader("User-Agent", "MediaTok-LinkGuard/1.0");
			tonReq.setTransferTimeout(5000);
			auto *tonReply = nam->get(tonReq);
			QObject::connect(tonReply, &QNetworkReply::finished, box.get(), [=] {
				const auto data = tonReply->readAll();
				const auto err = tonReply->error();
				tonReply->deleteLater();
				state->tonStatus = u"Не удалось загрузить"_q;
				if (err == QNetworkReply::NoError && !data.isEmpty()) {
					const auto obj = QJsonDocument::fromJson(data).object();
					const auto balVal = obj.value(u"balance"_q);
					const double nano = balVal.isString()
						? balVal.toString().toDouble()
						: balVal.toDouble();
					const double tonBal = nano / 1000000000.0;
					const auto status = obj.value(u"status"_q).toString(u"unknown"_q);
					const bool isScam = obj.value(u"is_scam"_q).toBool(false);
					const auto tag = obj.value(u"name"_q).toString();
					state->tonScam = isScam;
					state->tonStatus = u"%1%2 TON (%3)%4"_q
						.arg(isScam ? u"СКАМ · "_q : QString())
						.arg(QString::number(tonBal, 'f', 2))
						.arg(status)
						.arg(tag.isEmpty() ? QString() : u" · "_q + tag);
				}
				state->tonDone = true;
				finishOneProbe();
			});
		}

		auto startDnsAndRdap = [=] {
			const QString finalHost = PhishingExtractHost(state->finalUrl);
			const auto finalLocal = InspectSingleLinkLocalWin(primary, state->finalUrl);
			state->score = std::max(state->baseScore, finalLocal.score);
			state->reasons = state->baseReasons;
			for (const auto &r : finalLocal.reasons) {
				if (!state->reasons.contains(r)) {
					state->reasons.append(r);
				}
			}

			const QString finalLow = state->finalUrl.toLower();
			const bool isFinalHttp = finalLow.startsWith(u"http://"_q) || finalLow.startsWith(u"https://"_q);
			if (!isFinalHttp || finalHost.isEmpty() || !finalHost.contains('.') || PhishingIsIpHost(finalHost) || PhishingIsPrivateOrLocalHost(finalHost)) {
				state->cfStatus = !isFinalHttp ? u"Пропущено (спец-схема)"_q : u"Пропущено (IP/локальный)"_q;
				state->rdapStatus = u"Нет домена"_q;
				state->cfDone = true;
				state->rdapDone = true;
				finishOneProbe();
				return;
			}

			// 1. Cloudflare Security 1.1.1.2 DoH
			{
				QNetworkRequest req(QUrl(
					u"https://security.cloudflare-dns.com/dns-query?name=%1&type=A"_q.arg(
						QString::fromUtf8(QUrl::toPercentEncoding(finalHost)))));
				req.setRawHeader("Accept", "application/dns-json");
				req.setTransferTimeout(5000);
				auto *reply = nam->get(req);
				QObject::connect(reply, &QNetworkReply::finished, box.get(), [=] {
					const auto data = reply->readAll();
					const auto err = reply->error();
					reply->deleteLater();
					if (err == QNetworkReply::NoError && !data.isEmpty()) {
						const auto doc = QJsonDocument::fromJson(data);
						const auto obj = doc.object();
						bool zeroIp = false;
						for (const auto &v : obj.value(u"Answer"_q).toArray()) {
							if (v.toObject().value(u"data"_q).toString() == u"0.0.0.0"_q) {
								zeroIp = true;
							}
						}
						bool censored = false;
						for (const auto &v : obj.value(u"Comment"_q).toArray()) {
							const auto c = v.toString().toLower();
							if (c.contains(u"censored"_q) || c.contains(u"ede(16)"_q) || c.contains(u"malware"_q) || c.contains(u"phishing"_q)) {
								censored = true;
							}
						}
						if (zeroIp || censored) {
							state->cfBlocked = true;
							state->cfStatus = u"УГРОЗА (заблокирован)"_q;
						} else {
							state->cfStatus = u"Чисто"_q;
						}
					} else {
						state->cfStatus = u"Недоступно"_q;
					}
					state->cfDone = true;
					finishOneProbe();
				});
			}

			// 2. RDAP Domain Age
			{
				const QString regDom = PhishingRegistrableDomain(finalHost);
				QNetworkRequest req(QUrl(
					u"https://rdap.org/domain/%1"_q.arg(
						QString::fromUtf8(QUrl::toPercentEncoding(regDom)))));
				req.setRawHeader("Accept", "application/rdap+json");
				req.setRawHeader("User-Agent", "MediaTok-LinkGuard/1.0");
				req.setTransferTimeout(5500);
				auto *reply = nam->get(req);
				QObject::connect(reply, &QNetworkReply::finished, box.get(), [=] {
					const auto data = reply->readAll();
					const auto err = reply->error();
					reply->deleteLater();
					state->rdapStatus = u"Неизвестно"_q;
					if (err == QNetworkReply::NoError && !data.isEmpty()) {
						const auto doc = QJsonDocument::fromJson(data);
						for (const auto &evVal : doc.object().value(u"events"_q).toArray()) {
							const auto ev = evVal.toObject();
							if (ev.value(u"eventAction"_q).toString() == u"registration"_q) {
								const QString dateStr = ev.value(u"eventDate"_q).toString();
								const QDateTime dt = QDateTime::fromString(dateStr, Qt::ISODateWithMs).isValid()
									? QDateTime::fromString(dateStr, Qt::ISODateWithMs)
									: QDateTime::fromString(dateStr, Qt::ISODate);
								if (dt.isValid()) {
									const int days = std::max(0, int(dt.daysTo(QDateTime::currentDateTimeUtc())));
									const QString shortDate = dateStr.left(10);
									if (days < 14) {
										state->rdapStatus = u"Свежий (%1 дн. · %2)"_q.arg(days).arg(shortDate);
										state->rdapPts = 45;
										state->rdapReason = u"Очень свежий домен (создан %1 дн. назад, %2) — частый признак фишинга"_q.arg(days).arg(shortDate);
									} else if (days < 60) {
										state->rdapStatus = u"Новый (%1 дн. · %2)"_q.arg(days).arg(shortDate);
										state->rdapPts = 25;
										state->rdapReason = u"Новый домен (создан %1 дн. назад, %2)"_q.arg(days).arg(shortDate);
									} else if (days >= 365) {
										state->rdapStatus = u"%1 г. (%2)"_q.arg(days / 365).arg(shortDate);
									} else {
										state->rdapStatus = u"%1 дн. (%2)"_q.arg(days).arg(shortDate);
									}
								}
								break;
							}
						}
					}
					state->rdapDone = true;
					finishOneProbe();
				});
			}
		};

		if (!localPrimary.isIpLogger) {
			const auto stepHop = std::make_shared<std::function<void(QString, int, bool)>>();
			const std::weak_ptr<std::function<void(QString, int, bool)>> weakStep = stepHop;
			*stepHop = [=](QString curUrl, int depth, bool useGetFallback) {
				const QUrl parsed(curUrl);
				const QString scheme = parsed.scheme().toLower();
				const QString host = parsed.host().toLower();
				if (!parsed.isValid() || (scheme != u"http"_q && scheme != u"https"_q) || host.isEmpty()) {
					state->finalUrl = curUrl;
					startDnsAndRdap();
					return;
				}
				if (!PhishingDetectIpLogger(host).isEmpty()) {
					state->finalUrl = curUrl;
					state->baseScore = std::max(state->baseScore, 90);
					const QString r = u"Редирект ведёт на IP-логгер (%1) — переход остановлен"_q.arg(host);
					if (!state->baseReasons.contains(r)) {
						state->baseReasons.prepend(r);
					}
					startDnsAndRdap();
					return;
				}
				if (PhishingIsPrivateOrLocalHost(host)) {
					state->finalUrl = curUrl;
					state->baseScore = std::max(state->baseScore, 75);
					const QString r = u"Редирект ведёт на локальный/приватный хост (%1)"_q.arg(host);
					if (!state->baseReasons.contains(r)) {
						state->baseReasons.prepend(r);
					}
					startDnsAndRdap();
					return;
				}
				if (depth >= 5) {
					state->finalUrl = curUrl;
					startDnsAndRdap();
					return;
				}
				const auto stepKeepAlive = weakStep.lock();
				QHostInfo::lookupHost(host, box.get(), [=](const QHostInfo &info) {
					if (!weakBox) return;
					if (info.error() == QHostInfo::NoError) {
						for (const auto &a : info.addresses()) {
							if (PhishingIsPrivateAddress(a)) {
								state->finalUrl = curUrl;
								state->baseScore = std::max(state->baseScore, 80);
								const QString r = u"DNS хоста (%1) указывает на приватный/локальный IP (%2)"_q.arg(host, a.toString());
								if (!state->baseReasons.contains(r)) {
									state->baseReasons.prepend(r);
								}
								startDnsAndRdap();
								return;
							}
						}
					}
					QNetworkRequest req(parsed);
					req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
					req.setRawHeader("User-Agent", "MediaTok-LinkGuard/1.0");
					req.setTransferTimeout(4000);
					if (useGetFallback) {
						req.setRawHeader("Range", "bytes=0-0");
					}
					auto *reply = useGetFallback ? nam->get(req) : nam->head(req);
					QObject::connect(reply, &QNetworkReply::finished, box.get(), [=] {
						const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
						const QUrl redir = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
						reply->deleteLater();
						if (!useGetFallback && (status == 405 || status == 501)) {
							if (stepKeepAlive) {
								(*stepKeepAlive)(curUrl, depth, true);
							}
							return;
						}
						if (status >= 300 && status <= 399 && !redir.isEmpty()) {
							const QString nextUrl = parsed.resolved(redir).toString();
							if (!nextUrl.isEmpty() && nextUrl != curUrl) {
								state->redirectHops = depth + 1;
								if (stepKeepAlive) {
									(*stepKeepAlive)(nextUrl, depth + 1, false);
								}
								return;
							}
						}
						state->finalUrl = curUrl;
						startDnsAndRdap();
					});
				});
			};
			(*stepHop)(primary.url, 0, false);
		}

		box->addLeftButton(rpl::single(u"Чистая ссылка"_q), [=] {
			const auto cleanRes = PhishingStripTrackers(state->finalUrl);
			QGuiApplication::clipboard()->setText(cleanRes.first);
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(cleanRes.second > 0
					? u"Чистая ссылка скопирована (-%1 трекеров)"_q.arg(cleanRes.second)
					: u"Конечная ссылка скопирована"_q);
			}
		});
		if (!state->tonAddress.isEmpty()) {
			const auto tonAddr = state->tonAddress;
			box->addButton(rpl::single(u"Tonviewer"_q), [=] {
				QDesktopServices::openUrl(QUrl(u"https://tonviewer.com/%1"_q.arg(tonAddr)));
			});
		}
		box->addButton(rpl::single(u"Копировать отчёт"_q), [=] {
			QGuiApplication::clipboard()->setText(buildReport());
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Отчёт проверки скопирован"_q);
			}
		});
		box->addButton(rpl::single(u"Закрыть"_q), [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
		});
	}));
}

} // namespace MediaTok
