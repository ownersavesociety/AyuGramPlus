// This is part of MediaTok Desktop — Link Phishing, SSRF, IDN & RLO Inspector.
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
	for (const QChar sep : { QChar('/'), QChar('?'), QChar('#') }) {
		const int idx = s.indexOf(sep);
		if (idx >= 0) {
			s = s.left(idx);
		}
	}
	const int atPos = s.lastIndexOf('@');
	if (atPos >= 0) {
		s = s.mid(atPos + 1);
	}
	if (s.startsWith('[')) {
		const int closeBracket = s.indexOf(']');
		if (closeBracket > 1) {
			return s.mid(1, closeBracket - 1);
		}
	}
	const int colonIdx = s.indexOf(':');
	if (colonIdx >= 0) {
		s = s.left(colonIdx);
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
	QString h = host.toLower().trimmed();
	while (h.endsWith('.')) {
		h.chop(1);
	}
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
					const double rawNano = balVal.isString()
						? balVal.toString().toDouble()
						: balVal.toDouble();
					const double tonBal = (std::isfinite(rawNano) && rawNano >= 0.0)
						? (rawNano / 1000000000.0)
						: 0.0;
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
				QDesktopServices::openUrl(QUrl(u"https://tonviewer.com/%1"_q.arg(
					QString::fromUtf8(QUrl::toPercentEncoding(tonAddr)))));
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
