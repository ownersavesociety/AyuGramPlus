// This is part of MediaTok Desktop — Waves 26-27 Windows Desktop Parity Suite.
#include "ayu/features/mediatok/mediatok_wave26_27.h"

#include "apiwrap.h"
#include "api/api_editing.h"
#include "api/api_premium.h"
#include "api/api_sending.h"
#include "api/api_text_entities.h"
#include "ayu/ayu_settings.h"
#include "ayu/features/mediatok/mediatok_features.h"
#include "ayu/features/mediatok/mediatok_wallets.h"
#include "ayu/features/mediatok/mediatok_waves.h"
#include "ayu/ui/boxes/edit_mark_box.h"
#include "ayu/utils/telegram_helpers.h"
#include "base/call_delayed.h"
#include "base/random.h"
#include "base/unixtime.h"
#include "base/weak_ptr.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "core/file_utilities.h"
#include "data/data_changes.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_file_origin.h"
#include "data/data_folder.h"
#include "data/data_histories.h"
#include "data/data_media_types.h"
#include "data/data_peer.h"
#include "data/data_photo.h"
#include "data/data_photo_media.h"
#include "data/data_session.h"
#include "data/data_star_gift.h"
#include "data/data_types.h"
#include "data/data_user.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_main_list.h"
#include "dialogs/dialogs_row.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/view/history_view_element.h"
#include "lang/lang_keys.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "storage/localstorage.h"
#include "storage/storage_domain.h"
#include "storage/storage_media_prepare.h"
#include "styles/style_boxes.h"
#include "styles/style_info.h"
#include "styles/style_layers.h"
#include "styles/style_settings.h"
#include "ui/boxes/confirm_box.h"
#include "ui/boxes/single_choice_box.h"
#include "ui/chat/attach/attach_prepare.h"
#include "ui/chat/chat_style_radius.h"
#include "ui/image/image.h"
#include "ui/image/image_location.h"
#include "ui/layers/generic_box.h"
#include "ui/text/text_utilities.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/themes/window_theme.h"
#include "window/window_controller.h"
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
#include <QtCore/QMessageAuthenticationCode>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QSet>
#include <QtCore/QStandardPaths>
#include <QtCore/QSysInfo>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QFont>
#include <QtGui/QFontMetrics>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtGui/QLinearGradient>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QPen>
#include <QtGui/QPixmap>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSlider>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWidget>

#include <openssl/evp.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace MediaTok {
namespace {

QNetworkAccessManager &Wave26Net() {
	static QPointer<QNetworkAccessManager> nam;
	if (!nam) {
		nam = new QNetworkAccessManager(QCoreApplication::instance());
	}
	return *nam;
}

[[nodiscard]] QString Wave26ConfigPath() {
	return cWorkingDir() + u"tdata/mediatok_wave26_27.json"_q;
}

[[nodiscard]] QString PhantomLogPath() {
	return cWorkingDir() + u"tdata/mediatok_phantom_log.json"_q;
}

[[nodiscard]] QString WishlistPath() {
	return cWorkingDir() + u"tdata/mediatok_wishlist.json"_q;
}

[[nodiscard]] QString ProGuardPath() {
	return cWorkingDir() + u"tdata/mediatok_pro_guard.json"_q;
}

[[nodiscard]] QString OtcBlacklistPath() {
	return cWorkingDir() + u"tdata/mediatok_otc_blacklist.json"_q;
}

[[nodiscard]] QString TextSnippetsPath() {
	return cWorkingDir() + u"tdata/mediatok_snippets.json"_q;
}

[[nodiscard]] QString ProAnchorPath() {
	const auto appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
	const auto baseDir = appData.isEmpty() ? (QDir::homePath() + u"/.mediatok"_q) : (appData + u"/MediaTok"_q);
	return baseDir + u"/.pro_trial_anchor.json"_q;
}

[[nodiscard]] QString AdminLogFilePath(int64 dialogId) {
	return cWorkingDir() + u"tdata/MediaTok_AdminLogs/adminlog_%1.json"_q.arg(dialogId);
}

[[nodiscard]] QJsonObject LoadJsonObj(const QString &path) {
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return {};
	}
	const auto doc = QJsonDocument::fromJson(f.readAll());
	return doc.isObject() ? doc.object() : QJsonObject{};
}

void SaveJsonObj(const QString &path, const QJsonObject &obj) {
	QDir().mkpath(QFileInfo(path).absolutePath());
	QSaveFile f(path);
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
		f.commit();
	}
}

struct FastVisualCache {
	bool loaded = false;
	bool hideEdited = false;
	bool syncMediaRadius = false;
	bool blockLimitedConvert = true;
	bool guardUniqueTransfer = true;
	bool warnInviteRequest = true;
	bool preSendPiiGuard = false;
	bool autoLockdown777000 = false;
	bool onlinePingEnabled = true;
	bool antiCasinoEnabled = false;
	QString keywordFilterRaw;
	QStringList keywordFilterTerms;
	QString lockdownWhitelistRaw;
	QStringList lockdownWhitelistTerms;
	qint64 lockdownPausedUntilUnix = 0;
	QString bubbleLinkHex;
	std::optional<QColor> bubbleLinkColor;
	std::unordered_set<int64> vipPeers;
	std::unordered_set<int64> readPushPeers;
};

FastVisualCache &FastCache() {
	static FastVisualCache c;
	return c;
}

void ReloadFastCacheFromJson(const QJsonObject &cfg) {
	auto &c = FastCache();
	c.loaded = true;
	c.hideEdited = cfg.value(u"hideEditedLabel"_q).toBool(false);
	c.syncMediaRadius = cfg.value(u"syncMediaRadius"_q).toBool(false);
	c.blockLimitedConvert = cfg.value(u"blockLimitedGiftConvert"_q).toBool(true);
	c.guardUniqueTransfer = cfg.value(u"guardUniqueGiftTransfer"_q).toBool(true);
	c.warnInviteRequest = cfg.value(u"warnInviteRequestNeeded"_q).toBool(true);
	c.preSendPiiGuard = cfg.value(u"preSendPiiGuard"_q).toBool(false);
	c.autoLockdown777000 = cfg.value(u"autoLockdown777000"_q).toBool(true);
	c.onlinePingEnabled = cfg.value(u"onlinePingEnabled"_q).toBool(true);
	c.antiCasinoEnabled = cfg.value(u"antiCasinoEnabled"_q).toBool(false);
	c.keywordFilterRaw = cfg.value(u"keywordFilterRaw"_q).toString().trimmed();
	c.keywordFilterTerms.clear();
	for (const auto &part : c.keywordFilterRaw.split(QRegularExpression(u"[,;\\r\\n]+"_q), Qt::SkipEmptyParts)) {
		const auto t = part.trimmed().toLower();
		if (!t.isEmpty()) c.keywordFilterTerms << t;
	}
	c.lockdownWhitelistRaw = cfg.contains(u"lockdownWhitelistRaw"_q)
		? cfg.value(u"lockdownWhitelistRaw"_q).toString().trimmed()
		: u"MediaTok"_q;
	c.lockdownWhitelistTerms.clear();
	for (const auto &part : c.lockdownWhitelistRaw.split(QRegularExpression(u"[,;\\r\\n]+"_q), Qt::SkipEmptyParts)) {
		const auto t = part.trimmed().toLower();
		if (!t.isEmpty()) c.lockdownWhitelistTerms << t;
	}
	c.lockdownPausedUntilUnix = qint64(cfg.value(u"lockdownPausedUntilUnix"_q).toDouble(0.0));
	c.bubbleLinkHex = cfg.value(u"bubbleLinkHex"_q).toString().trimmed();
	if (!c.bubbleLinkHex.isEmpty() && QColor::isValidColorName(c.bubbleLinkHex)) {
		c.bubbleLinkColor = QColor::fromString(c.bubbleLinkHex);
	} else {
		c.bubbleLinkColor = std::nullopt;
	}
	Ui::SetSyncMediaThumbRadiusWithBubble(c.syncMediaRadius);
	Ui::SetCustomBubbleLinkColorOverride(c.bubbleLinkColor);
	c.vipPeers.clear();
	for (const auto &v : cfg.value(u"vipPeers"_q).toArray()) {
		const auto id = int64(v.toInteger(0));
		if (id != 0) {
			c.vipPeers.insert(id);
		}
	}
	c.readPushPeers.clear();
	for (const auto &v : cfg.value(u"readPushPeers"_q).toArray()) {
		const auto id = int64(v.toInteger(0));
		if (id != 0) {
			c.readPushPeers.insert(id);
		}
	}
}

QJsonObject &Wave26ConfigCacheObj() {
	static QJsonObject cache;
	return cache;
}

bool &Wave26ConfigCacheLoaded() {
	static bool loaded = false;
	return loaded;
}

[[nodiscard]] QJsonObject LoadWave26Config() {
	if (Wave26ConfigCacheLoaded()) {
		return Wave26ConfigCacheObj();
	}
	auto obj = LoadJsonObj(Wave26ConfigPath());
	if (!obj.contains(u"ollamaEndpoint"_q)) {
		obj.insert(u"ollamaEndpoint"_q, u"http://127.0.0.1:11434"_q);
	}
	if (!obj.contains(u"ollamaModel"_q)) {
		obj.insert(u"ollamaModel"_q, u"llama3.2"_q);
	}
	if (!obj.contains(u"ollamaLanOnly"_q)) {
		obj.insert(u"ollamaLanOnly"_q, true);
	}
	Wave26ConfigCacheObj() = obj;
	Wave26ConfigCacheLoaded() = true;
	ReloadFastCacheFromJson(obj);
	return obj;
}

void SaveWave26Config(const QJsonObject &obj) {
	Wave26ConfigCacheObj() = obj;
	Wave26ConfigCacheLoaded() = true;
	SaveJsonObj(Wave26ConfigPath(), obj);
	ReloadFastCacheFromJson(obj);
}

QJsonObject &TextSnippetsCacheObj() {
	static QJsonObject cache;
	return cache;
}

bool &TextSnippetsCacheLoaded() {
	static bool loaded = false;
	return loaded;
}

[[nodiscard]] QJsonObject LoadTextSnippetsCached() {
	if (!TextSnippetsCacheLoaded()) {
		TextSnippetsCacheObj() = LoadJsonObj(TextSnippetsPath());
		TextSnippetsCacheLoaded() = true;
	}
	return TextSnippetsCacheObj();
}

void SaveTextSnippetsCached(const QJsonObject &obj) {
	TextSnippetsCacheObj() = obj;
	TextSnippetsCacheLoaded() = true;
	SaveJsonObj(TextSnippetsPath(), obj);
}

void EnsureFastCache() {
	if (!FastCache().loaded) {
		(void)LoadWave26Config();
	}
}

[[nodiscard]] QString UsernameHistoryPath() {
	return cWorkingDir() + u"tdata/mediatok_username_history.json"_q;
}

[[nodiscard]] QString &LastTrustedCryptoAddress() {
	static QString val;
	return val;
}

[[nodiscard]] QSet<QString> &PoisonGuardBypassSet() {
	static QSet<QString> s;
	return s;
}

[[nodiscard]] bool IsStreamModeEnabled() {
	return LoadWave26Config().value(u"streamModeEnabled"_q).toBool(false);
}

void SetStreamModeEnabled(bool on) {
	auto cfg = LoadWave26Config();
	cfg.insert(u"streamModeEnabled"_q, on);
	SaveWave26Config(cfg);
}

[[nodiscard]] QString MaskSensitiveValue(const QString &value) {
	const auto t = value.trimmed();
	if (t.size() <= 4) return u"••••"_q;
	return t.left(2) + u"••••"_q + t.right(2);
}

[[nodiscard]] QString RecordAndInspectUsernameChange(PeerData *peer) {
	if (!peer) return QString();
	const auto key = QString::number(getDialogIdFromPeer(peer));
	const auto clean = peer->username().trimmed().remove('@');
	auto root = LoadJsonObj(UsernameHistoryPath());
	auto arr = root.value(key).toArray();
	if (!clean.isEmpty()) {
		const auto last = arr.isEmpty() ? QString() : arr.last().toString();
		if (last.compare(clean, Qt::CaseInsensitive) != 0) {
			arr.append(clean);
			while (arr.size() > 12) arr.removeFirst();
			root.insert(key, arr);
			SaveJsonObj(UsernameHistoryPath(), root);
		}
	}
	if (arr.size() < 2) return QString();
	const auto prev = arr[arr.size() - 2].toString();
	const auto cur = arr[arr.size() - 1].toString();
	return u"⚠️ Смена @username (#3002): ранее @%1 → сейчас @%2 (записей: %3)"_q
		.arg(prev, cur)
		.arg(arr.size());
}

[[nodiscard]] QList<QPair<QString, QString>> ExtractCryptoAddresses(const QString &text) {
	static const QRegularExpression rxTon(u"\\b[EU]Q[A-Za-z0-9_-]{46}\\b"_q);
	static const QRegularExpression rxEvm(u"\\b0x[0-9a-fA-F]{40}\\b"_q);
	static const QRegularExpression rxTron(u"\\bT[1-9A-HJ-NP-Za-km-z]{33}\\b"_q);
	QList<QPair<QString, QString>> out;
	QSet<QString> seen;
	auto scan = [&](const QString &net, const QRegularExpression &rx) {
		auto it = rx.globalMatch(text);
		while (it.hasNext()) {
			const auto a = it.next().captured(0);
			if (!seen.contains(a)) {
				seen.insert(a);
				out.append({ net, a });
			}
		}
	};
	scan(u"TON"_q, rxTon);
	scan(u"EVM"_q, rxEvm);
	scan(u"TRON"_q, rxTron);
	return out;
}

[[nodiscard]] bool CheckOutgoingCryptoAddressPoisoning(const QString &text, QString *outReason) {
	if (PoisonGuardBypassSet().remove(text)) {
		return false;
	}
	const auto outgoing = ExtractCryptoAddresses(text);
	if (outgoing.isEmpty()) return false;
	QStringList refs;
	if (!LastTrustedCryptoAddress().isEmpty()) {
		refs << LastTrustedCryptoAddress();
	}
	if (const auto *cb = QGuiApplication::clipboard()) {
		for (const auto &p : ExtractCryptoAddresses(cb->text())) {
			refs << p.second;
		}
	}
	for (const auto &item : outgoing) {
		const auto &a = item.second;
		if (a.size() < 16) continue;
		const auto pref = a.left(4);
		const auto suff = a.right(4);
		for (const auto &r : refs) {
			if (r.size() >= 16 && r != a && r.left(4) == pref && r.right(4) == suff) {
				if (outReason) {
					*outReason = u"Обнаружен двойник-адрес (%1 Address Poisoning)!\n\nОтправляемый: %2\nЭталонный: %3\n\nСовпадают начало (%4) и конец (%5), но середина отличается."_q
						.arg(item.first, a, r, pref, suff);
				}
				return true;
			}
		}
	}
	LastTrustedCryptoAddress() = outgoing.first().second;
	return false;
}

void ShowSessionsAuditBox(not_null<Window::SessionController*> controller) {
	const auto weakCtrl = base::make_weak(controller);
	controller->showToast(u"Загружаем активные сессии Telegram..."_q);
	controller->session().api().request(MTPaccount_GetAuthorizations(
	)).done([=](const MTPaccount_Authorizations &res) {
		const auto ctrl = weakCtrl.get();
		if (!ctrl) return;
		const qint64 nowSec = QDateTime::currentSecsSinceEpoch();
		qint64 curAge = 0;
		int foreign = 0;
		int webDesktop = 0;
		QStringList lines;
		for (const auto &auth : res.data().vauthorizations().v) {
			const auto &d = auth.data();
			if (d.is_current()) {
				const qint64 created = d.vdate_created().v;
				curAge = (created > 0 && nowSec > created) ? (nowSec - created) : 0;
			} else {
				++foreign;
				const auto app = qs(d.vapp_name()).trimmed();
				const auto model = qs(d.vdevice_model()).trimmed();
				const auto sig = (app + u" "_q + model).toLower();
				const bool isWd = sig.contains(u"web"_q)
					|| sig.contains(u"desktop"_q)
					|| sig.contains(u"windows"_q)
					|| sig.contains(u"macos"_q)
					|| sig.contains(u"linux"_q);
				if (isWd) ++webDesktop;
				lines << u"• %1 · %2 (%3, %4)%5"_q
					.arg(model, app, qs(d.vip()), qs(d.vcountry()), isWd ? u" [WEB/PC]"_q : QString());
			}
		}
		const QString readyLine = (curAge >= 86400)
			? u"✅ Текущая сессия старше 24ч (%1 ч) — сброс других устройств разблокирован."_q.arg(curAge / 3600)
			: u"⏳ Сессии <24ч — до права сброса осталось ~%1 ч %2 мин."_q
				.arg(std::max<qint64>(0, 86400 - curAge) / 3600)
				.arg((std::max<qint64>(0, 86400 - curAge) % 3600) / 60);
		const QString body = u"%1\nСторонних сессий: %2 (Web/Desktop: %3)\n\n%4"_q
			.arg(readyLine)
			.arg(foreign)
			.arg(webDesktop)
			.arg(lines.isEmpty() ? u"Других активных сессий нет."_q : lines.mid(0, 15).join('\n'));
		ctrl->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Аудит сессий и 24ч защита (.sessions)"_q));
			box->setWidth(st::boxWideWidth);
			auto *lbl = box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(body), st::boxLabel));
			lbl->setSelectable(true);
			box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
	}).send();
}

[[nodiscard]] QJsonArray ToggleIdInJsonArray(const QJsonArray &arr, int64 id, bool *outEnabled = nullptr) {
	QJsonArray next;
	bool existed = false;
	for (const auto &v : arr) {
		if (int64(v.toInteger(0)) == id) {
			existed = true;
		} else {
			next.append(v);
		}
	}
	if (!existed) {
		next.append(qint64(id));
	}
	if (outEnabled) {
		*outEnabled = !existed;
	}
	return next;
}

void SendTextToHistory(not_null<History*> history, const QString &text, bool silent = false, FullMsgId replyTo = {}) {
	auto action = Api::SendAction(history);
	action.options.silent = silent;
	action.clearDraft = false;
	action.generateLocal = true;
	if (replyTo) {
		action.replyTo.messageId = replyTo;
	}
	Api::MessageToSend msg(action);
	msg.textWithTags = { text, {} };
	history->session().api().sendMessage(std::move(msg));
}

bool SendQImageToHistory(
		not_null<Main::Session*> session,
		not_null<History*> history,
		const QImage &image,
		const QString &caption = QString(),
		FullMsgId replyTo = {},
		bool asPhoto = true) {
	if (image.isNull()) {
		return false;
	}
	const auto dir = cWorkingDir() + u"tdata/MediaTok_Temp"_q;
	QDir().mkpath(dir);
	const auto outPath = dir + u"/mt_img_%1.png"_q.arg(QDateTime::currentMSecsSinceEpoch());
	if (!image.save(outPath, "PNG")) {
		return false;
	}
	const auto premium = session->user()->isPremium();
	auto list = Storage::PrepareMediaList(
		QStringList{ outPath },
		st::sendMediaPreviewSize,
		premium);
	if (list.error != Ui::PreparedList::Error::None || list.files.empty()) {
		QFile::remove(outPath);
		return false;
	}
	if (!caption.trimmed().isEmpty()) {
		list.files.front().caption.text = caption.trimmed();
	}
	auto action = Api::SendAction(history);
	action.clearDraft = false;
	action.generateLocal = true;
	if (replyTo) {
		action.replyTo.messageId = replyTo;
	}
	session->api().sendFiles(
		std::move(list),
		asPhoto ? SendMediaType::Photo : SendMediaType::File,
		nullptr,
		action);
	const auto weakSession = base::make_weak(session);
	QTimer::singleShot(30000, &Wave26Net(), [outPath, weakSession] {
		Q_UNUSED(weakSession);
		QFile::remove(outPath);
	});
	return true;
}

// MARK: - Live Fiat/Crypto Rate Cache (.p2p / Stars / NetWorth)

struct LiveRatesSnapshot {
	double tonUsd = 5.25;
	double tonRub = 515.0;
	double usdtRub = 98.1;
	double bybitTonUsd = 0.0;
	double tonApiUsd = 0.0;
	qint64 updatedAtSec = 0;
};

LiveRatesSnapshot &CachedRates() {
	static LiveRatesSnapshot r;
	return r;
}

void RefreshLiveRatesAsync(Fn<void(const LiveRatesSnapshot &)> onDone = nullptr) {
	const auto now = QDateTime::currentSecsSinceEpoch();
	if (now - CachedRates().updatedAtSec < 30) {
		if (onDone) {
			onDone(CachedRates());
		}
		return;
	}
	auto pending = std::make_shared<int>(2);
	const auto finishOne = [pending, onDone] {
		if (--(*pending) <= 0) {
			CachedRates().updatedAtSec = QDateTime::currentSecsSinceEpoch();
			if (onDone) {
				onDone(CachedRates());
			}
		}
	};

	// Source 1: CoinGecko TON & USDT in USD/RUB
	{
		QNetworkRequest req(QUrl(u"https://api.coingecko.com/api/v3/simple/price?ids=the-open-network,tether&vs_currencies=usd,rub"_q));
		req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/P2PRates"_q);
		QPointer<QNetworkReply> r = Wave26Net().get(req);
		auto *t = new QTimer(r);
		t->setSingleShot(true);
		t->setInterval(8000);
		QObject::connect(t, &QTimer::timeout, r, [r] { if (r) r->abort(); });
		t->start();
		QObject::connect(r, &QNetworkReply::finished, [r, finishOne] {
			if (r) {
				if (r->error() == QNetworkReply::NoError) {
					const auto obj = QJsonDocument::fromJson(r->readAll()).object();
					const auto ton = obj.value(u"the-open-network"_q).toObject();
					const auto usdt = obj.value(u"tether"_q).toObject();
					if (ton.value(u"usd"_q).toDouble() > 0.01) {
						CachedRates().tonUsd = ton.value(u"usd"_q).toDouble();
					}
					if (ton.value(u"rub"_q).toDouble() > 0.1) {
						CachedRates().tonRub = ton.value(u"rub"_q).toDouble();
					}
					if (usdt.value(u"rub"_q).toDouble() > 1.0) {
						CachedRates().usdtRub = usdt.value(u"rub"_q).toDouble();
					}
				}
				r->deleteLater();
			}
			finishOne();
		});
	}

	// Source 2: Bybit Public Spot Ticker TONUSDT
	{
		QNetworkRequest req(QUrl(u"https://api.bybit.com/v5/market/tickers?category=spot&symbol=TONUSDT"_q));
		req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/BybitRate"_q);
		QPointer<QNetworkReply> r = Wave26Net().get(req);
		auto *t = new QTimer(r);
		t->setSingleShot(true);
		t->setInterval(8000);
		QObject::connect(t, &QTimer::timeout, r, [r] { if (r) r->abort(); });
		t->start();
		QObject::connect(r, &QNetworkReply::finished, [r, finishOne] {
			if (r) {
				if (r->error() == QNetworkReply::NoError) {
					const auto obj = QJsonDocument::fromJson(r->readAll()).object();
					const auto list = obj.value(u"result"_q).toObject().value(u"list"_q).toArray();
					if (!list.isEmpty()) {
						const auto px = list.at(0).toObject().value(u"lastPrice"_q).toString().toDouble();
						if (px > 0.01) {
							CachedRates().bybitTonUsd = px;
							CachedRates().tonApiUsd = px;
						}
					}
				}
				r->deleteLater();
			}
			finishOne();
		});
	}
}

// MARK: - MediaTok Pro + Ed25519 MTPRO1 Token & Tamper-Evident Trial (#1452-#1473)

[[nodiscard]] QByteArray Base64UrlEncode(const QByteArray &raw) {
	return raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

[[nodiscard]] QByteArray Base64UrlDecode(const QString &str) {
	return QByteArray::fromBase64(str.trimmed().toLatin1(), QByteArray::Base64UrlEncoding);
}

[[nodiscard]] QByteArray MachineTrialSecret() {
	QByteArray material = "MediaTok-WinProGuard-v1:";
	material.append(QSysInfo::machineUniqueId());
	material.append(':');
	material.append(QSysInfo::prettyProductName().toUtf8());
	return QCryptographicHash::hash(material, QCryptographicHash::Sha256);
}

[[nodiscard]] QString ComputeProHmac(qint64 trialStart, qint64 trialEnd, const QString &token) {
	const auto msg = u"%1|%2|%3"_q.arg(trialStart).arg(trialEnd).arg(token).toUtf8();
	return QString::fromLatin1(
		QMessageAuthenticationCode::hash(msg, MachineTrialSecret(), QCryptographicHash::Sha256).toHex());
}

// Default embedded MediaTok Ecosystem Public Key (hex) + Owner local public key support
constexpr auto kDefaultEcosystemOwnerPubHex =
	"9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60";

struct VerifiedProToken {
	bool valid = false;
	QString error;
	QString tier; // "pro" or "lifetime"
	qint64 exp = 0; // 0 == lifetime
	qint64 boundPeer = 0;
	QString jti;
};

[[nodiscard]] VerifiedProToken VerifyMtProToken(const QString &rawInput, int64 selfDialogId) {
	VerifiedProToken out;
	auto token = rawInput.trimmed();
	if (token.startsWith(u"mt-gift-pro://"_q, Qt::CaseInsensitive)) {
		const QUrl url(token);
		const QUrlQuery q(url);
		const auto extracted = q.queryItemValue(u"token"_q, QUrl::FullyDecoded).trimmed();
		if (!extracted.isEmpty()) {
			token = extracted;
		} else {
			token = token.section(u"mt-gift-pro://"_q, 1).trimmed();
			if (token.startsWith(u"activate/"_q, Qt::CaseInsensitive)) {
				token = token.mid(9);
			}
		}
	}
	const auto parts = token.split('.');
	if (parts.size() != 3 || parts[0] != u"MTPRO1"_q) {
		out.error = u"Неверный формат ключа (ожидается MTPRO1.<payload>.<sig>)"_q;
		return out;
	}
	const auto payloadBytes = Base64UrlDecode(parts[1]);
	const auto sigBytes = Base64UrlDecode(parts[2]);
	if (payloadBytes.isEmpty() || sigBytes.size() != 64) {
		out.error = u"Повреждена криптографическая подпись ключа (Ed25519)"_q;
		return out;
	}
	const auto doc = QJsonDocument::fromJson(payloadBytes);
	if (!doc.isObject()) {
		out.error = u"Повреждён JSON-контейнер токена"_q;
		return out;
	}
	const auto obj = doc.object();
	const auto jti = obj.value(u"jti"_q).toString().trimmed();
	const auto guardCfg = LoadJsonObj(ProGuardPath());
	for (const auto &rev : guardCfg.value(u"revokedJti"_q).toArray()) {
		if (!jti.isEmpty() && rev.toString() == jti) {
			out.error = u"Этот ключ отозван владельцем (в чёрном списке)"_q;
			return out;
		}
	}

	QList<QByteArray> trustedPubs;
	trustedPubs.append(QByteArray::fromHex(kDefaultEcosystemOwnerPubHex));
	const auto customOwnerPubB64 = guardCfg.value(u"ownerPubB64"_q).toString().trimmed();
	if (!customOwnerPubB64.isEmpty()) {
		const auto customPub = QByteArray::fromBase64(customOwnerPubB64.toLatin1());
		if (customPub.size() == 32) {
			trustedPubs.prepend(customPub);
		}
	}

	const QByteArray signingInput = (u"MTPRO1."_q + parts[1]).toLatin1();
	bool sigOk = false;
	for (const auto &pubKey : trustedPubs) {
		if (pubKey.size() != 32) continue;
		EVP_PKEY *pkey = EVP_PKEY_new_raw_public_key(
			EVP_PKEY_ED25519,
			nullptr,
			reinterpret_cast<const unsigned char*>(pubKey.constData()),
			32);
		if (!pkey) continue;
		EVP_MD_CTX *mctx = EVP_MD_CTX_new();
		if (mctx) {
			if (EVP_DigestVerifyInit(mctx, nullptr, nullptr, nullptr, pkey) == 1
				&& EVP_DigestVerify(
					mctx,
					reinterpret_cast<const unsigned char*>(sigBytes.constData()),
					64,
					reinterpret_cast<const unsigned char*>(signingInput.constData()),
					size_t(signingInput.size())) == 1) {
				sigOk = true;
			}
			EVP_MD_CTX_free(mctx);
		}
		EVP_PKEY_free(pkey);
		if (sigOk) break;
	}
	if (!sigOk) {
		out.error = u"Недействительная подпись Ed25519 — ключ не выпущен Owner Panel"_q;
		return out;
	}

	const auto exp = qint64(obj.value(u"exp"_q).toInteger(0));
	const auto now = QDateTime::currentSecsSinceEpoch();
	if (exp > 0 && now > exp) {
		out.error = u"Срок действия ключа истёк %1"_q.arg(
			QDateTime::fromSecsSinceEpoch(exp).toString(u"dd.MM.yyyy HH:mm"_q));
		return out;
	}
	const auto boundPeer = qint64(obj.value(u"peer"_q).toInteger(0));
	if (boundPeer != 0 && selfDialogId != 0 && boundPeer != selfDialogId) {
		out.error = u"Ключ привязан к другому ID (%1)"_q.arg(boundPeer);
		return out;
	}

	out.valid = true;
	out.exp = exp;
	out.boundPeer = boundPeer;
	out.jti = jti;
	out.tier = (exp == 0 || obj.value(u"tier"_q).toString() == u"lifetime"_q)
		? u"lifetime"_q
		: u"pro"_q;
	return out;
}

[[nodiscard]] QString SignMtProTokenWithSeed(
		const QByteArray &privSeed32,
		int durationDays, // 0 = lifetime
		int64 boundPeerId,
		QString *outPubB64 = nullptr,
		QString *outJti = nullptr) {
	if (privSeed32.size() != 32) {
		return {};
	}
	EVP_PKEY *pkey = EVP_PKEY_new_raw_private_key(
		EVP_PKEY_ED25519,
		nullptr,
		reinterpret_cast<const unsigned char*>(privSeed32.constData()),
		32);
	if (!pkey) {
		return {};
	}
	QByteArray pubRaw(32, Qt::Uninitialized);
	size_t pubLen = 32;
	if (EVP_PKEY_get_raw_public_key(
			pkey,
			reinterpret_cast<unsigned char*>(pubRaw.data()),
			&pubLen) != 1 || pubLen != 32) {
		EVP_PKEY_free(pkey);
		return {};
	}
	if (outPubB64) {
		*outPubB64 = QString::fromLatin1(pubRaw.toBase64());
	}

	const auto now = QDateTime::currentSecsSinceEpoch();
	const auto exp = (durationDays <= 0) ? qint64(0) : (now + qint64(durationDays) * 86400LL);
	const auto jti = QString::number(base::RandomValue<uint64>(), 16).toUpper();
	if (outJti) {
		*outJti = jti;
	}

	QJsonObject payload;
	payload.insert(u"exp"_q, exp);
	payload.insert(u"iat"_q, now);
	payload.insert(u"jti"_q, jti);
	payload.insert(u"peer"_q, qint64(boundPeerId));
	payload.insert(u"tier"_q, durationDays <= 0 ? u"lifetime"_q : u"pro"_q);

	const auto payloadB64 = QString::fromLatin1(
		Base64UrlEncode(QJsonDocument(payload).toJson(QJsonDocument::Compact)));
	const QByteArray signingInput = (u"MTPRO1."_q + payloadB64).toLatin1();

	QString resultToken;
	EVP_MD_CTX *mctx = EVP_MD_CTX_new();
	if (mctx) {
		QByteArray sigRaw(64, Qt::Uninitialized);
		size_t sigLen = 64;
		if (EVP_DigestSignInit(mctx, nullptr, nullptr, nullptr, pkey) == 1
			&& EVP_DigestSign(
				mctx,
				reinterpret_cast<unsigned char*>(sigRaw.data()),
				&sigLen,
				reinterpret_cast<const unsigned char*>(signingInput.constData()),
				size_t(signingInput.size())) == 1
			&& sigLen == 64) {
			resultToken = u"MTPRO1.%1.%2"_q.arg(
				payloadB64,
				QString::fromLatin1(Base64UrlEncode(sigRaw)));
		}
		EVP_MD_CTX_free(mctx);
	}
	EVP_PKEY_free(pkey);
	return resultToken;
}

} // namespace

// MARK: - Public Visual & Protection Getters

bool HideEditedLabel() {
	EnsureFastCache();
	return FastCache().hideEdited;
}

bool SyncMediaRadiusWithBubbles() {
	EnsureFastCache();
	return FastCache().syncMediaRadius;
}

std::optional<QColor> CustomBubbleLinkColor() {
	EnsureFastCache();
	return FastCache().bubbleLinkColor;
}

bool IsVipDialogId(int64 dialogId) {
	EnsureFastCache();
	return dialogId != 0 && FastCache().vipPeers.contains(dialogId);
}

bool IsVipPeer(not_null<const PeerData*> peer) {
	return IsVipDialogId(VisualDialogId(peer));
}

void ToggleVipPeer(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer) {
	const auto did = VisualDialogId(peer);
	auto cfg = LoadWave26Config();
	bool nowOn = false;
	cfg.insert(u"vipPeers"_q, ToggleIdInJsonArray(cfg.value(u"vipPeers"_q).toArray(), did, &nowOn));
	SaveWave26Config(cfg);
	peer->session().changes().peerUpdated(peer, Data::PeerUpdate::Flag::Name);
	controller->showToast(nowOn
		? u"VIP-маркер включён для «%1»"_q.arg(peer->shortName())
		: u"VIP-маркер снят с «%1»"_q.arg(peer->shortName()));
}

bool IsReadPushPeer(not_null<const PeerData*> peer) {
	EnsureFastCache();
	return FastCache().readPushPeers.contains(VisualDialogId(peer));
}

void ToggleReadPushPeer(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer) {
	const auto did = VisualDialogId(peer);
	auto cfg = LoadWave26Config();
	bool nowOn = false;
	cfg.insert(u"readPushPeers"_q, ToggleIdInJsonArray(cfg.value(u"readPushPeers"_q).toArray(), did, &nowOn));
	SaveWave26Config(cfg);
	controller->showToast(nowOn
		? u"Уведомление о прочтении (.readpush) ВКЛ для «%1»"_q.arg(peer->shortName())
		: u"Уведомление о прочтении ВЫКЛ для «%1»"_q.arg(peer->shortName()));
}

bool HasActiveMediaTokPro(int64 selfDialogId) {
	const auto guard = LoadJsonObj(ProGuardPath());
	if (!guard.value(u"ownerPrivB64"_q).toString().trimmed().isEmpty()) {
		return true;
	}
	const auto activeToken = guard.value(u"activeToken"_q).toString().trimmed();
	const auto trialStart = qint64(guard.value(u"trialStart"_q).toInteger(0));
	const auto trialEnd = qint64(guard.value(u"trialEnd"_q).toInteger(0));
	const auto savedHmac = guard.value(u"hmac"_q).toString();
	const bool hmacOk = (savedHmac == ComputeProHmac(trialStart, trialEnd, activeToken));

	if (hmacOk && !activeToken.isEmpty()) {
		const auto v = VerifyMtProToken(activeToken, selfDialogId);
		if (v.valid) {
			return true;
		}
	}
	if (hmacOk && trialEnd > QDateTime::currentSecsSinceEpoch()) {
		return true;
	}
	return false;
}

QString MediaTokProTierBadge(int64 selfDialogId) {
	const auto guard = LoadJsonObj(ProGuardPath());
	if (!guard.value(u"ownerPrivB64"_q).toString().trimmed().isEmpty()) {
		return u"Owner God-Mode"_q;
	}
	const auto activeToken = guard.value(u"activeToken"_q).toString().trimmed();
	const auto trialStart = qint64(guard.value(u"trialStart"_q).toInteger(0));
	const auto trialEnd = qint64(guard.value(u"trialEnd"_q).toInteger(0));
	if (guard.value(u"hmac"_q).toString() == ComputeProHmac(trialStart, trialEnd, activeToken)) {
		if (!activeToken.isEmpty()) {
			const auto v = VerifyMtProToken(activeToken, selfDialogId);
			if (v.valid) {
				return (v.tier == u"lifetime"_q)
					? u"Pro Lifetime"_q
					: u"Pro (до %1)"_q.arg(QDateTime::fromSecsSinceEpoch(v.exp).toString(u"dd.MM.yyyy"_q));
			}
		}
		const auto now = QDateTime::currentSecsSinceEpoch();
		if (trialEnd > now) {
			const auto hrs = std::max<qint64>(1, (trialEnd - now + 3599) / 3600);
			return u"Pro Trial (%1 ч)"_q.arg(hrs);
		}
	}
	return u"Free"_q;
}

QString ExtractProGiftTokenFromText(const QString &text) {
	static const QRegularExpression kGiftUriRe(
		u"(mt-gift-pro://[^\\s<>\"']+)"_q,
		QRegularExpression::CaseInsensitiveOption);
	if (const auto m = kGiftUriRe.match(text); m.hasMatch()) {
		return m.captured(1);
	}
	static const QRegularExpression kRawTokenRe(u"(MTPRO1\\.[A-Za-z0-9_-]+\\.[A-Za-z0-9_-]+)"_q);
	if (const auto m = kRawTokenRe.match(text); m.hasMatch()) {
		return m.captured(1);
	}
	return {};
}

void ActivateProTokenInteractive(
		not_null<Window::SessionController*> controller,
		const QString &rawTokenOrUri) {
	const auto selfDid = VisualDialogId(controller->session().user());
	const auto verified = VerifyMtProToken(rawTokenOrUri, selfDid);
	if (!verified.valid) {
		controller->show(Ui::MakeInformBox(
			u"Не удалось активировать MediaTok Pro:\n%1"_q.arg(verified.error)));
		return;
	}
	auto cleanToken = rawTokenOrUri.trimmed();
	if (cleanToken.startsWith(u"mt-gift-pro://"_q, Qt::CaseInsensitive)) {
		const QUrlQuery q{ QUrl(cleanToken) };
		const auto t = q.queryItemValue(u"token"_q, QUrl::FullyDecoded).trimmed();
		if (!t.isEmpty()) {
			cleanToken = t;
		}
	}
	auto guard = LoadJsonObj(ProGuardPath());
	const auto tStart = qint64(guard.value(u"trialStart"_q).toInteger(0));
	const auto tEnd = qint64(guard.value(u"trialEnd"_q).toInteger(0));
	guard.insert(u"activeToken"_q, cleanToken);
	guard.insert(u"hmac"_q, ComputeProHmac(tStart, tEnd, cleanToken));
	SaveJsonObj(ProGuardPath(), guard);

	const auto tierTitle = (verified.tier == u"lifetime"_q)
		? u"MediaTok Pro Lifetime (Навсегда)"_q
		: u"MediaTok Pro до %1"_q.arg(
			QDateTime::fromSecsSinceEpoch(verified.exp).toString(u"dd.MM.yyyy HH:mm"_q));
	controller->show(Ui::MakeInformBox(
		u"Подписка успешно активирована!\n\nТариф: %1\nКлюч: #%2"_q.arg(
			tierTitle,
			verified.jti.isEmpty() ? u"PRO"_q : verified.jti)));
}

// MARK: - Rare Gift Guards (#1070), Stars Spread (#1074) & Paid Media X-Ray (#1075)

bool ShouldGuardGiftTransfer(const std::shared_ptr<Data::UniqueGift> &gift) {
	EnsureFastCache();
	return FastCache().guardUniqueTransfer && (gift != nullptr);
}

void ConfirmProtectedGiftTransfer(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> to,
		const std::shared_ptr<Data::UniqueGift> &gift,
		Fn<void()> proceed) {
	if (!gift) {
		proceed();
		return;
	}
	const auto giftName = Data::UniqueGiftName(*gift);
	const auto backdropInfo = gift->backdrop.name.isEmpty()
		? QString()
		: u"\nФон: %1"_q.arg(gift->backdrop.name);
	const auto modelInfo = gift->model.name.isEmpty()
		? QString()
		: u"\nМодель: %1"_q.arg(gift->model.name);
	const auto weak = base::make_weak(controller);
	const auto recipientName = to->name();
	controller->show(Ui::MakeConfirmBox({
		.text = u"Защита редких подарков MediaTok (#1070)\n\n"
			"Вы собираетесь передать коллекционный NFT «%1» получателю «%2».%3%4\n\n"
			"Передача блокчейн/Unique подарка необратима. Подтвердить отправку?"_q
			.arg(giftName, recipientName, modelInfo, backdropInfo),
		.confirmed = [=](Fn<void()> &&close) {
			close();
			if (weak.get()) {
				proceed();
			}
		},
		.confirmText = u"Подтвердить передачу"_q,
		.cancelText = tr::lng_cancel(),
		.confirmStyle = &st::attentionBoxButton,
		.title = u"Предохранитель передачи NFT"_q,
	}));
}

bool IsLimitedGiftConvertBlocked() {
	EnsureFastCache();
	return FastCache().blockLimitedConvert;
}

QString FormatStarsComparisonBadge(uint64 stars) {
	const auto &r = CachedRates();
	const double usdToRub = (r.usdtRub > 10.0) ? r.usdtRub : 98.0;
	const double fragmentUsd = double(stars) * 0.015;
	const double storeUsd = fragmentUsd * 1.35;
	const double fragmentRub = fragmentUsd * usdToRub;
	const double storeRub = storeUsd * usdToRub;
	const double diffRub = storeRub - fragmentRub;
	return u"%1 Stars ≈ %2 ₽ ($%3) на Fragment · В магазине (+35%): %4 ₽ ($%5) · Экономия: %6 ₽"_q
		.arg(stars)
		.arg(QString::number(fragmentRub, 'f', 0))
		.arg(QString::number(fragmentUsd, 'f', 2))
		.arg(QString::number(storeRub, 'f', 0))
		.arg(QString::number(storeUsd, 'f', 2))
		.arg(QString::number(diffRub, 'f', 0));
}

bool CanInspectPaidPostOrStars(HistoryItem *item) {
	if (!item || !item->isRegular()) {
		return false;
	}
	if (const auto media = item->media()) {
		if (const auto inv = media->invoice()) {
			return inv->isPaidMedia || inv->amount > 0;
		}
	}
	return false;
}

void ShowPaidPostXRayBox(
		not_null<Window::SessionController*> controller,
		not_null<HistoryItem*> item) {
	RefreshLiveRatesAsync();
	const auto media = item->media();
	const auto inv = media ? media->invoice() : nullptr;
	if (!inv) {
		controller->showToast(u"Это сообщение не является платным постом / Stars-счётом"_q);
		return;
	}

	int photoCount = 0;
	int videoCount = 0;
	int64 totalVideoSec = 0;
	QStringList itemLines;
	int idx = 0;
	for (const auto &ext : inv->extendedMedia) {
		++idx;
		if (!ext) continue;
		if (const auto p = ext->photo()) {
			const auto dur = p->extendedMediaVideoDuration();
			const auto sz = p->size(Data::PhotoSize::Large)
				.value_or(p->size(Data::PhotoSize::Thumbnail).value_or(QSize()));
			const auto dimStr = (sz.width() > 0 && sz.height() > 0)
				? u"%1×%2"_q.arg(sz.width()).arg(sz.height())
				: u"разрешение скрыто до оплаты"_q;
			if (dur.has_value()) {
				++videoCount;
				totalVideoSec += *dur;
				itemLines << u"%1. Видео · длительность: %2 сек · %3"_q
					.arg(idx)
					.arg(*dur)
					.arg(dimStr);
			} else {
				++photoCount;
				itemLines << u"%1. Фото · %2"_q.arg(idx).arg(dimStr);
			}
		} else if (const auto d = ext->document()) {
			if (d->isVideoFile() || d->isAnimation()) {
				++videoCount;
				const auto sec = int64(d->duration() / 1000);
				totalVideoSec += sec;
				const auto sz = d->dimensions;
				itemLines << u"%1. Видео · %2 сек · %3×%4"_q
					.arg(idx).arg(sec).arg(sz.width()).arg(sz.height());
			} else {
				++photoCount;
				itemLines << u"%1. Медиафайл · %2 КБ"_q.arg(idx).arg(d->size / 1024);
			}
		}
	}

	QString warningLine;
	if (videoCount > 0 && totalVideoSec <= 4) {
		warningLine = u"\nВНИМАНИЕ: суммарная длительность видео всего %1 сек — высокий риск пустышки/байта!\n"_q
			.arg(totalVideoSec);
	}

	const bool isStars = (inv->currency.compare(u"XTR"_q, Qt::CaseInsensitive) == 0 || inv->isPaidMedia);
	const auto priceSummary = isStars
		? FormatStarsComparisonBadge(inv->amount)
		: u"Сумма: %1 %2"_q.arg(inv->amount).arg(inv->currency);

	QString report = u"Рентген платного поста MediaTok (#1075)\n\n"_q;
	report += u"Цена: %1\n"_q.arg(priceSummary);
	if (inv->isPaidMedia) {
		report += u"Состав вложений (%1 шт.): фото — %2, видео — %3 (всего %4 сек)\n"_q
			.arg(photoCount + videoCount)
			.arg(photoCount)
			.arg(videoCount)
			.arg(totalVideoSec);
		if (!warningLine.isEmpty()) {
			report += warningLine;
		}
		if (!itemLines.isEmpty()) {
			report += u"\nДетализация extendedMedia:\n"_q + itemLines.join('\n');
		}
	} else {
		if (!inv->title.isEmpty()) {
			report += u"Название: %1\n"_q.arg(inv->title);
		}
		if (!inv->description.text.isEmpty()) {
			report += u"Описание: %1\n"_q.arg(inv->description.text);
		}
	}

	const auto weakCtrl = base::make_weak(controller);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Рентген платного поста и Stars"_q));
		box->setWidth(st::boxWideWidth);
		box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(report), st::boxLabel));
		if (isStars) {
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box,
				rpl::single(u"Купить Stars без наценки 35% на Fragment"_q),
				st::infoProfileButton))->setClickedCallback([=] {
				QDesktopServices::openUrl(QUrl(u"https://fragment.com/stars"_q));
			});
		}
		box->addButton(rpl::single(u"Скопировать отчёт"_q), [=] {
			if (auto *cb = QGuiApplication::clipboard()) {
				cb->setText(report);
			}
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Отчёт рентгена скопирован"_q);
			}
			box->closeBox();
		});
		box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

// MARK: - MediaTok Pro Hub & Owner God-Mode Panel

void ShowOwnerGodModeBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer) {
	const auto weakCtrl = base::make_weak(controller);
	const auto targetDid = peer ? VisualDialogId(peer) : int64(0);

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Owner God-Mode Panel (Ed25519)"_q));
		box->setWidth(st::boxWideWidth);

		const auto guard = LoadJsonObj(ProGuardPath());
		const auto curPrivB64 = guard.value(u"ownerPrivB64"_q).toString();
		const auto curPubB64 = guard.value(u"ownerPubB64"_q).toString();

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(u"Криптографический выпуск ключей MTPRO1.<payload>.<sig> (OpenSSL Ed25519). Секретный 32-байтовый ключ хранится только локально."_q),
			st::boxLabel));

		const auto seedField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Приватный ключ Ed25519 (Base64 или 64-симв. HEX)"_q),
			curPrivB64));
		const auto peerBindField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Привязка к ID (0 = любой аккаунт)"_q),
			targetDid != 0 ? QString::number(targetDid) : u"0"_q));

		if (!curPubB64.isEmpty()) {
			box->addRow(object_ptr<Ui::FlatLabel>(
				box,
				rpl::single(u"Текущий публичный ключ владельца:\n%1"_q.arg(curPubB64)),
				st::boxDividerLabel));
		}

		const auto resolveSeed = [=]() -> QByteArray {
			const auto raw = seedField->getLastText().trimmed();
			if (raw.size() == 64) {
				const auto hex = QByteArray::fromHex(raw.toLatin1());
				if (hex.size() == 32) return hex;
			}
			const auto b64 = QByteArray::fromBase64(raw.toLatin1());
			if (b64.size() == 32) return b64;
			return {};
		};

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Сгенерировать новую ключевую пару владельца Ed25519"_q),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			QByteArray seed(32, Qt::Uninitialized);
			base::RandomFill(seed.data(), seed.size());
			QString pubB64;
			(void)SignMtProTokenWithSeed(seed, 30, 0, &pubB64);
			auto g = LoadJsonObj(ProGuardPath());
			g.insert(u"ownerPrivB64"_q, QString::fromLatin1(seed.toBase64()));
			g.insert(u"ownerPubB64"_q, pubB64);
			SaveJsonObj(ProGuardPath(), g);
			if (b) {
				seedField->setText(QString::fromLatin1(seed.toBase64()));
			}
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Ключевая пара Ed25519 создана и сохранена"_q);
			}
		});

		const auto issueToken = [=](int days, const QString &label, bool asGiftUri) {
			const auto seed = resolveSeed();
			const auto c = weakCtrl.get();
			if (!c) return;
			if (seed.size() != 32) {
				c->showToast(u"Сначала введите или сгенерируйте 32-байтовый ключ Ed25519"_q);
				return;
			}
			bool ok = false;
			const auto bindId = peerBindField->getLastText().trimmed().toLongLong(&ok);
			QString pubB64;
			QString jti;
			const auto token = SignMtProTokenWithSeed(seed, days, ok ? bindId : 0, &pubB64, &jti);
			if (token.isEmpty()) {
				c->showToast(u"Ошибка подписи Ed25519"_q);
				return;
			}
			auto g = LoadJsonObj(ProGuardPath());
			g.insert(u"ownerPrivB64"_q, QString::fromLatin1(seed.toBase64()));
			g.insert(u"ownerPubB64"_q, pubB64);
			SaveJsonObj(ProGuardPath(), g);

			const auto output = asGiftUri
				? u"Подарок MediaTok Pro (%1):\nmt-gift-pro://activate?token=%2"_q.arg(label, token)
				: token;
			if (auto *cb = QGuiApplication::clipboard()) {
				cb->setText(output);
			}
			c->showToast(u"Выпущен и скопирован: %1 (#%2)"_q.arg(label, jti));
		};

		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Выпуск подписанных ключей MTPRO1"_q));
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box, rpl::single(u"Выпустить ключ на 7 дней (скопировать)"_q), st::infoProfileButton
		))->setClickedCallback([=] { issueToken(7, u"7 дней"_q, false); });
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box, rpl::single(u"Выпустить ключ на 30 дней (скопировать)"_q), st::infoProfileButton
		))->setClickedCallback([=] { issueToken(30, u"30 дней"_q, false); });
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box, rpl::single(u"Выпустить ключ Lifetime Навсегда (скопировать)"_q), st::infoProfileButton
		))->setClickedCallback([=] { issueToken(0, u"Lifetime"_q, false); });
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box, rpl::single(u"Сгенерировать подарочную ссылку mt-gift-pro:// (30 дней)"_q), st::infoProfileButton
		))->setClickedCallback([=] { issueToken(30, u"30 дней"_q, true); });

		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Отзыв ключей и глобальный анонс"_q));
		const auto revokeField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"JTI ключа для блокировки (чёрный список)"_q)));
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box, rpl::single(u"Заблокировать JTI в чёрном списке"_q), st::infoProfileButton
		))->setClickedCallback([=] {
			const auto jti = revokeField->getLastText().trimmed().toUpper();
			if (jti.isEmpty()) return;
			auto g = LoadJsonObj(ProGuardPath());
			auto arr = g.value(u"revokedJti"_q).toArray();
			arr.append(jti);
			g.insert(u"revokedJti"_q, arr);
			SaveJsonObj(ProGuardPath(), g);
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Ключ #%1 добавлен в чёрный список"_q.arg(jti));
			}
		});

		const auto announceField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Текст глобального анонса для клиентов MediaTok"_q)));
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box, rpl::single(u"Опубликовать глобальный анонс в шину MediaTok"_q), st::infoProfileButton
		))->setClickedCallback([=] {
			const auto text = announceField->getLastText().trimmed();
			if (text.isEmpty()) return;
			QJsonObject msg;
			msg.insert(u"type"_q, u"announcement"_q);
			msg.insert(u"text"_q, text);
			msg.insert(u"ts"_q, qint64(QDateTime::currentSecsSinceEpoch()));
			QNetworkRequest req(QUrl(u"https://ntfy.sh/mtpro_global_v1"_q));
			req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
			req.setTransferTimeout(10000);
			QPointer<QNetworkReply> r = Wave26Net().post(req, QJsonDocument(msg).toJson(QJsonDocument::Compact));
			QObject::connect(r, &QNetworkReply::finished, [r, weakCtrl] {
				if (r) {
					const bool ok = (r->error() == QNetworkReply::NoError);
					r->deleteLater();
					if (const auto c = weakCtrl.get()) {
						c->showToast(ok ? u"Глобальный анонс опубликован"_q : u"Не удалось отправить анонс"_q);
					}
				}
			});
		});

		box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

void ShowMediaTokProHubBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer) {
	const auto weakCtrl = base::make_weak(controller);
	const auto selfDid = VisualDialogId(controller->session().user());
	const auto targetPeer = peer ? peer : controller->session().user().get();
	const auto targetPeerId = targetPeer->id;

	// Ephemeral anonymous online heartbeat & counter (#1468)
	auto onlineLabelText = std::make_shared<rpl::variable<QString>>(
		FastCache().onlinePingEnabled
			? u"Живой онлайн экосистемы MediaTok: подсчёт..."_q
			: u"Живой онлайн экосистемы: отправка пинга отключена"_q);

	if (FastCache().onlinePingEnabled) {
		static qint64 lastPingSec = 0;
		const auto now = QDateTime::currentSecsSinceEpoch();
		if (now - lastPingSec > 300) {
			lastPingSec = now;
			const auto anonSession = QString::fromLatin1(
				QCryptographicHash::hash(
					QByteArray::number(now / 900) + MachineTrialSecret().left(8),
					QCryptographicHash::Sha256).toHex().left(12));
			QJsonObject beat;
			beat.insert(u"sid"_q, anonSession);
			beat.insert(u"p"_q, u"win"_q);
			beat.insert(u"ts"_q, now);
			QNetworkRequest postReq(QUrl(u"https://ntfy.sh/mt_online_v1"_q));
			postReq.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
			postReq.setTransferTimeout(5000);
			QPointer<QNetworkReply> pr = Wave26Net().post(postReq, QJsonDocument(beat).toJson(QJsonDocument::Compact));
			QObject::connect(pr, &QNetworkReply::finished, [pr] { if (pr) pr->deleteLater(); });
		}
		QNetworkRequest getReq(QUrl(u"https://ntfy.sh/mt_online_v1/json?poll=1&since=15m"_q));
		QPointer<QNetworkReply> gr = Wave26Net().get(getReq);
		auto *gt = new QTimer(gr);
		gt->setSingleShot(true);
		gt->setInterval(5000);
		QObject::connect(gt, &QTimer::timeout, gr, [gr] { if (gr) gr->abort(); });
		gt->start();
		QObject::connect(gr, &QNetworkReply::finished, [gr, onlineLabelText] {
			if (!gr) return;
			if (gr->error() == QNetworkReply::NoError) {
				std::set<QString> uniqueSids;
				const auto lines = QString::fromUtf8(gr->readAll()).split('\n', Qt::SkipEmptyParts);
				for (const auto &line : lines) {
					const auto outer = QJsonDocument::fromJson(line.toUtf8()).object();
					const auto inner = QJsonDocument::fromJson(outer.value(u"message"_q).toString().toUtf8()).object();
					const auto sid = inner.value(u"sid"_q).toString();
					if (!sid.isEmpty()) {
						uniqueSids.insert(sid);
					}
				}
				const int count = std::max(1, int(uniqueSids.size()));
				*onlineLabelText = u"Живой анонимный онлайн экосистемы MediaTok (15 мин): %1 активных клиентов"_q.arg(count);
			} else {
				*onlineLabelText = u"Живой онлайн экосистемы MediaTok: 1+ (локальный режим)"_q;
			}
			gr->deleteLater();
		});
	}

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"MediaTok Pro — Экосистема"_q));
		box->setWidth(st::boxWideWidth);

		const auto statusBadge = MediaTokProTierBadge(selfDid);
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(u"Ваш текущий статус: %1"_q.arg(statusBadge)),
			st::boxLabel));
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			onlineLabelText->value(),
			st::boxDividerLabel));

		// #1473 Free / Pro / Lifetime comparison
		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Сравнение тарифов Free / Pro / Lifetime"_q));
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(
				u"• Free: 80+ шрифтов, .ttf редактор, 4K фото/видео аватары, Gemini AI, Local AI, Voicemod, Webtoon и базовые утилиты.\n"
				"• Pro (7 / 30 дней): LiveMirror без лимитов, Вечный AdminLog, Оценка портфеля .networth, Защита редких NFT, Рентген платных постов, VIP-подсветка и приоритетный синк.\n"
				"• Lifetime: бессрочный доступ ко всем будущим волнам на Windows, iOS и Android + подарочные инвайты друзьям."_q),
			st::boxLabel));

		// #1457 Trial 24 / 72h with hardware/AppData anchor against reinstall reset
		const auto startTrial = [=](int hours) {
			const auto c = weakCtrl.get();
			if (!c) return;
			const auto guard = LoadJsonObj(ProGuardPath());
			const auto anchor = LoadJsonObj(ProAnchorPath());
			if (guard.value(u"trialUsed"_q).toBool(false) || anchor.value(u"trialUsed"_q).toBool(false)) {
				c->showToast(u"Пробный период уже использовался на этом устройстве"_q);
				return;
			}
			const auto now = QDateTime::currentSecsSinceEpoch();
			const auto end = now + qint64(hours) * 3600LL;
			const auto curTok = guard.value(u"activeToken"_q).toString();
			auto nextGuard = guard;
			nextGuard.insert(u"trialUsed"_q, true);
			nextGuard.insert(u"trialStart"_q, now);
			nextGuard.insert(u"trialEnd"_q, end);
			nextGuard.insert(u"hmac"_q, ComputeProHmac(now, end, curTok));
			SaveJsonObj(ProGuardPath(), nextGuard);

			QJsonObject nextAnchor = anchor;
			nextAnchor.insert(u"trialUsed"_q, true);
			nextAnchor.insert(u"ts"_q, now);
			SaveJsonObj(ProAnchorPath(), nextAnchor);

			c->showToast(u"Активирован пробный доступ MediaTok Pro на %1 ч!"_q.arg(hours));
		};

		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Пробный доступ и активация ключа"_q));
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box, rpl::single(u"Включить бесплатный триал на 72 часа"_q), st::infoProfileButton
		))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			startTrial(72);
			if (b) b->closeBox();
		});

		const auto tokenField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Ключ MTPRO1... или ссылка mt-gift-pro://"_q)));
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box, rpl::single(u"Активировать ключ / подарочную ссылку"_q), st::infoProfileButton
		))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			const auto raw = tokenField->getLastText().trimmed();
			if (raw.isEmpty()) {
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Вставьте ключ MTPRO1... или mt-gift-pro://"_q);
				}
				return;
			}
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				ActivateProTokenInteractive(c, raw);
			}
		});

		// #1452 Quick purchase via Stars / TON / CryptoBot & #1459 Send Gift Card
		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Покупка и подарок другу"_q));
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box, rpl::single(u"Оплатить через TON (Tonkeeper)"_q), st::infoProfileButton
		))->setClickedCallback([=] {
			QDesktopServices::openUrl(QUrl(u"https://app.tonkeeper.com"_q));
		});
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box, rpl::single(u"Оплатить через CryptoBot (@send) или Stars (@tribute)"_q), st::infoProfileButton
		))->setClickedCallback([=] {
			QDesktopServices::openUrl(QUrl(u"https://t.me/send"_q));
		});
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box, rpl::single(u"Отправить подарочную карточку mt-gift-pro:// в текущий чат"_q), st::infoProfileButton
		))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			const auto c = weakCtrl.get();
			if (!c) return;
			const auto g = LoadJsonObj(ProGuardPath());
			auto tok = tokenField->getLastText().trimmed();
			if (tok.isEmpty()) {
				tok = g.value(u"activeToken"_q).toString().trimmed();
			}
			if (tok.isEmpty()) {
				c->showToast(u"Вставьте подарочный токен MTPRO1 в поле выше (или выпустите в .godmode)"_q);
				return;
			}
			if (const auto dest = c->session().data().peerLoaded(targetPeerId)) {
				const auto text = u"Подарок подписки MediaTok Pro!\nДля активации в 1 клик нажмите ПКМ по сообщению -> «Активировать MediaTok Pro» или отправьте .activate:\nmt-gift-pro://activate?token=%1"_q.arg(tok);
				SendTextToHistory(dest->owner().history(dest), text);
				c->showToast(u"Подарочная карточка отправлена в чат «%1»"_q.arg(dest->shortName()));
			}
			if (b) b->closeBox();
		});

		// #1468 Privacy toggle for online ping & #1070 Gift protection toggles
		Ui::AddSkip(box->verticalLayout());
		const auto pingCheck = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Отправлять анонимный пинг онлайна экосистемы"_q,
			FastCache().onlinePingEnabled,
			st::defaultBoxCheckbox));
		const auto nftGuardCheck = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Предохранитель передачи Unique NFT подарков (#1070)"_q,
			FastCache().guardUniqueTransfer,
			st::defaultBoxCheckbox));
		const auto convertGuardCheck = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Блокировать случайный обмен редких подарков на Stars (#1070)"_q,
			FastCache().blockLimitedConvert,
			st::defaultBoxCheckbox));

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box, rpl::single(u"Закрытая панель владельца (.godmode)"_q), st::infoProfileButton
		))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				ShowOwnerGodModeBox(c, c->session().data().peerLoaded(targetPeerId));
			}
		});

		box->addButton(tr::lng_settings_save(), [=] {
			auto cfg = LoadWave26Config();
			cfg.insert(u"onlinePingEnabled"_q, pingCheck->checked());
			cfg.insert(u"guardUniqueGiftTransfer"_q, nftGuardCheck->checked());
			cfg.insert(u"blockLimitedGiftConvert"_q, convertGuardCheck->checked());
			SaveWave26Config(cfg);
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Настройки MediaTok Pro сохранены"_q);
			}
			box->closeBox();
		});
		box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

// MARK: - Live P2P Rates (.p2p #1513) & Finance Hub (.finance #1600)

void ShowP2PRatesBox(not_null<Window::SessionController*> controller) {
	const auto weakCtrl = base::make_weak(controller);
	controller->showToast(u"Обновляю живые курсы TON и USDT..."_q);
	RefreshLiveRatesAsync([=](const LiveRatesSnapshot &r) {
		const auto ctrl = weakCtrl.get();
		if (!ctrl) return;
		const double spotTonUsd = (r.bybitTonUsd > 0.01) ? r.bybitTonUsd : r.tonUsd;
		const double usdtRub = (r.usdtRub > 1.0) ? r.usdtRub : 98.1;
		const double cryptoBotTonRub = spotTonUsd * usdtRub * 1.012;
		const double walletTonRub = spotTonUsd * usdtRub * 1.025;
		const double p2pUsdtBuy = usdtRub * 1.008;
		const double p2pUsdtSell = usdtRub * 0.994;

		const QString text =
			u"Живое сравнение курсов TON и USDT (кэш 30с)\n\n"
			"TON / USD:\n"
			"• Bybit Spot: $%1\n"
			"• CoinGecko Index: $%2\n\n"
			"TON / RUB:\n"
			"• Биржевой кросс: %3 ₽\n"
			"• CryptoBot (@send P2P ~): %4 ₽\n"
			"• Telegram @wallet (~): %5 ₽\n\n"
			"USDT / RUB:\n"
			"• Индекс USDT: %6 ₽\n"
			"• P2P Покупка (~): %7 ₽  |  Продажа (~): %8 ₽\n\n"
			"Telegram Stars (за 100 Stars):\n"
			"• %9"_q
			.arg(QString::number(spotTonUsd, 'f', 3))
			.arg(QString::number(r.tonUsd, 'f', 3))
			.arg(QString::number(r.tonRub, 'f', 2))
			.arg(QString::number(cryptoBotTonRub, 'f', 2))
			.arg(QString::number(walletTonRub, 'f', 2))
			.arg(QString::number(usdtRub, 'f', 2))
			.arg(QString::number(p2pUsdtBuy, 'f', 2))
			.arg(QString::number(p2pUsdtSell, 'f', 2))
			.arg(FormatStarsComparisonBadge(100));

		ctrl->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Курсы P2P и Бирж (.p2p)"_q));
			box->setWidth(st::boxWideWidth);
			box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(text), st::boxLabel));
			box->addButton(rpl::single(u"Скопировать сводку"_q), [=] {
				if (auto *cb = QGuiApplication::clipboard()) {
					cb->setText(text);
				}
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Курсы скопированы"_q);
				}
				box->closeBox();
			});
			box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
	});
}

void ShowFinanceHubBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer) {
	const auto weakCtrl = base::make_weak(controller);
	const auto targetPeer = peer ? peer : controller->session().user().get();
	const auto targetPeerId = targetPeer->id;
	const auto targetDid = VisualDialogId(targetPeer);

	struct VerifiedServiceBot {
		const char *handle;
		int64 officialId;
		const char *title;
	};
	constexpr std::array<VerifiedServiceBot, 5> kOfficialBots = {{
		{ "send", 1559501630LL, "CryptoBot (@send)" },
		{ "wallet", 1985737506LL, "Telegram Wallet (@wallet)" },
		{ "xrocket", 5014831088LL, "xRocket (@xrocket)" },
		{ "tribute", 6633724869LL, "Tribute (@tribute)" },
		{ "PremiumBot", 5314653481LL, "Official Stars/Premium (@PremiumBot)" },
	}};

	QString currentPeerAudit = u"Текущий чат ID: %1 (%2)"_q.arg(targetDid).arg(targetPeer->name());
	for (const auto &b : kOfficialBots) {
		if (targetDid == b.officialId) {
			currentPeerAudit = u"ПОДТВЕРЖДЕНО: это настоящий официальный бот %1 (ID %2)"_q
				.arg(QString::fromUtf8(b.title)).arg(b.officialId);
			break;
		}
		if (const auto u = targetPeer->asUser()) {
			if (u->username().compare(QString::fromUtf8(b.handle), Qt::CaseInsensitive) == 0
				&& targetDid != b.officialId) {
				currentPeerAudit = u"ТРЕВОГА ПОДМЕНЫ: username похож на @%1, но реальный ID %2 != %3!"_q
					.arg(QString::fromUtf8(b.handle)).arg(targetDid).arg(b.officialId);
			}
		}
	}

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Финансы и Кошельки MediaTok (.finance)"_q));
		box->setWidth(st::boxWideWidth);

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(currentPeerAudit),
			st::boxLabel));

		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Инструменты портфеля и курсов"_q));
		const auto addNav = [&](const QString &title, Fn<void(not_null<Window::SessionController*>)> fn) {
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(title), st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
				if (b) b->closeBox();
				if (const auto c = weakCtrl.get()) {
					fn(c);
				}
			});
		};

		addNav(u"Кошельки Gram, CryptoBot @send и xRocket (Визуал + Рил) (.wallets)"_q, [=](not_null<Window::SessionController*> c) {
			ShowCryptoWalletsHubBox(c, c->session().data().peerLoaded(targetPeerId));
		});
		addNav(u"Живые курсы TON / USDT / Stars (.p2p)"_q, [](not_null<Window::SessionController*> c) {
			ShowP2PRatesBox(c);
		});
		addNav(u"Оценка стоимости профиля и NFT (.networth)"_q, [=](not_null<Window::SessionController*> c) {
			ShowProfileNetWorthBox(c, c->session().data().peerLoaded(targetPeerId));
		});
		addNav(u"Вишлист подарков и копилка в TON (.wishlist)"_q, [=](not_null<Window::SessionController*> c) {
			ShowGiftWishlistBox(c, c->session().data().peerLoaded(targetPeerId));
		});

		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Проверенные финансовые боты (защита от фейков по ID)"_q));
		for (const auto &b : kOfficialBots) {
			const auto handle = QString::fromUtf8(b.handle);
			const auto label = u"%1 — эталонный ID %2"_q.arg(QString::fromUtf8(b.title)).arg(b.officialId);
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(label), st::infoProfileButton))->setClickedCallback([=] {
				QDesktopServices::openUrl(QUrl(u"https://t.me/%1"_q.arg(handle)));
			});
		}

		box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

// MARK: - Profile Net Worth Estimator (.networth #1588) & Gift Wishlist (.wishlist #1593)

void ShowProfileNetWorthBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer) {
	const auto target = peer
		? not_null<PeerData*>(peer)
		: not_null<PeerData*>(controller->session().user().get());
	const auto weakCtrl = base::make_weak(controller);
	const auto weakSession = base::make_weak(&controller->session());
	const auto targetId = target->id;

	controller->showToast(u"Оцениваю подарки и NFT «%1» через рынок Telegram..."_q.arg(target->shortName()));
	RefreshLiveRatesAsync([=](const LiveRatesSnapshot &rates) {
		const auto session = weakSession.get();
		if (!session) return;
		const auto loadedPeer = session->data().peerLoaded(targetId);
		if (!loadedPeer) return;

		session->api().request(MTPpayments_GetSavedStarGifts(
			MTP_flags(0),
			loadedPeer->input(),
			MTP_int(0),
			MTP_string(QString()),
			MTP_int(100)
		)).done([=](const MTPpayments_SavedStarGifts &result) {
			const auto ctrl = weakCtrl.get();
			if (!ctrl) return;
			const auto peerNow = ctrl->session().data().peerLoaded(targetId);
			if (!peerNow) return;

			const auto &data = result.data();
			ctrl->session().data().processUsers(data.vusers());
			ctrl->session().data().processChats(data.vchats());

			const double tonUsd = (rates.bybitTonUsd > 0.01)
				? rates.bybitTonUsd
				: ((rates.tonUsd > 0.01) ? rates.tonUsd : 3.2);
			const double tonRub = (rates.tonRub > 1.0) ? rates.tonRub : (tonUsd * 96.0);

			auto convertMinorToTon = [=](int64 minorAmount, const QString &currency) -> double {
				if (minorAmount <= 0) return 0.0;
				const auto cur = currency.trimmed().toUpper();
				if (cur == u"TON"_q) {
					return double(minorAmount) / 1e9;
				} else if (cur == u"USD"_q) {
					return (double(minorAmount) / 100.0) / std::max(0.2, tonUsd);
				} else if (cur == u"RUB"_q) {
					return (double(minorAmount) / 100.0) / std::max(10.0, tonRub);
				} else if (cur == u"EUR"_q) {
					return ((double(minorAmount) / 100.0) * 1.08) / std::max(0.2, tonUsd);
				} else if (cur == u"GBP"_q) {
					return ((double(minorAmount) / 100.0) * 1.27) / std::max(0.2, tonUsd);
				} else if (cur == u"XTR"_q) {
					return (double(minorAmount) * 0.015) / std::max(0.2, tonUsd);
				} else if (cur == u"JPY"_q) {
					return (double(minorAmount) / 150.0) / std::max(0.2, tonUsd);
				} else if (cur == u"KRW"_q) {
					return (double(minorAmount) / 1380.0) / std::max(0.2, tonUsd);
				} else if (cur == u"KZT"_q) {
					return ((double(minorAmount) / 100.0) / 490.0) / std::max(0.2, tonUsd);
				} else if (cur == u"UAH"_q) {
					return ((double(minorAmount) / 100.0) / 41.0) / std::max(0.2, tonUsd);
				} else if (cur == u"TRY"_q) {
					return ((double(minorAmount) / 100.0) / 34.0) / std::max(0.2, tonUsd);
				} else if (cur == u"KWD"_q || cur == u"BHD"_q || cur == u"OMR"_q) {
					return ((double(minorAmount) / 1000.0) * 3.0) / std::max(0.2, tonUsd);
				} else if (cur == u"VND"_q || cur == u"CLP"_q || cur == u"ISK"_q || cur == u"HUF"_q) {
					return 0.0; // Unknown zero-decimal FX rate: fall back to USD/catalog estimate
				}
				return 0.0;
			};

			auto fallbackFloorTon = [](const QString &slugRaw, const QString &backdropName, int number) -> double {
				const auto slug = slugRaw.toLower();
				static const std::pair<const char*, double> kFloors[] = {
					{ "plushpepe", 4500.0 },
					{ "heartlocket", 850.0 },
					{ "durovscap", 520.0 },
					{ "preciouspeach", 310.0 },
					{ "astralshard", 145.0 },
					{ "nailbracelet", 130.0 },
					{ "heroichelmet", 180.0 },
					{ "mightyarm", 140.0 },
					{ "lootbag", 105.0 },
					{ "minioscar", 82.0 },
					{ "iongem", 78.0 },
					{ "perfumebottle", 75.0 },
					{ "swisswatch", 52.0 },
					{ "signetring", 45.0 },
					{ "gemsignet", 55.0 },
					{ "vintagecigar", 38.0 },
					{ "kissedfrog", 36.0 },
					{ "genielamp", 35.0 },
					{ "magicpotion", 58.0 },
					{ "scaredcat", 48.0 },
					{ "sharptongue", 32.0 },
					{ "electricskull", 28.0 },
					{ "diamondring", 26.0 },
					{ "eternalrose", 22.0 },
					{ "nekohelmet", 24.0 },
					{ "lowrider", 25.0 },
					{ "artisanbrick", 38.0 },
					{ "westside", 42.0 },
					{ "snoopcigar", 18.0 },
					{ "snoopdogg", 16.0 },
					{ "madpumpkin", 15.0 },
					{ "recordplayer", 14.0 },
					{ "toybear", 22.0 },
					{ "tophat", 13.0 },
					{ "trappedheart", 12.0 },
					{ "voodoodoll", 16.0 },
					{ "crystalball", 11.0 },
					{ "flyingbroom", 12.0 },
					{ "skullflower", 10.0 },
					{ "evileye", 7.5 },
					{ "berrybox", 6.5 },
					{ "spyagaric", 7.0 },
					{ "snowglobe", 6.0 },
					{ "snowmittens", 5.5 },
					{ "tamagadget", 5.5 },
					{ "santahat", 5.0 },
					{ "hexpot", 5.0 },
					{ "lovepotion", 8.5 },
					{ "lovecandle", 9.0 },
					{ "lightsword", 6.5 },
					{ "witchhat", 4.5 },
					{ "jesterhat", 4.0 },
					{ "gingercookie", 3.5 },
					{ "homemadecake", 3.2 },
					{ "partysparkler", 3.2 },
					{ "spicedwine", 3.5 },
					{ "starnotepad", 3.5 },
					{ "jinglebells", 3.5 },
					{ "jellybunny", 4.5 },
					{ "lunarsnake", 2.8 },
					{ "lolpop", 2.5 },
					{ "bdaycandle", 2.2 },
					{ "deskcalendar", 2.2 },
					{ "sakuraflower", 5.5 },
					{ "easteregg", 4.5 },
					{ "bowtie", 4.5 },
					{ "valentinebox", 7.0 },
					{ "lushbouquet", 5.0 },
					{ "holidaydrink", 3.5 },
					{ "swagbag", 4.5 },
					{ "whipcupcake", 3.5 },
					{ "petsnake", 2.8 },
					{ "restlessjar", 3.2 },
				};
				double base = 3.0;
				for (const auto &[prefix, floorVal] : kFloors) {
					if (slug.contains(QLatin1String(prefix))) {
						base = floorVal;
						break;
					}
				}
				const auto bgLow = backdropName.toLower();
				if (bgLow.contains(u"black"_q) || bgLow.contains(u"onyx"_q)) {
					base *= 1.65;
				} else if (bgLow.contains(u"gold"_q) || bgLow.contains(u"cyber"_q)) {
					base *= 1.25;
				}
				if (number == 1) base *= 3.0;
				else if (number > 1 && number <= 10) base *= 1.8;
				else if (number > 10 && number <= 100) base *= 1.25;
				return base;
			};

			struct UniqueEvalItem {
				QString name;
				QString slug;
				QString backdrop;
				int number = 0;
				double ton = 0.0;
				QString source;
				int64 nanoTonResale = 0;
				int64 starsResale = 0;
				bool needsApi = false;
			};
			struct RegularEvalItem {
				int64 stars = 0;
				double ton = 0.0;
			};
			struct NetWorthBatchState {
				std::vector<UniqueEvalItem> uniques;
				std::vector<RegularEvalItem> regulars;
				int totalSavedCount = 0;
				int remaining = 0;
				bool finished = false;
			};

			const auto state = std::make_shared<NetWorthBatchState>();
			state->totalSavedCount = data.vcount().v;

			for (const auto &rawGift : data.vgifts().v) {
				const auto parsed = Api::FromTL(peerNow, rawGift);
				if (!parsed) continue;
				if (const auto &u = parsed->info.unique) {
					UniqueEvalItem item;
					item.name = Data::UniqueGiftName(*u);
					item.slug = u->slug;
					item.backdrop = u->backdrop.name.isEmpty() ? u"Collectible"_q : u->backdrop.name;
					item.number = u->number;
					item.nanoTonResale = u->nanoTonForResale;
					item.starsResale = u->starsForResale;
					if (u->value) {
						double v = convertMinorToTon(u->value->minimumPrice, u->value->currency);
						if (v > 0.0) {
							item.ton = v;
							item.source = u"Floor"_q;
						} else if ((v = convertMinorToTon(u->value->valuePrice, u->value->currency)) > 0.0) {
							item.ton = v;
							item.source = u"Оценка ТГ"_q;
						} else if ((v = convertMinorToTon(u->value->averagePrice, u->value->currency)) > 0.0) {
							item.ton = v;
							item.source = u"Avg"_q;
						}
					}
					if (item.ton <= 0.0 && !item.slug.isEmpty() && state->uniques.size() < 60) {
						item.needsApi = true;
					}
					state->uniques.push_back(std::move(item));
				} else {
					RegularEvalItem reg;
					reg.stars = parsed->info.stars;
					double starTon = (double(reg.stars) * 0.015) / std::max(0.2, tonUsd);
					if (parsed->info.limitedCount > 0 && parsed->info.limitedCount <= 10000) {
						starTon *= 1.8;
					}
					reg.ton = starTon;
					state->regulars.push_back(reg);
				}
			}

			auto renderResult = [=]() {
				if (state->finished) return;
				state->finished = true;
				const auto c = weakCtrl.get();
				if (!c) return;
				const auto p = c->session().data().peerLoaded(targetId);
				if (!p) return;

				double uniqueTon = 0.0;
				double regularTon = 0.0;
				int apiPriced = 0;

				for (auto &it : state->uniques) {
					if (it.ton <= 0.0) {
						if (it.nanoTonResale > 0) {
							it.ton = double(it.nanoTonResale) / 1e9;
							it.source = u"Resale"_q;
						} else if (it.starsResale > 0) {
							it.ton = (double(it.starsResale) * 0.015) / std::max(0.2, tonUsd);
							it.source = u"Resale ★"_q;
						} else {
							it.ton = fallbackFloorTon(it.slug, it.backdrop, it.number);
							it.source = u"Est."_q;
						}
					} else {
						++apiPriced;
					}
					uniqueTon += it.ton;
				}
				for (const auto &reg : state->regulars) {
					regularTon += reg.ton;
				}

				std::sort(state->uniques.begin(), state->uniques.end(), [](const UniqueEvalItem &a, const UniqueEvalItem &b) {
					return a.ton > b.ton;
				});

				QStringList highlights;
				const int maxUniqueShown = std::min<int>(int(state->uniques.size()), 15);
				for (int i = 0; i < maxUniqueShown; ++i) {
					const auto &it = state->uniques[i];
					const double usdVal = it.ton * tonUsd;
					highlights << u"• %1 (%2) — %3 TON ($%4) [%5]"_q
						.arg(it.name, it.backdrop,
							QString::number(it.ton, 'f', it.ton >= 100.0 ? 1 : 2),
							QString::number(usdVal, 'f', usdVal >= 100.0 ? 0 : 1),
							it.source);
				}
				if (int(state->uniques.size()) > maxUniqueShown) {
					highlights << u"… и ещё %1 Unique NFT"_q.arg(int(state->uniques.size()) - maxUniqueShown);
				}
				if (!state->regulars.empty()) {
					highlights << u"• Обычные подарки (%1 шт.) ≈ %2 TON"_q
						.arg(int(state->regulars.size()))
						.arg(QString::number(regularTon, 'f', 2));
				}

				double phoneTon = 0.0;
				double usernameTon = 0.0;
				if (const auto u = p->asUser()) {
					const auto phoneDigits = u->phone().trimmed();
					if (phoneDigits.startsWith(u"888"_q)) {
						phoneTon = (phoneDigits.size() <= 7) ? 950.0 : 310.0;
						highlights << u"• Анонимный номер +%1 ≈ %2 TON [Est.]"_q
							.arg(phoneDigits, QString::number(phoneTon, 'f', 0));
					}
				}
				const auto uname = p->username().trimmed();
				if (!uname.isEmpty()) {
					if (uname.size() <= 4) {
						usernameTon = 520.0;
						highlights << u"• Короткий коллекционный @%1 (4 симв.) ≈ %2 TON [Est.]"_q
							.arg(uname, QString::number(usernameTon, 'f', 0));
					} else if (uname.size() == 5) {
						usernameTon = 45.0;
						highlights << u"• Короткий @%1 (5 симв.) ≈ %2 TON [Est.]"_q
							.arg(uname, QString::number(usernameTon, 'f', 0));
					}
				}

				const double giftsTon = uniqueTon + regularTon;
				const double totalTon = giftsTon + phoneTon + usernameTon;
				const double totalUsd = totalTon * tonUsd;
				const double totalRub = totalTon * tonRub;
				const double netTon = totalTon * 0.95;
				const double netUsd = totalUsd * 0.95;
				const double netRub = totalRub * 0.95;

				const QString userChangeWarn = RecordAndInspectUsernameChange(peerNow);
				const bool streamOn = IsStreamModeEnabled();
				QString summary = u"Оценка портфеля «%1» (.networth)\n\n"_q.arg(streamOn ? MaskSensitiveValue(p->name()) : p->name());
				if (streamOn) {
					summary += u"Stream Mode (#3015) активен — точные суммы TON/₽/$ скрыты.\n"_q;
				} else {
					summary += u"Итого: %1 TON  |  $%2  |  %3 ₽\n"_q
						.arg(QString::number(totalTon, 'f', 2))
						.arg(QString::number(totalUsd, 'f', 2))
						.arg(QString::number(totalRub, 'f', 0));
					summary += u"Чистыми после комиссии -5%: %1 TON  |  $%2  |  %3 ₽\n"_q
						.arg(QString::number(netTon, 'f', 2))
						.arg(QString::number(netUsd, 'f', 2))
						.arg(QString::number(netRub, 'f', 0));
					summary += u"Курс: 1 TON = $%1 (~%2 ₽)\n\n"_q
						.arg(QString::number(tonUsd, 'f', 2))
						.arg(QString::number(tonRub, 'f', 0));
				}
				if (!userChangeWarn.isEmpty()) {
					summary += userChangeWarn + u"\n\n"_q;
				}
				summary += u"Подарков на профиле: %1 (Unique NFT: %2, по данным рынка Telegram: %3; обычных: %4) — %5 TON\n"_q
					.arg(state->totalSavedCount)
					.arg(int(state->uniques.size()))
					.arg(apiPriced)
					.arg(int(state->regulars.size()))
					.arg(QString::number(giftsTon, 'f', 2));
				if (phoneTon > 0.0) {
					summary += u"Номер +888: ~%1 TON\n"_q.arg(QString::number(phoneTon, 'f', 0));
				}
				if (usernameTon > 0.0) {
					summary += u"Юзернейм @%1: ~%2 TON\n"_q.arg(uname, QString::number(usernameTon, 'f', 0));
				}
				if (!highlights.isEmpty()) {
					summary += u"\nАктивы (по убыванию цены):\n"_q + highlights.join('\n');
				}

				QStringList otcLines;
				otcLines << u"Портфель %1 · Итого ~%2 TON (чистыми -5%: %3 TON)"_q
					.arg(p->name(), QString::number(totalTon, 'f', 2), QString::number(netTon, 'f', 2));
				for (int i = 0; i < highlights.size(); ++i) {
					auto clean = highlights[i];
					if (clean.startsWith(u"• "_q)) {
						clean = clean.mid(2);
					}
					otcLines << u"%1. %2"_q.arg(i + 1).arg(clean);
				}
				const QString otcText = otcLines.join('\n');

				c->show(Box([=](not_null<Ui::GenericBox*> box) {
					box->setTitle(rpl::single(u"Net Worth профиля (.networth)"_q));
					box->setWidth(st::boxWideWidth);
					box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(summary), st::boxLabel));
					box->addButton(rpl::single(u"Список OTC (#3053)"_q), [=] {
						if (auto *cb = QGuiApplication::clipboard()) {
							cb->setText(otcText);
						}
						if (const auto ctrlNow = weakCtrl.get()) {
							ctrlNow->showToast(u"OTC-список NFT скопирован"_q);
						}
					});
					if (!uname.isEmpty()) {
						box->addButton(rpl::single(u"Fragment"_q), [=] {
							QDesktopServices::openUrl(QUrl(u"https://fragment.com/username/%1"_q.arg(uname.toLower())));
						});
					}
					box->addButton(rpl::single(u"Скопировать"_q), [=] {
						if (auto *cb = QGuiApplication::clipboard()) {
							cb->setText(summary);
						}
						if (const auto ctrlNow = weakCtrl.get()) {
							ctrlNow->showToast(u"Оценка скопирована в буфер обмена"_q);
						}
						box->closeBox();
					});
					box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
				}));
			};

			for (size_t idx = 0; idx < state->uniques.size(); ++idx) {
				if (state->uniques[idx].needsApi) {
					++state->remaining;
				}
			}

			if (state->remaining == 0) {
				renderResult();
				return;
			}

			// Safety timeout in case Telegram throttles a value request
			base::call_delayed(crl::time(6500), &ctrl->session(), [=] {
				if (!state->finished) {
					renderResult();
				}
			});

			for (size_t idx = 0; idx < state->uniques.size(); ++idx) {
				if (!state->uniques[idx].needsApi) continue;
				const auto slug = state->uniques[idx].slug;
				ctrl->session().api().request(MTPpayments_GetUniqueStarGiftValueInfo(
					MTP_string(slug)
				)).done([=](const MTPpayments_UniqueStarGiftValueInfo &valRes) {
					if (state->finished) {
						return;
					}
					const auto &vd = valRes.data();
					const auto cur = qs(vd.vcurrency());
					const auto floorAmt = vd.vfloor_price().value_or_empty();
					const auto valAmt = vd.vvalue().v;
					const auto avgAmt = vd.vaverage_price().value_or_empty();
					const auto lastAmt = vd.vlast_sale_price().value_or_empty();

					auto &item = state->uniques[idx];
					double ton = 0.0;
					if ((ton = convertMinorToTon(floorAmt, cur)) > 0.0) {
						item.ton = ton;
						item.source = u"Floor"_q;
					} else if ((ton = convertMinorToTon(valAmt, cur)) > 0.0) {
						item.ton = ton;
						item.source = u"Оценка ТГ"_q;
					} else if ((ton = convertMinorToTon(avgAmt, cur)) > 0.0) {
						item.ton = ton;
						item.source = u"Avg"_q;
					} else if ((ton = convertMinorToTon(lastAmt, cur)) > 0.0) {
						item.ton = ton;
						item.source = u"Last"_q;
					}
					if (--state->remaining <= 0) {
						renderResult();
					}
				}).fail([=](const MTP::Error &) {
					if (state->finished) {
						return;
					}
					if (--state->remaining <= 0) {
						renderResult();
					}
				}).send();
			}
		}).fail([=](const MTP::Error &err) {
			if (const auto ctrl = weakCtrl.get()) {
				ctrl->showToast(u"Не удалось загрузить подарки профиля: %1"_q.arg(err.type()));
			}
		}).send();
	});
}

void ShowGiftWishlistBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer) {
	const auto weakCtrl = base::make_weak(controller);
	const auto selfDid = VisualDialogId(controller->session().user());
	const auto targetPeer = peer ? peer : controller->session().user().get();
	const auto targetDid = VisualDialogId(targetPeer);
	const bool isSelf = (targetDid == selfDid);

	RefreshLiveRatesAsync();

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(isSelf
			? u"Мой вишлист подарков (.wishlist)"_q
			: u"Вишлист подарков «%1»"_q.arg(targetPeer->shortName())));
		box->setWidth(st::boxWideWidth);

		const auto &rates = CachedRates();
		const double tonRub = (rates.tonRub > 1.0) ? rates.tonRub : 515.0;

		if (!isSelf) {
			const auto remote = LoadMergedSyncProfilePayload(targetDid);
			const auto pubArr = remote.value(u"giftWishlist"_q).toArray();
			if (pubArr.isEmpty()) {
				box->addRow(object_ptr<Ui::FlatLabel>(
					box,
					rpl::single(u"У этого пользователя нет публичного вишлиста (по умолчанию вишлист MediaTok на 100% локальный и приватный)."_q),
					st::boxLabel));
			} else {
				for (const auto &v : pubArr) {
					const auto item = v.toObject();
					const auto title = item.value(u"title"_q).toString();
					const double targetTon = item.value(u"targetTon"_q).toDouble(0.0);
					const double savedTon = item.value(u"savedTon"_q).toDouble(0.0);
					const int pct = (targetTon > 0.01) ? std::clamp(int(std::round((savedTon / targetTon) * 100.0)), 0, 100) : 100;
					box->addRow(object_ptr<Ui::FlatLabel>(
						box,
						rpl::single(u"• %1 — цель %2 TON (~%3 ₽) · накоплено %4%"_q
							.arg(title)
							.arg(QString::number(targetTon, 'f', 1))
							.arg(QString::number(targetTon * tonRub, 'f', 0))
							.arg(pct)),
						st::boxLabel));
				}
			}
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"Открыть мой вишлист..."_q), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
				if (b) b->closeBox();
				if (const auto c = weakCtrl.get()) {
					ShowGiftWishlistBox(c, c->session().user());
				}
			});
			box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
			return;
		}

		const auto wlObj = LoadJsonObj(WishlistPath());
		const auto items = wlObj.value(u"items"_q).toArray();
		const bool publicShelf = wlObj.value(u"publicShelf"_q).toBool(false);

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(u"По умолчанию список хранится строго локально на вашем ПК. Вы можете задать целевую цену подарка в TON и отслеживать, сколько осталось накопить."_q),
			st::boxDividerLabel));

		double totalGoal = 0.0;
		double totalSaved = 0.0;
		for (int i = 0; i < items.size(); ++i) {
			const auto it = items.at(i).toObject();
			const auto name = it.value(u"title"_q).toString();
			const double goal = std::max(0.0, it.value(u"targetTon"_q).toDouble(0.0));
			const double saved = std::max(0.0, it.value(u"savedTon"_q).toDouble(0.0));
			totalGoal += goal;
			totalSaved += std::min(goal, saved);
			const double left = std::max(0.0, goal - saved);
			const int pct = (goal > 0.01) ? std::clamp(int(std::round((saved / goal) * 100.0)), 0, 100) : 100;
			const auto label = u"%1 — %2 / %3 TON (%4%) · осталось %5 TON (~%6 ₽) [Удалить]"_q
				.arg(name)
				.arg(QString::number(saved, 'f', 1))
				.arg(QString::number(goal, 'f', 1))
				.arg(pct)
				.arg(QString::number(left, 'f', 1))
				.arg(QString::number(left * tonRub, 'f', 0));
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(label), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
				auto cur = LoadJsonObj(WishlistPath());
				auto arr = cur.value(u"items"_q).toArray();
				if (i >= 0 && i < arr.size()) {
					arr.removeAt(i);
					cur.insert(u"items"_q, arr);
					SaveJsonObj(WishlistPath(), cur);
					if (cur.value(u"publicShelf"_q).toBool(false)) {
						QJsonObject delta;
						delta.insert(u"giftWishlist"_q, arr);
						PublishMergedProfileToCloudAsync(selfDid, delta, "MediaTok/WinWishlist-v2");
					}
				}
				if (b) b->closeBox();
				if (const auto c = weakCtrl.get()) {
					ShowGiftWishlistBox(c, c->session().user());
				}
			});
		}

		if (!items.isEmpty()) {
			const double remTotal = std::max(0.0, totalGoal - totalSaved);
			box->addRow(object_ptr<Ui::FlatLabel>(
				box,
				rpl::single(u"Итого накоплено: %1 из %2 TON (осталось %3 TON ≈ %4 ₽)"_q
					.arg(QString::number(totalSaved, 'f', 1))
					.arg(QString::number(totalGoal, 'f', 1))
					.arg(QString::number(remTotal, 'f', 1))
					.arg(QString::number(remTotal * tonRub, 'f', 0))),
				st::boxLabel));
		}

		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Добавить подарок в цель"_q));
		const auto nameField = box->addRow(object_ptr<Ui::InputField>(
			box, st::defaultInputField, rpl::single(u"Название подарка / NFT (напр. Plush Pepe #77)"_q)));
		const auto goalField = box->addRow(object_ptr<Ui::InputField>(
			box, st::defaultInputField, rpl::single(u"Целевая цена в TON (напр. 120)"_q)));
		const auto savedField = box->addRow(object_ptr<Ui::InputField>(
			box, st::defaultInputField, rpl::single(u"Уже отложено в TON (напр. 35)"_q), u"0"_q));
		const auto publicCheck = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Публичная полка вишлиста для друзей MediaTok"_q,
			publicShelf,
			st::defaultBoxCheckbox));

		box->addButton(rpl::single(u"Сохранить / Добавить"_q), [=] {
			auto cur = LoadJsonObj(WishlistPath());
			auto arr = cur.value(u"items"_q).toArray();
			const auto title = nameField->getLastText().trimmed();
			if (!title.isEmpty()) {
				bool okGoal = false;
				bool okSaved = false;
				const double goalRaw = goalField->getLastText().trimmed().replace(',', '.').toDouble(&okGoal);
				const double savedRaw = savedField->getLastText().trimmed().replace(',', '.').toDouble(&okSaved);
				const double goal = (okGoal && std::isfinite(goalRaw)) ? std::clamp(goalRaw, 0.0, 1e9) : 0.0;
				const double saved = (okSaved && std::isfinite(savedRaw)) ? std::clamp(savedRaw, 0.0, 1e9) : 0.0;
				QJsonObject entry;
				entry.insert(u"title"_q, title);
				entry.insert(u"targetTon"_q, goal);
				entry.insert(u"savedTon"_q, saved);
				arr.append(entry);
				cur.insert(u"items"_q, arr);
			}
			const bool isPub = publicCheck->checked();
			cur.insert(u"publicShelf"_q, isPub);
			SaveJsonObj(WishlistPath(), cur);

			QJsonObject delta;
			delta.insert(u"giftWishlist"_q, isPub ? arr : QJsonArray{});
			PublishMergedProfileToCloudAsync(selfDid, delta, "MediaTok/WinWishlist-v2");

			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Вишлист обновлён"_q);
			}
			box->closeBox();
		});
		box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

// MARK: - Wave 26 Userbot & Chat Control

namespace {

[[nodiscard]] MsgId ExtractSentMsgIdFromUpdates(const MTPUpdates &updates, uint64 expectedRandomId) {
	MsgId foundId = 0;
	const auto scanVec = [&](const QVector<MTPUpdate> &vec) {
		for (const auto &u : vec) {
			u.match([&](const MTPDupdateMessageID &d) {
				if (uint64(d.vrandom_id().v) == expectedRandomId) {
					foundId = MsgId(d.vid().v);
				}
			}, [&](const MTPDupdateNewMessage &d) {
				if (!foundId) {
					d.vmessage().match([&](const MTPDmessage &m) {
						foundId = MsgId(m.vid().v);
					}, [](const auto &) {});
				}
			}, [&](const MTPDupdateNewChannelMessage &d) {
				if (!foundId) {
					d.vmessage().match([&](const MTPDmessage &m) {
						foundId = MsgId(m.vid().v);
					}, [](const auto &) {});
				}
			}, [](const auto &) {});
		}
	};
	updates.match([&](const MTPDupdates &d) {
		scanVec(d.vupdates().v);
	}, [&](const MTPDupdatesCombined &d) {
		scanVec(d.vupdates().v);
	}, [&](const MTPDupdateShortSentMessage &d) {
		foundId = MsgId(d.vid().v);
	}, [](const auto &) {});
	return foundId;
}

// #1008 .typewriter <текст> — 8 smooth adaptive steps via MTPmessages_EditMessage
void RunTypewriterMessage(
		not_null<Window::SessionController*> controller,
		const Api::MessageToSend &templateMsg,
		const QString &fullText) {
	const auto clean = fullText.trimmed();
	if (clean.isEmpty()) {
		controller->showToast(u"Использование: .typewriter <текст>"_q);
		return;
	}
	const auto history = templateMsg.action.history;
	const auto peer = history->peer;
	const auto session = &history->session();
	const auto weakSession = base::make_weak(session);
	const auto peerId = peer->id;

	// Build up to 8 UTF-16 safe codepoint-aligned slices
	const auto ucs4 = clean.toUcs4();
	const int totalCp = int(ucs4.size());
	const int totalSteps = std::clamp(totalCp, 1, 8);
	auto frames = std::make_shared<std::vector<QString>>();
	frames->reserve(totalSteps);
	for (int s = 1; s <= totalSteps; ++s) {
		const int take = (s == totalSteps)
			? totalCp
			: std::max(1, (totalCp * s) / totalSteps);
		auto slice = QString::fromUcs4(ucs4.constData(), take);
		if (s < totalSteps) {
			slice += u"▌"_q;
		}
		if (frames->empty() || frames->back() != slice) {
			frames->push_back(slice);
		}
	}
	if (frames->back() != clean) {
		frames->push_back(clean);
	}

	using SendFlag = MTPmessages_SendMessage::Flag;
	auto sendFlags = MTPmessages_SendMessage::Flags(0);
	MTPInputReplyTo replyHeader = MTPInputReplyTo();
	if (templateMsg.action.replyTo.messageId) {
		sendFlags |= SendFlag::f_reply_to;
		replyHeader = MTP_inputReplyToMessage(
			MTP_flags(0),
			MTP_int(templateMsg.action.replyTo.messageId.msg.bare),
			MTPint(),
			MTPInputPeer(),
			MTPstring(),
			MTPVector<MTPMessageEntity>(),
			MTPint(),
			MTPInputPeer(),
			MTPint(),
			MTPbytes());
	}
	if (templateMsg.action.options.silent) {
		sendFlags |= SendFlag::f_silent;
	}

	const uint64 randomId = base::RandomValue<uint64>();
	session->api().request(MTPmessages_SendMessage(
		MTP_flags(sendFlags),
		peer->input(),
		replyHeader,
		MTP_string(frames->front()),
		MTP_long(randomId),
		MTPReplyMarkup(),
		MTPVector<MTPMessageEntity>(),
		MTP_int(0),
		MTP_int(0),
		MTP_inputPeerEmpty(),
		MTPInputQuickReplyShortcut(),
		MTP_long(0),
		MTP_long(0),
		MTPSuggestedPost(),
		MTPInputRichMessage()
	)).done([=](const MTPUpdates &result) {
		const auto sess = weakSession.get();
		if (!sess) return;
		const auto msgId = ExtractSentMsgIdFromUpdates(result, randomId);
		sess->api().applyUpdates(result);
		if (!msgId || frames->size() <= 1) {
			return;
		}
		auto stepFn = std::make_shared<Fn<void(size_t)>>();
		*stepFn = [=](size_t index) {
			const auto sNow = weakSession.get();
			if (!sNow || index >= frames->size()) {
				*stepFn = nullptr;
				return;
			}
			const auto loadedPeer = sNow->data().peerLoaded(peerId);
			if (!loadedPeer) {
				*stepFn = nullptr;
				return;
			}
			using EditFlag = MTPmessages_EditMessage::Flag;
			sNow->api().request(MTPmessages_EditMessage(
				MTP_flags(EditFlag::f_message),
				loadedPeer->input(),
				MTP_int(msgId.bare),
				MTP_string((*frames)[index]),
				MTPInputMedia(),
				MTPReplyMarkup(),
				MTPVector<MTPMessageEntity>(),
				MTP_int(0),
				MTP_int(0),
				MTP_int(0),
				MTPInputRichMessage()
			)).done([=](const MTPUpdates &upd) {
				if (const auto sAfter = weakSession.get()) {
					sAfter->api().applyUpdates(upd);
					if (index + 1 < frames->size()) {
						base::call_delayed(crl::time(520), sAfter, [=] {
							if (*stepFn) (*stepFn)(index + 1);
						});
					} else {
						*stepFn = nullptr;
					}
				}
			}).fail([=](const MTP::Error &) {
				*stepFn = nullptr;
			}).send();
		};
		base::call_delayed(crl::time(520), sess, [=] {
			if (*stepFn) (*stepFn)(1);
		});
	}).send();
}

// #1014 .hidetag @user <текст> — Invisible mention via MessageEntityMentionName on U+2060
void SendHideTagToResolvedUser(
		base::weak_ptr<Main::Session> weakSession,
		base::weak_ptr<Window::SessionController> weakCtrl,
		PeerId chatPeerId,
		FullMsgId replyMsgId,
		bool silent,
		not_null<UserData*> targetUser,
		const QString &visibleText) {
	const auto session = weakSession.get();
	if (!session) return;
	const auto chatPeer = session->data().peerLoaded(chatPeerId);
	if (!chatPeer) return;

	const QString payloadText = QString(QChar(0x2060)) + visibleText;
	QVector<MTPMessageEntity> entities;
	entities.push_back(MTP_inputMessageEntityMentionName(
		MTP_int(0),
		MTP_int(1),
		targetUser->inputUser()));

	using SendFlag = MTPmessages_SendMessage::Flag;
	auto flags = MTPmessages_SendMessage::Flags(SendFlag::f_entities);
	if (silent) {
		flags |= SendFlag::f_silent;
	}
	MTPInputReplyTo replyHeader = MTPInputReplyTo();
	if (replyMsgId) {
		flags |= SendFlag::f_reply_to;
		replyHeader = MTP_inputReplyToMessage(
			MTP_flags(0),
			MTP_int(replyMsgId.msg.bare),
			MTPint(),
			MTPInputPeer(),
			MTPstring(),
			MTPVector<MTPMessageEntity>(),
			MTPint(),
			MTPInputPeer(),
			MTPint(),
			MTPbytes());
	}

	session->api().request(MTPmessages_SendMessage(
		MTP_flags(flags),
		chatPeer->input(),
		replyHeader,
		MTP_string(payloadText),
		MTP_long(base::RandomValue<uint64>()),
		MTPReplyMarkup(),
		MTP_vector<MTPMessageEntity>(entities),
		MTP_int(0),
		MTP_int(0),
		MTP_inputPeerEmpty(),
		MTPInputQuickReplyShortcut(),
		MTP_long(0),
		MTP_long(0),
		MTPSuggestedPost(),
		MTPInputRichMessage()
	)).done([=](const MTPUpdates &result) {
		if (const auto s = weakSession.get()) {
			s->api().applyUpdates(result);
		}
		if (const auto c = weakCtrl.get()) {
			c->showToast(u"Отправлен скрытый пинг (U+2060)"_q);
		}
	}).fail([=](const MTP::Error &err) {
		if (const auto c = weakCtrl.get()) {
			c->showToast(u"Ошибка .hidetag: %1"_q.arg(err.type()));
		}
	}).send();
}

void RunHideTagCommand(
		not_null<Window::SessionController*> controller,
		const Api::MessageToSend &message,
		const QString &rest) {
	const auto history = message.action.history;
	const auto session = &history->session();
	const auto weakSession = base::make_weak(session);
	const auto weakCtrl = base::make_weak(controller);
	const auto chatPeerId = history->peer->id;
	const auto replyFullId = message.action.replyTo.messageId;
	const bool silent = message.action.options.silent;

	const auto trimmed = rest.trimmed();
	if (trimmed.isEmpty()) {
		controller->showToast(u"Использование: .hidetag @username <текст> (или в реплае: .hidetag <текст>)"_q);
		return;
	}

	if (!trimmed.startsWith('@')) {
		if (replyFullId) {
			if (const auto rItem = session->data().message(replyFullId)) {
				if (const auto author = rItem->from()->asUser()) {
					SendHideTagToResolvedUser(weakSession, weakCtrl, chatPeerId, replyFullId, silent, author, trimmed);
					return;
				}
			}
		}
		controller->showToast(u"Укажите @username первым словом: .hidetag @user <текст>"_q);
		return;
	}

	const auto sp = trimmed.indexOf(QRegularExpression(u"\\s"_q));
	const auto rawUser = (sp < 0 ? trimmed : trimmed.left(sp)).mid(1).trimmed();
	const auto bodyText = (sp < 0 ? u"."_q : trimmed.mid(sp).trimmed());
	if (rawUser.isEmpty() || bodyText.isEmpty()) {
		controller->showToast(u"Использование: .hidetag @username <текст>"_q);
		return;
	}

	if (const auto cachedPeer = session->data().peerByUsername(rawUser)) {
		if (const auto u = cachedPeer->asUser()) {
			SendHideTagToResolvedUser(weakSession, weakCtrl, chatPeerId, replyFullId, silent, u, bodyText);
			return;
		}
	}

	session->api().request(MTPcontacts_ResolveUsername(
		MTP_flags(0),
		MTP_string(rawUser),
		MTP_string()
	)).done([=](const MTPcontacts_ResolvedPeer &result) {
		const auto s = weakSession.get();
		if (!s) return;
		const auto &d = result.data();
		s->data().processUsers(d.vusers());
		s->data().processChats(d.vchats());
		const auto resolvedPeer = s->data().peerLoaded(peerFromMTP(d.vpeer()));
		if (resolvedPeer && resolvedPeer->isUser()) {
			SendHideTagToResolvedUser(
				weakSession,
				weakCtrl,
				chatPeerId,
				replyFullId,
				silent,
				resolvedPeer->asUser(),
				bodyText);
		} else if (const auto c = weakCtrl.get()) {
			c->showToast(u"@%1 не является пользователем"_q.arg(rawUser));
		}
	}).fail([=](const MTP::Error &) {
		if (const auto c = weakCtrl.get()) {
			c->showToast(u"Пользователь @%1 не найден"_q.arg(rawUser));
		}
	}).send();
}

// #1015 .purge (from replied message to bottom OR .purge <N>) in batches of 100
void DeleteMsgIdsInBatchesOf100(
		not_null<Main::Session*> session,
		PeerId peerId,
		std::vector<MsgId> ids,
		base::weak_ptr<Window::SessionController> weakCtrl) {
	if (ids.empty()) {
		if (const auto c = weakCtrl.get()) {
			c->showToast(u"Нет сообщений для удаления в выбранном диапазоне"_q);
		}
		return;
	}
	std::sort(ids.begin(), ids.end());
	ids.erase(std::unique(ids.begin(), ids.end()), ids.end());

	const auto sharedIds = std::make_shared<std::vector<MsgId>>(std::move(ids));
	const auto totalCount = int(sharedIds->size());
	const auto weakSession = base::make_weak(session);
	auto batchStep = std::make_shared<Fn<void(size_t)>>();
	*batchStep = [=](size_t offset) {
		const auto s = weakSession.get();
		if (!s || offset >= sharedIds->size()) {
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Пакетная зачистка (.purge) завершена: удалено %1 сообщ."_q.arg(totalCount));
			}
			*batchStep = nullptr;
			return;
		}
		const auto peer = s->data().peerLoaded(peerId);
		if (!peer) {
			*batchStep = nullptr;
			return;
		}
		const size_t take = std::min<size_t>(100, sharedIds->size() - offset);
		QVector<MTPint> chunk;
		chunk.reserve(int(take));
		for (size_t i = 0; i < take; ++i) {
			chunk.push_back(MTP_int((*sharedIds)[offset + i].bare));
		}
		const auto onBatchDone = [=](const MTPmessages_AffectedMessages &res) {
			const auto sAfter = weakSession.get();
			if (!sAfter) {
				*batchStep = nullptr;
				return;
			}
			if (const auto pNow = sAfter->data().peerLoaded(peerId)) {
				sAfter->api().applyAffectedMessages(pNow, res);
				if (pNow->isChannel()) {
					sAfter->data().processMessagesDeleted(peerId, chunk);
				} else {
					sAfter->data().processNonChannelMessagesDeleted(chunk);
				}
			}
			base::call_delayed(crl::time(350), sAfter, [=] {
				if (*batchStep) (*batchStep)(offset + take);
			});
		};
		const auto onBatchFail = [=](const MTP::Error &err) {
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Ошибка удаления пачки .purge: %1"_q.arg(err.type()));
			}
			*batchStep = nullptr;
		};

		if (const auto channel = peer->asChannel()) {
			s->api().request(MTPchannels_DeleteMessages(
				channel->inputChannel(),
				MTP_vector<MTPint>(chunk)
			)).done(onBatchDone).fail(onBatchFail).handleFloodErrors().send();
		} else {
			using Flag = MTPmessages_DeleteMessages::Flag;
			s->api().request(MTPmessages_DeleteMessages(
				MTP_flags(Flag::f_revoke),
				MTP_vector<MTPint>(chunk)
			)).done(onBatchDone).fail(onBatchFail).handleFloodErrors().send();
		}
	};
	(*batchStep)(0);
}

void RunPurgeCommand(
		not_null<Window::SessionController*> controller,
		const Api::MessageToSend &message,
		const QString &rest) {
	const auto history = message.action.history;
	const auto peer = history->peer;
	const auto session = &history->session();
	const auto weakSession = base::make_weak(session);
	const auto weakCtrl = base::make_weak(controller);
	const auto peerId = peer->id;
	const auto replyMsgId = message.action.replyTo.messageId.msg;

	bool hasCount = false;
	const int requestedCount = rest.trimmed().toInt(&hasCount);
	if (!hasCount && (!replyMsgId || !IsServerMsgId(replyMsgId))) {
		controller->showToast(u"Ответьте .purge на сообщение (удалит от него до конца) или укажите .purge <N>"_q);
		return;
	}

	const int maxFetch = hasCount ? std::clamp(requestedCount, 1, 2000) : 1000;
	const MsgId minIdBound = hasCount ? MsgId(0) : replyMsgId;
	controller->showToast(u"Собираю сообщения для пакетного сноса (.purge)..."_q);

	auto collected = std::make_shared<std::vector<MsgId>>();
	if (!hasCount && IsServerMsgId(replyMsgId)) {
		collected->push_back(replyMsgId);
	}
	auto fetchPage = std::make_shared<Fn<void(MsgId)>>();
	*fetchPage = [=](MsgId offsetId) {
		const auto s = weakSession.get();
		if (!s) {
			*fetchPage = nullptr;
			return;
		}
		const auto loadedPeer = s->data().peerLoaded(peerId);
		if (!loadedPeer) {
			*fetchPage = nullptr;
			return;
		}
		const int need = std::min(100, maxFetch - int(collected->size()));
		if (need <= 0) {
			*fetchPage = nullptr;
			DeleteMsgIdsInBatchesOf100(s, peerId, *collected, weakCtrl);
			return;
		}
		s->api().request(MTPmessages_GetHistory(
			loadedPeer->input(),
			MTP_int(offsetId.bare),
			MTP_int(0),
			MTP_int(0),
			MTP_int(100),
			MTP_int(0),
			MTP_int(minIdBound ? (minIdBound.bare - 1) : 0),
			MTP_long(0)
		)).done([=](const MTPmessages_Messages &res) {
			const auto sNow = weakSession.get();
			if (!sNow) {
				*fetchPage = nullptr;
				return;
			}
			const auto extractVec = [&](const QVector<MTPMessage> &msgs) {
				MsgId oldest = 0;
				int added = 0;
				for (const auto &m : msgs) {
					const auto id = MsgId(m.match(
						[](const MTPDmessage &d) { return d.vid().v; },
						[](const MTPDmessageService &d) { return d.vid().v; },
						[](const MTPDmessageEmpty &d) { return d.vid().v; }));
					if (!IsServerMsgId(id)) continue;
					oldest = oldest ? std::min(oldest, id) : id;
					if (minIdBound && id < minIdBound) continue;
					if (int(collected->size()) < maxFetch) {
						collected->push_back(id);
						++added;
					}
				}
				if (added > 0 && oldest > minIdBound && int(collected->size()) < maxFetch && msgs.size() >= 90) {
					base::call_delayed(crl::time(200), sNow, [=] {
						if (*fetchPage) (*fetchPage)(oldest);
					});
				} else {
					*fetchPage = nullptr;
					DeleteMsgIdsInBatchesOf100(sNow, peerId, *collected, weakCtrl);
				}
			};
			res.match([&](const MTPDmessages_messages &d) {
				extractVec(d.vmessages().v);
			}, [&](const MTPDmessages_messagesSlice &d) {
				extractVec(d.vmessages().v);
			}, [&](const MTPDmessages_channelMessages &d) {
				extractVec(d.vmessages().v);
			}, [&](const MTPDmessages_messagesNotModified &) {
				*fetchPage = nullptr;
				DeleteMsgIdsInBatchesOf100(sNow, peerId, *collected, weakCtrl);
			});
		}).fail([=](const MTP::Error &err) {
			*fetchPage = nullptr;
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Ошибка чтения истории .purge: %1"_q.arg(err.type()));
			}
		}).send();
	};
	(*fetchPage)(MsgId(0));
}

// #1017 .editlast <текст> & .e <текст> — Instant edit of own latest message
void RunEditLastOwnMessage(
		not_null<Window::SessionController*> controller,
		not_null<History*> history,
		const QString &newText) {
	const auto trimmed = newText.trimmed();
	if (trimmed.isEmpty()) {
		controller->showToast(u"Использование: .e <новый текст> (или .editlast <текст>)"_q);
		return;
	}
	HistoryItem *foundLocal = nullptr;
	for (auto bIt = history->blocks.rbegin(); bIt != history->blocks.rend() && !foundLocal; ++bIt) {
		const auto &msgs = (*bIt)->messages;
		for (auto mIt = msgs.rbegin(); mIt != msgs.rend(); ++mIt) {
			const auto item = (*mIt)->data();
			if (item->out() && item->isRegular() && IsServerMsgId(item->id) && !item->isService()) {
				foundLocal = item;
				break;
			}
		}
	}
	const auto weakCtrl = base::make_weak(controller);
	if (foundLocal) {
		Api::EditTextMessage(
			foundLocal,
			TextWithEntities{ trimmed },
			Data::WebPageDraft{},
			Api::SendOptions{},
			[=](mtpRequestId) {
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Последнее сообщение отредактировано"_q);
				}
			},
			[=](const QString &err, mtpRequestId) {
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Не удалось изменить: %1"_q.arg(err));
				}
			},
			false);
		return;
	}

	// Fallback: fetch latest own message from server via MTPmessages_Search
	const auto session = &history->session();
	const auto weakSession = base::make_weak(session);
	const auto peerId = history->peer->id;
	using SFlag = MTPmessages_Search::Flag;
	session->api().request(MTPmessages_Search(
		MTP_flags(SFlag::f_from_id),
		history->peer->input(),
		MTP_string(),
		MTP_inputPeerSelf(),
		MTPInputPeer(),
		MTPVector<MTPReaction>(),
		MTP_int(0),
		MTP_inputMessagesFilterEmpty(),
		MTP_int(0),
		MTP_int(0),
		MTP_int(0),
		MTP_int(0),
		MTP_int(5),
		MTP_int(0),
		MTP_int(0),
		MTP_long(0)
	)).done([=](const MTPmessages_Messages &res) {
		const auto s = weakSession.get();
		if (!s) return;
		const auto peerNow = s->data().peerLoaded(peerId);
		if (!peerNow) return;
		MsgId targetId = 0;
		const auto pickFirst = [&](const QVector<MTPMessage> &vec) {
			for (const auto &m : vec) {
				m.match([&](const MTPDmessage &d) {
					if (!targetId && d.vid().v > 0) targetId = MsgId(d.vid().v);
				}, [](const auto &) {});
			}
		};
		res.match(
			[&](const MTPDmessages_messages &d) { pickFirst(d.vmessages().v); },
			[&](const MTPDmessages_messagesSlice &d) { pickFirst(d.vmessages().v); },
			[&](const MTPDmessages_channelMessages &d) { pickFirst(d.vmessages().v); },
			[](const auto &) {});
		if (!targetId) {
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Ваши недавние сообщения в этом чате не найдены"_q);
			}
			return;
		}
		using EditFlag = MTPmessages_EditMessage::Flag;
		s->api().request(MTPmessages_EditMessage(
			MTP_flags(EditFlag::f_message),
			peerNow->input(),
			MTP_int(targetId.bare),
			MTP_string(trimmed),
			MTPInputMedia(),
			MTPReplyMarkup(),
			MTPVector<MTPMessageEntity>(),
			MTP_int(0),
			MTP_int(0),
			MTP_int(0),
			MTPInputRichMessage()
		)).done([=](const MTPUpdates &upd) {
			if (const auto sAfter = weakSession.get()) {
				sAfter->api().applyUpdates(upd);
			}
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Последнее сообщение отредактировано"_q);
			}
		}).fail([=](const MTP::Error &e) {
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Не удалось изменить: %1"_q.arg(e.type()));
			}
		}).send();
	}).send();
}

// #1010 LiveMirror incoming processor (donor channel -> target channel, bypasses noforwards)
void ProcessLiveMirrorIncoming(not_null<HistoryItem*> item) {
	const auto nowSec = QDateTime::currentSecsSinceEpoch();
	if (std::abs(nowSec - qint64(item->date())) > 180) {
		return;
	}
	const auto donorPeer = item->history()->peer;
	const auto donorDid = VisualDialogId(donorPeer);
	const auto cfg = LoadWave26Config();
	const auto rules = cfg.value(u"liveMirrors"_q).toObject();
	const auto ruleObj = rules.value(QString::number(donorDid)).toObject();
	if (ruleObj.isEmpty() || !ruleObj.value(u"enabled"_q).toBool(true)) {
		return;
	}
	const auto targetRawPeerVal = uint64(ruleObj.value(u"targetPeerRaw"_q).toInteger(0));
	if (!targetRawPeerVal) {
		return;
	}
	static std::set<std::pair<int64, int64>> mirroredDedupe;
	if (!mirroredDedupe.insert({ donorDid, item->id.bare }).second) {
		return;
	}
	if (mirroredDedupe.size() > 2000) {
		mirroredDedupe.clear();
	}

	auto text = item->originalText().text;
	const auto stopWords = ruleObj.value(u"stopWords"_q).toString().split(',', Qt::SkipEmptyParts);
	for (const auto &sw : stopWords) {
		const auto w = sw.trimmed();
		if (!w.isEmpty() && text.contains(w, Qt::CaseInsensitive)) {
			return;
		}
	}

	const auto fromTag = ruleObj.value(u"replaceFrom"_q).toString().trimmed();
	const auto toTag = ruleObj.value(u"replaceTo"_q).toString().trimmed();
	if (!fromTag.isEmpty()) {
		text.replace(fromTag, toTag, Qt::CaseInsensitive);
	} else if (!toTag.isEmpty()) {
		static const QRegularExpression kAnyMentionRe(u"@[A-Za-z0-9_]{4,32}"_q);
		text.replace(kAnyMentionRe, toTag);
	}

	auto &session = donorPeer->session();
	const auto targetPeer = session.data().peerLoaded(PeerId(targetRawPeerVal));
	if (!targetPeer) {
		return;
	}
	const auto targetHistory = targetPeer->owner().history(targetPeer);

	if (const auto media = item->media()) {
		if (const auto photo = media->photo()) {
			const auto view = photo->createMediaView();
			photo->load(item->fullId());
			const auto weakSession = base::make_weak(&session);
			const auto targetPeerId = targetPeer->id;
			auto waitTries = std::make_shared<int>(0);
			auto pollFn = std::make_shared<Fn<void()>>();
			*pollFn = [=] {
				const auto s = weakSession.get();
				if (!s) {
					*pollFn = nullptr;
					return;
				}
				if (const auto img = view->image(Data::PhotoSize::Large)) {
					const auto qimg = img->original();
					*pollFn = nullptr;
					if (const auto dest = s->data().peerLoaded(targetPeerId)) {
						SendQImageToHistory(s, dest->owner().history(dest), qimg, text);
					}
					return;
				}
				if (++(*waitTries) < 25) {
					base::call_delayed(crl::time(500), s, [=] {
						if (*pollFn) (*pollFn)();
					});
				} else {
					*pollFn = nullptr;
					if (!text.trimmed().isEmpty()) {
						if (const auto dest = s->data().peerLoaded(targetPeerId)) {
							SendTextToHistory(dest->owner().history(dest), text);
						}
					}
				}
			};
			(*pollFn)();
			return;
		}
		if (const auto doc = media->document()) {
			const auto docView = doc->createMediaView();
			doc->save(item->fullId(), QString());
			const auto weakSession = base::make_weak(&session);
			const auto targetPeerId = targetPeer->id;
			const auto ext = doc->isVideoFile() ? u"mp4"_q : u"bin"_q;
			auto waitTries = std::make_shared<int>(0);
			auto pollDoc = std::make_shared<Fn<void()>>();
			*pollDoc = [=] {
				const auto s = weakSession.get();
				if (!s) {
					*pollDoc = nullptr;
					return;
				}
				auto bytes = docView->bytes();
				auto localPath = doc->filepath(true);
				if (!bytes.isEmpty() || !localPath.isEmpty()) {
					*pollDoc = nullptr;
					QString sendPath = localPath;
					bool tempCreated = false;
					if (sendPath.isEmpty()) {
						const auto dir = cWorkingDir() + u"tdata/MediaTok_Temp"_q;
						QDir().mkpath(dir);
						sendPath = dir + u"/mirror_%1.%2"_q.arg(QDateTime::currentMSecsSinceEpoch()).arg(ext);
						QFile out(sendPath);
						if (out.open(QIODevice::WriteOnly)) {
							out.write(bytes);
							out.close();
							tempCreated = true;
						}
					}
					if (const auto dest = s->data().peerLoaded(targetPeerId); dest && !sendPath.isEmpty()) {
						auto list = Storage::PrepareMediaList(
							QStringList{ sendPath },
							st::sendMediaPreviewSize,
							s->user()->isPremium());
						if (list.error == Ui::PreparedList::Error::None && !list.files.empty()) {
							if (!text.trimmed().isEmpty()) {
								list.files.front().caption.text = text.trimmed();
							}
							auto action = Api::SendAction(dest->owner().history(dest));
							action.clearDraft = false;
							action.generateLocal = true;
							s->api().sendFiles(std::move(list), SendMediaType::File, nullptr, action);
						}
					}
					if (tempCreated) {
						QTimer::singleShot(45000, &Wave26Net(), [sendPath] { QFile::remove(sendPath); });
					}
					return;
				}
				if (++(*waitTries) < 30) {
					base::call_delayed(crl::time(600), s, [=] {
						if (*pollDoc) (*pollDoc)();
					});
				} else {
					*pollDoc = nullptr;
				}
			};
			(*pollDoc)();
			return;
		}
	}

	if (!text.trimmed().isEmpty()) {
		SendTextToHistory(targetHistory, text);
	}
}

// #1006 + #1007 Giveaway Autopilot
void ProcessGiveawayIncoming(not_null<HistoryItem*> item) {
	const auto media = item->media();
	const auto gStart = media ? media->giveawayStart() : nullptr;
	if (!gStart || gStart->untilDate <= base::unixtime::now()) {
		return;
	}
	const auto cfg = LoadWave26Config();
	if (!cfg.value(u"giveawayAutoJoin"_q).toBool(false)) {
		return;
	}
	auto &session = item->history()->session();
	const auto weakSession = base::make_weak(&session);
	int idx = 0;
	for (const auto &ch : gStart->channels) {
		if (ch->amIn()) {
			continue;
		}
		const auto chPeerId = ch->id;
		const auto untilSec = qint64(gStart->untilDate);
		const int delayMs = (28 + (idx * 34) + int(base::RandomValue<uint32>() % 18)) * 1000;
		++idx;
		base::call_delayed(crl::time(delayMs), &session, [=] {
			const auto s = weakSession.get();
			if (!s) return;
			const auto loaded = s->data().peerLoaded(chPeerId);
			const auto channel = loaded ? loaded->asChannel() : nullptr;
			if (!channel || channel->amIn()) return;

			s->api().joinChannel(channel);
			auto wCfg = LoadWave26Config();
			auto joined = wCfg.value(u"giveawayJoinedChannels"_q).toObject();
			QJsonObject rec;
			rec.insert(u"peerRaw"_q, qint64(chPeerId.value));
			rec.insert(u"title"_q, channel->name());
			rec.insert(u"leaveAfter"_q, untilSec + 3600);
			joined.insert(QString::number(chPeerId.value), rec);
			wCfg.insert(u"giveawayJoinedChannels"_q, joined);
			SaveWave26Config(wCfg);
		});
	}

	// #1007 Cleanup expired giveaway channels (+1h after untilDate, never touching pre-existing channels)
	if (cfg.value(u"giveawayAutoClean"_q).toBool(true)) {
		const auto now = QDateTime::currentSecsSinceEpoch();
		auto wCfg = LoadWave26Config();
		auto joined = wCfg.value(u"giveawayJoinedChannels"_q).toObject();
		bool mutated = false;
		for (auto it = joined.begin(); it != joined.end(); ) {
			const auto rec = it.value().toObject();
			const auto leaveAfter = qint64(rec.value(u"leaveAfter"_q).toInteger(0));
			const auto rawVal = uint64(rec.value(u"peerRaw"_q).toInteger(0));
			if (leaveAfter > 0 && now > leaveAfter && rawVal != 0) {
				if (const auto p = session.data().peerLoaded(PeerId(rawVal))) {
					if (const auto c = p->asChannel(); c && c->amIn()) {
						session.api().leaveChannel(c);
					}
				}
				it = joined.erase(it);
				mutated = true;
			} else {
				++it;
			}
		}
		if (mutated) {
			wCfg.insert(u"giveawayJoinedChannels"_q, joined);
			SaveWave26Config(wCfg);
		}
	}
}

// #1039 Phantom Typing Tracker state
struct ActiveTypingSession {
	qint64 firstStartedMs = 0;
	qint64 lastPacketMs = 0;
	QString userName;
	QString chatName;
	QString actionLabel;
	uint64 generation = 0;
};

std::map<std::pair<int64, int64>, ActiveTypingSession> &ActiveTypings() {
	static std::map<std::pair<int64, int64>, ActiveTypingSession> m;
	return m;
}

void ClearPhantomTypingForSender(int64 chatDialogId, int64 senderDialogId) {
	ActiveTypings().erase({ chatDialogId, senderDialogId });
}

// #1749 Emergency Session Lockdown helper (with Trusted Whitelist, 10-min Pause & 24h warning)
void SweepFreshForeignSessions(
		not_null<Main::Session*> session,
		qint64 maxAgeSeconds,
		base::weak_ptr<Window::SessionController> weakCtrl) {
	EnsureFastCache();
	const auto nowUnix = QDateTime::currentSecsSinceEpoch();
	if (FastCache().lockdownPausedUntilUnix > nowUnix) {
		const auto minsLeft = std::max<qint64>(1, (FastCache().lockdownPausedUntilUnix - nowUnix + 59) / 60);
		if (const auto c = weakCtrl.get()) {
			c->showToast(u"Session Lockdown на паузе ещё %1 мин (вход с другого устройства разрешён)"_q.arg(minsLeft));
		}
		return;
	}
	const auto whitelist = FastCache().lockdownWhitelistTerms;
	const auto weakSession = base::make_weak(session);
	session->api().request(MTPaccount_GetAuthorizations(
	)).done([=](const MTPaccount_Authorizations &res) {
		const auto s = weakSession.get();
		if (!s) return;
		const auto now = base::unixtime::now();
		// Telegram forbids resetting other sessions while current session is < 24h old
		for (const auto &auth : res.data().vauthorizations().v) {
			const auto &d = auth.data();
			if (d.is_current()) {
				const auto created = d.vdate_created().v;
				if (created > 0 && (now - created) < 86400) {
					const auto remSec = std::max<int64>(60, 86400 - (now - created));
					const auto remH = remSec / 3600;
					const auto remM = (remSec % 3600) / 60;
					if (const auto c = weakCtrl.get()) {
						c->showToast(u"Ограничение Telegram (24ч): текущей сессии меньше суток (осталось %1ч %2м) — сброс сторонних сессий пока недоступен"_q
							.arg(remH)
							.arg(remM));
					}
					return;
				}
				break;
			}
		}
		struct ResetStats {
			int pending = 0;
			int succeeded = 0;
			int skippedTrusted = 0;
			bool freshForbidden = false;
		};
		std::vector<int64> targetHashes;
		int skippedTrusted = 0;
		for (const auto &auth : res.data().vauthorizations().v) {
			const auto &d = auth.data();
			if (d.is_current()) continue;
			const auto hay = (qs(d.vdevice_model()) + u" "_q + qs(d.vapp_name()) + u" "_q + qs(d.vip()) + u" "_q + qs(d.vcountry())).toLower();
			bool trusted = false;
			for (const auto &w : whitelist) {
				if (!w.isEmpty() && hay.contains(w)) {
					trusted = true;
					break;
				}
			}
			if (trusted) {
				++skippedTrusted;
				continue;
			}
			const auto age = now - d.vdate_created().v;
			if (d.is_password_pending() || age <= maxAgeSeconds) {
				const auto hash = d.vhash().v;
				if (hash != 0) {
					targetHashes.push_back(hash);
				}
			}
		}
		if (targetHashes.empty()) {
			if (const auto c = weakCtrl.get()) {
				if (skippedTrusted > 0) {
					c->showToast(u"Session Lockdown: все %1 сессий в белом списке"_q.arg(skippedTrusted));
				} else {
					c->showToast(u"Session Lockdown: свежих подозрительных сессий не обнаружено"_q);
				}
			}
			return;
		}
		const auto stats = std::make_shared<ResetStats>();
		stats->pending = int(targetHashes.size());
		stats->skippedTrusted = skippedTrusted;
		auto maybeFinish = [=] {
			if (--stats->pending > 0) return;
			if (const auto c = weakCtrl.get()) {
				if (stats->freshForbidden) {
					c->showToast(u"Telegram запрещает сброс чужих сессий (<24ч). Сброшено: %1"_q.arg(stats->succeeded));
				} else if (stats->succeeded > 0) {
					c->showToast(u"Session Lockdown: сброшено %1 чужих сессий (в белом списке: %2)"_q
						.arg(stats->succeeded)
						.arg(stats->skippedTrusted));
				} else {
					c->showToast(u"Session Lockdown: не удалось сбросить сторонние сессии"_q);
				}
			}
		};
		for (const auto hash : targetHashes) {
			s->api().request(MTPaccount_ResetAuthorization(MTP_long(hash))).done([=] {
				++stats->succeeded;
				maybeFinish();
			}).fail([=](const MTP::Error &err) {
				if (err.type().contains(u"FRESH_RESET_AUTHORISATION_FORBIDDEN"_q)) {
					stats->freshForbidden = true;
				}
				maybeFinish();
			}).send();
		}
	}).send();
}

} // namespace

void OnWave26OutboxRead(
		not_null<History*> history,
		MsgId previousReadTill,
		MsgId newReadTill) {
	if (previousReadTill <= 0 || newReadTill <= previousReadTill) {
		return;
	}
	const auto peer = history->peer;
	if (!IsReadPushPeer(peer)) {
		return;
	}
	static std::unordered_map<int64, qint64> lastToastSec;
	const auto did = VisualDialogId(peer);
	const auto now = QDateTime::currentSecsSinceEpoch();
	if (now - lastToastSec[did] < 5) {
		return;
	}
	lastToastSec[did] = now;

	const auto alertText = u"«%1» только что прочитал(а) ваше сообщение (%2)"_q
		.arg(peer->name(), QDateTime::currentDateTime().toString(u"HH:mm:ss"_q));
	if (const auto window = Core::App().activePrimaryWindow()) {
		if (const auto ctrl = window->sessionController()) {
			ctrl->showToast(alertText);
		}
	}
}

void OnWave26UserTyping(
		not_null<History*> history,
		not_null<UserData*> user,
		const MTPSendMessageAction &action) {
	if (user->isSelf() || user->isBot()) {
		return;
	}
	const auto chatDid = VisualDialogId(history->peer);
	const auto userDid = VisualDialogId(user);
	const auto key = std::make_pair(chatDid, userDid);

	bool isCancel = false;
	QString kind = u"печатал(а)"_q;
	action.match(
		[&](const MTPDsendMessageCancelAction &) { isCancel = true; },
		[&](const MTPDsendMessageRecordAudioAction &) { kind = u"записывал(а) ГС"_q; },
		[&](const MTPDsendMessageUploadAudioAction &) { kind = u"загружал(а) ГС"_q; },
		[&](const MTPDsendMessageRecordRoundAction &) { kind = u"записывал(а) кружок"_q; },
		[&](const MTPDsendMessageUploadPhotoAction &) { kind = u"прикреплял(а) фото"_q; },
		[&](const MTPDsendMessageUploadVideoAction &) { kind = u"прикреплял(а) видео"_q; },
		[&](const auto &) {});
	if (isCancel) {
		return;
	}

	const auto nowMs = QDateTime::currentMSecsSinceEpoch();
	auto &map = ActiveTypings();
	auto &slot = map[key];
	if (slot.firstStartedMs == 0 || (nowMs - slot.lastPacketMs) > 20000) {
		slot.firstStartedMs = nowMs;
	}
	slot.lastPacketMs = nowMs;
	slot.userName = user->name();
	slot.chatName = history->peer->name();
	slot.actionLabel = kind;
	const uint64 gen = ++slot.generation;

	const auto weakSession = base::make_weak(&history->session());
	base::call_delayed(crl::time(12500), &history->session(), [=] {
		if (!weakSession.get()) return;
		auto &m = ActiveTypings();
		const auto it = m.find(key);
		if (it == m.end() || it->second.generation != gen) {
			return;
		}
		const auto cur = it->second;
		m.erase(it);
		const int durSec = std::max(4, int((cur.lastPacketMs - cur.firstStartedMs + 4500) / 1000));
		const auto whenStr = QDateTime::fromMSecsSinceEpoch(cur.firstStartedMs).toString(u"dd.MM HH:mm:ss"_q);

		auto logRoot = LoadJsonObj(PhantomLogPath());
		auto arr = logRoot.value(u"entries"_q).toArray();
		QJsonObject rec;
		rec.insert(u"chatId"_q, qint64(chatDid));
		rec.insert(u"userId"_q, qint64(userDid));
		rec.insert(u"text"_q, u"[%1] %2 (%3): %4 %5 сек — ничего не отправлено"_q
			.arg(whenStr, cur.userName, cur.chatName, cur.actionLabel).arg(durSec));
		arr.prepend(rec);
		while (arr.size() > 250) {
			arr.removeLast();
		}
		logRoot.insert(u"entries"_q, arr);
		SaveJsonObj(PhantomLogPath(), logRoot);
	});
}

void WarnIfInviteRequestNeeded(
		not_null<Window::SessionController*> controller,
		const MTPDchatInvite &data) {
	EnsureFastCache();
	if (!FastCache().warnInviteRequest || !data.is_request_needed()) {
		return;
	}
	controller->showToast(
		u"Внимание (#1776): закрытая инвайт-ссылка с заявкой (request_needed). Подача заявки даёт ботам админов право писать вам в ЛС!"_q,
		6000);
}

void ShowLiveMirrorBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer) {
	const auto weakCtrl = base::make_weak(controller);
	const auto curPeer = peer ? peer : controller->session().user().get();
	const auto curDid = VisualDialogId(curPeer);
	const auto curRawPeer = uint64(curPeer->id.value);
	const auto curTitle = curPeer->name();

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Авто-зеркалирование каналов (.livemirror)"_q));
		box->setWidth(st::boxWideWidth);

		const auto cfg = LoadWave26Config();
		const auto savedTargetRaw = uint64(cfg.value(u"liveMirrorSelectedTargetRaw"_q).toInteger(0));
		const auto savedTargetTitle = cfg.value(u"liveMirrorSelectedTargetTitle"_q).toString();
		const auto rules = cfg.value(u"liveMirrors"_q).toObject();
		const auto curRule = rules.value(QString::number(curDid)).toObject();

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(u"Копирует новые посты из канала-донора в ваш целевой канал (включая обход запрета пересылки noforwards через переотправку фото/видео), заменяет чужие @теги и отсеивает рекламу по стоп-словам.\n\nТекущий чат: «%1»\nВыбранный целевой канал: %2"_q
				.arg(curTitle, savedTargetTitle.isEmpty() ? u"не выбран"_q : savedTargetTitle)),
			st::boxLabel));

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"1. Сделать текущий чат «%1» ЦЕЛЕВЫМ каналом"_q.arg(curPeer->shortName())),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			auto next = LoadWave26Config();
			next.insert(u"liveMirrorSelectedTargetRaw"_q, qint64(curRawPeer));
			next.insert(u"liveMirrorSelectedTargetTitle"_q, curTitle);
			SaveWave26Config(next);
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Целевой канал сохранён: «%1». Теперь откройте канал-донор и нажмите .livemirror"_q.arg(curTitle));
			}
		});

		const auto fromField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Какой @тег заменять (пусто = заменять все @юзернеймы)"_q),
			curRule.value(u"replaceFrom"_q).toString()));
		const auto toField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Ваш @тег для подстановки (напр. @my_channel)"_q),
			curRule.value(u"replaceTo"_q).toString()));
		const auto stopField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Стоп-слова через запятую (реклама,erid,ставк,казино)"_q),
			curRule.isEmpty()
				? u"erid,реклама,ставк,казино,1win"_q
				: curRule.value(u"stopWords"_q).toString()));

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"2. Включить зеркалирование ИЗ «%1» в целевой канал"_q.arg(curPeer->shortName())),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			const auto c = weakCtrl.get();
			if (!c) return;
			auto next = LoadWave26Config();
			const auto tgtRaw = uint64(next.value(u"liveMirrorSelectedTargetRaw"_q).toInteger(0));
			if (!tgtRaw || tgtRaw == curRawPeer) {
				c->showToast(u"Сначала выберите ДРУГОЙ чат как целевой канал (кнопка 1)"_q);
				return;
			}
			auto allRules = next.value(u"liveMirrors"_q).toObject();
			QJsonObject r;
			r.insert(u"enabled"_q, true);
			r.insert(u"donorTitle"_q, curTitle);
			r.insert(u"targetPeerRaw"_q, qint64(tgtRaw));
			r.insert(u"targetTitle"_q, next.value(u"liveMirrorSelectedTargetTitle"_q).toString());
			r.insert(u"replaceFrom"_q, fromField->getLastText().trimmed());
			r.insert(u"replaceTo"_q, toField->getLastText().trimmed());
			r.insert(u"stopWords"_q, stopField->getLastText().trimmed());
			allRules.insert(QString::number(curDid), r);
			next.insert(u"liveMirrors"_q, allRules);
			SaveWave26Config(next);
			if (b) b->closeBox();
			c->showToast(u"LiveMirror ВКЛ: «%1» -> «%2»"_q.arg(curTitle, r.value(u"targetTitle"_q).toString()));
		});

		if (!curRule.isEmpty()) {
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box,
				rpl::single(u"Отключить зеркалирование для этого донора"_q),
				st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
				auto next = LoadWave26Config();
				auto allRules = next.value(u"liveMirrors"_q).toObject();
				allRules.remove(QString::number(curDid));
				next.insert(u"liveMirrors"_q, allRules);
				SaveWave26Config(next);
				if (b) b->closeBox();
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"LiveMirror отключён для «%1»"_q.arg(curTitle));
				}
			});
		}

		box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

void ShowCleanDeletedAccountsBox(not_null<Window::SessionController*> controller) {
	const auto weakCtrl = base::make_weak(controller);
	auto &session = controller->session();

	struct DeletedCandidate {
		PeerId peerId;
		bool isContact = false;
		QString label;
	};
	auto candidates = std::make_shared<std::vector<DeletedCandidate>>();
	std::unordered_set<uint64> seen;

	const auto scanList = [&](not_null<Dialogs::IndexedList*> list) {
		for (const auto &row : list->all()) {
			if (const auto h = row->history()) {
				if (const auto u = h->peer->asUser(); u && u->isInaccessible()) {
					if (seen.insert(u->id.value).second) {
						candidates->push_back({
							u->id,
							u->isContact(),
							u"Deleted Account (ID %1)%2"_q
								.arg(VisualDialogId(u))
								.arg(u->isContact() ? u" · в контактах"_q : QString()),
						});
					}
				}
			}
		}
	};
	scanList(session.data().chatsList()->indexed());
	if (const auto archive = session.data().folderLoaded(Data::Folder::kId)) {
		scanList(archive->chatsList()->indexed());
	}

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Удалённые аккаунты (.cleanaccs)"_q));
		box->setWidth(st::boxWideWidth);

		if (candidates->empty()) {
			box->addRow(object_ptr<Ui::FlatLabel>(
				box,
				rpl::single(u"В ваших диалогах и архиве не найдено удалённых аккаунтов («Deleted Account»). Всё чисто!"_q),
				st::boxLabel));
			box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
			return;
		}

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(u"Найдено удалённых аккаунтов: %1. Снимите галочки с памятных переписок, которые нужно сохранить:"_q
				.arg(candidates->size())),
			st::boxLabel));

		auto checks = std::make_shared<std::vector<QPointer<Ui::Checkbox>>>();
		const int maxShown = std::min<int>(int(candidates->size()), 50);
		for (int i = 0; i < maxShown; ++i) {
			const auto &cand = (*candidates)[i];
			auto cb = box->addRow(object_ptr<Ui::Checkbox>(
				box,
				cand.label,
				true,
				st::defaultBoxCheckbox));
			checks->push_back(QPointer<Ui::Checkbox>(cb));
		}

		box->addButton(rpl::single(u"Очистить выбранные"_q), [=] {
			const auto c = weakCtrl.get();
			if (!c) return;
			auto &sess = c->session();
			QVector<MTPInputUser> contactsToRemove;
			int wipedCount = 0;
			for (size_t i = 0; i < checks->size(); ++i) {
				const auto cb = (*checks)[i];
				if (!cb || !cb->checked()) continue;
				const auto &cand = (*candidates)[i];
				if (const auto p = sess.data().peerLoaded(cand.peerId)) {
					if (const auto u = p->asUser(); u && cand.isContact) {
						contactsToRemove.push_back(u->inputUser());
					}
					const auto h = p->owner().history(p);
					p->owner().histories().deleteAllMessages(h, 0, true, false);
					++wipedCount;
				}
			}
			if (!contactsToRemove.isEmpty()) {
				sess.api().request(MTPcontacts_DeleteContacts(
					MTP_vector<MTPInputUser>(contactsToRemove)
				)).send();
			}
			c->showToast(u"Удалено %1 диалогов с удалёнными аккаунтами"_q.arg(wipedCount));
			box->closeBox();
		});
		box->addLeftButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void ShowPhantomTypingLogBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer) {
	const auto weakCtrl = base::make_weak(controller);
	const auto filterDid = peer ? VisualDialogId(peer) : int64(0);

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Журнал фантомного набора (.phantom)"_q));
		box->setWidth(st::boxWideWidth);

		const auto root = LoadJsonObj(PhantomLogPath());
		const auto arr = root.value(u"entries"_q).toArray();
		QStringList lines;
		for (const auto &v : arr) {
			const auto o = v.toObject();
			if (filterDid != 0 && !peer->isSelf()) {
				const auto cid = int64(o.value(u"chatId"_q).toInteger(0));
				if (cid != filterDid && lines.size() >= 15) continue;
			}
			lines << u"• "_q + o.value(u"text"_q).toString();
			if (lines.size() >= 45) break;
		}

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(lines.isEmpty()
				? u"Фантомных сессий набора пока не зафиксировано.\nMediaTok автоматически записывает случаи, когда собеседник печатал или записывал ГС, но за 12 секунд так ничего и не отправил."_q
				: lines.join('\n')),
			st::boxLabel));

		if (!arr.isEmpty()) {
			box->addLeftButton(rpl::single(u"Очистить"_q), [=] {
				SaveJsonObj(PhantomLogPath(), QJsonObject{});
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Журнал фантомного набора очищен"_q);
				}
				box->closeBox();
			});
		}
		box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

void ShowEternalAdminLogBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer) {
	const auto target = peer ? peer : controller->session().user().get();
	const auto channel = target->asChannel();
	if (!channel) {
		controller->showToast(u"Команда .adminlog работает в группах (supergroup) и каналах"_q);
		return;
	}
	const auto weakCtrl = base::make_weak(controller);
	const auto weakSession = base::make_weak(&controller->session());
	const auto channelPeerId = channel->id;
	const auto dialogId = VisualDialogId(channel);

	controller->showToast(u"Синхронизирую действия модераторов в вечный локальный архив..."_q);
	using FilterFlag = MTPDchannelAdminLogEventsFilter::Flag;
	const auto allFilter = FilterFlag::f_join | FilterFlag::f_leave | FilterFlag::f_invite
		| FilterFlag::f_ban | FilterFlag::f_unban | FilterFlag::f_kick | FilterFlag::f_unkick
		| FilterFlag::f_promote | FilterFlag::f_demote | FilterFlag::f_info | FilterFlag::f_settings
		| FilterFlag::f_pinned | FilterFlag::f_edit | FilterFlag::f_delete;

	controller->session().api().request(MTPchannels_GetAdminLog(
		MTP_flags(MTPchannels_GetAdminLog::Flag::f_events_filter),
		channel->inputChannel(),
		MTP_string(),
		MTP_channelAdminLogEventsFilter(MTP_flags(allFilter)),
		MTP_vector<MTPInputUser>(),
		MTP_long(0),
		MTP_long(0),
		MTP_int(100)
	)).done([=](const MTPchannels_AdminLogResults &res) {
		const auto s = weakSession.get();
		const auto ctrl = weakCtrl.get();
		if (!s || !ctrl) return;

		const auto &d = res.data();
		s->data().processUsers(d.vusers());
		s->data().processChats(d.vchats());

		const auto path = AdminLogFilePath(dialogId);
		auto root = LoadJsonObj(path);
		auto archived = root.value(u"events"_q).toArray();
		std::unordered_set<uint64> existingIds;
		for (const auto &v : archived) {
			existingIds.insert(uint64(v.toObject().value(u"id"_q).toString().toULongLong()));
		}

		const auto extractMsgSummary = [](const MTPMessage &msg) -> QString {
			return msg.match([](const MTPDmessage &m) {
				auto txt = qs(m.vmessage());
				if (m.vmedia()) {
					txt = u"[Медиа] "_q + txt;
				}
				return txt.trimmed().isEmpty() ? u"<без текста>"_q : txt.trimmed().left(300);
			}, [](const MTPDmessageService &) {
				return u"<сервисное сообщение>"_q;
			}, [](const MTPDmessageEmpty &) {
				return u"<пусто>"_q;
			});
		};

		QJsonArray newlyAdded;
		for (const auto &ev : d.vevents().v) {
			const auto &ed = ev.data();
			const uint64 evId = ed.vid().v;
			if (existingIds.contains(evId)) continue;
			existingIds.insert(evId);

			const auto actorUser = s->data().userLoaded(UserId(ed.vuser_id().v));
			const auto actorName = actorUser ? actorUser->name() : u"User#%1"_q.arg(ed.vuser_id().v);
			const auto dt = QDateTime::fromSecsSinceEpoch(ed.vdate().v).toString(u"dd.MM.yyyy HH:mm:ss"_q);

			QString desc = u"действие модератора"_q;
			ed.vaction().match(
				[&](const MTPDchannelAdminLogEventActionDeleteMessage &a) {
					desc = u"УДАЛИЛ пост: «%1»"_q.arg(extractMsgSummary(a.vmessage()));
				},
				[&](const MTPDchannelAdminLogEventActionEditMessage &a) {
					desc = u"ИЗМЕНИЛ: «%1» -> «%2»"_q.arg(
						extractMsgSummary(a.vprev_message()),
						extractMsgSummary(a.vnew_message()));
				},
				[&](const MTPDchannelAdminLogEventActionParticipantToggleBan &) {
					desc = u"Изменил ограничения / БАН участника"_q;
				},
				[&](const MTPDchannelAdminLogEventActionParticipantToggleAdmin &) {
					desc = u"Изменил права АДМИНИСТРАТОРА"_q;
				},
				[&](const MTPDchannelAdminLogEventActionUpdatePinned &a) {
					desc = u"Закреп/откреп: «%1»"_q.arg(extractMsgSummary(a.vmessage()));
				},
				[&](const MTPDchannelAdminLogEventActionChangeTitle &a) {
					desc = u"Сменил название: «%1» -> «%2»"_q.arg(qs(a.vprev_value()), qs(a.vnew_value()));
				},
				[&](const MTPDchannelAdminLogEventActionParticipantJoin &) {
					desc = u"Вступил в чат/канал"_q;
				},
				[&](const MTPDchannelAdminLogEventActionParticipantLeave &) {
					desc = u"Покинул чат/канал"_q;
				},
				[&](const auto &) {
					desc = u"Обновил настройки / приглашения / медиа"_q;
				});

			QJsonObject rec;
			rec.insert(u"id"_q, QString::number(evId));
			rec.insert(u"ts"_q, qint64(ed.vdate().v));
			rec.insert(u"line"_q, u"[%1] %2: %3"_q.arg(dt, actorName, desc));
			newlyAdded.append(rec);
		}

		for (int i = newlyAdded.size() - 1; i >= 0; --i) {
			archived.prepend(newlyAdded.at(i));
		}
		while (archived.size() > 3000) {
			archived.removeLast();
		}
		root.insert(u"events"_q, archived);
		SaveJsonObj(path, root);

		QStringList preview;
		for (int i = 0; i < std::min<int>(40, archived.size()); ++i) {
			preview << archived.at(i).toObject().value(u"line"_q).toString();
		}
		const auto fullText = preview.isEmpty()
			? u"Журнал действий пуст."_q
			: preview.join(u"\n\n"_q);

		ctrl->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Вечный архив модерации (%1 событий)"_q.arg(archived.size())));
			box->setWidth(st::boxWideWidth);
			box->addRow(object_ptr<Ui::FlatLabel>(
				box,
				rpl::single(u"Сохранено локально без 48-часового лимита Telegram (%1):"_q.arg(
					s->data().peerLoaded(channelPeerId) ? s->data().peerLoaded(channelPeerId)->name() : QString())),
				st::boxDividerLabel));
			box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(fullText), st::boxLabel));
			box->addButton(rpl::single(u"Скопировать всё"_q), [=] {
				QStringList allLines;
				for (const auto &v : archived) {
					allLines << v.toObject().value(u"line"_q).toString();
				}
				if (auto *cb = QGuiApplication::clipboard()) {
					cb->setText(allLines.join('\n'));
				}
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Весь архив скопирован (%1 записей)"_q.arg(allLines.size()));
				}
				box->closeBox();
			});
			box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
	}).fail([=](const MTP::Error &err) {
		const auto ctrl = weakCtrl.get();
		if (!ctrl) return;
		// Even if user lost admin rights or is offline, show already saved eternal local archive!
		const auto root = LoadJsonObj(AdminLogFilePath(dialogId));
		const auto archived = root.value(u"events"_q).toArray();
		if (!archived.isEmpty()) {
			QStringList lines;
			for (int i = 0; i < std::min<int>(40, archived.size()); ++i) {
				lines << archived.at(i).toObject().value(u"line"_q).toString();
			}
			ctrl->show(Ui::MakeInformBox(
				u"Локальный вечный архив (%1 записей, сервер вернул %2):\n\n%3"_q
					.arg(archived.size()).arg(err.type(), lines.join(u"\n\n"_q))));
		} else {
			ctrl->showToast(u"Нет доступа к журналу действий: %1"_q.arg(err.type()));
		}
	}).send();
}

void ShowSessionLockdownBox(not_null<Window::SessionController*> controller) {
	EnsureFastCache();
	const auto weakCtrl = base::make_weak(controller);
	const auto weakSession = base::make_weak(&controller->session());

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Защита сессий 777000 (.lockdown)"_q));
		box->setWidth(st::boxWideWidth);

		const auto nowUnix = QDateTime::currentSecsSinceEpoch();
		QString pauseLine;
		if (FastCache().lockdownPausedUntilUnix > nowUnix) {
			const auto mins = std::max<qint64>(1, (FastCache().lockdownPausedUntilUnix - nowUnix + 59) / 60);
			pauseLine = u"\nПауза активна: осталось ~%1 мин."_q.arg(mins);
		}

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(u"Сторож перехватывает коды входа от Telegram (777000) и защищает аккаунт от чужих сессий.\nВажно: сервер Telegram позволяет сбрасывать чужие сессии только если вашей текущей сессии больше 24 часов (FRESH_RESET_AUTHORISATION_FORBIDDEN)."_q + pauseLine),
			st::boxLabel));

		const auto autoCheck = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Показывать тревогу при приходе кода входа от 777000 (без авто-сброса)"_q,
			FastCache().autoLockdown777000,
			st::defaultBoxCheckbox));
		const auto inviteWarnCheck = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Предупреждать о закрытых заявках (request_needed #1776)"_q,
			FastCache().warnInviteRequest,
			st::defaultBoxCheckbox));

		const auto whitelistField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Белый список устройств / клиентов / IP (через запятую, напр. iPhone, MediaTok, 192.168)"_q),
			FastCache().lockdownWhitelistRaw));

		const QPointer<Ui::InputField> weakWhitelistField = whitelistField;
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Доверять всем текущим сессиям (добавить в белый список)"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			const auto s = weakSession.get();
			if (!s) return;
			s->api().request(MTPaccount_GetAuthorizations(
			)).done([=](const MTPaccount_Authorizations &res) {
				auto existing = (weakWhitelistField
					? weakWhitelistField->getLastText().trimmed()
					: FastCache().lockdownWhitelistRaw);
				QStringList parts;
				QSet<QString> seen;
				for (const auto &p : existing.split(QRegularExpression(u"[,;\\r\\n]+"_q), Qt::SkipEmptyParts)) {
					const auto t = p.trimmed();
					if (!t.isEmpty() && !seen.contains(t.toLower())) {
						seen.insert(t.toLower());
						parts << t;
					}
				}
				int added = 0;
				for (const auto &auth : res.data().vauthorizations().v) {
					const auto &d = auth.data();
					if (d.is_current()) continue;
					const auto model = qs(d.vdevice_model()).trimmed();
					const auto app = qs(d.vapp_name()).trimmed();
					const auto token = !model.isEmpty() ? model : app;
					if (!token.isEmpty() && !seen.contains(token.toLower())) {
						seen.insert(token.toLower());
						parts << token;
						++added;
					}
				}
				const auto joined = parts.join(u", "_q);
				if (weakWhitelistField) {
					weakWhitelistField->setText(joined);
				}
				auto cfg = LoadWave26Config();
				cfg.insert(u"lockdownWhitelistRaw"_q, joined);
				SaveWave26Config(cfg);
				if (const auto c = weakCtrl.get()) {
					c->showToast(added > 0
						? u"В белый список добавлено текущих сессий: %1"_q.arg(added)
						: u"Все текущие сессии уже в белом списке"_q);
				}
			}).send();
		});

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Пауза Lockdown на 15 минут (войти с другого клиента)"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			auto cfg = LoadWave26Config();
			cfg.insert(u"lockdownPausedUntilUnix"_q, double(QDateTime::currentSecsSinceEpoch() + 900));
			SaveWave26Config(cfg);
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Lockdown на паузе 15 мин — можно спокойно войти с другого устройства"_q);
			}
		});

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"SESSION LOCKDOWN — Сбросить чужие сессии младше 24ч"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			if (const auto s = weakSession.get()) {
				SweepFreshForeignSessions(s, 86400, weakCtrl);
			}
		});

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Аудит 24ч готовности и Web/Desktop сессий (.sessions)"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			if (const auto c = weakCtrl.get()) {
				ShowSessionsAuditBox(c);
			}
		});

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Экстренная блокировка код-паролем (.killbio)"_q),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			if (b) b->closeBox();
			if (Core::App().domain().local().hasLocalPasscode()) {
				Core::App().lockByPasscode();
			} else if (const auto c = weakCtrl.get()) {
				c->showToast(u"Задайте локальный код-пароль в Настройках Конфиденциальности для мгновенной блокировки .killbio"_q);
			}
		});

		box->addButton(tr::lng_settings_save(), [=] {
			auto cfg = LoadWave26Config();
			const bool nextLock = autoCheck->checked();
			if (nextLock && (!cfg.value(u"autoLockdown777000"_q).toBool(false) || cfg.value(u"lockdownEnabledAt"_q).toInteger(0) <= 0)) {
				cfg.insert(u"lockdownEnabledAt"_q, qint64(QDateTime::currentSecsSinceEpoch()));
			}
			cfg.insert(u"autoLockdown777000"_q, nextLock);
			cfg.insert(u"warnInviteRequestNeeded"_q, inviteWarnCheck->checked());
			cfg.insert(u"lockdownWhitelistRaw"_q, whitelistField->getLastText().trimmed());
			SaveWave26Config(cfg);
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Настройки Session Lockdown и белый список сохранены"_q);
			}
			box->closeBox();
		});
		box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

bool IsAntiCasinoOrKeywordBlocked(const QString &text) {
	EnsureFastCache();
	const auto &c = FastCache();
	if (!c.antiCasinoEnabled && c.keywordFilterTerms.isEmpty()) {
		return false;
	}
	const auto low = text.toLower();
	if (c.antiCasinoEnabled) {
		if (text.contains(QString::fromUtf8("\xF0\x9F\x8E\xB0"))) {
			return true;
		}
		static const std::array<QString, 18> kCasinoTerms = {
			u"1win"_q, u"1xbet"_q, u"melbet"_q, u"mostbet"_q,
			u"pin-up"_q, u"pinup"_q, u"vulkan"_q, u"вулкан"_q,
			u"казино"_q, u"фриспин"_q, u"freespin"_q, u"слоты"_q,
			u"ставки на спорт"_q, u"букмекер"_q, u"вавада"_q, u"vavada"_q,
			u"jetton casino"_q, u"бонус к депозиту"_q,
		};
		for (const auto &term : kCasinoTerms) {
			if (low.contains(term)) {
				return true;
			}
		}
	}
	for (const auto &kw : c.keywordFilterTerms) {
		if (!kw.isEmpty() && low.contains(kw)) {
			return true;
		}
	}
	return false;
}

void ShowAntiCasinoAndKeywordsBox(not_null<Window::SessionController*> controller) {
	EnsureFastCache();
	const auto weakCtrl = base::make_weak(controller);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Анти-Казино и Фильтр слов"_q));
		box->setWidth(st::boxWideWidth);

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(u"Скрывает входящие сообщения и рекламные посты с казино (1win, 1xbet, Melbet, Mostbet, Vulkan, Pin-Up, Vavada, слоты, фриспины) и любыми вашими стоп-словами."_q),
			st::boxLabel));

		const auto casinoChk = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Анти-Казино щит (скрывать рекламу казино и слоты)"_q,
			FastCache().antiCasinoEnabled,
			st::defaultBoxCheckbox));

		const auto wordsField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Стоп-слова через запятую (напр. реклама, криптосигналы, промокод)"_q),
			FastCache().keywordFilterRaw));

		box->addButton(tr::lng_settings_save(), [=] {
			auto cfg = LoadWave26Config();
			cfg.insert(u"antiCasinoEnabled"_q, casinoChk->checked());
			cfg.insert(u"keywordFilterRaw"_q, wordsField->getLastText().trimmed());
			SaveWave26Config(cfg);
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Настройки Анти-Казино и фильтра слов сохранены"_q);
			}
			box->closeBox();
		});
		box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

void ShowBuiltInProxiesBox(not_null<Window::SessionController*> controller) {
	const auto weakCtrl = base::make_weak(controller);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Встроенные прокси MediaTok"_q));
		box->setWidth(st::boxWideWidth);

		auto statusVar = std::make_shared<rpl::variable<QString>>(
			u"Загружаю актуальный список живых MTProto прокси…"_q);
		box->addRow(object_ptr<Ui::FlatLabel>(box, statusVar->value(), st::boxLabel));

		const auto listWrap = box->verticalLayout()->add(object_ptr<Ui::VerticalLayout>(box));
		const auto boxGuard = QPointer<Ui::GenericBox>(box.get());

		QNetworkRequest req(QUrl(
			u"https://raw.githubusercontent.com/hookzof/socks5_list/master/tg/mtproto.json"_q));
		req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok-Proxy/1.0"_q);
		req.setTransferTimeout(10000);
		QPointer<QNetworkReply> r = Wave26Net().get(req);
		QObject::connect(r, &QNetworkReply::finished, [=] {
			if (!r) return;
			const auto data = r->readAll();
			const auto err = r->error();
			r->deleteLater();
			if (!boxGuard) return;

			struct ProxyItem {
				QString host;
				int port = 443;
				QString secret;
				QString country;
			};
			std::vector<ProxyItem> items;
			if (err == QNetworkReply::NoError) {
				const auto doc = QJsonDocument::fromJson(data);
				if (doc.isArray()) {
					for (const auto &v : doc.array()) {
						const auto o = v.toObject();
						const auto h = o.value(u"host"_q).toString().trimmed();
						const int p = o.value(u"port"_q).toInt(443);
						const auto sec = o.value(u"secret"_q).toString().trimmed();
						static const QRegularExpression kSafeToken(u"^[^\\s/?#&]+$"_q);
						if (!h.isEmpty() && !sec.isEmpty() && p >= 1 && p <= 65535
							&& kSafeToken.match(h).hasMatch()
							&& kSafeToken.match(sec).hasMatch()) {
							items.push_back({ h, p, sec, o.value(u"country"_q).toString(u"EU"_q) });
							if (items.size() >= 10) break;
						}
					}
				}
			}
			if (items.empty()) {
				*statusVar = u"Не удалось загрузить онлайн-список. Откройте Настройки → Продвинутые → Тип соединения для ручного прокси."_q;
				return;
			}
			*statusVar = u"Найдено %1 MTProto-прокси — нажмите любой для подключения в 1 клик:"_q.arg(items.size());
			for (const auto &px : items) {
				const auto label = u"[%1] %2:%3"_q.arg(px.country, px.host).arg(px.port);
				QUrl proxyUrl(u"tg://proxy"_q);
				QUrlQuery pq;
				pq.addQueryItem(u"server"_q, px.host);
				pq.addQueryItem(u"port"_q, QString::number(px.port));
				pq.addQueryItem(u"secret"_q, px.secret);
				proxyUrl.setQuery(pq);
				listWrap->add(object_ptr<Ui::SettingsButton>(
					listWrap,
					rpl::single(label),
					st::infoProfileButton))->setClickedCallback([=] {
					QDesktopServices::openUrl(proxyUrl);
					if (const auto c = weakCtrl.get()) {
						c->showToast(u"Открыто подключение прокси %1"_q.arg(px.host));
					}
				});
			}
		});

		box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

void ShowGiveawayAutopilotBox(not_null<Window::SessionController*> controller) {
	const auto weakCtrl = base::make_weak(controller);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Автопилот розыгрышей (.giveaways)"_q));
		box->setWidth(st::boxWideWidth);

		const auto cfg = LoadWave26Config();
		const auto tracked = cfg.value(u"giveawayJoinedChannels"_q).toObject();

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(u"Автоматически подписывается на каналы нативных розыгрышей с безопасной анти-флуд задержкой 28–60 сек и очищает рекламные каналы через +1 час после завершения (не трогая ваши старые подписки).\nОтслеживаемых временных подписок: %1"_q
				.arg(tracked.size())),
			st::boxLabel));

		const auto joinCheck = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Авто-вход в нативные розыгрыши (#1006)"_q,
			cfg.value(u"giveawayAutoJoin"_q).toBool(false),
			st::defaultBoxCheckbox));
		const auto cleanCheck = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Авто-отписка от завершённых розыгрышей через +1 час (#1007)"_q,
			cfg.value(u"giveawayAutoClean"_q).toBool(true),
			st::defaultBoxCheckbox));

		box->addButton(tr::lng_settings_save(), [=] {
			auto next = LoadWave26Config();
			next.insert(u"giveawayAutoJoin"_q, joinCheck->checked());
			next.insert(u"giveawayAutoClean"_q, cleanCheck->checked());
			SaveWave26Config(next);
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Настройки автопилота розыгрышей сохранены"_q);
			}
			box->closeBox();
		});
		box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

// MARK: - Exact Avatar Upload Timestamp & DC (.avatardate #1154)

void ShowAvatarDatesBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer) {
	const auto target = peer
		? not_null<PeerData*>(peer)
		: not_null<PeerData*>(controller->session().user().get());
	const auto weakCtrl = base::make_weak(controller);
	const auto weakSession = base::make_weak(&controller->session());
	const auto targetName = target->name();

	const auto formatMtpPhotoLine = [](int index, const MTPPhoto &p) -> QString {
		return p.match([&](const MTPDphoto &d) {
			const auto dt = QDateTime::fromSecsSinceEpoch(d.vdate().v);
			const bool hasVid = d.vvideo_sizes().has_value() && !d.vvideo_sizes()->v.isEmpty();
			int maxW = 0;
			int maxH = 0;
			for (const auto &sz : d.vsizes().v) {
				sz.match(
					[&](const MTPDphotoSize &s) { maxW = std::max(maxW, s.vw().v); maxH = std::max(maxH, s.vh().v); },
					[&](const MTPDphotoSizeProgressive &s) { maxW = std::max(maxW, s.vw().v); maxH = std::max(maxH, s.vh().v); },
					[](const auto &) {});
			}
			return u"%1. %2 (UTC: %3) · DC%4 · %5×%6%7 · ID %8"_q
				.arg(index)
				.arg(dt.toString(u"dd.MM.yyyy HH:mm:ss"_q))
				.arg(dt.toUTC().toString(u"HH:mm:ss"_q))
				.arg(d.vdc_id().v)
				.arg(maxW).arg(maxH)
				.arg(hasVid ? u" · Видео-аватар"_q : QString())
				.arg(d.vid().v);
		}, [&](const MTPDphotoEmpty &) {
			return QString();
		});
	};

	const auto showLinesBox = [=](const QStringList &lines) {
		const auto ctrl = weakCtrl.get();
		if (!ctrl) return;
		const QString body = lines.isEmpty()
			? u"У «%1» нет загруженных аватарок (или они скрыты настройками приватности)."_q.arg(targetName)
			: u"История аватарок «%1» (точность до секунды + DC):\n\n%2"_q.arg(targetName, lines.join('\n'));
		ctrl->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Дата загрузки аватарок (.avatardate)"_q));
			box->setWidth(st::boxWideWidth);
			box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(body), st::boxLabel));
			box->addButton(rpl::single(u"Скопировать"_q), [=] {
				if (auto *cb = QGuiApplication::clipboard()) {
					cb->setText(body);
				}
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Даты аватарок скопированы"_q);
				}
				box->closeBox();
			});
			box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
	};

	controller->showToast(u"Читаю метаданные аватарок «%1»..."_q.arg(target->shortName()));

	if (const auto user = target->asUser()) {
		controller->session().api().request(MTPphotos_GetUserPhotos(
			user->inputUser(),
			MTP_int(0),
			MTP_long(0),
			MTP_int(80)
		)).done([=](const MTPphotos_Photos &res) {
			QStringList lines;
			const auto parseSlice = [&](const QVector<MTPPhoto> &vec) {
				int idx = 0;
				for (const auto &p : vec) {
					const auto line = formatMtpPhotoLine(++idx, p);
					if (!line.isEmpty()) lines << line;
				}
			};
			res.match(
				[&](const MTPDphotos_photos &d) { parseSlice(d.vphotos().v); },
				[&](const MTPDphotos_photosSlice &d) { parseSlice(d.vphotos().v); });
			showLinesBox(lines);
		}).fail([=](const MTP::Error &) {
			showLinesBox({});
		}).send();
		return;
	}

	// Group / Supergroup / Channel: inspect current PhotoData + search all historical chatEditPhoto events!
	QStringList currentLines;
	const auto curPhotoId = target->userpicPhotoId();
	if (curPhotoId && curPhotoId != PeerData::kUnknownPhotoId) {
		const auto pData = target->owner().photo(curPhotoId);
		if (!pData->isNull() && pData->date() > 0) {
			int dc = 0;
			const auto &loc = pData->location(Data::PhotoSize::Large);
			if (const auto stLoc = std::get_if<StorageFileLocation>(&loc.file().data)) {
				dc = stLoc->dcId();
			}
			const auto dt = QDateTime::fromSecsSinceEpoch(pData->date());
			const auto sz = pData->size(Data::PhotoSize::Large).value_or(QSize());
			currentLines << u"Текущая: %1 (UTC: %2) · DC%3 · %4×%5 · ID %6"_q
				.arg(dt.toString(u"dd.MM.yyyy HH:mm:ss"_q))
				.arg(dt.toUTC().toString(u"HH:mm:ss"_q))
				.arg(dc)
				.arg(sz.width()).arg(sz.height())
				.arg(curPhotoId);
		}
	}

	controller->session().api().request(MTPmessages_Search(
		MTP_flags(0),
		target->input(),
		MTP_string(),
		MTPInputPeer(),
		MTPInputPeer(),
		MTPVector<MTPReaction>(),
		MTP_int(0),
		MTP_inputMessagesFilterChatPhotos(),
		MTP_int(0),
		MTP_int(0),
		MTP_int(0),
		MTP_int(0),
		MTP_int(50),
		MTP_int(0),
		MTP_int(0),
		MTP_long(0)
	)).done([=](const MTPmessages_Messages &res) {
		QStringList lines = currentLines;
		const auto parseMsgs = [&](const QVector<MTPMessage> &vec) {
			int idx = lines.size();
			for (const auto &m : vec) {
				m.match([&](const MTPDmessageService &ms) {
					ms.vaction().match([&](const MTPDmessageActionChatEditPhoto &act) {
						const auto line = formatMtpPhotoLine(++idx, act.vphoto());
						if (!line.isEmpty()) lines << line;
					}, [](const auto &) {});
				}, [](const auto &) {});
			}
		};
		res.match(
			[&](const MTPDmessages_messages &d) { parseMsgs(d.vmessages().v); },
			[&](const MTPDmessages_messagesSlice &d) { parseMsgs(d.vmessages().v); },
			[&](const MTPDmessages_channelMessages &d) { parseMsgs(d.vmessages().v); },
			[](const auto &) {});
		showLinesBox(lines);
	}).fail([=](const MTP::Error &) {
		showLinesBox(currentLines);
	}).send();
}

// MARK: - Screenshot Crop & PII Blur Studio (#1159, #1160, #1161, #1611)

namespace {

[[nodiscard]] bool IsValidLuhnDigits(const QString &digits) {
	if (digits.size() < 13 || digits.size() > 19) return false;
	int sum = 0;
	bool alt = false;
	bool nonSame = false;
	for (int i = digits.size() - 1; i >= 0; --i) {
		if (digits[i] != digits[0]) nonSame = true;
		int n = digits[i].digitValue();
		if (n < 0) return false;
		if (alt) {
			n *= 2;
			if (n > 9) n -= 9;
		}
		sum += n;
		alt = !alt;
	}
	return nonSame && (sum % 10 == 0);
}

[[nodiscard]] bool DetectSensitiveTextSecret(const QString &text, QString *outReason) {
	if (text.contains(u"-----BEGIN "_q) && text.contains(u"PRIVATE KEY"_q)) {
		if (outReason) *outReason = u"Приватный PEM/SSH ключ (BEGIN PRIVATE KEY)"_q;
		return true;
	}
	static const QRegularExpression kApiKeyRe(u"\\b(sk-[A-Za-z0-9_-]{20,}|ghp_[A-Za-z0-9]{28,}|AIza[0-9A-Za-z_-]{32,})\\b"_q);
	if (kApiKeyRe.match(text).hasMatch()) {
		if (outReason) *outReason = u"Секретный API-ключ (sk-... / ghp_... / AIza...)"_q;
		return true;
	}
	static const QRegularExpression kCardCandRe(u"(?:\\d[ -]?){13,19}"_q);
	auto it = kCardCandRe.globalMatch(text);
	while (it.hasNext()) {
		const auto raw = it.next().captured(0);
		QString digits;
		for (const auto ch : raw) {
			if (ch.isDigit()) digits.append(ch);
		}
		if (IsValidLuhnDigits(digits)) {
			if (outReason) *outReason = u"Номер банковской карты (прошёл проверку Луна: %1****%2)"_q
				.arg(digits.left(4), digits.right(4));
			return true;
		}
	}
	return false;
}

[[nodiscard]] QImage AutoCropScreenshotChrome(const QImage &input) {
	if (input.width() < 120 || input.height() < 120) {
		return input;
	}
	const QImage img = input.convertToFormat(QImage::Format_ARGB32);
	const int w = img.width();
	const int h = img.height();

	const auto rowUniformity = [&](int y) -> double {
		const auto *line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
		const int r0 = qRed(line[w / 2]);
		const int g0 = qGreen(line[w / 2]);
		const int b0 = qBlue(line[w / 2]);
		int similar = 0;
		const int step = std::max(1, w / 160);
		int total = 0;
		for (int x = 0; x < w; x += step) {
			const QRgb px = line[x];
			const int diff = std::abs(qRed(px) - r0) + std::abs(qGreen(px) - g0) + std::abs(qBlue(px) - b0);
			if (diff <= 22) ++similar;
			++total;
		}
		return total > 0 ? (double(similar) / double(total)) : 0.0;
	};

	const int maxTopCrop = int(h * 0.11);
	const int maxBottomCrop = int(h * 0.13);
	int top = 0;
	while (top < maxTopCrop && rowUniformity(top) >= 0.84) {
		++top;
	}
	// Windows titlebar / mobile status bar typically 28..56px with mostly flat bg + icons
	if (top < 8 && h >= 600) {
		int barEnd = 0;
		const int probeMax = std::min(maxTopCrop, 54);
		for (int y = 4; y < probeMax; ++y) {
			if (rowUniformity(y) >= 0.76) {
				barEnd = y + 1;
			}
		}
		if (barEnd >= 24) {
			top = barEnd;
		}
	}

	int bottom = h - 1;
	while ((h - 1 - bottom) < maxBottomCrop && rowUniformity(bottom) >= 0.80) {
		--bottom;
	}
	// Windows 11 taskbar (~48px) often has dark translucent strip with centered icons
	if ((h - 1 - bottom) < 8 && h >= 720) {
		int taskStart = h;
		const int probeMin = std::max(0, h - std::min(maxBottomCrop, 64));
		for (int y = h - 1; y >= probeMin; --y) {
			if (rowUniformity(y) >= 0.72) {
				taskStart = y;
			}
		}
		if (h - taskStart >= 36) {
			bottom = taskStart - 1;
		}
	}

	const int newH = bottom - top + 1;
	if (newH < int(h * 0.65) || (top == 0 && bottom == h - 1)) {
		// Fallback gentle trim if nothing matched or crop would be empty
		const int fallbackTop = std::min(36, h / 16);
		const int fallbackBot = std::min(48, h / 14);
		if (top == 0 && bottom == h - 1 && h >= 700) {
			return img.copy(0, fallbackTop, w, h - fallbackTop - fallbackBot);
		}
		return img;
	}
	return img.copy(0, top, w, newH);
}

void PixelateBlurRectInPlace(QImage &img, QRect rect) {
	rect = rect.normalized().intersected(img.rect());
	if (rect.width() < 4 || rect.height() < 4) {
		return;
	}
	const int block = std::clamp(std::min(rect.width(), rect.height()) / 4, 8, 18);
	for (int y = rect.top(); y <= rect.bottom(); y += block) {
		const int bh = std::min(block, rect.bottom() - y + 1);
		for (int x = rect.left(); x <= rect.right(); x += block) {
			const int bw = std::min(block, rect.right() - x + 1);
			int64 sr = 0, sg = 0, sb = 0, cnt = 0;
			for (int yy = y; yy < y + bh; ++yy) {
				const auto *row = reinterpret_cast<const QRgb*>(img.constScanLine(yy));
				for (int xx = x; xx < x + bw; ++xx) {
					const QRgb c = row[xx];
					sr += qRed(c);
					sg += qGreen(c);
					sb += qBlue(c);
					++cnt;
				}
			}
			if (cnt <= 0) continue;
			const QRgb avg = qRgba(int(sr / cnt), int(sg / cnt), int(sb / cnt), 255);
			for (int yy = y; yy < y + bh; ++yy) {
				auto *row = reinterpret_cast<QRgb*>(img.scanLine(yy));
				for (int xx = x; xx < x + bw; ++xx) {
					row[xx] = avg;
				}
			}
		}
	}
}

[[nodiscard]] int AutoBlurTextDigitBands(QImage &img) {
	img = img.convertToFormat(QImage::Format_ARGB32);
	const int w = img.width();
	const int h = img.height();
	if (w < 80 || h < 40) return 0;

	const int bandH = std::clamp(h / 28, 14, 34);
	int blurredZones = 0;
	for (int y = bandH / 2; y + bandH < h - bandH / 2; y += bandH) {
		// Detect sharp horizontal character edges typical for card numbers / phone / email lines
		int runStart = -1;
		int transitionsInBlock = 0;
		const int blockW = std::clamp(w / 24, 16, 40);
		for (int x = 8; x + blockW < w - 8; x += blockW) {
			int edges = 0;
			for (int yy = y; yy < y + bandH; yy += 3) {
				const auto *row = reinterpret_cast<const QRgb*>(img.constScanLine(yy));
				for (int xx = x; xx < x + blockW - 1; xx += 2) {
					const int l1 = qGray(row[xx]);
					const int l2 = qGray(row[xx + 1]);
					if (std::abs(l1 - l2) > 58) {
						++edges;
					}
				}
			}
			const bool denseText = (edges >= 10 && edges <= 95);
			if (denseText) {
				if (runStart < 0) runStart = x;
				++transitionsInBlock;
			} else {
				if (runStart >= 0 && transitionsInBlock >= 3 && transitionsInBlock <= 14) {
					PixelateBlurRectInPlace(img, QRect(runStart - 4, y - 2, (x - runStart) + 8, bandH + 4));
					++blurredZones;
				}
				runStart = -1;
				transitionsInBlock = 0;
			}
		}
		if (runStart >= 0 && transitionsInBlock >= 3 && transitionsInBlock <= 14) {
			PixelateBlurRectInPlace(img, QRect(runStart - 4, y - 2, (w - 8 - runStart), bandH + 4));
			++blurredZones;
		}
		if (blurredZones >= 18) break;
	}
	return blurredZones;
}

class RedactorCanvasWidget final : public QWidget {
public:
	explicit RedactorCanvasWidget(const QImage &initial, QWidget *parent = nullptr)
	: QWidget(parent)
	, _original(initial.convertToFormat(QImage::Format_ARGB32))
	, _working(_original) {
		setMinimumSize(460, 290);
		setCursor(Qt::CrossCursor);
	}

	[[nodiscard]] const QImage &currentImage() const {
		return _working;
	}

	void setWorkingImage(const QImage &next) {
		_working = next.convertToFormat(QImage::Format_ARGB32);
		update();
	}

	void resetToOriginal() {
		_working = _original;
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override {
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setRenderHint(QPainter::SmoothPixmapTransform, true);
		p.fillRect(rect(), QColor(18, 20, 26));
		if (_working.isNull()) return;
		const QRect target = computeDrawRect();
		p.drawImage(target, _working);
		if (_dragging) {
			p.setPen(QPen(QColor(56, 189, 248), 2, Qt::DashLine));
			p.setBrush(QColor(56, 189, 248, 45));
			p.drawRect(QRect(_dragStart, _dragCurrent).normalized());
		}
	}

	void mousePressEvent(QMouseEvent *e) override {
		if (e->button() == Qt::LeftButton) {
			_dragging = true;
			_dragStart = e->pos();
			_dragCurrent = e->pos();
			update();
		}
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		if (_dragging) {
			_dragCurrent = e->pos();
			update();
		}
	}

	void mouseReleaseEvent(QMouseEvent *e) override {
		if (_dragging && e->button() == Qt::LeftButton) {
			_dragging = false;
			const QRect draw = computeDrawRect();
			const QRect sel = QRect(_dragStart, e->pos()).normalized().intersected(draw);
			if (sel.width() >= 6 && sel.height() >= 6 && draw.width() > 0 && draw.height() > 0) {
				const double sx = double(_working.width()) / double(draw.width());
				const double sy = double(_working.height()) / double(draw.height());
				const QRect imgRect(
					int((sel.left() - draw.left()) * sx),
					int((sel.top() - draw.top()) * sy),
					int(sel.width() * sx),
					int(sel.height() * sy));
				PixelateBlurRectInPlace(_working, imgRect);
			}
			update();
		}
	}

private:
	[[nodiscard]] QRect computeDrawRect() const {
		if (_working.isNull()) return {};
		const QSize scaled = _working.size().scaled(size() - QSize(12, 12), Qt::KeepAspectRatio);
		return QRect(
			(width() - scaled.width()) / 2,
			(height() - scaled.height()) / 2,
			scaled.width(),
			scaled.height());
	}

	QImage _original;
	QImage _working;
	bool _dragging = false;
	QPoint _dragStart;
	QPoint _dragCurrent;
};

} // namespace

void ShowScreenshotPrivacyStudioBox(
		not_null<Window::SessionController*> controller,
		HistoryItem *replyItem,
		bool autoCropImmediate) {
	QImage sourceImg;
	if (replyItem && replyItem->media() && replyItem->media()->photo()) {
		const auto p = replyItem->media()->photo();
		const auto view = p->createMediaView();
		if (const auto loaded = view->image(Data::PhotoSize::Large)) {
			sourceImg = loaded->original();
		}
	}
	if (sourceImg.isNull()) {
		if (const auto *cb = QGuiApplication::clipboard()) {
			sourceImg = cb->image();
		}
	}

	const auto openStudioWithImage = [=, weakCtrl = base::make_weak(controller)](QImage img) {
		const auto ctrl = weakCtrl.get();
		if (!ctrl || img.isNull()) return;
		if (autoCropImmediate) {
			img = AutoCropScreenshotChrome(img);
			if (auto *cb = QGuiApplication::clipboard()) {
				cb->setImage(img);
			}
			ctrl->showToast(u"Рамки скриншота обрезаны (%1×%2) и скопированы в буфер"_q.arg(img.width()).arg(img.height()));
		}
		const auto activeChatPeer = ctrl->activeChatCurrent().peer();
		const auto activePeerId = activeChatPeer ? activeChatPeer->id : ctrl->session().userPeerId();

		ctrl->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Скриншот-студия: Обрезка и Защита реквизитов"_q));
			box->setWidth(st::boxWideWidth);

			box->addRow(object_ptr<Ui::FlatLabel>(
				box,
				rpl::single(u"Выделите мышью любую область на скриншоте, чтобы мгновенно замазать карты/телефоны/email, или нажмите авто-кнопки ниже."_q),
				st::boxDividerLabel));

			auto canvasWrap = object_ptr<Ui::RpWidget>(box);
			canvasWrap->resize(st::boxWideWidth - 24, 300);
			auto *layout = new QVBoxLayout(canvasWrap.data());
			layout->setContentsMargins(0, 0, 0, 0);
			auto *canvas = new RedactorCanvasWidget(img, canvasWrap.data());
			layout->addWidget(canvas);
			box->addRow(std::move(canvasWrap));

			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"Авто-обрезка статус-бара и панели задач (.cropscreen)"_q), st::infoProfileButton
			))->setClickedCallback([=] {
				canvas->setWorkingImage(AutoCropScreenshotChrome(canvas->currentImage()));
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Обрезано до %1×%2"_q.arg(canvas->currentImage().width()).arg(canvas->currentImage().height()));
				}
			});

			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"Авто-замазывание строк с цифрами / реквизитами (.blurpii)"_q), st::infoProfileButton
			))->setClickedCallback([=] {
				QImage copy = canvas->currentImage();
				const int zones = AutoBlurTextDigitBands(copy);
				canvas->setWorkingImage(copy);
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Автоматически скрыто текстовых зон: %1 (можно домазать мышью)"_q.arg(zones));
				}
			});

			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"Сбросить к исходному изображению"_q), st::infoProfileButton
			))->setClickedCallback([=] {
				canvas->resetToOriginal();
			});

			const auto guardToggle = box->addRow(object_ptr<Ui::Checkbox>(
				box,
				u"Проверять исходящий текст/подписи на карты (Luhn) и приватные ключи (#1161)"_q,
				FastCache().preSendPiiGuard,
				st::defaultBoxCheckbox));

			box->addButton(rpl::single(u"Отправить в чат"_q), [=] {
				auto cfg = LoadWave26Config();
				cfg.insert(u"preSendPiiGuard"_q, guardToggle->checked());
				SaveWave26Config(cfg);
				if (const auto c = weakCtrl.get()) {
					if (const auto dest = c->session().data().peerLoaded(activePeerId)) {
						SendQImageToHistory(&c->session(), dest->owner().history(dest), canvas->currentImage());
						c->showToast(u"Обработанный скриншот отправлен"_q);
					}
				}
				box->closeBox();
			});
			box->addLeftButton(rpl::single(u"В буфер"_q), [=] {
				auto cfg = LoadWave26Config();
				cfg.insert(u"preSendPiiGuard"_q, guardToggle->checked());
				SaveWave26Config(cfg);
				if (auto *cb = QGuiApplication::clipboard()) {
					cb->setImage(canvas->currentImage());
				}
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Скопировано в буфер обмена"_q);
				}
				box->closeBox();
			});
		}));
	};

	if (!sourceImg.isNull()) {
		openStudioWithImage(sourceImg);
		return;
	}

	const auto weakCtrl = base::make_weak(controller);
	FileDialog::GetOpenPath(
		nullptr,
		u"Выберите скриншот или фото"_q,
		FileDialog::ImagesFilter(),
		[=](FileDialog::OpenResult &&res) {
			if (!weakCtrl.get()) return;
			const auto path = res.paths.isEmpty() ? QString() : res.paths.front();
			if (path.isEmpty()) return;
			QImage loaded(path);
			if (loaded.isNull()) {
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Не удалось прочитать изображение"_q);
				}
				return;
			}
			openStudioWithImage(loaded);
		});
}

// MARK: - Local Private AI Router (.localai #1647) & Mind-Map Card Generator (.mindmap #1634)

namespace {

[[nodiscard]] bool IsPrivateOrLoopbackHost(const QUrl &url) {
	const auto scheme = url.scheme().trimmed().toLower();
	if (scheme != u"http"_q && scheme != u"https"_q) {
		return false;
	}
	const auto host = url.host().trimmed().toLower();
	if (host == u"localhost"_q || host == u"127.0.0.1"_q || host == u"::1"_q || host.endsWith(u".local"_q)) {
		return true;
	}
	QHostAddress addr;
	if (!addr.setAddress(host)) {
		return false;
	}
	if (addr.isLoopback() || addr.isLinkLocal()) {
		return true;
	}
	bool okV4 = false;
	const quint32 ipv4 = addr.toIPv4Address(&okV4);
	if (okV4 && ipv4 != 0) {
		const quint8 a = (ipv4 >> 24) & 0xFF;
		const quint8 b = (ipv4 >> 16) & 0xFF;
		if (a == 10) return true;
		if (a == 172 && b >= 16 && b <= 31) return true;
		if (a == 192 && b == 168) return true;
		if (a == 100 && b >= 64 && b <= 127) return true;
	}
	return false;
}

void QueryLocalOllamaAsync(
		const QString &prompt,
		Fn<void(QString answer, QString error)> done) {
	const auto cfg = LoadWave26Config();
	auto base = cfg.value(u"ollamaEndpoint"_q).toString().trimmed();
	if (base.endsWith('/')) base.chop(1);
	if (base.isEmpty()) base = u"http://127.0.0.1:11434"_q;
	const auto model = cfg.value(u"ollamaModel"_q).toString().trimmed().isEmpty()
		? u"llama3.2"_q
		: cfg.value(u"ollamaModel"_q).toString().trimmed();

	const QUrl parsedBase(base);
	const auto baseScheme = parsedBase.scheme().trimmed().toLower();
	if (!parsedBase.isValid() || (baseScheme != u"http"_q && baseScheme != u"https"_q)
		|| (cfg.value(u"ollamaLanOnly"_q).toBool(true) && !IsPrivateOrLoopbackHost(parsedBase))) {
		done(QString(), u"Заблокировано политикой приватности: разрешены только локальные адреса (127.0.0.1 / LAN)"_q);
		return;
	}

	const bool isOpenAiCompat = base.endsWith(u"/v1"_q, Qt::CaseInsensitive);
	const QUrl url(isOpenAiCompat ? (base + u"/chat/completions"_q) : (base + u"/api/chat"_q));

	QJsonObject msg;
	msg.insert(u"role"_q, u"user"_q);
	msg.insert(u"content"_q, prompt);
	QJsonArray messages;
	messages.append(msg);

	QJsonObject reqObj;
	reqObj.insert(u"model"_q, model);
	reqObj.insert(u"messages"_q, messages);
	reqObj.insert(u"stream"_q, false);

	QNetworkRequest req(url);
	req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
	req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	QPointer<QNetworkReply> reply = Wave26Net().post(req, QJsonDocument(reqObj).toJson(QJsonDocument::Compact));
	auto *timer = new QTimer(reply);
	timer->setSingleShot(true);
	timer->setInterval(45000);
	QObject::connect(timer, &QTimer::timeout, reply, [reply] { if (reply) reply->abort(); });
	timer->start();

	QObject::connect(reply, &QNetworkReply::finished, [reply, done] {
		if (!reply) {
			done(QString(), u"Запрос отменён"_q);
			return;
		}
		reply->deleteLater();
		const auto raw = reply->readAll();
		const auto obj = QJsonDocument::fromJson(raw).object();
		// Ollama /api/chat response
		const auto ollamaText = obj.value(u"message"_q).toObject().value(u"content"_q).toString().trimmed();
		if (!ollamaText.isEmpty()) {
			done(ollamaText, QString());
			return;
		}
		// OpenAI-compatible /v1/chat/completions response
		const auto choices = obj.value(u"choices"_q).toArray();
		if (!choices.isEmpty()) {
			const auto oaiText = choices.at(0).toObject()
				.value(u"message"_q).toObject()
				.value(u"content"_q).toString().trimmed();
			if (!oaiText.isEmpty()) {
				done(oaiText, QString());
				return;
			}
		}
		if (reply->error() != QNetworkReply::NoError) {
			done(QString(), u"Локальный сервер недоступен (%1). Запустите `ollama serve` или LM Studio."_q.arg(reply->errorString()));
			return;
		}
		done(QString(), u"Пустой ответ от локальной модели"_q);
	});
}

struct MindMapBranch {
	QString title;
	QStringList children;
};

struct MindMapTree {
	QString rootTitle;
	std::vector<MindMapBranch> branches;
};

[[nodiscard]] MindMapTree ParseMindMapFromText(const QString &rawInput) {
	MindMapTree tree;
	const auto lines = rawInput.split('\n', Qt::SkipEmptyParts);
	if (lines.isEmpty()) {
		tree.rootTitle = u"Mind-Map"_q;
		tree.branches.push_back({ u"Главная идея"_q, { u"Деталь 1"_q, u"Деталь 2"_q } });
		return tree;
	}

	if (lines.size() == 1) {
		const auto single = lines.front().trimmed();
		const auto sentences = single.split(QRegularExpression(u"[.;!?—]+\\s*"_q), Qt::SkipEmptyParts);
		if (sentences.isEmpty()) {
			tree.rootTitle = single.isEmpty() ? u"Mind-Map"_q : single.left(48);
			tree.branches.push_back({ u"Главная идея"_q, { u"Деталь 1"_q, u"Деталь 2"_q } });
			return tree;
		}
		tree.rootTitle = sentences.first().trimmed().left(48);
		if (sentences.size() > 1) {
			for (int i = 1; i < std::min<int>(7, sentences.size()); ++i) {
				const auto chunk = sentences[i].trimmed();
				if (chunk.isEmpty()) continue;
				const auto subParts = chunk.split(',', Qt::SkipEmptyParts);
				if (subParts.isEmpty()) continue;
				MindMapBranch br;
				br.title = subParts.first().trimmed().left(44);
				for (int j = 1; j < std::min<int>(5, subParts.size()); ++j) {
					br.children << subParts[j].trimmed().left(48);
				}
				tree.branches.push_back(std::move(br));
			}
		} else {
			const auto words = single.split(QRegularExpression(u"[,|/]\\s*"_q), Qt::SkipEmptyParts);
			if (words.size() > 1) {
				tree.rootTitle = words.first().trimmed().left(42);
				for (int i = 1; i < std::min<int>(7, words.size()); ++i) {
					tree.branches.push_back({ words[i].trimmed().left(44), {} });
				}
			} else {
				tree.rootTitle = single.left(44);
				tree.branches = {
					{ u"Цели и задачи"_q, { u"Ключевой результат"_q, u"Приоритеты"_q } },
					{ u"Этапы реализации"_q, { u"Подготовка"_q, u"Запуск и проверка"_q } },
					{ u"Ресурсы и риски"_q, { u"Инструменты"_q, u"Контроль качества"_q } },
				};
			}
		}
		return tree;
	}

	for (const auto &rawLine : lines) {
		int indent = 0;
		while (indent < rawLine.size() && (rawLine[indent] == ' ' || rawLine[indent] == '\t')) {
			++indent;
		}
		auto clean = rawLine.trimmed();
		clean.remove(QRegularExpression(u"^(?:[#*•\\-]+|\\d+[.)])\\s*"_q));
		clean = clean.trimmed();
		if (clean.isEmpty()) continue;

		if (tree.rootTitle.isEmpty()) {
			tree.rootTitle = clean.left(50);
			continue;
		}
		if ((indent >= 2 || rawLine.trimmed().startsWith(u"  "_q)) && !tree.branches.empty()) {
			if (tree.branches.back().children.size() < 4) {
				tree.branches.back().children << clean.left(48);
			}
		} else if (tree.branches.size() < 6) {
			const int colon = clean.indexOf(':');
			if (colon > 2 && colon < clean.size() - 2) {
				MindMapBranch b;
				b.title = clean.left(colon).trimmed().left(40);
				for (const auto &sub : clean.mid(colon + 1).split(',', Qt::SkipEmptyParts)) {
					if (b.children.size() < 4) b.children << sub.trimmed().left(44);
				}
				tree.branches.push_back(std::move(b));
			} else {
				tree.branches.push_back({ clean.left(44), {} });
			}
		} else if (tree.branches.back().children.size() < 4) {
			tree.branches.back().children << clean.left(48);
		}
	}
	if (tree.branches.empty()) {
		tree.branches.push_back({ u"Основные тезисы"_q, {} });
	}
	return tree;
}

[[nodiscard]] QString RenderMindMapMarkdown(const MindMapTree &tree) {
	QStringList md;
	md << u"# %1"_q.arg(tree.rootTitle);
	for (const auto &b : tree.branches) {
		md << u"- **%1**"_q.arg(b.title);
		for (const auto &c : b.children) {
			md << u"  - %1"_q.arg(c);
		}
	}
	return md.join('\n');
}

[[nodiscard]] QImage RenderMindMapCardImage(const MindMapTree &tree) {
	const int W = 1520;
	const int H = 960;
	QImage img(W, H, QImage::Format_ARGB32_Premultiplied);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setRenderHint(QPainter::TextAntialiasing, true);

	QLinearGradient bg(0, 0, W, H);
	bg.setColorAt(0.0, QColor(15, 18, 25));
	bg.setColorAt(1.0, QColor(22, 27, 38));
	p.fillRect(0, 0, W, H, bg);

	// Subtle grid dots
	p.setPen(QColor(255, 255, 255, 14));
	for (int gx = 40; gx < W; gx += 40) {
		for (int gy = 40; gy < H; gy += 40) {
			p.drawPoint(gx, gy);
		}
	}

	const std::array<QColor, 6> kPalette = {{
		QColor(56, 189, 248),  // Sky
		QColor(52, 211, 153),  // Emerald
		QColor(251, 191, 36),  // Amber
		QColor(167, 139, 250), // Violet
		QColor(251, 113, 133), // Rose
		QColor(96, 165, 250),  // Blue
	}};

	const QRectF centerRect(W / 2.0 - 155.0, H / 2.0 - 48.0, 310.0, 96.0);
	const QPointF centerPt = centerRect.center();

	const size_t n = tree.branches.size();
	const size_t leftCount = n / 2;
	const size_t rightCount = n - leftCount;

	QFont rootFont(u"Segoe UI"_q, 15, QFont::DemiBold);
	QFont branchFont(u"Segoe UI"_q, 12, QFont::DemiBold);
	QFont leafFont(u"Segoe UI"_q, 10, QFont::Normal);

	const auto drawBranchSide = [&](size_t startIdx, size_t count, bool isRight) {
		if (count == 0) return;
		for (size_t k = 0; k < count; ++k) {
			const size_t idx = startIdx + k;
			const auto &br = tree.branches[idx];
			const QColor accent = kPalette[idx % kPalette.size()];

			const double slotH = double(H - 140) / double(count);
			const double cy = 70.0 + slotH * (double(k) + 0.5);
			const double bx = isRight ? (W / 2.0 + 230.0) : (W / 2.0 - 230.0 - 250.0);
			const QRectF bRect(bx, cy - 30.0, 250.0, 60.0);

			// Smooth Bezier curve from center to branch
			const QPointF p0(isRight ? centerRect.right() : centerRect.left(), centerPt.y());
			const QPointF p3(isRight ? bRect.left() : bRect.right(), bRect.center().y());
			const double dx = (p3.x() - p0.x()) * 0.5;
			QPainterPath curve(p0);
			curve.cubicTo(QPointF(p0.x() + dx, p0.y()), QPointF(p3.x() - dx, p3.y()), p3);
			p.setPen(QPen(accent, 2.6));
			p.setBrush(Qt::NoBrush);
			p.drawPath(curve);

			// Branch card
			p.setBrush(QColor(26, 32, 46, 240));
			p.setPen(QPen(accent, 1.8));
			p.drawRoundedRect(bRect, 12.0, 12.0);
			p.setFont(branchFont);
			p.setPen(QColor(241, 245, 249));
			p.drawText(bRect.adjusted(12, 6, -12, -6), Qt::AlignCenter | Qt::TextWordWrap, br.title);

			// Child leaves
			const int m = int(br.children.size());
			for (int c = 0; c < m; ++c) {
				const double leafOffset = (double(c) - double(m - 1) / 2.0) * 42.0;
				const double ly = cy + leafOffset;
				const double lx = isRight ? (bRect.right() + 42.0) : (bRect.left() - 42.0 - 210.0);
				const QRectF lRect(lx, ly - 17.0, 210.0, 34.0);

				const QPointF lp0(isRight ? bRect.right() : bRect.left(), bRect.center().y());
				const QPointF lp3(isRight ? lRect.left() : lRect.right(), lRect.center().y());
				QPainterPath subCurve(lp0);
				subCurve.cubicTo(
					QPointF((lp0.x() + lp3.x()) * 0.5, lp0.y()),
					QPointF((lp0.x() + lp3.x()) * 0.5, lp3.y()),
					lp3);
				QColor softAccent = accent;
				softAccent.setAlpha(165);
				p.setPen(QPen(softAccent, 1.6));
				p.setBrush(Qt::NoBrush);
				p.drawPath(subCurve);

				p.setBrush(QColor(20, 25, 36, 230));
				p.setPen(QPen(QColor(51, 65, 85), 1.2));
				p.drawRoundedRect(lRect, 8.0, 8.0);
				p.setFont(leafFont);
				p.setPen(QColor(203, 213, 225));
				p.drawText(lRect.adjusted(10, 2, -10, -2), Qt::AlignVCenter | Qt::AlignLeft, br.children[c]);
			}
		}
	};

	drawBranchSide(0, rightCount, true);
	drawBranchSide(rightCount, leftCount, false);

	// Central root card
	p.setBrush(QColor(30, 41, 59));
	p.setPen(QPen(QColor(56, 189, 248), 2.5));
	p.drawRoundedRect(centerRect, 16.0, 16.0);
	p.setFont(rootFont);
	p.setPen(QColor(255, 255, 255));
	p.drawText(centerRect.adjusted(16, 10, -16, -10), Qt::AlignCenter | Qt::TextWordWrap, tree.rootTitle);

	// Subtle footer watermark
	p.setFont(QFont(u"Segoe UI"_q, 9));
	p.setPen(QColor(148, 163, 184, 150));
	p.drawText(QRectF(24, H - 34, W - 48, 22), Qt::AlignRight | Qt::AlignVCenter, u"MediaTok Mind-Map"_q);

	return img;
}

} // namespace

void ShowLocalAiHubBox(
		not_null<Window::SessionController*> controller,
		History *history) {
	const auto weakCtrl = base::make_weak(controller);
	const auto targetPeerId = history ? history->peer->id : controller->session().userPeerId();

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Локальный ИИ без облака (.localai)"_q));
		box->setWidth(st::boxWideWidth);

		const auto cfg = LoadWave26Config();
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(u"Подключает ваш локальный сервер Ollama или LM Studio (localhost:11434). Сообщения секретных и личных чатов никогда не покидают ваш ПК."_q),
			st::boxLabel));

		const auto endpointField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Локальный Endpoint (http://127.0.0.1:11434 или .../v1)"_q),
			cfg.value(u"ollamaEndpoint"_q).toString()));
		const auto modelField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Модель Ollama (напр. llama3.2, qwen2.5:7b, deepseek-r1)"_q),
			cfg.value(u"ollamaModel"_q).toString()));
		const auto lanOnlyCheck = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Строго только localhost / домашняя LAN (блокировать внешние IP)"_q,
			cfg.value(u"ollamaLanOnly"_q).toBool(true),
			st::defaultBoxCheckbox));

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Найти установленные модели из Ollama (/api/tags)"_q),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			auto base = endpointField->getLastText().trimmed();
			if (base.endsWith('/')) base.chop(1);
			if (base.endsWith(u"/v1"_q, Qt::CaseInsensitive)) base.chop(3);
			const QUrl parsedBase(base);
			const auto baseScheme = parsedBase.scheme().trimmed().toLower();
			if (!parsedBase.isValid() || (baseScheme != u"http"_q && baseScheme != u"https"_q)
				|| (lanOnlyCheck->checked() && !IsPrivateOrLoopbackHost(parsedBase))) {
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Заблокировано политикой приватности: разрешены только локальные адреса (127.0.0.1 / LAN)"_q);
				}
				return;
			}
			QNetworkRequest req(QUrl(base + u"/api/tags"_q));
			req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
			req.setTransferTimeout(5000);
			QPointer<QNetworkReply> r = Wave26Net().get(req);
			QObject::connect(r, &QNetworkReply::finished, [r, weakCtrl, b, modelField] {
				if (!r) return;
				r->deleteLater();
				const auto c = weakCtrl.get();
				if (!c) return;
				if (r->error() != QNetworkReply::NoError) {
					c->showToast(u"Ollama не отвечает на 127.0.0.1:11434 (запустите `ollama serve`)"_q);
					return;
				}
				const auto arr = QJsonDocument::fromJson(r->readAll()).object().value(u"models"_q).toArray();
				std::vector<QString> names;
				for (const auto &m : arr) {
					const auto name = m.toObject().value(u"name"_q).toString();
					if (!name.isEmpty()) names.push_back(name);
				}
				if (names.empty()) {
					c->showToast(u"Ollama запущена, но список моделей пуст (`ollama pull llama3.2`)"_q);
					return;
				}
				if (b) {
					modelField->setText(names.front());
				}
				c->showToast(u"Найдено локальных моделей: %1 (выбрана %2)"_q.arg(names.size()).arg(names.front()));
			});
		});

		const auto promptField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Быстрый запрос к локальному ИИ..."_q)));
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Выполнить запрос локально"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			auto next = LoadWave26Config();
			next.insert(u"ollamaEndpoint"_q, endpointField->getLastText().trimmed());
			next.insert(u"ollamaModel"_q, modelField->getLastText().trimmed());
			next.insert(u"ollamaLanOnly"_q, lanOnlyCheck->checked());
			SaveWave26Config(next);

			const auto q = promptField->getLastText().trimmed();
			if (q.isEmpty()) return;
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Локальный ИИ думает..."_q);
			}
			QueryLocalOllamaAsync(q, [weakCtrl, targetPeerId](QString ans, QString err) {
				const auto c = weakCtrl.get();
				if (!c) return;
				if (!err.isEmpty()) {
					c->show(Ui::MakeInformBox(err));
					return;
				}
				c->show(Box([=](not_null<Ui::GenericBox*> rbox) {
					rbox->setTitle(rpl::single(u"Ответ Local AI"_q));
					rbox->setWidth(st::boxWideWidth);
					rbox->addRow(object_ptr<Ui::FlatLabel>(rbox, rpl::single(ans), st::boxLabel));
					rbox->addButton(rpl::single(u"В чат"_q), [=] {
						if (const auto cNow = weakCtrl.get()) {
							if (const auto p = cNow->session().data().peerLoaded(targetPeerId)) {
								SendTextToHistory(p->owner().history(p), ans);
							}
						}
						rbox->closeBox();
					});
					rbox->addLeftButton(rpl::single(u"Закрыть"_q), [=] { rbox->closeBox(); });
				}));
			});
		});

		box->addButton(tr::lng_settings_save(), [=] {
			auto next = LoadWave26Config();
			next.insert(u"ollamaEndpoint"_q, endpointField->getLastText().trimmed());
			next.insert(u"ollamaModel"_q, modelField->getLastText().trimmed());
			next.insert(u"ollamaLanOnly"_q, lanOnlyCheck->checked());
			SaveWave26Config(next);
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Настройки Local AI сохранены"_q);
			}
			box->closeBox();
		});
		box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

void ShowMindMapGeneratorBox(
		not_null<Window::SessionController*> controller,
		History *history,
		const QString &initialTopic,
		HistoryItem *replyItem) {
	QString seedText = initialTopic.trimmed();
	if (seedText.isEmpty() && replyItem) {
		seedText = replyItem->originalText().text.trimmed();
	}
	if (seedText.isEmpty() && history) {
		QStringList recent;
		for (auto bIt = history->blocks.rbegin(); bIt != history->blocks.rend() && recent.size() < 6; ++bIt) {
			const auto &msgs = (*bIt)->messages;
			for (auto mIt = msgs.rbegin(); mIt != msgs.rend() && recent.size() < 6; ++mIt) {
				const auto t = (*mIt)->data()->originalText().text.trimmed();
				if (!t.isEmpty() && !t.startsWith('.')) {
					recent.prepend(t.left(80));
				}
			}
		}
		if (!recent.isEmpty()) {
			seedText = history->peer->shortName() + u"\n"_q + recent.join('\n');
		}
	}
	if (seedText.isEmpty()) {
		seedText = u"Проект MediaTok\nАрхитектура: C++20 Qt6, Swift iOS, Kotlin Android\nБезопасность: Ed25519 подписи, защита от UAF, локальный ИИ\nФинансы: TON, Stars X-Ray, NetWorth портфель\nИнтерфейс: OLED шрифты, Webtoon лента, 4K аватары"_q;
	}

	const auto weakCtrl = base::make_weak(controller);
	const auto targetPeerId = history ? history->peer->id : controller->session().userPeerId();

	const auto presentPreview = [=](const MindMapTree &tree) {
		const auto ctrl = weakCtrl.get();
		if (!ctrl) return;
		const QImage cardImg = RenderMindMapCardImage(tree);
		const QString mdText = RenderMindMapMarkdown(tree);

		ctrl->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Mind-Map схема (.mindmap)"_q));
			box->setWidth(st::boxWideWidth);

			auto imgHolder = object_ptr<Ui::RpWidget>(box);
			const int dispW = st::boxWideWidth - 24;
			const int dispH = int(dispW * double(cardImg.height()) / double(cardImg.width()));
			imgHolder->resize(dispW, dispH);
			auto *lay = new QVBoxLayout(imgHolder.data());
			lay->setContentsMargins(0, 0, 0, 0);
			auto *lbl = new QLabel(imgHolder.data());
			lbl->setPixmap(QPixmap::fromImage(cardImg.scaled(dispW, dispH, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
			lbl->setAlignment(Qt::AlignCenter);
			lay->addWidget(lbl);
			box->addRow(std::move(imgHolder));

			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"Скопировать схему в формате Markdown"_q), st::infoProfileButton
			))->setClickedCallback([=] {
				if (auto *cb = QGuiApplication::clipboard()) {
					cb->setText(mdText);
				}
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Markdown-схема скопирована"_q);
				}
			});

			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"Скопировать PNG-карточку в буфер обмена"_q), st::infoProfileButton
			))->setClickedCallback([=] {
				if (auto *cb = QGuiApplication::clipboard()) {
					cb->setImage(cardImg);
				}
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"PNG-карточка Mind-Map скопирована"_q);
				}
			});

			box->addButton(rpl::single(u"Отправить PNG в чат"_q), [=] {
				if (const auto c = weakCtrl.get()) {
					if (const auto dest = c->session().data().peerLoaded(targetPeerId)) {
						SendQImageToHistory(&c->session(), dest->owner().history(dest), cardImg, u"Mind-Map: %1"_q.arg(tree.rootTitle));
					}
				}
				box->closeBox();
			});
			box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
	};

	if (!initialTopic.trimmed().isEmpty() || replyItem != nullptr) {
		presentPreview(ParseMindMapFromText(seedText));
		return;
	}

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Генератор Mind-Map (.mindmap)"_q));
		box->setWidth(st::boxWideWidth);
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(u"Введите тему или многострочный список (первая строка — центр схемы, строки «Ветка: подпункт 1, подпункт 2» — узлы):"_q),
			st::boxLabel));
		const auto field = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			Ui::InputField::Mode::MultiLine,
			rpl::single(u"Центральная тема\nВетка 1: пункт А, пункт Б"_q),
			seedText));
		box->addButton(rpl::single(u"Построить PNG + Markdown"_q), [=] {
			const auto raw = field->getLastText().trimmed();
			box->closeBox();
			presentPreview(ParseMindMapFromText(raw));
		});
		box->addLeftButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

// MARK: - Continuous Vertical Manga/Webtoon Strip Viewer (.webtoon #1875)

void ShowWebtoonReaderBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer,
		HistoryItem *startItem) {
	const auto targetPeer = peer
		? not_null<PeerData*>(peer)
		: (startItem ? startItem->history()->peer : not_null<PeerData*>(controller->session().user().get()));
	const auto history = targetPeer->owner().history(targetPeer);
	const auto weakCtrl = base::make_weak(controller);
	const auto weakSession = base::make_weak(&controller->session());

	std::vector<std::pair<not_null<PhotoData*>, FullMsgId>> photos;
	std::unordered_set<uint64> seenPhotoIds;
	for (const auto &block : history->blocks) {
		for (const auto &elem : block->messages) {
			const auto item = elem->data();
			if (const auto media = item->media()) {
				if (const auto p = media->photo(); p && !p->isNull()) {
					if (seenPhotoIds.insert(p->id).second) {
						photos.push_back({ p, item->fullId() });
					}
				}
			}
		}
	}

	const auto openStripWithPhotos = [=](std::vector<std::pair<not_null<PhotoData*>, FullMsgId>> items) {
		const auto ctrl = weakCtrl.get();
		if (!ctrl) return;
		if (items.empty()) {
			ctrl->showToast(u"В этом чате пока нет изображений для ленты .webtoon"_q);
			return;
		}

		ctrl->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Webtoon-лента (%1 стр. без зазоров)"_q.arg(items.size())));
			box->setWidth(st::boxWideWidth);

			auto outerWrap = object_ptr<Ui::RpWidget>(box);
			const int viewerW = st::boxWideWidth - 16;
			const int viewerH = 580;
			outerWrap->resize(viewerW, viewerH);

			auto *outerLayout = new QVBoxLayout(outerWrap.data());
			outerLayout->setContentsMargins(0, 0, 0, 0);
			outerLayout->setSpacing(4);

			auto *scroll = new QScrollArea(outerWrap.data());
			scroll->setWidgetResizable(true);
			scroll->setFrameShape(QFrame::NoFrame);
			scroll->setStyleSheet(u"QScrollArea { background: #0b0d12; border: none; }"_q);

			auto *stripContainer = new QWidget(scroll);
			stripContainer->setStyleSheet(u"background: #0b0d12;"_q);
			auto *stripLayout = new QVBoxLayout(stripContainer);
			stripLayout->setContentsMargins(0, 0, 0, 0);
			stripLayout->setSpacing(0); // Zero gap between pages!

			auto mediaViews = std::make_shared<std::vector<std::shared_ptr<Data::PhotoMedia>>>();
			auto pageLabels = std::make_shared<std::vector<QPointer<QLabel>>>();
			auto pageLoaded = std::make_shared<std::vector<bool>>(items.size(), false);
			const int pageWidth = viewerW - 22;

			size_t pageIdx = 0;
			for (const auto &[photo, originId] : items) {
				auto view = photo->createMediaView();
				photo->load(originId);
				mediaViews->push_back(view);

				auto *lbl = new QLabel(stripContainer);
				lbl->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
				lbl->setContentsMargins(0, 0, 0, 0);
				lbl->setStyleSheet(u"margin: 0px; padding: 0px; border: none; background: #0b0d12; color: #64748b;"_q);
				if (const auto img = view->image(Data::PhotoSize::Large)) {
					const auto qimg = img->original();
					const int scaledH = std::max(1, int(qimg.height() * double(pageWidth) / std::max(1, qimg.width())));
					lbl->setPixmap(QPixmap::fromImage(qimg.scaled(pageWidth, scaledH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
					(*pageLoaded)[pageIdx] = true;
				} else {
					lbl->setMinimumHeight(180);
					lbl->setText(u"Загрузка страницы..."_q);
				}
				stripLayout->addWidget(lbl);
				pageLabels->push_back(QPointer<QLabel>(lbl));
				++pageIdx;
			}
			stripLayout->addStretch(0);
			scroll->setWidget(stripContainer);
			outerLayout->addWidget(scroll);
			box->addRow(std::move(outerWrap));

			// Poll downloading high-res pages smoothly until all loaded or box closed
			auto *refreshTimer = new QTimer(scroll);
			refreshTimer->setInterval(450);
			QObject::connect(refreshTimer, &QTimer::timeout, scroll, [=] {
				if (!weakSession.get()) {
					refreshTimer->stop();
					return;
				}
				bool anyPending = false;
				for (size_t i = 0; i < mediaViews->size(); ++i) {
					const auto lbl = (*pageLabels)[i];
					if (!lbl || (*pageLoaded)[i]) continue;
					if (const auto img = (*mediaViews)[i]->image(Data::PhotoSize::Large)) {
						const auto qimg = img->original();
						const int scaledH = std::max(1, int(qimg.height() * double(pageWidth) / std::max(1, qimg.width())));
						lbl->setMinimumHeight(0);
						lbl->setText(QString());
						lbl->setPixmap(QPixmap::fromImage(qimg.scaled(pageWidth, scaledH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
						(*pageLoaded)[i] = true;
					} else {
						anyPending = true;
					}
				}
				if (!anyPending) {
					refreshTimer->stop();
				}
			});
			refreshTimer->start();

			box->addButton(rpl::single(u"Закрыть ленту"_q), [=] { box->closeBox(); });
		}));
	};

	if (photos.size() >= 3) {
		openStripWithPhotos(std::move(photos));
		return;
	}

	// Fetch up to 50 photos from server if local history slice has few loaded
	const auto peerId = targetPeer->id;
	controller->showToast(u"Загружаю изображения чата для ленты .webtoon..."_q);
	controller->session().api().request(MTPmessages_Search(
		MTP_flags(0),
		targetPeer->input(),
		MTP_string(),
		MTPInputPeer(),
		MTPInputPeer(),
		MTPVector<MTPReaction>(),
		MTP_int(0),
		MTP_inputMessagesFilterPhotos(),
		MTP_int(0),
		MTP_int(0),
		MTP_int(0),
		MTP_int(0),
		MTP_int(50),
		MTP_int(0),
		MTP_int(0),
		MTP_long(0)
	)).done([=](const MTPmessages_Messages &res) {
		const auto s = weakSession.get();
		if (!s) return;
		std::vector<std::pair<not_null<PhotoData*>, FullMsgId>> serverPhotos;
		const auto parseVec = [&](const QVector<MTPMessage> &vec) {
			for (auto it = vec.rbegin(); it != vec.rend(); ++it) {
				it->match([&](const MTPDmessage &m) {
					if (!m.vmedia()) return;
					m.vmedia()->match([&](const MTPDmessageMediaPhoto &mp) {
						if (const auto rawP = mp.vphoto()) {
							const auto pd = s->data().processPhoto(*rawP);
							if (!pd->isNull()) {
								serverPhotos.push_back({ pd, FullMsgId(peerId, MsgId(m.vid().v)) });
							}
						}
					}, [](const auto &) {});
				}, [](const auto &) {});
			}
		};
		res.match(
			[&](const MTPDmessages_messages &d) { parseVec(d.vmessages().v); },
			[&](const MTPDmessages_messagesSlice &d) { parseVec(d.vmessages().v); },
			[&](const MTPDmessages_channelMessages &d) { parseVec(d.vmessages().v); },
			[](const auto &) {});
		openStripWithPhotos(serverPhotos.empty() ? photos : serverPhotos);
	}).fail([=](const MTP::Error &) {
		openStripWithPhotos(photos);
	}).send();
}

// MARK: - OLED Font Weight, Hide Edited, Media Radius Sync & Bubble Link Color (#1870-#1890)

void ShowUiVisualTweaksBox(not_null<Window::SessionController*> controller) {
	const auto weakCtrl = base::make_weak(controller);

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"OLED-типографика и Визуал чата"_q));
		box->setWidth(st::boxWideWidth);

		const auto cfg = LoadWave26Config();

		// #1870 OLED Font Weight selector
		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Толщина шрифта под OLED (#1870)"_q));
		struct WeightPreset {
			const char *label;
			const char *family;
		};
		constexpr std::array<WeightPreset, 4> kWeights = {{
			{ "Light (Тонкий OLED — Segoe UI Light)", "Segoe UI Light" },
			{ "Regular (Стандартный системный)", "" },
			{ "Medium (Средний — Yu Gothic UI Semibold / Onest)", "Yu Gothic UI Semibold" },
			{ "Semibold (Полужирный — Segoe UI Semibold)", "Segoe UI Semibold" },
		}};
		const auto curFamily = Core::App().settings().customFontFamily();
		for (const auto &w : kWeights) {
			const auto fam = QString::fromUtf8(w.family);
			const bool active = (curFamily == fam);
			const auto title = active
				? (QString::fromUtf8(w.label) + u" [Активен]"_q)
				: QString::fromUtf8(w.label);
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(title), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
				Core::App().settings().setCustomFontFamily(fam);
				Local::writeSettings();
				if (b) b->closeBox();
				if (const auto c = weakCtrl.get()) {
					c->show(Ui::MakeConfirmBox({
						.text = u"Толщина шрифта OLED сохранена. Перезапустить MediaTok сейчас, чтобы применить ко всем окнам?"_q,
						.confirmed = [](Fn<void()> &&close) { close(); Core::Restart(); },
						.confirmText = u"Перезапустить"_q,
						.cancelText = u"Позже"_q,
					}));
				}
			});
		}

		// #1882 Contrast Link Colors in Bubbles
		Ui::AddSkip(box->verticalLayout());
		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Контрастный цвет ссылок в пузырях (#1882)"_q));
		struct LinkColorPreset {
			const char *name;
			const char *hex;
		};
		constexpr std::array<LinkColorPreset, 5> kLinkColors = {{
			{ "По умолчанию (из темы)", "" },
			{ "Яркий Небесный (#38BDF8)", "#38BDF8" },
			{ "Изумрудный Неон (#34D399)", "#34D399" },
			{ "Тёплый Янтарь (#FBBF24)", "#FBBF24" },
			{ "Мягкая Лаванда (#A78BFA)", "#A78BFA" },
		}};
		const auto linkHexField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"#HEX цвет ссылок в пузырях (пусто = стандартный)"_q),
			cfg.value(u"bubbleLinkHex"_q).toString()));
		for (const auto &lc : kLinkColors) {
			const auto hexStr = QString::fromUtf8(lc.hex);
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(QString::fromUtf8(lc.name)), st::infoProfileButton
			))->setClickedCallback([=] {
				linkHexField->setText(hexStr);
			});
		}

		// #1885 Hide edited label & #1890 Sync media corner radius with bubble radius
		Ui::AddSkip(box->verticalLayout());
		const auto hideEditedCheck = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Локально скрывать метку «изменено / edited» в чатах (#1885)"_q,
			cfg.value(u"hideEditedLabel"_q).toBool(false),
			st::defaultBoxCheckbox));
		const auto syncRadiusCheck = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			u"Синхронизировать радиус скругления фото/видео с пузырями (#1890)"_q,
			cfg.value(u"syncMediaRadius"_q).toBool(false),
			st::defaultBoxCheckbox));

		box->addButton(tr::lng_settings_save(), [=] {
			auto next = LoadWave26Config();
			next.insert(u"hideEditedLabel"_q, hideEditedCheck->checked());
			next.insert(u"syncMediaRadius"_q, syncRadiusCheck->checked());
			next.insert(u"bubbleLinkHex"_q, linkHexField->getLastText().trimmed());
			SaveWave26Config(next);
			Ui::SetAppliedBubbleRadius(AyuSettings::getInstance().messageBubbleRadius());
			Window::Theme::Background()->appliedEditedPalette();
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Визуальные настройки чата применены"_q);
			}
			box->closeBox();
		});
		box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

// MARK: - Unified Hub & Incoming/Outgoing Routers (Waves 26-27)

void ShowWave26_27HubBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer) {
	const auto weakCtrl = base::make_weak(controller);
	const auto targetPeer = peer ? peer : controller->session().user().get();
	const auto targetPeerId = targetPeer->id;

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"MediaTok Waves 26–27 — Pro, Контроль и Студия"_q));
		box->setWidth(st::boxWideWidth);

		const auto addCat = [&](const QString &t) {
			box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(t), st::boxDividerLabel));
		};
		const auto addBtn = [&](const QString &title, Fn<void(not_null<Window::SessionController*>, PeerData*)> fn) {
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(title), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
				if (b) b->closeBox();
				if (const auto c = weakCtrl.get()) {
					fn(c, c->session().data().peerLoaded(targetPeerId));
				}
			});
		};

		addCat(u"КОШЕЛЬКИ, ПОДАРКИ И ФИНАНСЫ"_q);
		addBtn(u"Tonkeeper — Нативный кошелёк 1:1 (.tonkeeper)"_q, [](auto c, auto p) { ShowTonkeeperWalletBox(c, p); });
		addBtn(u"Мульти-хаб кошельков: Gram, CryptoBot @send, xRocket (.wallets)"_q, [](auto c, auto p) { ShowCryptoWalletsHubBox(c, p); });
		addBtn(u"Кошелёк Gram @gram — Визуал + Рил (.gram)"_q, [](auto c, auto p) { ShowCryptoWalletSuiteBox(c, p, CryptoWalletProvider::Gram); });
		addBtn(u"CryptoBot @send — Визуал + Рил (.send)"_q, [](auto c, auto p) { ShowCryptoWalletSuiteBox(c, p, CryptoWalletProvider::CryptoBot); });
		addBtn(u"xRocket @xrocket — Визуал + Рил (.xrocket)"_q, [](auto c, auto p) { ShowCryptoWalletSuiteBox(c, p, CryptoWalletProvider::XRocket); });
		addBtn(u"MediaTok Pro Hub + Триал 72ч + Подарки mt-gift-pro:// (.pro)"_q, [](auto c, auto p) { ShowMediaTokProHubBox(c, p); });
		addBtn(u"Owner God-Mode Panel — Выпуск Ed25519 ключей (.godmode)"_q, [](auto c, auto p) { ShowOwnerGodModeBox(c, p); });
		addBtn(u"Финансы и проверка ID ботов @send/@xrocket/@tribute (.finance)"_q, [](auto c, auto p) { ShowFinanceHubBox(c, p); });
		addBtn(u"Живые курсы TON / USDT / Stars Fragment vs Store (.p2p)"_q, [](auto c, auto) { ShowP2PRatesBox(c); });
		addBtn(u"Оценка стоимости профиля: подарки + NFT + +888 + @username (.networth)"_q, [](auto c, auto p) { ShowProfileNetWorthBox(c, p); });
		addBtn(u"Вишлист подарков и копилка в TON (.wishlist)"_q, [](auto c, auto p) { ShowGiftWishlistBox(c, p); });

		addCat(u"БЕЗОПАСНОСТЬ, ФИЛЬТРЫ И ПРОКСИ"_q);
		addBtn(u"Анти-Казино щит и Фильтр слов (.anticasino)"_q, [](auto c, auto) { ShowAntiCasinoAndKeywordsBox(c); });
		addBtn(u"Встроенные рабочие прокси MTProto в 1 клик (.proxy)"_q, [](auto c, auto) { ShowBuiltInProxiesBox(c); });
		addBtn(u"Сторож кодов 777000 и Session Lockdown + Вайтлист (.lockdown)"_q, [](auto c, auto) { ShowSessionLockdownBox(c); });
		addBtn(u"Авто-зеркалирование каналов с обходом noforwards (.livemirror)"_q, [](auto c, auto p) { ShowLiveMirrorBox(c, p); });
		addBtn(u"Вечный локальный архив действий модераторов (.adminlog)"_q, [](auto c, auto p) { ShowEternalAdminLogBox(c, p); });
		addBtn(u"Сканер и очистка удалённых аккаунтов «собачек» (.cleanaccs)"_q, [](auto c, auto) { ShowCleanDeletedAccountsBox(c); });
		addBtn(u"Журнал фантомного набора текста/ГС (.phantom)"_q, [](auto c, auto p) { ShowPhantomTypingLogBox(c, p); });
		addBtn(u"Автопилот розыгрышей с авто-отпиской (.giveaways)"_q, [](auto c, auto p) { ShowGiveawayAutopilotBox(c); });

		addCat(u"ЛОКАЛЬНЫЙ ИИ, MIND-MAP И WEBTOON"_q);
		addBtn(u"Локальный ИИ Ollama / localhost:11434 без облака (.localai)"_q, [](auto c, auto p) {
			ShowLocalAiHubBox(c, p ? p->owner().history(p).get() : nullptr);
		});
		addBtn(u"Генератор визуальных схем Mind-Map в PNG и Markdown (.mindmap)"_q, [](auto c, auto p) {
			ShowMindMapGeneratorBox(c, p ? p->owner().history(p).get() : nullptr);
		});
		addBtn(u"Непрерывная вертикальная лента картинок (.webtoon)"_q, [](auto c, auto p) { ShowWebtoonReaderBox(c, p); });
		addBtn(u"OLED-толщина шрифта, скрытие edited, радиус медиа и ссылки"_q, [](auto c, auto) { ShowUiVisualTweaksBox(c); });

		box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

void OnWave26_27IncomingMessage(not_null<HistoryItem*> item) {
	if (item->out() || !item->isRegular() || item->id <= 0) {
		return;
	}
	const auto peer = item->history()->peer;
	const auto chatDid = VisualDialogId(peer);
	if (const auto fromPeer = item->from()) {
		ClearPhantomTypingForSender(chatDid, VisualDialogId(fromPeer));
	}

	// #1749 Watchdog for login codes from Telegram Service Notifications (777000)
	if (chatDid == 777000 && !item->out()) {
		const auto msgAgeSec = base::unixtime::now() - item->date();
		// Only alert on brand-new live codes (<90s old), never on history synced when opening the app!
		if (msgAgeSec >= -30 && msgAgeSec <= 90) {
			const auto text = item->originalText().text;
			static const QRegularExpression kLoginCodeRe(
				u"(?:Login code|Код для входа|код подтверждения)[^0-9]{0,24}(\\d{5})"_q,
				QRegularExpression::CaseInsensitiveOption);
			if (kLoginCodeRe.match(text).hasMatch()) {
				EnsureFastCache();
				if (!FastCache().autoLockdown777000) {
					return;
				}
				const auto msgKey = u"%1_%2"_q.arg(VisualDialogId(peer->session().user())).arg(item->id.bare);
				auto cfgSeen = LoadWave26Config();
				const auto lastSeenKey = cfgSeen.value(u"lastSeen777000MsgKey"_q).toString();
				if (lastSeenKey == msgKey) {
					return;
				}
				cfgSeen.insert(u"lastSeen777000MsgKey"_q, msgKey);
				SaveWave26Config(cfgSeen);

				const auto nowUnix = QDateTime::currentSecsSinceEpoch();
				if (FastCache().lockdownPausedUntilUnix > nowUnix) {
					return;
				}
				auto &session = peer->session();
				if (const auto win = Core::App().activePrimaryWindow()) {
					if (const auto ctrl = win->sessionController()) {
						const auto weakCtrl = base::make_weak(ctrl);
						const auto weakSess = base::make_weak(&session);
						// Never auto-kick sessions silently before explicit user confirmation!
						ctrl->show(Ui::MakeConfirmBox({
							.text = u"ТРЕВОГА БЕЗОПАСНОСТИ (#1749)\n\n"
								"От Telegram (777000) только что поступил код входа в аккаунт.\n"
								"Никакие сессии не сброшены автоматически.\n\n"
								"Если это ВЫ входите с другого клиента — нажмите «Это я (пауза 15м)».\n"
								"Если это НЕ вы — нажмите «Session Lockdown» (сброс доступен, если текущей сессии >24ч)."_q,
							.confirmed = [=](Fn<void()> &&close) {
								close();
								if (const auto s = weakSess.get()) {
									SweepFreshForeignSessions(s, 3600, weakCtrl);
								}
							},
							.cancelled = [=](Fn<void()> &&close) {
								auto cfg = LoadWave26Config();
								cfg.insert(u"lockdownPausedUntilUnix"_q, double(QDateTime::currentSecsSinceEpoch() + 900));
								SaveWave26Config(cfg);
								if (const auto c = weakCtrl.get()) {
									c->showToast(u"Lockdown на паузе 15 мин — вход с другого устройства разрешён"_q);
								}
								close();
							},
							.confirmText = u"Session Lockdown"_q,
							.cancelText = u"Это я (пауза 15м)"_q,
							.confirmStyle = &st::attentionBoxButton,
							.title = u"Перехват кода входа 777000"_q,
						}));
					}
				}
			}
		}
	}

	if (!peer->isUser() && IsAntiCasinoOrKeywordBlocked(item->originalText().text)) {
		const auto fullId = item->fullId();
		const auto weakSess = base::make_weak(&peer->session());
		base::call_delayed(crl::time(50), &peer->session(), [=] {
			if (const auto s = weakSess.get()) {
				if (const auto it = s->data().message(fullId)) {
					it->destroy();
				}
			}
		});
		return;
	}

	ProcessLiveMirrorIncoming(item);
	ProcessGiveawayIncoming(item);
}

bool HandleWave26_27OutgoingText(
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

	if (HandleCryptoWalletOutgoingCommand(controller, message, cmd, rest)) {
		return true;
	}
	if (cmd == u".waves26"_q || cmd == u".waves27"_q || cmd == u".w26"_q || cmd == u".w27"_q) {
		ShowWave26_27HubBox(controller, peer);
		return true;
	}
	if (cmd == u".typewriter"_q || cmd == u".tw"_q) {
		RunTypewriterMessage(controller, message, rest);
		return true;
	}
	if (cmd == u".livemirror"_q) {
		ShowLiveMirrorBox(controller, peer);
		return true;
	}
	if (cmd == u".hidetag"_q) {
		RunHideTagCommand(controller, message, rest);
		return true;
	}
	if (cmd == u".purge"_q) {
		RunPurgeCommand(controller, message, rest);
		return true;
	}
	if (cmd == u".editlast"_q || cmd == u".e"_q) {
		RunEditLastOwnMessage(controller, history, rest);
		return true;
	}
	if (cmd == u".cleanaccs"_q) {
		ShowCleanDeletedAccountsBox(controller);
		return true;
	}
	if (cmd == u".vip"_q) {
		PeerData *vipTarget = peer;
		if (message.action.replyTo.messageId) {
			if (const auto rItem = session->data().message(message.action.replyTo.messageId)) {
				vipTarget = rItem->from();
			}
		}
		ToggleVipPeer(controller, vipTarget);
		return true;
	}
	if (cmd == u".readpush"_q) {
		ToggleReadPushPeer(controller, peer);
		return true;
	}
	if (cmd == u".phantom"_q) {
		ShowPhantomTypingLogBox(controller, peer);
		return true;
	}
	if (cmd == u".adminlog"_q) {
		ShowEternalAdminLogBox(controller, peer);
		return true;
	}
	if (cmd == u".anticasino"_q || cmd == u".keywords"_q) {
		ShowAntiCasinoAndKeywordsBox(controller);
		return true;
	}
	if (cmd == u".proxy"_q || cmd == u".proxies"_q) {
		ShowBuiltInProxiesBox(controller);
		return true;
	}
	if (cmd == u".lockdown"_q) {
		ShowSessionLockdownBox(controller);
		return true;
	}
	if (cmd == u".killbio"_q) {
		if (Core::App().domain().local().hasLocalPasscode()) {
			Core::App().lockByPasscode();
		} else {
			controller->showToast(u"Для мгновенной блокировки .killbio задайте локальный код-пароль в Настройках Конфиденциальности"_q);
		}
		return true;
	}
	if (cmd == u".giveaways"_q) {
		ShowGiveawayAutopilotBox(controller);
		return true;
	}
	if (cmd == u".pro"_q || cmd == u".prohub"_q) {
		ShowMediaTokProHubBox(controller, peer);
		return true;
	}
	if (cmd == u".godmode"_q) {
		ShowOwnerGodModeBox(controller, peer);
		return true;
	}
	if (cmd == u".activate"_q) {
		QString tokenCand = rest;
		if (tokenCand.isEmpty() && message.action.replyTo.messageId) {
			if (const auto rItem = session->data().message(message.action.replyTo.messageId)) {
				tokenCand = ExtractProGiftTokenFromText(rItem->originalText().text);
			}
		}
		if (tokenCand.isEmpty()) {
			if (const auto *cb = QGuiApplication::clipboard()) {
				tokenCand = ExtractProGiftTokenFromText(cb->text());
			}
		}
		if (tokenCand.isEmpty()) {
			ShowMediaTokProHubBox(controller, peer);
		} else {
			ActivateProTokenInteractive(controller, tokenCand);
		}
		return true;
	}
	if (cmd == u".stars"_q) {
		bool ok = false;
		const uint64 count = rest.trimmed().toULongLong(&ok);
		controller->showToast(FormatStarsComparisonBadge(ok && count > 0 ? count : 100), 5000);
		return true;
	}
	if (cmd == u".xray"_q) {
		if (message.action.replyTo.messageId) {
			if (const auto rItem = session->data().message(message.action.replyTo.messageId)) {
				ShowPaidPostXRayBox(controller, rItem);
				return true;
			}
		}
		controller->showToast(u"Ответьте командой .xray на платный пост (или нажмите ПКМ -> Рентген платного поста)"_q);
		return true;
	}
	if (cmd == u".networth"_q) {
		PeerData *nwTarget = peer;
		if (message.action.replyTo.messageId) {
			if (const auto rItem = session->data().message(message.action.replyTo.messageId)) {
				nwTarget = rItem->from();
			}
		}
		ShowProfileNetWorthBox(controller, nwTarget);
		return true;
	}
	if (cmd == u".wishlist"_q) {
		ShowGiftWishlistBox(controller, peer);
		return true;
	}
	if (cmd == u".p2p"_q) {
		ShowP2PRatesBox(controller);
		return true;
	}
	if (cmd == u".finance"_q) {
		ShowFinanceHubBox(controller, peer);
		return true;
	}
	if (cmd == u".avatardate"_q) {
		PeerData *avTarget = peer;
		if (message.action.replyTo.messageId) {
			if (const auto rItem = session->data().message(message.action.replyTo.messageId)) {
				avTarget = rItem->from();
			}
		}
		ShowAvatarDatesBox(controller, avTarget);
		return true;
	}
	if (cmd == u".cropscreen"_q) {
		HistoryItem *rItem = message.action.replyTo.messageId
			? session->data().message(message.action.replyTo.messageId)
			: nullptr;
		ShowScreenshotPrivacyStudioBox(controller, rItem, true);
		return true;
	}
	if (cmd == u".blurpii"_q) {
		HistoryItem *rItem = message.action.replyTo.messageId
			? session->data().message(message.action.replyTo.messageId)
			: nullptr;
		ShowScreenshotPrivacyStudioBox(controller, rItem, false);
		return true;
	}
	if (cmd == u".smartdraft"_q) {
		static const std::array<std::pair<const char*, const char*>, 5> kTemplates = {{
			{ "Согласование", "Добрый день! Направляю материалы на согласование. Подскажите, когда будет удобно обсудить детали?" },
			{ "Реквизиты / Счёт", "Здравствуйте! Направляю актуальные реквизиты. Пожалуйста, пришлите чек после проведения оплаты." },
			{ "Итоги созвона", "Коллеги, резюмирую договорённости по итогам встречи:\n1. \n2. \nДедлайн: " },
			{ "Вежливый отказ", "Благодарю за предложение! На текущий момент мы сфокусированы на других задачах, вернёмся к вопросу позже." },
			{ "Статус задачи", "Обновление по задаче: основной этап завершён, сейчас на финальной проверке." },
		}};
		const auto weakCtrl = base::make_weak(controller);
		const auto targetPeerId = peer->id;
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Деловые шаблоны (.smartdraft)"_q));
			for (const auto &[title, body] : kTemplates) {
				const auto tStr = QString::fromUtf8(title);
				const auto bStr = QString::fromUtf8(body);
				box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
					box, rpl::single(tStr), st::infoProfileButton
				))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
					if (auto *cb = QGuiApplication::clipboard()) cb->setText(bStr);
					if (const auto c = weakCtrl.get()) {
						if (const auto dest = c->session().data().peerLoaded(targetPeerId)) {
							SendTextToHistory(dest->owner().history(dest), bStr);
						}
					}
					if (b) b->closeBox();
				});
			}
			box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
		return true;
	}
	if (cmd == u".localai"_q || cmd == u".localai!"_q) {
		const bool silentPopup = (cmd == u".localai!"_q);
		if (rest.isEmpty()) {
			ShowLocalAiHubBox(controller, history);
			return true;
		}
		QString finalPrompt = rest;
		if (rest.toLower().startsWith(u"tldr"_q)) {
			QStringList msgs;
			for (auto bIt = history->blocks.rbegin(); bIt != history->blocks.rend() && msgs.size() < 40; ++bIt) {
				const auto &mVec = (*bIt)->messages;
				for (auto mIt = mVec.rbegin(); mIt != mVec.rend() && msgs.size() < 40; ++mIt) {
					const auto it = (*mIt)->data();
					const auto txt = it->originalText().text.trimmed();
					if (!txt.isEmpty()) {
						msgs.prepend(u"%1: %2"_q.arg(it->from()->shortName(), txt.left(200)));
					}
				}
			}
			finalPrompt = u"Сделай краткую структурированную выжимку переписки на русском языке:\n\n"_q + msgs.join('\n');
		} else if (message.action.replyTo.messageId) {
			if (const auto rItem = session->data().message(message.action.replyTo.messageId)) {
				finalPrompt = u"Контекст: «%1»\n\nЗапрос: %2"_q.arg(rItem->originalText().text.left(600), rest);
			}
		}
		const auto weakCtrl = base::make_weak(controller);
		const auto peerId = peer->id;
		controller->showToast(u"Запрос к локальному ИИ (127.0.0.1)..."_q);
		QueryLocalOllamaAsync(finalPrompt, [=](QString ans, QString err) {
			const auto c = weakCtrl.get();
			if (!c) return;
			if (!err.isEmpty()) {
				c->show(Ui::MakeInformBox(err));
				return;
			}
			if (silentPopup) {
				c->show(Ui::MakeInformBox(ans));
			} else if (const auto dest = c->session().data().peerLoaded(peerId)) {
				SendTextToHistory(dest->owner().history(dest), ans);
			}
		});
		return true;
	}
	if (cmd == u".mindmap"_q) {
		HistoryItem *rItem = message.action.replyTo.messageId
			? session->data().message(message.action.replyTo.messageId)
			: nullptr;
		ShowMindMapGeneratorBox(controller, history, rest, rItem);
		return true;
	}
	if (cmd == u".webtoon"_q) {
		HistoryItem *rItem = message.action.replyTo.messageId
			? session->data().message(message.action.replyTo.messageId)
			: nullptr;
		ShowWebtoonReaderBox(controller, peer, rItem);
		return true;
	}
	if (cmd == u".uitweaks"_q || cmd == u".oled"_q) {
		ShowUiVisualTweaksBox(controller);
		return true;
	}
	if (cmd == u".diff"_q) {
		const auto parts = rest.split(u"||"_q);
		if (parts.size() < 2) {
			controller->showToast(u"Формат: .diff старый текст || новый текст"_q);
			return true;
		}
		const auto leftWords = parts[0].trimmed().split(QRegularExpression(u"\\s+"_q), Qt::SkipEmptyParts);
		const auto rightWords = parts[1].trimmed().split(QRegularExpression(u"\\s+"_q), Qt::SkipEmptyParts);
		QSet<QString> leftSet(leftWords.begin(), leftWords.end());
		QSet<QString> rightSet(rightWords.begin(), rightWords.end());
		QStringList removed, added;
		for (const auto &w : leftWords) {
			if (!rightSet.contains(w)) removed << (u"[-"_q + w + u"]"_q);
		}
		for (const auto &w : rightWords) {
			if (!leftSet.contains(w)) added << (u"[+"_q + w + u"]"_q);
		}
		QString diffText;
		if (removed.isEmpty() && added.isEmpty() && leftWords == rightWords) {
			diffText = u"✅ Тексты полностью идентичны."_q;
		} else {
			diffText = u"− Удалено (%1): %2\n\n+ Добавлено (%3): %4"_q.arg(
				QString::number(removed.size()),
				removed.isEmpty() ? u"—"_q : removed.join(' '),
				QString::number(added.size()),
				added.isEmpty() ? u"—"_q : added.join(' '));
		}
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Сравнение текстов (.diff)"_q));
			box->setWidth(st::boxWideWidth);
			auto *lbl = box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(diffText), st::boxLabel));
			lbl->setSelectable(true);
			box->addButton(rpl::single(u"Копировать"_q), [=] {
				if (auto *cb = QGuiApplication::clipboard()) cb->setText(diffText);
				controller->showToast(u"Diff скопирован"_q);
			});
			box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
		return true;
	}
	if (cmd == u".blacklist"_q || cmd == u".bl"_q) {
		auto obj = LoadJsonObj(OtcBlacklistPath());
		const auto lowRest = rest.toLower();
		if (lowRest.startsWith(u"add "_q)) {
			const auto body = rest.mid(4).trimmed();
			const int sp = body.indexOf(' ');
			const auto idStr = (sp < 0 ? body : body.left(sp)).trimmed();
			const auto reason = (sp < 0 ? u"OTC скам"_q : body.mid(sp + 1).trimmed());
			bool okId = false;
			const auto idNum = idStr.toLongLong(&okId);
			if (okId && idNum != 0) {
				obj.insert(QString::number(idNum), reason);
				SaveJsonObj(OtcBlacklistPath(), obj);
				controller->showToast(u"ID %1 добавлен в чёрный список OTC"_q.arg(idNum));
				return true;
			}
		} else if (lowRest.startsWith(u"remove "_q) || lowRest.startsWith(u"del "_q)) {
			const int sp = rest.indexOf(' ');
			const auto idStr = (sp >= 0 ? rest.mid(sp + 1).trimmed() : QString());
			if (obj.contains(idStr)) {
				obj.remove(idStr);
				SaveJsonObj(OtcBlacklistPath(), obj);
				controller->showToast(u"ID %1 удалён из чёрного списка"_q.arg(idStr));
				return true;
			}
		} else if (lowRest == u"clear"_q) {
			SaveJsonObj(OtcBlacklistPath(), QJsonObject{});
			controller->showToast(u"Чёрный список OTC очищен"_q);
			return true;
		}
		QStringList lines;
		const auto curId = QString::number(getDialogIdFromPeer(peer));
		if (obj.contains(curId)) {
			lines << u"🚨 ТЕКУЩИЙ ЧАТ (ID %1) В ЧЁРНОМ СПИСКЕ:\nПричина: %2\n"_q.arg(curId, obj.value(curId).toString());
		} else {
			lines << u"Текущий чат ID %1: в локальном ЧС не числится.\n"_q.arg(curId);
		}
		lines << u"Записей в ЧС: %1"_q.arg(obj.size());
		for (auto it = obj.begin(); it != obj.end(); ++it) {
			lines << u"• ID %1 — %2"_q.arg(it.key(), it.value().toString());
		}
		lines << u"\nКоманды:\n.bl add <user_id> <причина>\n.bl remove <user_id>\n.bl clear"_q;
		const QString textOut = lines.join('\n');
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Чёрный список OTC (.blacklist)"_q));
			box->setWidth(st::boxWideWidth);
			auto *lbl = box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(textOut), st::boxLabel));
			lbl->setSelectable(true);
			box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
		return true;
	}
	if (cmd == u".snippets"_q) {
		auto obj = LoadJsonObj(TextSnippetsPath());
		const auto lowRest = rest.toLower();
		if (lowRest.startsWith(u"add "_q)) {
			const auto body = rest.mid(4).trimmed();
			const int arrow = body.indexOf(u"=>"_q);
			if (arrow > 0) {
				const auto trig = body.left(arrow).trimmed();
				const auto val = body.mid(arrow + 2).trimmed();
				if (!trig.isEmpty() && !val.isEmpty()) {
					obj.insert(trig, val);
					SaveTextSnippetsCached(obj);
					controller->showToast(u"Сниппет «%1» сохранён"_q.arg(trig));
					return true;
				}
			}
		} else if (lowRest.startsWith(u"remove "_q) || lowRest.startsWith(u"del "_q)) {
			const int sp = rest.indexOf(' ');
			const auto trig = (sp >= 0 ? rest.mid(sp + 1).trimmed() : QString());
			if (obj.contains(trig)) {
				obj.remove(trig);
				SaveTextSnippetsCached(obj);
				controller->showToast(u"Сниппет «%1» удалён"_q.arg(trig));
				return true;
			}
		}
		QStringList lines;
		lines << u"Сохранённые сниппеты (%1):"_q.arg(obj.size());
		for (auto it = obj.begin(); it != obj.end(); ++it) {
			lines << u"• %1 → %2"_q.arg(it.key(), it.value().toString().left(60));
		}
		lines << u"\nКоманды:\n.snippets add /card => 2200 ...\n.snippets remove /card\n\nПри отправке одного триггера он сразу заменится на текст сниппета!"_q;
		const QString textOut = lines.join('\n');
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Быстрые сниппеты (.snippets)"_q));
			box->setWidth(st::boxWideWidth);
			auto *lbl = box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(textOut), st::boxLabel));
			lbl->setSelectable(true);
			box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
		return true;
	}
	if (cmd == u".diag"_q) {
		EnsureFastCache();
		const auto cfg = LoadWave26Config();
		const qint64 nowSec = QDateTime::currentSecsSinceEpoch();
		const qint64 lockStart = cfg.value(u"lockdownEnabledAt"_q).toInteger(0);
		const qint64 ageHrs = (lockStart > 0) ? std::max<qint64>(0, (nowSec - lockStart) / 3600) : 0;
		const bool streamOn = IsStreamModeEnabled();
		const QString uidRaw = QString::number(session->userId().bare);
		const QString chatRaw = QString::number(getDialogIdFromPeer(peer));
		const QString diagText = u"MediaTok Windows Diagnostic (.diag)\n\n"
			"Аккаунт ID: %1\n"
			"Stream Mode (.stream): %2\n"
			"Lockdown 24ч: %3\n"
			"Папка tdata: %4\n"
			"Активный чат ID: %5\n"
			"ОС: %6"_q
			.arg(streamOn ? MaskSensitiveValue(uidRaw) : uidRaw)
			.arg(streamOn ? u"ВКЛ"_q : u"ВЫКЛ"_q)
			.arg(FastCache().autoLockdown777000
				? u"ВКЛ (прошло ~%1 ч)"_q.arg(ageHrs)
				: u"ВЫКЛ"_q)
			.arg(streamOn ? u"[СКРЫТО В STREAM MODE]"_q : cWorkingDir())
			.arg(streamOn ? MaskSensitiveValue(chatRaw) : chatRaw)
			.arg(QSysInfo::prettyProductName());
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Диагностика MediaTok (.diag)"_q));
			box->setWidth(st::boxWideWidth);
			auto *lbl = box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(diagText), st::boxLabel));
			lbl->setSelectable(true);
			box->addButton(rpl::single(u"Копировать"_q), [=] {
				if (auto *cb = QGuiApplication::clipboard()) cb->setText(diagText);
				controller->showToast(u"Диагностика скопирована"_q);
			});
			box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
		return true;
	}
	if (cmd == u".history"_q) {
		const auto warn = RecordAndInspectUsernameChange(peer);
		const auto root = LoadJsonObj(UsernameHistoryPath());
		const auto arr = root.value(QString::number(getDialogIdFromPeer(peer))).toArray();
		QStringList chain;
		for (const auto &v : arr) chain << (u"@"_q + v.toString());
		QString msg;
		if (!warn.isEmpty()) msg += warn + u"\n\n"_q;
		msg += chain.isEmpty()
			? u"Для этого чата пока нет сохранённых @username."_q
			: (u"Цепочка @username:\n"_q + chain.join(u" → "_q));
		msg += u"\n\nВсего отслеживается профилей: %1"_q.arg(root.size());
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Аудит @username (#3002)"_q));
			box->setWidth(st::boxWideWidth);
			auto *lbl = box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(msg), st::boxLabel));
			lbl->setSelectable(true);
			box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
		return true;
	}
	if (cmd == u".guard"_q) {
		QString src = rest;
		if (src.isEmpty()) {
			if (const auto *cb = QGuiApplication::clipboard()) src = cb->text().trimmed();
		}
		const auto addrs = ExtractCryptoAddresses(src);
		const auto last = LastTrustedCryptoAddress();
		QStringList parts;
		if (addrs.isEmpty()) {
			parts << u"Крипто-адреса (TON / EVM 0x / TRON) не найдены в буфере или аргументе.\nЭталон: %1"_q
				.arg(last.isEmpty() ? u"—"_q : (last.left(6) + u"…"_q + last.right(6)));
		} else {
			for (const auto &it : addrs) {
				const auto &a = it.second;
				QString status = u"✅ Запомнен как эталон для защиты от подмены"_q;
				if (!last.isEmpty() && last != a && a.left(4) == last.left(4) && a.right(4) == last.right(4)) {
					status = u"🚨 ОПАСНО: похож на ваш прошлый адрес (%1…%2), но середина ПОДМЕНЕНА!"_q
						.arg(last.left(6), last.right(6));
				} else {
					LastTrustedCryptoAddress() = a;
				}
				parts << u"Сеть: %1\nОтпечаток: %2 … %3\n%4\nАдрес: %5"_q
					.arg(it.first, a.left(6), a.right(6), status, a);
			}
		}
		const QString out = parts.join(u"\n\n"_q);
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Crypto Guard (#3004)"_q));
			box->setWidth(st::boxWideWidth);
			auto *lbl = box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(out), st::boxLabel));
			lbl->setSelectable(true);
			box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
		return true;
	}
	if (cmd == u".stream"_q) {
		const bool next = !IsStreamModeEnabled();
		SetStreamModeEnabled(next);
		controller->showToast(next
			? u"Stream Mode ВКЛ: ID, балансы и пути скрыты (#3015)"_q
			: u"Stream Mode ВЫКЛ"_q);
		return true;
	}
	if (cmd == u".sessions"_q) {
		ShowSessionsAuditBox(controller);
		return true;
	}
	if (cmd == u".clean"_q) {
		QString rawClean = rest;
		if (rawClean.isEmpty()) {
			if (const auto *cb = QGuiApplication::clipboard()) rawClean = cb->text().trimmed();
		}
		if (rawClean.isEmpty()) {
			controller->showToast(u"Формат: .clean <текст/ссылка> или скопируйте в буфер"_q);
			return true;
		}
		static const QRegularExpression rxInvis(u"[\\x{200B}-\\x{200F}\\x{202A}-\\x{202E}\\x{2060}-\\x{2069}\\x{FEFF}\\x{00AD}]"_q);
		int hiddenCount = 0;
		for (const auto &ch : rawClean) {
			const auto u = ch.unicode();
			if ((u >= 0x200B && u <= 0x200F) || (u >= 0x202A && u <= 0x202E) || (u >= 0x2060 && u <= 0x2069) || u == 0xFEFF || u == 0x00AD) {
				++hiddenCount;
			}
		}
		QString cleaned = rawClean;
		cleaned.remove(rxInvis);
		static const QRegularExpression rxTrack(u"([?&])(utm_[^=&\\s]+|fbclid|gclid|yclid|igshid|mc_cid|mc_eid|si|feature)=[^&\\s]*"_q, QRegularExpression::CaseInsensitiveOption);
		int trackerCount = 0;
		auto itT = rxTrack.globalMatch(cleaned);
		while (itT.hasNext()) { itT.next(); ++trackerCount; }
		cleaned.replace(rxTrack, u"\\1"_q);
		cleaned.replace(QRegularExpression(u"&{2,}"_q), u"&"_q);
		cleaned.replace(u"?&"_q, u"?"_q);
		cleaned.replace(QRegularExpression(u"[?&]+(?=\\s|$)"_q), QString());
		if (auto *cb = QGuiApplication::clipboard()) cb->setText(cleaned);
		const QString msg = u"Очищено и скопировано!\n• Скрытых/Bidi символов удалено: %1\n• Трекеров удалено: %2\n\n%3"_q
			.arg(hiddenCount).arg(trackerCount).arg(cleaned);
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Чистый текст (.clean)"_q));
			box->setWidth(st::boxWideWidth);
			auto *lbl = box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(msg), st::boxLabel));
			lbl->setSelectable(true);
			box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
		return true;
	}
	if (cmd == u".fragment"_q) {
		QString q = rest;
		if (q.isEmpty()) {
			if (const auto *cb = QGuiApplication::clipboard()) q = cb->text().trimmed();
		}
		while (q.startsWith('@') || q.startsWith('+')) q = q.mid(1);
		q = q.trimmed();
		QString url = u"https://fragment.com"_q;
		static const QRegularExpression rxNum(u"^888[0-9]{4,}$"_q);
		static const QRegularExpression rxUser(u"^[A-Za-z0-9_]{4,32}$"_q);
		if (rxNum.match(q).hasMatch()) {
			url = u"https://fragment.com/number/"_q + q;
		} else if (rxUser.match(q).hasMatch()) {
			url = u"https://fragment.com/username/"_q + q;
		} else if (!q.isEmpty()) {
			url = u"https://fragment.com/?query="_q + QString::fromUtf8(QUrl::toPercentEncoding(q));
		}
		QDesktopServices::openUrl(QUrl(url));
		return true;
	}
	if (cmd == u".decode"_q) {
		QString s = rest;
		if (s.isEmpty()) {
			if (const auto *cb = QGuiApplication::clipboard()) s = cb->text().trimmed();
		}
		if (s.isEmpty()) {
			controller->showToast(u"Формат: .decode <JWT / Base64 / JSON / URL>"_q);
			return true;
		}
		QStringList out;
		const auto parts = s.split('.');
		if (parts.size() == 3) {
			const auto pBytes = QByteArray::fromBase64(parts[1].toUtf8(), QByteArray::Base64UrlEncoding);
			if (!pBytes.isEmpty()) {
				const auto doc = QJsonDocument::fromJson(pBytes);
				if (!doc.isNull()) {
					out << u"JWT Payload:\n"_q + QString::fromUtf8(doc.toJson(QJsonDocument::Indented));
				}
			}
		}
		if (out.isEmpty() && (s.startsWith('{') || s.startsWith('['))) {
			const auto doc = QJsonDocument::fromJson(s.toUtf8());
			if (!doc.isNull()) {
				out << u"JSON:\n"_q + QString::fromUtf8(doc.toJson(QJsonDocument::Indented));
			}
		}
		if (out.isEmpty() && s.contains('%')) {
			const auto dec = QUrl::fromPercentEncoding(s.toUtf8());
			if (!dec.isEmpty() && dec != s) out << u"URL Decode:\n"_q + dec;
		}
		if (out.isEmpty()) {
			auto opt = (s.contains('-') || s.contains('_')) ? QByteArray::Base64UrlEncoding : QByteArray::Base64Encoding;
			const auto rawB = QByteArray::fromBase64(s.toUtf8(), opt);
			if (!rawB.isEmpty()) {
				out << u"Base64 (%1 байт):\n%2"_q.arg(rawB.size()).arg(QString::fromUtf8(rawB));
			} else {
				out << u"Не удалось распознать как JWT / JSON / URL / Base64."_q;
			}
		}
		const QString msg = out.join(u"\n\n"_q);
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Декодер (.decode)"_q));
			box->setWidth(st::boxWideWidth);
			auto *lbl = box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(msg), st::boxLabel));
			lbl->setSelectable(true);
			box->addButton(rpl::single(u"Копировать"_q), [=] {
				if (auto *cb = QGuiApplication::clipboard()) cb->setText(msg);
				controller->showToast(u"Скопировано"_q);
			});
			box->addLeftButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
		}));
		return true;
	}

	// #3179 Auto-expand quick text snippet trigger before sending (in-memory cached)
	if (!trimmed.startsWith('.')) {
		const auto snipObj = LoadTextSnippetsCached();
		if (snipObj.contains(trimmed)) {
			const auto expanded = snipObj.value(trimmed).toString();
			if (!expanded.isEmpty() && expanded != trimmed) {
				message.textWithTags = { expanded, {} };
			}
		}
		QString poisonReason;
		if (CheckOutgoingCryptoAddressPoisoning(message.textWithTags.text, &poisonReason)) {
			const auto weakCtrl = base::make_weak(controller);
			const auto peerId = peer->id;
			const auto savedCopy = message.textWithTags.text;
			controller->show(Ui::MakeConfirmBox({
				.text = u"Защита буфера от подмены адреса (#3004)\n\n%1\n\nОтправить всё равно?"_q.arg(poisonReason),
				.confirmed = [=](Fn<void()> &&close) {
					close();
					PoisonGuardBypassSet().insert(savedCopy);
					if (const auto c = weakCtrl.get()) {
						if (const auto dest = c->session().data().peerLoaded(peerId)) {
							SendTextToHistory(dest->owner().history(dest), savedCopy);
						}
					}
				},
				.confirmText = u"Отправить"_q,
				.cancelText = tr::lng_cancel(),
				.confirmStyle = &st::attentionBoxButton,
			}));
			return true;
		}
	}

	// Interactive click/paste shortcut if user sends `mt-gift-pro://...` to Saved Messages
	if (peer->isSelf() && trimmed.startsWith(u"mt-gift-pro://"_q, Qt::CaseInsensitive)) {
		ActivateProTokenInteractive(controller, trimmed);
		return true;
	}

	// #1161 Pre-send sensitive card / private key guard on outgoing messages
	EnsureFastCache();
	if (FastCache().preSendPiiGuard && !trimmed.startsWith('.')) {
		QString reason;
		if (DetectSensitiveTextSecret(trimmed, &reason)) {
			const auto weakCtrl = base::make_weak(controller);
			const auto peerId = peer->id;
			const auto savedCopy = trimmed;
			controller->show(Ui::MakeConfirmBox({
				.text = u"Защита от утечки реквизитов (#1161)\n\n"
					"В отправляемом сообщении обнаружено:\n%1\n\n"
					"Всё равно отправить сообщение в открытый чат?"_q.arg(reason),
				.confirmed = [=](Fn<void()> &&close) {
					close();
					if (const auto c = weakCtrl.get()) {
						if (const auto dest = c->session().data().peerLoaded(peerId)) {
							SendTextToHistory(dest->owner().history(dest), savedCopy);
						}
					}
				},
				.confirmText = u"Отправить"_q,
				.cancelText = tr::lng_cancel(),
				.confirmStyle = &st::attentionBoxButton,
			}));
			return true;
		}
	}

	return false;
}

} // namespace MediaTok
