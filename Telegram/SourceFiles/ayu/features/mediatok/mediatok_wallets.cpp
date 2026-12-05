// This is part of MediaTok Desktop — Gram (@gram), CryptoBot (@send) & xRocket (@xrocket) Visual + Real Wallets Suite.
#include "ayu/features/mediatok/mediatok_wallets.h"

#include "apiwrap.h"
#include "api/api_sending.h"
#include "ayu/features/mediatok/mediatok_features.h"
#include "base/call_delayed.h"
#include "base/random.h"
#include "base/unixtime.h"
#include "base/weak_ptr.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "data/data_types.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/view/history_view_element.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "scheme.h"
#include "styles/style_boxes.h"
#include "styles/style_info.h"
#include "styles/style_layers.h"
#include "styles/style_settings.h"
#include "ui/boxes/confirm_box.h"
#include "ui/layers/generic_box.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"
#include "window/window_session_controller_link_info.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMutex>
#include <QtCore/QMutexLocker>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtCore/QVariant>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QGuiApplication>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QPixmap>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDialog>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace MediaTok {
namespace {

constexpr auto kGramJettonMaster = "EQC47093oX5Xhb0xuk2lCr2RhS8rj-vul61u4W2UH5ORmG_O";
constexpr auto kUsdtJettonMaster = "EQCxE6mUtQJKFnGfaROTKOt1lZbDiiX1kCixRv7Nw2Id_sDs";

constexpr int64 kOfficialCryptoBotId = 1559501630LL;
constexpr int64 kOfficialXRocketBotId = 5014831088LL;

QNetworkAccessManager &WalletNet() {
	static QPointer<QNetworkAccessManager> nam;
	if (!nam) {
		nam = new QNetworkAccessManager(QCoreApplication::instance());
	}
	return *nam;
}

QMutex &WalletStoreMutex() {
	static QMutex m;
	return m;
}

[[nodiscard]] QString WalletConfigPath() {
	return cWorkingDir() + u"tdata/mediatok_crypto_wallets.json"_q;
}

[[nodiscard]] QJsonObject DefaultWalletsState() {
	QJsonObject root;

	QJsonObject gram;
	QJsonObject gramBal;
	gramBal.insert(u"GRAM"_q, 25000.0);
	gramBal.insert(u"TON"_q, 45.0);
	gramBal.insert(u"USDT"_q, 250.0);
	gram.insert(u"balances"_q, gramBal);
	gram.insert(u"address"_q, u"UQD47093oX5Xhb0xuk2lCr2RhS8rj-vul61u4W2UH5ORmK9A"_q);
	root.insert(u"gram"_q, gram);

	QJsonObject send;
	QJsonObject sendBal;
	sendBal.insert(u"USDT"_q, 1250.0);
	sendBal.insert(u"TON"_q, 120.5);
	sendBal.insert(u"BTC"_q, 0.025);
	sendBal.insert(u"ETH"_q, 0.45);
	sendBal.insert(u"GRAM"_q, 50000.0);
	sendBal.insert(u"NOT"_q, 15000.0);
	send.insert(u"balances"_q, sendBal);
	send.insert(u"p2pRating"_q, u"99.8%"_q);
	send.insert(u"p2pTrades"_q, 148);
	send.insert(u"cryptoPayToken"_q, QString());
	root.insert(u"cryptobot"_q, send);

	QJsonObject xrock;
	QJsonObject xrockBal;
	xrockBal.insert(u"TON"_q, 85.0);
	xrockBal.insert(u"USDT"_q, 640.0);
	xrockBal.insert(u"XROCK"_q, 2500.0);
	xrockBal.insert(u"GRAM"_q, 15000.0);
	xrockBal.insert(u"TRX"_q, 1200.0);
	xrock.insert(u"balances"_q, xrockBal);
	xrock.insert(u"chequesCreated"_q, 38);
	xrock.insert(u"chequesActivations"_q, 215);
	xrock.insert(u"rocketPayKey"_q, QString());
	root.insert(u"xrocket"_q, xrock);

	root.insert(u"onchainAddress"_q, QString());
	root.insert(u"history"_q, QJsonArray{});
	return root;
}

[[nodiscard]] QJsonObject LoadWalletsConfig() {
	QMutexLocker lock(&WalletStoreMutex());
	auto base = DefaultWalletsState();
	QFile f(WalletConfigPath());
	if (!f.open(QIODevice::ReadOnly)) {
		return base;
	}
	const auto parsed = QJsonDocument::fromJson(f.readAll());
	if (!parsed.isObject()) {
		return base;
	}
	const auto disk = parsed.object();
	for (auto it = disk.begin(); it != disk.end(); ++it) {
		if (it.value().isObject() && base.value(it.key()).isObject()) {
			auto mergedSub = base.value(it.key()).toObject();
			const auto diskSub = it.value().toObject();
			for (auto sIt = diskSub.begin(); sIt != diskSub.end(); ++sIt) {
				if (sIt.key() == u"balances"_q && sIt.value().isObject() && mergedSub.value(u"balances"_q).isObject()) {
					auto mergedBal = mergedSub.value(u"balances"_q).toObject();
					const auto diskBal = sIt.value().toObject();
					for (auto bIt = diskBal.begin(); bIt != diskBal.end(); ++bIt) {
						mergedBal.insert(bIt.key(), bIt.value());
					}
					mergedSub.insert(u"balances"_q, mergedBal);
				} else {
					mergedSub.insert(sIt.key(), sIt.value());
				}
			}
			base.insert(it.key(), mergedSub);
		} else {
			base.insert(it.key(), it.value());
		}
	}
	return base;
}

void SaveWalletsConfig(const QJsonObject &obj) {
	QMutexLocker lock(&WalletStoreMutex());
	const auto path = WalletConfigPath();
	QDir().mkpath(QFileInfo(path).absolutePath());
	QSaveFile f(path);
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
		f.commit();
	}
}

template <typename FnMutate>
void MutateWalletsConfig(FnMutate &&fn) {
	auto cfg = LoadWalletsConfig();
	fn(cfg);
	SaveWalletsConfig(cfg);
}

// MARK: - Live CoinGecko Crypto Rates (USD & RUB) + Offline Fallbacks

struct CoinFiatRate {
	double usd = 0.0;
	double rub = 0.0;
};

struct WalletPriceTable {
	CoinFiatRate ton{ 5.25, 515.0 };
	CoinFiatRate gram{ 0.0042, 0.412 };
	CoinFiatRate usdt{ 1.00, 98.10 };
	CoinFiatRate btc{ 96500.0, 9466000.0 };
	CoinFiatRate eth{ 3420.0, 335500.0 };
	CoinFiatRate notcoin{ 0.0068, 0.667 };
	CoinFiatRate trx{ 0.245, 24.05 };
	CoinFiatRate xrock{ 0.046, 4.51 };
	qint64 updatedAtSec = 0;
	bool liveLoaded = false;
};

WalletPriceTable &PriceCache() {
	static WalletPriceTable t;
	return t;
}

[[nodiscard]] CoinFiatRate RateForAsset(const QString &assetUpper) {
	const auto &p = PriceCache();
	const auto a = assetUpper.trimmed().toUpper();
	if (a == u"TON"_q || a == u"TONCOIN"_q) return p.ton;
	if (a == u"GRAM"_q) return p.gram;
	if (a == u"USDT"_q || a == u"USD₮"_q) return p.usdt;
	if (a == u"BTC"_q) return p.btc;
	if (a == u"ETH"_q) return p.eth;
	if (a == u"NOT"_q) return p.notcoin;
	if (a == u"TRX"_q) return p.trx;
	if (a == u"XROCK"_q) return p.xrock;
	return { 1.0, p.usdt.rub };
}

void RefreshCoinGeckoRatesAsync(Fn<void(const WalletPriceTable &)> onDone = nullptr) {
	const auto now = QDateTime::currentSecsSinceEpoch();
	if (now - PriceCache().updatedAtSec < 45 && PriceCache().liveLoaded) {
		if (onDone) {
			onDone(PriceCache());
		}
		return;
	}

	QNetworkRequest req(QUrl(
		u"https://api.coingecko.com/api/v3/simple/price?ids=the-open-network,gram,tether,bitcoin,ethereum,notcoin,tron&vs_currencies=usd,rub"_q));
	req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/CryptoWalletsSuite"_q);
	QPointer<QNetworkReply> r = WalletNet().get(req);
	auto *timer = new QTimer(r);
	timer->setSingleShot(true);
	timer->setInterval(8000);
	QObject::connect(timer, &QTimer::timeout, r, [r] {
		if (r) r->abort();
	});
	timer->start();

	QObject::connect(r, &QNetworkReply::finished, [r, onDone] {
		if (r) {
			if (r->error() == QNetworkReply::NoError) {
				const auto obj = QJsonDocument::fromJson(r->readAll()).object();
				const auto applyCoin = [&](const QString &id, CoinFiatRate &slot) {
					const auto c = obj.value(id).toObject();
					const double u = c.value(u"usd"_q).toDouble(0.0);
					const double ru = c.value(u"rub"_q).toDouble(0.0);
					if (u > 0.0) slot.usd = u;
					if (ru > 0.0) slot.rub = ru;
				};
				auto &pc = PriceCache();
				applyCoin(u"the-open-network"_q, pc.ton);
				applyCoin(u"gram"_q, pc.gram);
				applyCoin(u"tether"_q, pc.usdt);
				applyCoin(u"bitcoin"_q, pc.btc);
				applyCoin(u"ethereum"_q, pc.eth);
				applyCoin(u"notcoin"_q, pc.notcoin);
				applyCoin(u"tron"_q, pc.trx);
				pc.xrock.rub = pc.xrock.usd * pc.usdt.rub;
				pc.updatedAtSec = QDateTime::currentSecsSinceEpoch();
				pc.liveLoaded = true;
			}
			r->deleteLater();
		}
		if (onDone) {
			onDone(PriceCache());
		}
	});
}

// MARK: - Provider Metadata & Formatting Helpers

[[nodiscard]] QString ProviderJsonKey(CryptoWalletProvider p) {
	switch (p) {
	case CryptoWalletProvider::Gram: return u"gram"_q;
	case CryptoWalletProvider::CryptoBot: return u"cryptobot"_q;
	case CryptoWalletProvider::XRocket: return u"xrocket"_q;
	}
	return u"gram"_q;
}

[[nodiscard]] QString ProviderTitle(CryptoWalletProvider p) {
	switch (p) {
	case CryptoWalletProvider::Gram: return u"Кошелёк Gram (@gram)"_q;
	case CryptoWalletProvider::CryptoBot: return u"CryptoBot (@send)"_q;
	case CryptoWalletProvider::XRocket: return u"xRocket (@xrocket)"_q;
	}
	return u"Кошелёк"_q;
}

[[nodiscard]] QString ProviderBotHandle(CryptoWalletProvider p) {
	switch (p) {
	case CryptoWalletProvider::Gram: return u"gram"_q;
	case CryptoWalletProvider::CryptoBot: return u"send"_q;
	case CryptoWalletProvider::XRocket: return u"xrocket"_q;
	}
	return u"send"_q;
}

[[nodiscard]] int64 ProviderOfficialBotId(CryptoWalletProvider p) {
	switch (p) {
	case CryptoWalletProvider::Gram: return 0;
	case CryptoWalletProvider::CryptoBot: return kOfficialCryptoBotId;
	case CryptoWalletProvider::XRocket: return kOfficialXRocketBotId;
	}
	return 0;
}

[[nodiscard]] std::vector<QString> ProviderAssets(CryptoWalletProvider p) {
	switch (p) {
	case CryptoWalletProvider::Gram:
		return { u"GRAM"_q, u"TON"_q, u"USDT"_q };
	case CryptoWalletProvider::CryptoBot:
		return { u"USDT"_q, u"TON"_q, u"BTC"_q, u"ETH"_q, u"GRAM"_q, u"NOT"_q };
	case CryptoWalletProvider::XRocket:
		return { u"TON"_q, u"USDT"_q, u"XROCK"_q, u"GRAM"_q, u"TRX"_q };
	}
	return { u"TON"_q, u"USDT"_q };
}

[[nodiscard]] QString DefaultAssetForProvider(CryptoWalletProvider p) {
	switch (p) {
	case CryptoWalletProvider::Gram: return u"GRAM"_q;
	case CryptoWalletProvider::CryptoBot: return u"USDT"_q;
	case CryptoWalletProvider::XRocket: return u"TON"_q;
	}
	return u"TON"_q;
}

[[nodiscard]] QString FormatCryptoAmount(double val, const QString &asset) {
	const auto up = asset.toUpper();
	int decimals = 2;
	if (up == u"BTC"_q) decimals = 6;
	else if (up == u"ETH"_q) decimals = 4;
	else if (up == u"TON"_q || up == u"TONCOIN"_q) decimals = 3;
	else if (up == u"GRAM"_q || up == u"NOT"_q) decimals = (std::floor(val) == val) ? 0 : 2;
	auto str = QString::number(val, 'f', decimals);
	if (str.contains('.')) {
		while (str.endsWith('0')) str.chop(1);
		if (str.endsWith('.')) str.chop(1);
	}
	return str;
}

[[nodiscard]] QString FormatFiatPair(double amount, const QString &asset) {
	const auto r = RateForAsset(asset);
	const double usd = amount * r.usd;
	const double rub = amount * r.rub;
	return u"$%1 / %2 ₽"_q
		.arg(QString::number(usd, 'f', usd >= 100.0 ? 0 : 2))
		.arg(QString::number(rub, 'f', rub >= 100.0 ? 0 : 2));
}

[[nodiscard]] QString RandomAlphaNum(int len) {
	static constexpr char kChars[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
	QString out;
	out.reserve(len);
	for (int i = 0; i < len; ++i) {
		const auto idx = base::RandomValue<uint32>() % (sizeof(kChars) - 1);
		out.append(QLatin1Char(kChars[idx]));
	}
	return out;
}

[[nodiscard]] QString ExtractTonAddressFromText(const QString &text) {
	static const QRegularExpression kTonAddrRe(u"\\b((?:EQ|UQ)[A-Za-z0-9_-]{46})\\b"_q);
	const auto m = kTonAddrRe.match(text);
	return m.hasMatch() ? m.captured(1) : QString();
}

void SendRealTextToPeer(not_null<PeerData*> peer, const QString &text) {
	const auto history = peer->owner().history(peer);
	auto action = Api::SendAction(history);
	action.clearDraft = false;
	action.generateLocal = true;
	Api::MessageToSend msg(action);
	msg.textWithTags = { text, {} };
	peer->session().api().sendMessage(std::move(msg));
}

void AppendWalletHistoryEntry(
		CryptoWalletProvider provider,
		const QString &modeLabel,
		bool isOutgoing,
		const QString &asset,
		double amount,
		int activations,
		const QString &peerName,
		const QString &urlOrCode) {
	const auto r = RateForAsset(asset);
	const double usd = amount * r.usd;
	const double rub = amount * r.rub;
	const auto ts = QDateTime::currentDateTime().toString(u"dd.MM.yyyy HH:mm:ss"_q);
	const auto provShort = (provider == CryptoWalletProvider::Gram)
		? u"Gram"_q
		: (provider == CryptoWalletProvider::CryptoBot ? u"CryptoBot"_q : u"xRocket"_q);
	const auto dirStr = isOutgoing ? u"Исходящий"_q : u"Входящий"_q;
	const auto actStr = (activations > 1) ? u"1/%1"_q.arg(activations) : u"1/1"_q;
	const auto line = u"[%1] %2 (%3 · %4 · %5): %6 %7 ($%8 / %9 ₽) ↔ «%10» · %11"_q
		.arg(ts)
		.arg(provShort)
		.arg(modeLabel)
		.arg(dirStr)
		.arg(actStr)
		.arg(FormatCryptoAmount(amount, asset))
		.arg(asset)
		.arg(QString::number(usd, 'f', 2))
		.arg(QString::number(rub, 'f', 0))
		.arg(peerName)
		.arg(urlOrCode);

	MutateWalletsConfig([&](QJsonObject &cfg) {
		auto arr = cfg.value(u"history"_q).toArray();
		QJsonObject rec;
		rec.insert(u"ts"_q, qint64(QDateTime::currentSecsSinceEpoch()));
		rec.insert(u"line"_q, line);
		arr.prepend(rec);
		while (arr.size() > 200) {
			arr.removeLast();
		}
		cfg.insert(u"history"_q, arr);
	});
}

[[nodiscard]] QString BuildProviderSummaryText(CryptoWalletProvider provider) {
	const auto cfg = LoadWalletsConfig();
	const auto key = ProviderJsonKey(provider);
	const auto sub = cfg.value(key).toObject();
	const auto bal = sub.value(u"balances"_q).toObject();
	const auto assets = ProviderAssets(provider);

	double totalUsd = 0.0;
	double totalRub = 0.0;
	QStringList coinLines;
	for (const auto &a : assets) {
		const double val = std::max(0.0, bal.value(a).toDouble(0.0));
		const auto rate = RateForAsset(a);
		const double u = val * rate.usd;
		const double ru = val * rate.rub;
		totalUsd += u;
		totalRub += ru;
		coinLines << u"• %1: %2  ($%3 / %4 ₽)"_q
			.arg(a)
			.arg(FormatCryptoAmount(val, a))
			.arg(QString::number(u, 'f', 2))
			.arg(QString::number(ru, 'f', 0));
	}

	QString extra;
	if (provider == CryptoWalletProvider::Gram) {
		const auto addr = sub.value(u"address"_q).toString();
		if (!addr.isEmpty()) {
			extra = u"\nМой Gram/TON адрес: %1…%2"_q.arg(addr.left(8), addr.right(6));
		}
	} else if (provider == CryptoWalletProvider::CryptoBot) {
		extra = u"\nP2P Маркет @send: рейтинг %1 · сделок: %2"_q
			.arg(sub.value(u"p2pRating"_q).toString(u"99.8%"_q))
			.arg(sub.value(u"p2pTrades"_q).toInt(148));
	} else {
		extra = u"\nМульти-чеки @xrocket: создано %1 · активаций: %2"_q
			.arg(sub.value(u"chequesCreated"_q).toInt(38))
			.arg(sub.value(u"chequesActivations"_q).toInt(215));
	}

	const auto rateSource = PriceCache().liveLoaded
		? u"живой курс CoinGecko"_q
		: u"офлайн-курс (обновление...)"_q;
	return u"Портфель %1 (%2):\nИтого: $%3  |  %4 ₽\n\n%5%6"_q
		.arg(ProviderTitle(provider))
		.arg(rateSource)
		.arg(QString::number(totalUsd, 'f', 2))
		.arg(QString::number(totalRub, 'f', 0))
		.arg(coinLines.join('\n'))
		.arg(extra);
}

// MARK: - 1:1 Native Visual Check / Transfer Delivery into History

struct VisualCheckParams {
	CryptoWalletProvider provider = CryptoWalletProvider::CryptoBot;
	QString asset = u"USDT"_q;
	double amount = 10.0;
	int activations = 1;
	QString comment;
	QString password;
	bool isOutgoing = true;
};

[[nodiscard]] UserData *LookupCachedBotUser(
		not_null<Main::Session*> session,
		CryptoWalletProvider provider) {
	const auto handle = ProviderBotHandle(provider);
	if (const auto byName = session->data().peerByUsername(handle)) {
		if (const auto u = byName->asUser()) {
			return u;
		}
	}
	const auto officialId = ProviderOfficialBotId(provider);
	if (officialId > 0) {
		if (const auto byId = session->data().userLoaded(UserId(uint64(officialId)))) {
			if (!byId->username().isEmpty()) {
				return byId;
			}
		}
	}
	return nullptr;
}

void PrewarmBotUsernameResolve(
		not_null<Main::Session*> session,
		CryptoWalletProvider provider) {
	if (LookupCachedBotUser(session, provider)) {
		return;
	}
	const auto handle = ProviderBotHandle(provider);
	const auto weakSession = base::make_weak(session);
	session->api().request(MTPcontacts_ResolveUsername(
		MTP_flags(0),
		MTP_string(handle),
		MTP_string()
	)).done([=](const MTPcontacts_ResolvedPeer &res) {
		if (const auto s = weakSession.get()) {
			const auto &d = res.data();
			s->data().processUsers(d.vusers());
			s->data().processChats(d.vchats());
		}
	}).send();
}

void DeliverNativeVisualCheckNow(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> targetPeer,
		const VisualCheckParams &params,
		UserData *resolvedBotUser) {
	auto &session = controller->session();
	auto &owner = session.data();
	const auto history = owner.history(targetPeer);

	const auto asset = params.asset.trimmed().toUpper();
	const double totalAmount = std::max(0.000001, params.amount);
	const int activations = std::clamp(params.activations, 1, 100000);
	const double perClaimAmount = totalAmount / double(activations);
	const auto amountStr = FormatCryptoAmount(totalAmount, asset);
	const auto perClaimStr = FormatCryptoAmount(perClaimAmount, asset);

	const auto rate = RateForAsset(asset);
	const double usdVal = totalAmount * rate.usd;
	const double rubVal = totalAmount * rate.rub;
	const auto usdStr = QString::number(usdVal, 'f', 2);
	const auto rubStr = QString::number(rubVal, 'f', 0);

	QString bodyText;
	QVector<MTPMessageEntity> entities;
	const auto appendPlain = [&](const QString &s) {
		bodyText.append(s);
	};
	const auto appendBold = [&](const QString &s) {
		if (s.isEmpty()) return;
		const int off = int(bodyText.size());
		bodyText.append(s);
		entities.push_back(MTP_messageEntityBold(MTP_int(off), MTP_int(int(s.size()))));
	};
	const auto appendCode = [&](const QString &s) {
		if (s.isEmpty()) return;
		const int off = int(bodyText.size());
		bodyText.append(s);
		entities.push_back(MTP_messageEntityCode(MTP_int(off), MTP_int(int(s.size()))));
	};

	QString btnTitle;
	QString btnUrl;
	QString checkCode;

	if (params.provider == CryptoWalletProvider::Gram) {
		checkCode = u"check_"_q + RandomAlphaNum(12);
		btnUrl = u"https://t.me/gram?start="_q + checkCode;
		btnTitle = u"💎 Получить %1 %2"_q.arg(perClaimStr, asset);

		appendPlain(u"💎 "_q);
		appendBold(activations > 1
			? u"Мульти-чек Gram на %1 %2"_q.arg(amountStr, asset)
			: u"Чек Gram на %1 %2"_q.arg(amountStr, asset));
		appendPlain(u" ($%1 / %2 ₽)\n"_q.arg(usdStr, rubStr));
		if (activations > 1) {
			appendPlain(u"\n👥 Активаций: "_q);
			appendCode(u"1/%1"_q.arg(activations));
			appendPlain(u" (по %1 %2)"_q.arg(perClaimStr, asset));
		} else {
			appendPlain(u"\n🎟 Статус: "_q);
			appendCode(u"1/1 активен"_q);
		}
	} else if (params.provider == CryptoWalletProvider::CryptoBot) {
		checkCode = u"CQ"_q + RandomAlphaNum(10);
		btnUrl = u"https://t.me/send?start="_q + checkCode;
		btnTitle = u"🦋 Получить %1 %2 ($%3)"_q.arg(
			perClaimStr,
			asset,
			QString::number(perClaimAmount * rate.usd, 'f', 2));

		appendPlain(u"🦋 "_q);
		appendBold(activations > 1
			? u"Мульти-чек на %1 %2 ($%3)"_q.arg(amountStr, asset, usdStr)
			: u"Чек на %1 %2 ($%3)"_q.arg(amountStr, asset, usdStr));
		appendPlain(u"\n≈ %1 ₽"_q.arg(rubStr));
		if (activations > 1) {
			appendPlain(u"\n👥 Внутри чека: "_q);
			appendBold(u"%1 активаций"_q.arg(activations));
			appendPlain(u" по "_q);
			appendCode(u"%1 %2"_q.arg(perClaimStr, asset));
		}
	} else {
		checkCode = u"mc_"_q + RandomAlphaNum(12).toLower();
		btnUrl = u"https://t.me/xrocket?start="_q + checkCode;
		btnTitle = u"🚀 Активировать чек %1 %2"_q.arg(perClaimStr, asset);

		appendPlain(u"🚀 "_q);
		appendBold(activations > 1
			? u"Мульти-чек xRocket на %1 %2"_q.arg(amountStr, asset)
			: u"Чек xRocket на %1 %2"_q.arg(amountStr, asset));
		appendPlain(u" ($%1 / %2 ₽)\n"_q.arg(usdStr, rubStr));
		appendPlain(u"📦 Доступно активаций: "_q);
		appendCode(u"1/%1"_q.arg(activations));
	}

	if (!params.comment.trimmed().isEmpty()) {
		appendPlain(u"\n💬 "_q);
		appendPlain(params.comment.trimmed());
	}
	if (!params.password.trimmed().isEmpty()) {
		appendPlain(u"\n🔒 Пароль чека: "_q);
		appendCode(params.password.trimmed());
	}

	// Update visual balances & provider counters atomically
	MutateWalletsConfig([&](QJsonObject &cfg) {
		const auto pKey = ProviderJsonKey(params.provider);
		auto sub = cfg.value(pKey).toObject();
		auto bal = sub.value(u"balances"_q).toObject();
		const double cur = std::max(0.0, bal.value(asset).toDouble(0.0));
		const double next = params.isOutgoing
			? std::max(0.0, cur - totalAmount)
			: (cur + totalAmount);
		bal.insert(asset, next);
		sub.insert(u"balances"_q, bal);
		if (params.provider == CryptoWalletProvider::XRocket && params.isOutgoing) {
			sub.insert(u"chequesCreated"_q, sub.value(u"chequesCreated"_q).toInt(38) + 1);
			sub.insert(u"chequesActivations"_q, sub.value(u"chequesActivations"_q).toInt(215) + activations);
		}
		cfg.insert(pKey, sub);
	});

	AppendWalletHistoryEntry(
		params.provider,
		u"Визуал 1:1"_q,
		params.isOutgoing,
		asset,
		totalAmount,
		activations,
		targetPeer->shortName(),
		btnUrl);

	// Build native MTP_replyInlineMarkup with URL button
	const auto inlineBtn = MTP_keyboardInlineButton(
		MTP_flags(0),
		MTPKeyboardButtonStyle(),
		MTP_string(btnTitle),
		MTP_inlineButtonTypeUrl(MTP_string(btnUrl)));
	const auto inlineRow = MTP_keyboardInlineButtonRow(
		MTP_vector<MTPKeyboardInlineButton>(1, inlineBtn));
	const auto replyMarkup = MTP_replyInlineMarkup(
		MTP_flags(0),
		MTP_vector<MTPKeyboardInlineButtonRow>(1, inlineRow));

	const auto channel = targetPeer->asChannel();
	const bool isBroadcast = (channel && channel->isBroadcast());

	auto msgFlags = MTPDmessage::Flags(MTPDmessage::Flag::f_reply_markup)
		| MTPDmessage::Flag::f_entities;

	MTPPeer fromPeerMtp = MTPPeer();
	if (isBroadcast) {
		msgFlags |= MTPDmessage::Flag::f_post
			| MTPDmessage::Flag::f_views
			| MTPDmessage::Flag::f_forwards;
		if (params.isOutgoing) {
			msgFlags |= MTPDmessage::Flag::f_out;
		}
	} else if (params.isOutgoing) {
		msgFlags |= MTPDmessage::Flag::f_out | MTPDmessage::Flag::f_from_id;
		fromPeerMtp = peerToMTP(session.userPeerId());
	} else {
		msgFlags |= MTPDmessage::Flag::f_from_id;
		PeerId senderId = targetPeer->id;
		if (!targetPeer->isUser()) {
			senderId = session.userPeerId();
			for (auto bIt = history->blocks.rbegin(); bIt != history->blocks.rend(); ++bIt) {
				bool foundSender = false;
				const auto &msgs = (*bIt)->messages;
				for (auto mIt = msgs.rbegin(); mIt != msgs.rend(); ++mIt) {
					const auto from = (*mIt)->data()->from();
					if (from && from->isUser() && !from->isSelf()) {
						senderId = from->id;
						foundSender = true;
						break;
					}
				}
				if (foundSender) break;
			}
		} else if (targetPeer->isSelf()) {
			senderId = session.userPeerId();
		}
		fromPeerMtp = peerToMTP(senderId);
	}

	MTPlong viaBotMtp = MTPlong();
	if (resolvedBotUser) {
		const auto botBare = peerToUser(resolvedBotUser->id).bare;
		if (botBare != 0) {
			msgFlags |= MTPDmessage::Flag::f_via_bot_id;
			viaBotMtp = MTP_long(botBare);
		}
	}

	const auto localId = owner.nextLocalMessageId();
	const auto mtpMsg = MTP_message(
		MTP_flags(msgFlags),
		MTP_int(0),
		fromPeerMtp,
		MTPint(), // from_boosts_applied
		MTPstring(), // from_rank
		peerToMTP(targetPeer->id),
		MTPPeer(), // saved_peer_id
		MTPMessageFwdHeader(),
		viaBotMtp,
		MTPlong(), // via_business_bot_id
		MTPPeer(), // guestchat_via_from
		MTPMessageReplyHeader(),
		MTP_int(base::unixtime::now()),
		MTP_string(bodyText),
		MTPMessageMedia(),
		replyMarkup,
		MTP_vector<MTPMessageEntity>(entities),
		isBroadcast ? MTP_int(1) : MTPint(),
		isBroadcast ? MTP_int(0) : MTPint(),
		MTPMessageReplies(),
		MTPint(), // edit_date
		MTPstring(), // post_author
		MTPlong(), // grouped_id
		MTPMessageReactions(),
		MTPVector<MTPRestrictionReason>(),
		MTPint(), // ttl_period
		MTPint(), // quick_reply_shortcut_id
		MTPlong(), // effect
		MTPFactCheck(),
		MTPint(), // report_delivery_until_date
		MTPlong(), // paid_message_stars
		MTPSuggestedPost(),
		MTPint(), // schedule_repeat_period
		MTPstring(), // summary_from_language
		MTPRichMessage());

	const auto localFlags = MessageFlags(MessageFlag::Local)
		| MessageFlag::HistoryEntry
		| (params.isOutgoing ? MessageFlags() : MessageFlags(MessageFlag::ClientSideUnread));

	if (const auto item = owner.addNewMessage(
			localId,
			mtpMsg,
			localFlags,
			NewMessageType::Unread)) {
		owner.requestItemRepaint(item);
	}
	owner.sendHistoryChangeNotifications();
	controller->showPeerHistory(
		targetPeer->id,
		Window::SectionShow::Way::ClearStack,
		ShowAtUnreadMsgId);
	controller->showToast(u"%1 чек на %2 %3 доставлен в «%4»"_q
		.arg(params.isOutgoing ? u"Исходящий визуал-"_q : u"Входящий визуал-"_q)
		.arg(amountStr, asset, targetPeer->shortName()));
}

void InsertVisualCheckWithBotResolve(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> targetPeer,
		const VisualCheckParams &params) {
	auto &session = controller->session();
	if (const auto cachedBot = LookupCachedBotUser(&session, params.provider)) {
		DeliverNativeVisualCheckNow(controller, targetPeer, params, cachedBot);
		return;
	}

	const auto weakCtrl = base::make_weak(controller);
	const auto weakSession = base::make_weak(&session);
	const auto targetPeerId = targetPeer->id;
	const auto handle = ProviderBotHandle(params.provider);
	auto delivered = std::make_shared<bool>(false);

	const auto deliverFallback = [=](UserData *botUser) {
		if (*delivered) return;
		*delivered = true;
		const auto ctrl = weakCtrl.get();
		if (!ctrl) return;
		if (const auto dest = ctrl->session().data().peerLoaded(targetPeerId)) {
			DeliverNativeVisualCheckNow(ctrl, dest, params, botUser);
		}
	};

	// Non-blocking fallback timer so check inserts quickly even if offline or flood-limited
	base::call_delayed(crl::time(1800), &session, [=] {
		if (!*delivered) {
			const auto s = weakSession.get();
			deliverFallback(s ? LookupCachedBotUser(s, params.provider) : nullptr);
		}
	});

	session.api().request(MTPcontacts_ResolveUsername(
		MTP_flags(0),
		MTP_string(handle),
		MTP_string()
	)).done([=](const MTPcontacts_ResolvedPeer &res) {
		const auto s = weakSession.get();
		if (!s) return;
		const auto &d = res.data();
		s->data().processUsers(d.vusers());
		s->data().processChats(d.vchats());
		UserData *botUser = nullptr;
		if (const auto p = s->data().peerLoaded(peerFromMTP(d.vpeer()))) {
			botUser = p->asUser();
		}
		if (!botUser) {
			botUser = LookupCachedBotUser(s, params.provider);
		}
		deliverFallback(botUser);
	}).fail([=](const MTP::Error &) {
		deliverFallback(nullptr);
	}).send();
}

// MARK: - Local Operations History Viewer & Balance Editor Boxes

void ShowWalletHistoryBox(
		not_null<Window::SessionController*> controller,
		PeerData *returnPeer = nullptr,
		std::optional<CryptoWalletProvider> returnProvider = std::nullopt) {
	const auto weakCtrl = base::make_weak(controller);
	const auto retPeerId = returnPeer ? returnPeer->id : PeerId(0);

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"История операций кошельков MediaTok"_q));
		box->setWidth(st::boxWideWidth);

		const auto cfg = LoadWalletsConfig();
		const auto arr = cfg.value(u"history"_q).toArray();
		QStringList lines;
		for (int i = 0; i < std::min<int>(50, arr.size()); ++i) {
			lines << u"• "_q + arr.at(i).toObject().value(u"line"_q).toString();
		}

		const auto text = lines.isEmpty()
			? u"История операций пока пуста.\nВсе созданные визуальные и реальные API-чеки Gram, CryptoBot и xRocket автоматически сохраняются здесь."_q
			: lines.join(u"\n\n"_q);

		box->addRow(object_ptr<Ui::FlatLabel>(box, rpl::single(text), st::boxLabel));

		if (!lines.isEmpty()) {
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box,
				rpl::single(u"Скопировать журнал операций"_q),
				st::infoProfileButton))->setClickedCallback([=] {
				if (auto *cb = QGuiApplication::clipboard()) {
					cb->setText(text);
				}
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"История операций скопирована"_q);
				}
			});

			box->addLeftButton(rpl::single(u"Сбросить историю"_q), [=] {
				MutateWalletsConfig([](QJsonObject &c) {
					c.insert(u"history"_q, QJsonArray{});
				});
				box->closeBox();
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"История операций очищена"_q);
					if (returnProvider.has_value()) {
						ShowCryptoWalletSuiteBox(
							c,
							retPeerId ? c->session().data().peerLoaded(retPeerId) : nullptr,
							*returnProvider);
					}
				}
			});
		}

		box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

void ShowEditVisualBalancesBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer,
		CryptoWalletProvider provider) {
	const auto weakCtrl = base::make_weak(controller);
	const auto peerId = peer ? peer->id : controller->session().userPeerId();
	const auto pKey = ProviderJsonKey(provider);
	const auto assets = ProviderAssets(provider);

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Редактор визуал-портфеля · %1"_q.arg(ProviderTitle(provider))));
		box->setWidth(st::boxWideWidth);

		const auto cfg = LoadWalletsConfig();
		const auto sub = cfg.value(pKey).toObject();
		const auto bal = sub.value(u"balances"_q).toObject();

		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Быстрые пресеты пополнения"_q));
		const auto applyPreset = [=](const QString &coin, double delta, bool setExact, QPointer<Ui::GenericBox> b) {
			MutateWalletsConfig([&](QJsonObject &root) {
				auto s = root.value(pKey).toObject();
				auto bl = s.value(u"balances"_q).toObject();
				const double cur = std::max(0.0, bl.value(coin).toDouble(0.0));
				bl.insert(coin, setExact ? delta : (cur + delta));
				s.insert(u"balances"_q, bl);
				root.insert(pKey, s);
			});
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Баланс %1 обновлён"_q.arg(coin));
				ShowCryptoWalletSuiteBox(c, c->session().data().peerLoaded(peerId), provider);
			}
		};

		if (provider == CryptoWalletProvider::Gram) {
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"+25 000 GRAM к балансу"_q), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] { applyPreset(u"GRAM"_q, 25000.0, false, b); });
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"+250 000 GRAM (Китовый пресет)"_q), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] { applyPreset(u"GRAM"_q, 250000.0, false, b); });
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"+100 TON к балансу"_q), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] { applyPreset(u"TON"_q, 100.0, false, b); });
		} else if (provider == CryptoWalletProvider::CryptoBot) {
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"+1 000 USDT к балансу"_q), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] { applyPreset(u"USDT"_q, 1000.0, false, b); });
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"+250 TON к балансу"_q), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] { applyPreset(u"TON"_q, 250.0, false, b); });
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"+0.1 BTC к балансу"_q), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] { applyPreset(u"BTC"_q, 0.1, false, b); });
		} else {
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"+200 TON к балансу"_q), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] { applyPreset(u"TON"_q, 200.0, false, b); });
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"+10 000 XROCK к балансу"_q), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] { applyPreset(u"XROCK"_q, 10000.0, false, b); });
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box, rpl::single(u"+1 000 USDT к балансу"_q), st::infoProfileButton
			))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] { applyPreset(u"USDT"_q, 1000.0, false, b); });
		}

		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Ручной ввод любых сумм и параметров"_q));
		auto coinFields = std::make_shared<std::vector<std::pair<QString, Ui::InputField*>>>();
		for (const auto &coin : assets) {
			const auto curVal = FormatCryptoAmount(bal.value(coin).toDouble(0.0), coin);
			auto *fld = box->addRow(object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				rpl::single(u"Баланс %1"_q.arg(coin)),
				curVal));
			coinFields->push_back({ coin, fld });
		}

		Ui::InputField *gramAddrField = nullptr;
		Ui::InputField *p2pRatingField = nullptr;
		Ui::InputField *p2pTradesField = nullptr;
		Ui::InputField *chequesCountField = nullptr;
		Ui::InputField *chequesActsField = nullptr;

		if (provider == CryptoWalletProvider::Gram) {
			gramAddrField = box->addRow(object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				rpl::single(u"Ваш адрес кошелька Gram (UQ... / EQ...)"_q),
				sub.value(u"address"_q).toString()));
		} else if (provider == CryptoWalletProvider::CryptoBot) {
			p2pRatingField = box->addRow(object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				rpl::single(u"Рейтинг P2P в @send (напр. 99.9%)"_q),
				sub.value(u"p2pRating"_q).toString(u"99.8%"_q)));
			p2pTradesField = box->addRow(object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				rpl::single(u"Число завершённых P2P-сделок"_q),
				QString::number(sub.value(u"p2pTrades"_q).toInt(148))));
		} else {
			chequesCountField = box->addRow(object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				rpl::single(u"Создано мульти-чеков @xrocket"_q),
				QString::number(sub.value(u"chequesCreated"_q).toInt(38))));
			chequesActsField = box->addRow(object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				rpl::single(u"Всего активаций мульти-чеков"_q),
				QString::number(sub.value(u"chequesActivations"_q).toInt(215))));
		}

		box->addButton(tr::lng_settings_save(), [=] {
			MutateWalletsConfig([&](QJsonObject &root) {
				auto s = root.value(pKey).toObject();
				auto bl = s.value(u"balances"_q).toObject();
				for (const auto &[coin, fld] : *coinFields) {
					bool ok = false;
					const double v = fld->getLastText().trimmed().replace(',', '.').toDouble(&ok);
					if (ok && std::isfinite(v) && v >= 0.0 && v <= 1e12) {
						bl.insert(coin, v);
					}
				}
				s.insert(u"balances"_q, bl);
				if (gramAddrField) {
					s.insert(u"address"_q, gramAddrField->getLastText().trimmed());
				}
				if (p2pRatingField) {
					s.insert(u"p2pRating"_q, p2pRatingField->getLastText().trimmed());
				}
				if (p2pTradesField) {
					s.insert(u"p2pTrades"_q, std::max(0, p2pTradesField->getLastText().trimmed().toInt()));
				}
				if (chequesCountField) {
					s.insert(u"chequesCreated"_q, std::max(0, chequesCountField->getLastText().trimmed().toInt()));
				}
				if (chequesActsField) {
					s.insert(u"chequesActivations"_q, std::max(0, chequesActsField->getLastText().trimmed().toInt()));
				}
				root.insert(pKey, s);
			});
			box->closeBox();
			if (const auto c = weakCtrl.get()) {
				c->showToast(u"Визуал-портфель сохранён"_q);
				ShowCryptoWalletSuiteBox(c, c->session().data().peerLoaded(peerId), provider);
			}
		});
		box->addLeftButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

// MARK: - Real On-Chain TonAPI v2 + Real Crypto Pay API + Real xRocket Pay API

void FetchTonOnchainPortfolioAsync(
		const QString &rawAddress,
		Fn<void(QString report, QString error)> onDone) {
	const auto addr = rawAddress.trimmed();
	if (addr.isEmpty()) {
		onDone(QString(), u"Введите TON/Gram адрес формата UQ... или EQ..."_q);
		return;
	}

	struct SharedResult {
		int remaining = 2;
		bool netFailed = false;
		QString errText;
		double ton = 0.0;
		double gram = 0.0;
		double usdt = 0.0;
		QString statusStr;
	};
	auto state = std::make_shared<SharedResult>();

	const auto finishStep = [state, addr, onDone] {
		if (--state->remaining > 0) {
			return;
		}
		if (state->netFailed && state->ton <= 0.0 && state->gram <= 0.0 && state->usdt <= 0.0) {
			onDone(QString(), u"Ошибка TonAPI v2: %1"_q.arg(state->errText));
			return;
		}
		const auto tonRate = RateForAsset(u"TON"_q);
		const auto gramRate = RateForAsset(u"GRAM"_q);
		const auto usdtRate = RateForAsset(u"USDT"_q);
		const double totalUsd = state->ton * tonRate.usd + state->gram * gramRate.usd + state->usdt * usdtRate.usd;
		const double totalRub = state->ton * tonRate.rub + state->gram * gramRate.rub + state->usdt * usdtRate.rub;

		QString summary = u"РИЛ On-Chain баланс TonAPI v2 (%1…%2):\n"_q.arg(addr.left(6), addr.right(6));
		summary += u"Итого On-Chain: $%1  |  %2 ₽\n"_q
			.arg(QString::number(totalUsd, 'f', 2))
			.arg(QString::number(totalRub, 'f', 0));
		summary += u"• TON: %1 (%2)\n"_q.arg(FormatCryptoAmount(state->ton, u"TON"_q), FormatFiatPair(state->ton, u"TON"_q));
		summary += u"• GRAM Jetton: %1 (%2)\n"_q.arg(FormatCryptoAmount(state->gram, u"GRAM"_q), FormatFiatPair(state->gram, u"GRAM"_q));
		summary += u"• USDT Jetton: %1 (%2)"_q.arg(FormatCryptoAmount(state->usdt, u"USDT"_q), FormatFiatPair(state->usdt, u"USDT"_q));
		if (!state->statusStr.isEmpty()) {
			summary += u"\nСтатус смарт-контракта: %1"_q.arg(state->statusStr);
		}
		onDone(summary, QString());
	};

	const auto encAddr = QString::fromUtf8(QUrl::toPercentEncoding(addr));

	// 1. Native TON account balance
	{
		QNetworkRequest req(QUrl(u"https://tonapi.io/v2/accounts/%1"_q.arg(encAddr)));
		req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/TonAPIv2"_q);
		req.setTransferTimeout(10000);
		QPointer<QNetworkReply> r = WalletNet().get(req);
		auto *t = new QTimer(r);
		t->setSingleShot(true);
		t->setInterval(10000);
		QObject::connect(t, &QTimer::timeout, r, [r] { if (r) r->abort(); });
		t->start();
		QObject::connect(r, &QNetworkReply::finished, [r, state, finishStep] {
			if (r) {
				if (r->error() == QNetworkReply::NoError) {
					const auto obj = QJsonDocument::fromJson(r->readAll()).object();
					const double nano = obj.value(u"balance"_q).toVariant().toDouble();
					state->ton = (std::isfinite(nano) && nano > 0.0) ? (nano / 1e9) : 0.0;
					state->statusStr = obj.value(u"status"_q).toString();
				} else {
					state->netFailed = true;
					state->errText = r->errorString();
				}
				r->deleteLater();
			}
			finishStep();
		});
	}

	// 2. Jetton balances (GRAM + USDT)
	{
		QNetworkRequest req(QUrl(u"https://tonapi.io/v2/accounts/%1/jettons"_q.arg(encAddr)));
		req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/TonAPIv2"_q);
		req.setTransferTimeout(10000);
		QPointer<QNetworkReply> r = WalletNet().get(req);
		auto *t = new QTimer(r);
		t->setSingleShot(true);
		t->setInterval(10000);
		QObject::connect(t, &QTimer::timeout, r, [r] { if (r) r->abort(); });
		t->start();
		QObject::connect(r, &QNetworkReply::finished, [r, state, finishStep] {
			if (r) {
				if (r->error() == QNetworkReply::NoError) {
					const auto root = QJsonDocument::fromJson(r->readAll()).object();
					for (const auto &v : root.value(u"balances"_q).toArray()) {
						const auto item = v.toObject();
						const auto rawBalStr = item.value(u"balance"_q).toVariant().toString();
						const auto jet = item.value(u"jetton"_q).toObject();
						const auto sym = jet.value(u"symbol"_q).toString().trimmed().toUpper();
						const int dec = std::clamp(jet.value(u"decimals"_q).toInt(9), 0, 18);
						bool okRaw = false;
						const double rawNum = rawBalStr.toDouble(&okRaw);
						const double amount = (okRaw && std::isfinite(rawNum) && rawNum > 0.0)
							? (rawNum / std::pow(10.0, double(dec)))
							: 0.0;
						if (!std::isfinite(amount) || amount <= 0.0) continue;
						if (sym == u"GRAM"_q) {
							state->gram += amount;
						} else if (sym == u"USDT"_q || sym == u"USD₮"_q || sym == u"JUSDT"_q) {
							state->usdt += amount;
						}
					}
				}
				r->deleteLater();
			}
			finishStep();
		});
	}
}

void FetchRealCustodialBalanceAsync(
		CryptoWalletProvider provider,
		const QString &apiToken,
		Fn<void(QString summary, QString error)> onDone) {
	const auto tok = apiToken.trimmed();
	if (tok.isEmpty()) {
		onDone(QString(), u"Введите API-токен для запроса реального кастодиального баланса"_q);
		return;
	}

	if (provider == CryptoWalletProvider::CryptoBot) {
		QNetworkRequest req(QUrl(u"https://pay.crypt.bot/api/getBalance"_q));
		req.setRawHeader("Crypto-Pay-API-Token", tok.toUtf8());
		req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/CryptoPayAPI"_q);
		req.setTransferTimeout(10000);
		QPointer<QNetworkReply> r = WalletNet().get(req);
		auto *t = new QTimer(r);
		t->setSingleShot(true);
		t->setInterval(10000);
		QObject::connect(t, &QTimer::timeout, r, [r] { if (r) r->abort(); });
		t->start();
		QObject::connect(r, &QNetworkReply::finished, [r, onDone] {
			if (!r) return;
			const auto bytes = r->readAll();
			const auto netErr = r->error();
			const auto errStr = r->errorString();
			r->deleteLater();

			const auto obj = QJsonDocument::fromJson(bytes).object();
			if (netErr != QNetworkReply::NoError || !obj.value(u"ok"_q).toBool(false)) {
				const auto apiErr = obj.value(u"error"_q).toObject().value(u"name"_q).toString();
				onDone(QString(), u"Crypto Pay API отклонил запрос: %1"_q.arg(apiErr.isEmpty() ? errStr : apiErr));
				return;
			}
			double totalUsd = 0.0;
			double totalRub = 0.0;
			QStringList lines;
			for (const auto &v : obj.value(u"result"_q).toArray()) {
				const auto b = v.toObject();
				const auto code = b.value(u"currency_code"_q).toString().toUpper();
				const double rawAvail = b.value(u"available"_q).toVariant().toDouble();
				const double rawHold = b.value(u"onhold"_q).toVariant().toDouble();
				const double avail = (std::isfinite(rawAvail) && rawAvail > 0.0) ? rawAvail : 0.0;
				const double hold = (std::isfinite(rawHold) && rawHold > 0.0) ? rawHold : 0.0;
				if (avail <= 0.0 && hold <= 0.0 && lines.size() >= 6) continue;
				const auto rt = RateForAsset(code);
				totalUsd += avail * rt.usd;
				totalRub += avail * rt.rub;
				if (avail > 0.0 || hold > 0.0) {
					lines << u"• %1: %2 (в холде: %3) — %4"_q
						.arg(code, FormatCryptoAmount(avail, code), FormatCryptoAmount(hold, code), FormatFiatPair(avail, code));
				}
			}
			if (lines.isEmpty()) {
				lines << u"• Все балансы приложения Crypto Pay сейчас равны 0"_q;
			}
			onDone(u"РИЛ баланс Crypto Pay API (@send):\nИтого доступно: $%1  |  %2 ₽\n%3"_q
				.arg(QString::number(totalUsd, 'f', 2))
				.arg(QString::number(totalRub, 'f', 0))
				.arg(lines.join('\n')), QString());
		});
		return;
	}

	if (provider == CryptoWalletProvider::XRocket) {
		QNetworkRequest req(QUrl(u"https://pay.xrocket.tg/app/info"_q));
		req.setRawHeader("Rocket-Pay-Key", tok.toUtf8());
		req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok/xRocketPayAPI"_q);
		req.setTransferTimeout(10000);
		QPointer<QNetworkReply> r = WalletNet().get(req);
		auto *t = new QTimer(r);
		t->setSingleShot(true);
		t->setInterval(10000);
		QObject::connect(t, &QTimer::timeout, r, [r] { if (r) r->abort(); });
		t->start();
		QObject::connect(r, &QNetworkReply::finished, [r, onDone] {
			if (!r) return;
			const auto bytes = r->readAll();
			const auto netErr = r->error();
			const auto errStr = r->errorString();
			r->deleteLater();

			const auto obj = QJsonDocument::fromJson(bytes).object();
			if (netErr != QNetworkReply::NoError || !obj.value(u"success"_q).toBool(false)) {
				const auto msg = obj.value(u"message"_q).toString();
				onDone(QString(), u"xRocket Pay API отклонил запрос: %1"_q.arg(msg.isEmpty() ? errStr : msg));
				return;
			}
			const auto data = obj.value(u"data"_q).toObject();
			const auto appName = data.value(u"name"_q).toString();
			double totalUsd = 0.0;
			double totalRub = 0.0;
			QStringList lines;
			for (const auto &v : data.value(u"balances"_q).toArray()) {
				const auto b = v.toObject();
				auto code = b.value(u"currency"_q).toString().toUpper();
				if (code == u"TONCOIN"_q) code = u"TON"_q;
				const double rawBal = b.value(u"balance"_q).toVariant().toDouble();
				const double bal = (std::isfinite(rawBal) && rawBal > 0.0) ? rawBal : 0.0;
				const auto rt = RateForAsset(code);
				totalUsd += bal * rt.usd;
				totalRub += bal * rt.rub;
				if (bal > 0.0 || lines.size() < 4) {
					lines << u"• %1: %2 (%3)"_q.arg(code, FormatCryptoAmount(bal, code), FormatFiatPair(bal, code));
				}
			}
			onDone(u"РИЛ баланс xRocket Pay API (%1):\nИтого: $%2  |  %3 ₽\n%4"_q
				.arg(appName.isEmpty() ? u"@xrocket"_q : appName)
				.arg(QString::number(totalUsd, 'f', 2))
				.arg(QString::number(totalRub, 'f', 0))
				.arg(lines.join('\n')), QString());
		});
	}
}

void CreateAndSendRealApiCheck(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> targetPeer,
		CryptoWalletProvider provider,
		const QString &apiToken,
		const QString &assetRaw,
		double totalAmount,
		int activations,
		const QString &comment,
		const QString &password) {
	const auto tok = apiToken.trimmed();
	if (tok.isEmpty()) {
		controller->showToast(u"Сначала введите реальный API-токен в разделе РИЛ"_q);
		return;
	}
	if (totalAmount <= 0.0) {
		controller->showToast(u"Укажите сумму чека больше 0"_q);
		return;
	}

	const auto weakCtrl = base::make_weak(controller);
	const auto targetPeerId = targetPeer->id;
	const auto asset = assetRaw.trimmed().toUpper();

	if (provider == CryptoWalletProvider::CryptoBot) {
		QJsonObject payload;
		payload.insert(u"asset"_q, asset);
		payload.insert(u"amount"_q, QString::number(totalAmount, 'f', 6));

		QNetworkRequest req(QUrl(u"https://pay.crypt.bot/api/createCheck"_q));
		req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
		req.setRawHeader("Crypto-Pay-API-Token", tok.toUtf8());
		req.setTransferTimeout(12000);
		QPointer<QNetworkReply> r = WalletNet().post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
		auto *t = new QTimer(r);
		t->setSingleShot(true);
		t->setInterval(12000);
		QObject::connect(t, &QTimer::timeout, r, [r] { if (r) r->abort(); });
		t->start();

		QObject::connect(r, &QNetworkReply::finished, [r, weakCtrl, targetPeerId, asset, totalAmount, comment] {
			if (!r) return;
			const auto err = r->error();
			const auto bytes = r->readAll();
			const auto errStr = r->errorString();
			r->deleteLater();

			const auto ctrl = weakCtrl.get();
			if (!ctrl) return;
			const auto obj = QJsonDocument::fromJson(bytes).object();
			if (err != QNetworkReply::NoError || !obj.value(u"ok"_q).toBool(false)) {
				const auto apiErr = obj.value(u"error"_q).toObject().value(u"name"_q).toString();
				ctrl->show(Ui::MakeInformBox(
					u"Не удалось выпустить РИЛ чек Crypto Pay API:\n%1"_q.arg(apiErr.isEmpty() ? errStr : apiErr)));
				return;
			}
			const auto checkUrl = obj.value(u"result"_q).toObject().value(u"bot_check_url"_q).toString().trimmed();
			if (checkUrl.isEmpty() || !checkUrl.startsWith(u"https://"_q, Qt::CaseInsensitive)) {
				ctrl->showToast(u"Crypto Pay API не вернул корректную HTTPS-ссылку чека"_q);
				return;
			}
			if (const auto dest = ctrl->session().data().peerLoaded(targetPeerId)) {
				QString outText = u"🦋 Чек CryptoBot на %1 %2\n%3"_q
					.arg(FormatCryptoAmount(totalAmount, asset), asset, checkUrl);
				if (!comment.trimmed().isEmpty()) {
					outText += u"\n💬 "_q + comment.trimmed();
				}
				SendRealTextToPeer(dest, outText);
				AppendWalletHistoryEntry(
					CryptoWalletProvider::CryptoBot,
					u"РИЛ API"_q,
					true,
					asset,
					totalAmount,
					1,
					dest->shortName(),
					checkUrl);
				ctrl->showPeerHistory(dest->id, Window::SectionShow::Way::ClearStack, ShowAtUnreadMsgId);
				ctrl->showToast(u"Настоящий чек CryptoBot создан и отправлен в «%1»!"_q.arg(dest->shortName()));
			}
		});
		return;
	}

	if (provider == CryptoWalletProvider::XRocket) {
		const int usersNum = std::max(1, activations);
		const double perUser = totalAmount / double(usersNum);
		QJsonObject payload;
		payload.insert(u"currency"_q, (asset == u"TON"_q) ? u"TONCOIN"_q : asset);
		payload.insert(u"chequePerUser"_q, perUser);
		payload.insert(u"usersNumber"_q, usersNum);
		payload.insert(u"refProgram"_q, 0);
		if (!password.trimmed().isEmpty()) {
			payload.insert(u"password"_q, password.trimmed());
		}
		if (!comment.trimmed().isEmpty()) {
			payload.insert(u"description"_q, comment.trimmed());
		}

		QNetworkRequest req(QUrl(u"https://pay.xrocket.tg/multi-cheque"_q));
		req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
		req.setRawHeader("Rocket-Pay-Key", tok.toUtf8());
		req.setTransferTimeout(12000);
		QPointer<QNetworkReply> r = WalletNet().post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
		auto *t = new QTimer(r);
		t->setSingleShot(true);
		t->setInterval(12000);
		QObject::connect(t, &QTimer::timeout, r, [r] { if (r) r->abort(); });
		t->start();

		QObject::connect(r, &QNetworkReply::finished, [r, weakCtrl, targetPeerId, asset, totalAmount, usersNum, comment] {
			if (!r) return;
			const auto err = r->error();
			const auto bytes = r->readAll();
			const auto errStr = r->errorString();
			r->deleteLater();

			const auto ctrl = weakCtrl.get();
			if (!ctrl) return;
			const auto obj = QJsonDocument::fromJson(bytes).object();
			if (err != QNetworkReply::NoError || !obj.value(u"success"_q).toBool(false)) {
				const auto msg = obj.value(u"message"_q).toString();
				ctrl->show(Ui::MakeInformBox(
					u"Не удалось выпустить РИЛ чек xRocket Pay API:\n%1"_q.arg(msg.isEmpty() ? errStr : msg)));
				return;
			}
			const auto link = obj.value(u"data"_q).toObject().value(u"link"_q).toString().trimmed();
			if (link.isEmpty() || !link.startsWith(u"https://"_q, Qt::CaseInsensitive)) {
				ctrl->showToast(u"xRocket Pay API не вернул корректную HTTPS-ссылку чека"_q);
				return;
			}
			if (const auto dest = ctrl->session().data().peerLoaded(targetPeerId)) {
				QString outText = u"🚀 Чек xRocket на %1 %2 (%3 акт.)\n%4"_q
					.arg(FormatCryptoAmount(totalAmount, asset), asset)
					.arg(usersNum)
					.arg(link);
				if (!comment.trimmed().isEmpty()) {
					outText += u"\n💬 "_q + comment.trimmed();
				}
				SendRealTextToPeer(dest, outText);
				AppendWalletHistoryEntry(
					CryptoWalletProvider::XRocket,
					u"РИЛ API"_q,
					true,
					asset,
					totalAmount,
					usersNum,
					dest->shortName(),
					link);
				ctrl->showPeerHistory(dest->id, Window::SectionShow::Way::ClearStack, ShowAtUnreadMsgId);
				ctrl->showToast(u"Настоящий чек xRocket создан и отправлен в «%1»!"_q.arg(dest->shortName()));
			}
		});
	}
}

void OpenOfficialBotInClient(
		not_null<Window::SessionController*> controller,
		CryptoWalletProvider provider) {
	const auto handle = ProviderBotHandle(provider);
	if (const auto cached = controller->session().data().peerByUsername(handle)) {
		controller->showPeerHistory(cached->id, Window::SectionShow::Way::Forward, ShowAtUnreadMsgId);
		return;
	}
	Window::PeerByLinkInfo info;
	info.usernameOrId = handle;
	info.resolveType = Window::ResolveType::Default;
	controller->showPeerByLink(info);
}

} // namespace

// MARK: - Public Multi-Wallet Hub & Individual Suite Box

void ShowCryptoWalletsHubBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer) {
	const auto weakCtrl = base::make_weak(controller);
	const auto targetPeer = peer ? peer : controller->session().user().get();
	const auto targetPeerId = targetPeer->id;

	auto summaryVar = std::make_shared<rpl::variable<QString>>(
		BuildProviderSummaryText(CryptoWalletProvider::Gram)
		+ u"\n\n"_q
		+ BuildProviderSummaryText(CryptoWalletProvider::CryptoBot)
		+ u"\n\n"_q
		+ BuildProviderSummaryText(CryptoWalletProvider::XRocket));

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Кошельки MediaTok — Визуал + Рил (.wallets)"_q));
		box->setWidth(st::boxWideWidth);

		const auto boxGuard = QPointer<Ui::GenericBox>(box.get());
		RefreshCoinGeckoRatesAsync([weakCtrl, boxGuard, summaryVar](const WalletPriceTable &) {
			if (!weakCtrl.get() || !boxGuard) return;
			*summaryVar = BuildProviderSummaryText(CryptoWalletProvider::Gram)
				+ u"\n\n"_q
				+ BuildProviderSummaryText(CryptoWalletProvider::CryptoBot)
				+ u"\n\n"_q
				+ BuildProviderSummaryText(CryptoWalletProvider::XRocket);
		});

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(u"Целевой чат для вставки/отправки чеков: «%1»"_q.arg(targetPeer->name())),
			st::boxDividerLabel));

		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Выберите кошелёк (Визуал + Рил)"_q));

		const auto openProvider = [=](CryptoWalletProvider prov, QPointer<Ui::GenericBox> b) {
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				ShowCryptoWalletSuiteBox(c, c->session().data().peerLoaded(targetPeerId), prov);
			}
		};

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Tonkeeper — Нативный кошелёк 1:1 (TonAPI v2 + Визуал)"_q),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				ShowTonkeeperWalletBox(c, c->session().data().peerLoaded(targetPeerId));
			}
		});

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Кошелёк Gram @gram (Визуал + Рил On-Chain)"_q),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			openProvider(CryptoWalletProvider::Gram, b);
		});
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"CryptoBot @send (Визуал + Рил Crypto Pay API)"_q),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			openProvider(CryptoWalletProvider::CryptoBot, b);
		});
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"xRocket @xrocket (Визуал + Рил Rocket Pay API)"_q),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			openProvider(CryptoWalletProvider::XRocket, b);
		});

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"История всех операций и сброс"_q),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				ShowWalletHistoryBox(c, c->session().data().peerLoaded(targetPeerId));
			}
		});

		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Сводка визуальных портфелей ($ / ₽)"_q));
		box->addRow(object_ptr<Ui::FlatLabel>(box, summaryVar->value(), st::boxLabel));

		box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

void ShowCryptoWalletSuiteBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer,
		CryptoWalletProvider provider) {
	const auto weakCtrl = base::make_weak(controller);
	const auto targetPeer = peer ? peer : controller->session().user().get();
	const auto targetPeerId = targetPeer->id;
	const auto targetName = targetPeer->name();

	targetPeer->updateFull();
	PrewarmBotUsernameResolve(&controller->session(), provider);

	const auto pKey = ProviderJsonKey(provider);
	const auto assets = ProviderAssets(provider);
	const auto defaultAsset = DefaultAssetForProvider(provider);

	auto portfolioVar = std::make_shared<rpl::variable<QString>>(BuildProviderSummaryText(provider));
	auto selectedAsset = std::make_shared<QString>(defaultAsset);
	auto selectedAssetLabel = std::make_shared<rpl::variable<QString>>(
		u"Выбранная монета чека: %1 (%2)"_q.arg(defaultAsset, FormatFiatPair(1.0, defaultAsset)));
	auto realStatusVar = std::make_shared<rpl::variable<QString>>(
		u"Нажмите кнопку ниже для живой проверки реального баланса через блокчейн / API."_q);

	const auto peerBioAddress = ExtractTonAddressFromText(targetPeer->about());

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"%1 — Визуал + Рил"_q.arg(ProviderTitle(provider))));
		box->setWidth(st::boxWideWidth);

		const auto boxGuard = QPointer<Ui::GenericBox>(box.get());
		RefreshCoinGeckoRatesAsync([weakCtrl, boxGuard, provider, portfolioVar, selectedAsset, selectedAssetLabel](const WalletPriceTable &) {
			if (!weakCtrl.get() || !boxGuard) return;
			*portfolioVar = BuildProviderSummaryText(provider);
			*selectedAssetLabel = u"Выбранная монета чека: %1 (1 %1 = %2)"_q
				.arg(*selectedAsset, FormatFiatPair(1.0, *selectedAsset));
		});

		const auto cfg = LoadWalletsConfig();
		const auto sub = cfg.value(pKey).toObject();

		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			rpl::single(u"Активный чат: «%1» · Быстрое переключение между Gram / @send / @xrocket:"_q.arg(targetName)),
			st::boxDividerLabel));

		// Switcher between the 3 wallets
		for (const auto other : { CryptoWalletProvider::Gram, CryptoWalletProvider::CryptoBot, CryptoWalletProvider::XRocket }) {
			if (other == provider) continue;
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box,
				rpl::single(u"Переключить на %1"_q.arg(ProviderTitle(other))),
				st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
				if (b) b->closeBox();
				if (const auto c = weakCtrl.get()) {
					ShowCryptoWalletSuiteBox(c, c->session().data().peerLoaded(targetPeerId), other);
				}
			});
		}

		// ==================== SECTION 1: VISUAL MODE ====================
		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"1. РЕЖИМ «ВИЗУАЛ» — Портфель и 1:1 Нативный чек в чат"_q));
		box->addRow(object_ptr<Ui::FlatLabel>(box, portfolioVar->value(), st::boxLabel));

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Изменить визуал-балансы, адрес, P2P-рейтинг и пресеты..."_q),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				ShowEditVisualBalancesBox(c, c->session().data().peerLoaded(targetPeerId), provider);
			}
		});

		box->addRow(object_ptr<Ui::FlatLabel>(box, selectedAssetLabel->value(), st::boxDividerLabel));
		for (const auto &coin : assets) {
			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box,
				rpl::single(u"Выбрать монету: %1"_q.arg(coin)),
				st::infoProfileButton))->setClickedCallback([=] {
				*selectedAsset = coin;
				*selectedAssetLabel = u"Выбранная монета чека: %1 (1 %1 = %2)"_q
					.arg(coin, FormatFiatPair(1.0, coin));
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Выбрана монета %1"_q.arg(coin));
				}
			});
		}

		const auto defaultAmountStr = (provider == CryptoWalletProvider::Gram)
			? u"5000"_q
			: (provider == CryptoWalletProvider::CryptoBot ? u"50"_q : u"10"_q);
		const auto amountField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Общая сумма чека / перевода"_q),
			defaultAmountStr));
		const auto activationsField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Число активаций (1 = обычный 1/1, >1 = мульти-чек 1/N)"_q),
			u"1"_q));
		const auto commentField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Комментарий к чеку (необязательно)"_q)));
		const auto passwordField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Пароль на активацию (необязательно)"_q)));

		const auto buildCheckParams = [=](bool isOutgoing, VisualCheckParams *out) -> bool {
			bool okAmt = false;
			const double amt = amountField->getLastText().trimmed().replace(',', '.').toDouble(&okAmt);
			if (!okAmt || !std::isfinite(amt) || amt <= 0.0 || amt > 1e9) {
				if (const auto c = weakCtrl.get()) {
					c->showToast(u"Введите корректную сумму чека (от 0 до 1 000 000 000)"_q);
				}
				return false;
			}
			bool okAct = false;
			const int acts = activationsField->getLastText().trimmed().toInt(&okAct);
			out->provider = provider;
			out->asset = *selectedAsset;
			out->amount = amt;
			out->activations = (okAct && acts >= 1) ? acts : 1;
			out->comment = commentField->getLastText().trimmed();
			out->password = passwordField->getLastText().trimmed();
			out->isOutgoing = isOutgoing;
			return true;
		};

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Вставить 1:1 ИСХОДЯЩИЙ чек от меня (via @%1)"_q.arg(ProviderBotHandle(provider))),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			VisualCheckParams p;
			if (!buildCheckParams(true, &p)) return;
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				if (const auto dest = c->session().data().peerLoaded(targetPeerId)) {
					InsertVisualCheckWithBotResolve(c, dest, p);
				}
			}
		});

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Вставить 1:1 ВХОДЯЩИЙ чек от собеседника (via @%1)"_q.arg(ProviderBotHandle(provider))),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			VisualCheckParams p;
			if (!buildCheckParams(false, &p)) return;
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				if (const auto dest = c->session().data().peerLoaded(targetPeerId)) {
					InsertVisualCheckWithBotResolve(c, dest, p);
				}
			}
		});

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Открыть локальную Историю операций (и сброс)"_q),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				ShowWalletHistoryBox(c, c->session().data().peerLoaded(targetPeerId), provider);
			}
		});

		// ==================== SECTION 2: REAL MODE ====================
		Ui::AddSkip(box->verticalLayout());
		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"2. РЕЖИМ «РИЛ» — TonAPI v2 On-Chain, Real Pay API и 1-Тап боты"_q));

		box->addRow(object_ptr<Ui::FlatLabel>(box, realStatusVar->value(), st::boxLabel));

		// 2A. Real On-Chain TON + GRAM + USDT via TonAPI v2
		const auto savedOnchain = !cfg.value(u"onchainAddress"_q).toString().trimmed().isEmpty()
			? cfg.value(u"onchainAddress"_q).toString().trimmed()
			: cfg.value(u"gram"_q).toObject().value(u"address"_q).toString().trimmed();
		const auto onchainAddrField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Ваш реальный TON/Gram адрес (UQ... / EQ...) для TonAPI v2"_q),
			savedOnchain));

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Проверить РИЛ On-Chain баланс TON + GRAM + USDT (TonAPI v2)"_q),
			st::infoProfileButton))->setClickedCallback([=] {
			const auto addr = onchainAddrField->getLastText().trimmed();
			MutateWalletsConfig([&](QJsonObject &root) {
				root.insert(u"onchainAddress"_q, addr);
			});
			*realStatusVar = u"Запрашиваю блокчейн TON (tonapi.io/v2)..."_q;
			FetchTonOnchainPortfolioAsync(addr, [weakCtrl, boxGuard, realStatusVar](QString rep, QString err) {
				if (!weakCtrl.get() || !boxGuard) return;
				*realStatusVar = err.isEmpty() ? rep : err;
			});
		});

		// Auto-detected TON/Gram address in targetPeer->about()
		const auto peerAddrField = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(peerBioAddress.isEmpty()
				? u"TON/Gram адрес собеседника (в bio не найден — вставьте UQ.../EQ...)"_q
				: u"Найден TON/Gram адрес в О себе собеседника!"_q),
			peerBioAddress));

		const auto openTonTransferUrl = [=](bool asGramJetton) {
			const auto c = weakCtrl.get();
			if (!c) return;
			auto destAddr = peerAddrField->getLastText().trimmed();
			if (destAddr.isEmpty()) {
				if (const auto pNow = c->session().data().peerLoaded(targetPeerId)) {
					destAddr = ExtractTonAddressFromText(pNow->about());
				}
			}
			if (destAddr.isEmpty()) {
				c->showToast(u"У собеседника в «О себе» не указан UQ/EQ-адрес — вставьте адрес получателя в поле выше"_q);
				return;
			}
			bool okAmt = false;
			const double rawAmt = amountField->getLastText().trimmed().replace(',', '.').toDouble(&okAmt);
			const double amt = (okAmt && std::isfinite(rawAmt) && rawAmt > 0.0 && rawAmt <= 1e9) ? rawAmt : 0.0;
			const auto comm = commentField->getLastText().trimmed();
			const auto safeAddr = QString::fromUtf8(QUrl::toPercentEncoding(destAddr));
			QUrl url(u"ton://transfer/%1"_q.arg(safeAddr));
			QUrlQuery q;
			if (asGramJetton) {
				q.addQueryItem(u"jetton"_q, QString::fromLatin1(kGramJettonMaster));
				if (amt > 0.0) {
					q.addQueryItem(u"amount"_q, QString::number(qint64(std::llround(amt * 1e9))));
				}
			} else if (*selectedAsset == u"USDT"_q) {
				q.addQueryItem(u"jetton"_q, QString::fromLatin1(kUsdtJettonMaster));
				if (amt > 0.0) {
					q.addQueryItem(u"amount"_q, QString::number(qint64(std::llround(amt * 1e6))));
				}
			} else if (amt > 0.0) {
				q.addQueryItem(u"amount"_q, QString::number(qint64(std::llround(amt * 1e9))));
			}
			if (!comm.isEmpty()) {
				q.addQueryItem(u"text"_q, comm);
			}
			url.setQuery(q);
			QDesktopServices::openUrl(url);
			c->showToast(u"Открыт РИЛ ончейн-перевод ton://transfer/..."_q);
		};

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Рил перевод TON / USDT по адресу собеседника (ton://transfer)"_q),
			st::infoProfileButton))->setClickedCallback([=] { openTonTransferUrl(false); });
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Рил перевод GRAM Jetton по адресу собеседника (ton://transfer)"_q),
			st::infoProfileButton))->setClickedCallback([=] { openTonTransferUrl(true); });

		// 2B. Real Custodial Crypto Pay API (@send) & xRocket Pay API (@xrocket)
		if (provider == CryptoWalletProvider::CryptoBot || provider == CryptoWalletProvider::XRocket) {
			const bool isSend = (provider == CryptoWalletProvider::CryptoBot);
			const auto tokenJsonField = isSend ? u"cryptoPayToken"_q : u"rocketPayKey"_q;
			const auto curToken = sub.value(tokenJsonField).toString();

			const auto apiTokenField = box->addRow(object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				rpl::single(isSend
					? u"Реальный Crypto-Pay-API-Token (из @send -> Crypto Pay)"_q
					: u"Реальный Rocket-Pay-Key (из @xrocket -> Rocket Pay)"_q),
				curToken));

			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box,
				rpl::single(isSend
					? u"Запросить РИЛ баланс по Crypto Pay API (/getBalance)"_q
					: u"Запросить РИЛ баланс по xRocket Pay API (/app/info)"_q),
				st::infoProfileButton))->setClickedCallback([=] {
				const auto tok = apiTokenField->getLastText().trimmed();
				MutateWalletsConfig([&](QJsonObject &root) {
					auto s = root.value(pKey).toObject();
					s.insert(tokenJsonField, tok);
					root.insert(pKey, s);
				});
				*realStatusVar = u"Запрос реального баланса по API..."_q;
				FetchRealCustodialBalanceAsync(provider, tok, [weakCtrl, boxGuard, realStatusVar](QString sum, QString err) {
					if (!weakCtrl.get() || !boxGuard) return;
					*realStatusVar = err.isEmpty() ? sum : err;
				});
			});

			box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
				box,
				rpl::single(isSend
					? u"Создать РИЛ чек по Crypto Pay API и отправить в чат"_q
					: u"Создать РИЛ мульти-чек по xRocket API и отправить в чат"_q),
				st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
				const auto tok = apiTokenField->getLastText().trimmed();
				MutateWalletsConfig([&](QJsonObject &root) {
					auto s = root.value(pKey).toObject();
					s.insert(tokenJsonField, tok);
					root.insert(pKey, s);
				});
				bool okAmt = false;
				const double rawAmt = amountField->getLastText().trimmed().replace(',', '.').toDouble(&okAmt);
				const double amt = (okAmt && std::isfinite(rawAmt) && rawAmt > 0.0 && rawAmt <= 1e9) ? rawAmt : 0.0;
				const int acts = std::max(1, activationsField->getLastText().trimmed().toInt());
				const auto comm = commentField->getLastText().trimmed();
				const auto pass = passwordField->getLastText().trimmed();
				if (const auto c = weakCtrl.get()) {
					if (const auto dest = c->session().data().peerLoaded(targetPeerId)) {
						CreateAndSendRealApiCheck(c, dest, provider, tok, *selectedAsset, amt, acts, comm, pass);
						if (!tok.isEmpty() && amt > 0.0 && b) {
							b->closeBox();
						}
					}
				}
			});
		}

		// 2C. 1-Tap Quick Real Actions without API Tokens
		Ui::AddSubsectionTitle(box->verticalLayout(), rpl::single(u"Быстрые РИЛ-действия в 1 тап (без API-ключей)"_q));
		const auto handle = ProviderBotHandle(provider);
		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Открыть официального бота @%1 в клиенте"_q.arg(handle)),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				OpenOfficialBotInClient(c, provider);
			}
		});

		box->verticalLayout()->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Скопировать инлайн-команду @%1 <сумма> <монета> и открыть чат"_q.arg(handle)),
			st::infoProfileButton))->setClickedCallback([=, b = QPointer<Ui::GenericBox>(box.get())] {
			const auto amtTxt = amountField->getLastText().trimmed().isEmpty()
				? u"10"_q
				: amountField->getLastText().trimmed();
			const auto inlineCmd = u"@%1 %2 %3"_q.arg(handle, amtTxt, *selectedAsset);
			if (auto *cb = QGuiApplication::clipboard()) {
				cb->setText(inlineCmd);
			}
			if (b) b->closeBox();
			if (const auto c = weakCtrl.get()) {
				if (const auto dest = c->session().data().peerLoaded(targetPeerId)) {
					c->showPeerHistory(dest->id, Window::SectionShow::Way::ClearStack, ShowAtUnreadMsgId);
				}
				c->showToast(u"Скопировано «%1» — вставьте (Ctrl+V) в строку ввода!"_q.arg(inlineCmd));
			}
		});

		box->addButton(rpl::single(u"Закрыть"_q), [=] { box->closeBox(); });
	}));
}

// MARK: - Native 1:1 Dark Tonkeeper Wallet UI (TonAPI v2 + Visual Mode)

namespace {

[[nodiscard]] QPixmap MakeTonkeeperBadgePixmap(int size, const QColor &bg, const QString &kind) {
	QPixmap pm(size, size);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(Qt::NoPen);
	p.setBrush(bg);
	p.drawEllipse(0, 0, size, size);

	const qreal s = qreal(size);
	if (kind == u"ton"_q) {
		QPainterPath crystal;
		crystal.moveTo(s * 0.50, s * 0.22);
		crystal.lineTo(s * 0.78, s * 0.40);
		crystal.lineTo(s * 0.50, s * 0.80);
		crystal.lineTo(s * 0.22, s * 0.40);
		crystal.closeSubpath();
		p.setBrush(QColor(255, 255, 255, 240));
		p.drawPath(crystal);
		p.setPen(QPen(bg, std::max(1.2, s * 0.04)));
		p.drawLine(QPointF(s * 0.50, s * 0.22), QPointF(s * 0.50, s * 0.80));
		p.drawLine(QPointF(s * 0.22, s * 0.40), QPointF(s * 0.78, s * 0.40));
	} else if (kind == u"usdt"_q) {
		p.setPen(QColor(255, 255, 255));
		QFont f = p.font();
		f.setPixelSize(int(s * 0.48));
		f.setBold(true);
		p.setFont(f);
		p.drawText(QRect(0, 0, size, size), Qt::AlignCenter, u"₮"_q);
	} else if (kind == u"gram"_q) {
		QPainterPath tri;
		tri.moveTo(s * 0.50, s * 0.22);
		tri.lineTo(s * 0.76, s * 0.72);
		tri.lineTo(s * 0.24, s * 0.72);
		tri.closeSubpath();
		p.setBrush(QColor(255, 255, 255, 240));
		p.drawPath(tri);
	} else {
		QPainterPath inv;
		inv.moveTo(s * 0.26, s * 0.30);
		inv.lineTo(s * 0.74, s * 0.30);
		inv.lineTo(s * 0.50, s * 0.76);
		inv.closeSubpath();
		p.setBrush(QColor(16, 22, 31));
		p.drawPath(inv);
	}
	return pm;
}

[[nodiscard]] QString ShortTonAddress(const QString &addr) {
	const auto t = addr.trimmed();
	if (t.size() <= 14) {
		return t.isEmpty() ? u"UQBx7m...k9P1A"_q : t;
	}
	return t.left(6) + u"..."_q + t.right(5);
}

[[nodiscard]] QString FormatUsdPretty(double v) {
	return u"$%1"_q.arg(QString::number(v, 'f', 2));
}

[[nodiscard]] QString FormatRubPretty(double v) {
	return u"%1 ₽"_q.arg(QString::number(v, 'f', 0));
}

} // namespace

void ShowTonkeeperWalletBox(
		not_null<Window::SessionController*> controller,
		PeerData *peer) {
	const auto weakCtrl = base::make_weak(controller);
	const auto targetPeerId = peer ? peer->id : controller->session().user()->id;

	auto *dlg = new QDialog(QApplication::activeWindow());
	dlg->setAttribute(Qt::WA_DeleteOnClose);
	dlg->setWindowTitle(u"Tonkeeper · MediaTok"_q);
	dlg->resize(410, 660);
	dlg->setStyleSheet(
		u"QDialog { background: #10161F; color: #F5F7FA; }"
		"QScrollArea { background: transparent; border: none; }"
		"QWidget#tkScrollBody { background: #10161F; }"
		"QFrame#tkCard { background: #1D2633; border-radius: 14px; border: 1px solid #263345; }"
		"QPushButton#tkPill { background: #1D2633; color: #8FA3BF; border: 1px solid #263345; border-radius: 13px; padding: 5px 14px; font-size: 12px; font-weight: 600; }"
		"QPushButton#tkPill:hover { border-color: #45AEF5; color: #FFFFFF; }"
		"QPushButton#tkAction { background: #1D2633; color: #45AEF5; border: 1px solid #263345; border-radius: 22px; font-size: 17px; font-weight: 700; min-width: 44px; max-width: 44px; min-height: 44px; max-height: 44px; }"
		"QPushButton#tkAction:hover { background: #243244; border-color: #45AEF5; }"
		"QPushButton#tkPrimary { background: #45AEF5; color: #FFFFFF; border: none; border-radius: 11px; padding: 9px 16px; font-size: 13px; font-weight: 700; }"
		"QPushButton#tkPrimary:hover { background: #5BB9F7; }"_q);

	struct TkState {
		QString address;
		bool useRealTonApi = false;
		bool showRub = false;
		double ton = 1240.5;
		double usdt = 3500.0;
		double gram = 250000.0;
		double notcoin = 48000.0;
		QString liveStatus = u"Визуальный режим"_q;
	};
	auto st = std::make_shared<TkState>();
	{
		const auto cfg = LoadWalletsConfig();
		const auto tk = cfg.value(u"tonkeeper"_q).toObject();
		st->address = tk.value(u"address"_q).toString(
			cfg.value(u"onchainAddress"_q).toString(
				u"UQD47093oX5Xhb0xuk2lCr2RhS8rj-vul61u4W2UH5ORmK9A"_q));
		st->useRealTonApi = tk.value(u"useRealTonApi"_q).toBool(false);
		st->ton = tk.value(u"ton"_q).toDouble(1240.5);
		st->usdt = tk.value(u"usdt"_q).toDouble(3500.0);
		st->gram = tk.value(u"gram"_q).toDouble(250000.0);
		st->notcoin = tk.value(u"notcoin"_q).toDouble(48000.0);
		st->liveStatus = st->useRealTonApi ? u"TonAPI v2"_q : u"Визуальный режим"_q;
	}

	auto *outer = new QVBoxLayout(dlg);
	outer->setContentsMargins(0, 0, 0, 0);
	auto *scroll = new QScrollArea(dlg);
	scroll->setWidgetResizable(true);
	auto *body = new QWidget(scroll);
	body->setObjectName(u"tkScrollBody"_q);
	auto *lay = new QVBoxLayout(body);
	lay->setContentsMargins(18, 18, 18, 18);
	lay->setSpacing(12);
	scroll->setWidget(body);
	outer->addWidget(scroll);

	// Top header row
	auto *topRow = new QHBoxLayout();
	auto *logoLbl = new QLabel(body);
	logoLbl->setPixmap(MakeTonkeeperBadgePixmap(28, QColor(0x45, 0xAE, 0xF5), u"ton"_q));
	auto *titleLbl = new QLabel(u"Tonkeeper"_q, body);
	titleLbl->setStyleSheet(u"font-size: 17px; font-weight: 700; color: #FFFFFF;"_q);
	auto *settingsBtn = new QPushButton(u"Настройки"_q, body);
	settingsBtn->setObjectName(u"tkPill"_q);
	topRow->addWidget(logoLbl);
	topRow->addWidget(titleLbl);
	topRow->addStretch(1);
	topRow->addWidget(settingsBtn);
	lay->addLayout(topRow);

	// Copyable address pill
	auto *addrRow = new QHBoxLayout();
	addrRow->addStretch(1);
	auto *addrPill = new QPushButton(ShortTonAddress(st->address), body);
	addrPill->setObjectName(u"tkPill"_q);
	addrRow->addWidget(addrPill);
	addrRow->addStretch(1);
	lay->addLayout(addrRow);

	// Hero balance
	auto *heroBtn = new QPushButton(body);
	heroBtn->setFlat(true);
	heroBtn->setCursor(Qt::PointingHandCursor);
	heroBtn->setStyleSheet(u"QPushButton { background: transparent; border: none; color: #FFFFFF; font-size: 34px; font-weight: 800; padding: 6px 0 0 0; }"_q);
	lay->addWidget(heroBtn, 0, Qt::AlignHCenter);

	auto *subHeroLbl = new QLabel(body);
	subHeroLbl->setAlignment(Qt::AlignCenter);
	subHeroLbl->setStyleSheet(u"font-size: 13px; font-weight: 600; color: #45AEF5; padding-bottom: 6px;"_q);
	lay->addWidget(subHeroLbl);

	// 4 circular action buttons
	auto *actRow = new QHBoxLayout();
	actRow->setSpacing(18);
	actRow->addStretch(1);
	auto makeActionCol = [&](const QString &glyph, const QString &caption, auto onClick) {
		auto *col = new QVBoxLayout();
		col->setSpacing(6);
		auto *btn = new QPushButton(glyph, body);
		btn->setObjectName(u"tkAction"_q);
		btn->setCursor(Qt::PointingHandCursor);
		auto *cap = new QLabel(caption, body);
		cap->setAlignment(Qt::AlignCenter);
		cap->setStyleSheet(u"font-size: 11px; color: #8FA3BF; font-weight: 600;"_q);
		col->addWidget(btn, 0, Qt::AlignHCenter);
		col->addWidget(cap, 0, Qt::AlignHCenter);
		QObject::connect(btn, &QPushButton::clicked, dlg, onClick);
		actRow->addLayout(col);
	};

	// Asset value labels (updated dynamically)
	auto *tonAmtLbl = new QLabel(body);
	auto *tonFiatLbl = new QLabel(body);
	auto *usdtAmtLbl = new QLabel(body);
	auto *usdtFiatLbl = new QLabel(body);
	auto *gramAmtLbl = new QLabel(body);
	auto *gramFiatLbl = new QLabel(body);
	auto *notAmtLbl = new QLabel(body);
	auto *notFiatLbl = new QLabel(body);

	const auto refreshUi = [=] {
		const auto tonR = RateForAsset(u"TON"_q);
		const auto usdtR = RateForAsset(u"USDT"_q);
		const auto gramR = RateForAsset(u"GRAM"_q);
		const auto notR = RateForAsset(u"NOT"_q);

		const double tonUsd = st->ton * tonR.usd;
		const double usdtUsd = st->usdt * usdtR.usd;
		const double gramUsd = st->gram * gramR.usd;
		const double notUsd = st->notcoin * notR.usd;
		const double totalUsd = tonUsd + usdtUsd + gramUsd + notUsd;
		const double totalRub = st->ton * tonR.rub + st->usdt * usdtR.rub
			+ st->gram * gramR.rub + st->notcoin * notR.rub;

		addrPill->setText(ShortTonAddress(st->address));
		heroBtn->setText(st->showRub ? FormatRubPretty(totalRub) : FormatUsdPretty(totalUsd));
		subHeroLbl->setText(u"%1 TON · %2"_q
			.arg(QString::number(st->ton, 'f', 2), st->liveStatus));

		tonAmtLbl->setText(u"%1 TON"_q.arg(QString::number(st->ton, 'f', 2)));
		tonFiatLbl->setText(st->showRub ? FormatRubPretty(st->ton * tonR.rub) : FormatUsdPretty(tonUsd));

		usdtAmtLbl->setText(u"%1 USDT"_q.arg(QString::number(st->usdt, 'f', 2)));
		usdtFiatLbl->setText(st->showRub ? FormatRubPretty(st->usdt * usdtR.rub) : FormatUsdPretty(usdtUsd));

		gramAmtLbl->setText(u"%1 GRAM"_q.arg(QString::number(st->gram, 'f', 0)));
		gramFiatLbl->setText(st->showRub ? FormatRubPretty(st->gram * gramR.rub) : FormatUsdPretty(gramUsd));

		notAmtLbl->setText(u"%1 NOT"_q.arg(QString::number(st->notcoin, 'f', 0)));
		notFiatLbl->setText(st->showRub ? FormatRubPretty(st->notcoin * notR.rub) : FormatUsdPretty(notUsd));
	};

	const auto saveTkState = [=] {
		MutateWalletsConfig([&](QJsonObject &root) {
			QJsonObject tk;
			tk.insert(u"address"_q, st->address);
			tk.insert(u"useRealTonApi"_q, st->useRealTonApi);
			tk.insert(u"ton"_q, st->ton);
			tk.insert(u"usdt"_q, st->usdt);
			tk.insert(u"gram"_q, st->gram);
			tk.insert(u"notcoin"_q, st->notcoin);
			root.insert(u"tonkeeper"_q, tk);
			if (!st->address.isEmpty()) {
				root.insert(u"onchainAddress"_q, st->address);
			}
		});
	};

	const auto fetchTonApi = [=, dlgGuard = QPointer<QDialog>(dlg)] {
		if (!st->useRealTonApi || st->address.trimmed().size() < 20) {
			st->liveStatus = u"Визуальный режим"_q;
			if (dlgGuard) refreshUi();
			return;
		}
		st->liveStatus = u"Синхронизация TonAPI v2..."_q;
		if (dlgGuard) refreshUi();
		const auto addr = QUrl::toPercentEncoding(st->address.trimmed());
		QNetworkRequest req(QUrl(u"https://tonapi.io/v2/accounts/%1"_q.arg(QString::fromUtf8(addr))));
		req.setHeader(QNetworkRequest::UserAgentHeader, u"MediaTok-Tonkeeper/1.0"_q);
		req.setTransferTimeout(10000);
		QPointer<QNetworkReply> r = WalletNet().get(req);
		QObject::connect(r, &QNetworkReply::finished, [r, st, dlgGuard, refreshUi, saveTkState] {
			if (!r) return;
			const auto data = r->readAll();
			const auto err = r->error();
			r->deleteLater();
			if (!dlgGuard) return;
			if (err == QNetworkReply::NoError) {
				const auto doc = QJsonDocument::fromJson(data);
				if (doc.isObject()) {
					const double nano = doc.object().value(u"balance"_q).toDouble(0.0);
					st->ton = nano / 1e9;
					st->liveStatus = u"TonAPI v2 (Live)"_q;
					saveTkState();
				}
			} else {
				st->liveStatus = u"TonAPI оффлайн"_q;
			}
			refreshUi();
		});
	};

	makeActionCol(u"↑"_q, u"Отправить"_q, [=] {
		if (const auto c = weakCtrl.get()) {
			c->show(Box([=](not_null<Ui::GenericBox*> sbox) {
				sbox->setTitle(rpl::single(u"Tonkeeper · Отправить TON"_q));
				const auto toF = sbox->addRow(object_ptr<Ui::InputField>(
					sbox, st::defaultInputField, rpl::single(u"TON-адрес получателя (UQ.../EQ...)"_q), QString()));
				const auto amtF = sbox->addRow(object_ptr<Ui::InputField>(
					sbox, st::defaultInputField, rpl::single(u"Сумма TON"_q), u"10"_q));
				const auto memoF = sbox->addRow(object_ptr<Ui::InputField>(
					sbox, st::defaultInputField, rpl::single(u"Комментарий (необязательно)"_q), QString()));
				sbox->addButton(rpl::single(u"Отправить (ton://transfer)"_q), [=] {
					const auto to = toF->getLastText().trimmed();
					bool okAmt = false;
					const double rawAmt = amtF->getLastText().trimmed().replace(',', '.').toDouble(&okAmt);
					const double amt = (okAmt && std::isfinite(rawAmt) && rawAmt > 0.0 && rawAmt <= 1e9) ? rawAmt : 0.0;
					const auto memo = memoF->getLastText().trimmed();
					if (to.isEmpty()) return;
					const auto safeTo = QString::fromUtf8(QUrl::toPercentEncoding(to));
					QUrl url(u"ton://transfer/%1"_q.arg(safeTo));
					QUrlQuery q;
					if (amt > 0.0) {
						q.addQueryItem(u"amount"_q, QString::number(qint64(std::llround(amt * 1e9))));
					}
					if (!memo.isEmpty()) {
						q.addQueryItem(u"text"_q, memo);
					}
					url.setQuery(q);
					QDesktopServices::openUrl(url);
					sbox->closeBox();
				});
				sbox->addLeftButton(rpl::single(u"Отмена"_q), [=] { sbox->closeBox(); });
			}));
		}
	});
	makeActionCol(u"↓"_q, u"Получить"_q, [=] {
		if (auto *cb = QGuiApplication::clipboard()) {
			cb->setText(st->address);
		}
		if (const auto c = weakCtrl.get()) {
			c->showToast(u"TON-адрес скопирован: %1"_q.arg(ShortTonAddress(st->address)));
		}
	});
	makeActionCol(u"⇄"_q, u"Обмен"_q, [=] {
		st->showRub = !st->showRub;
		refreshUi();
	});
	makeActionCol(u"↻"_q, u"Обновить"_q, [=] {
		RefreshCoinGeckoRatesAsync([dlgGuard = QPointer<QDialog>(dlg), refreshUi](const WalletPriceTable &) {
			if (dlgGuard) refreshUi();
		});
		fetchTonApi();
	});
	actRow->addStretch(1);
	lay->addLayout(actRow);

	// 4 Asset Cards
	auto addAssetCard = [&](const QString &name, const QColor &badgeColor, const QString &badgeKind, QLabel *amtLbl, QLabel *fiatLbl) {
		auto *card = new QFrame(body);
		card->setObjectName(u"tkCard"_q);
		auto *h = new QHBoxLayout(card);
		h->setContentsMargins(14, 12, 14, 12);
		h->setSpacing(12);

		auto *icon = new QLabel(card);
		icon->setPixmap(MakeTonkeeperBadgePixmap(38, badgeColor, badgeKind));
		h->addWidget(icon);

		auto *leftCol = new QVBoxLayout();
		leftCol->setSpacing(2);
		auto *nameLbl = new QLabel(name, card);
		nameLbl->setStyleSheet(u"font-size: 14px; font-weight: 700; color: #FFFFFF;"_q);
		amtLbl->setParent(card);
		amtLbl->setStyleSheet(u"font-size: 12px; color: #8FA3BF;"_q);
		leftCol->addWidget(nameLbl);
		leftCol->addWidget(amtLbl);
		h->addLayout(leftCol, 1);

		fiatLbl->setParent(card);
		fiatLbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		fiatLbl->setStyleSheet(u"font-size: 14px; font-weight: 700; color: #FFFFFF;"_q);
		h->addWidget(fiatLbl);

		lay->addWidget(card);
	};

	addAssetCard(u"Toncoin"_q, QColor(0x45, 0xAE, 0xF5), u"ton"_q, tonAmtLbl, tonFiatLbl);
	addAssetCard(u"USD₮ (TON)"_q, QColor(0x26, 0xA1, 0x7B), u"usdt"_q, usdtAmtLbl, usdtFiatLbl);
	addAssetCard(u"Gram"_q, QColor(0x2A, 0xAB, 0xEE), u"gram"_q, gramAmtLbl, gramFiatLbl);
	addAssetCard(u"Notcoin"_q, QColor(0xE8, 0xEE, 0xF5), u"not"_q, notAmtLbl, notFiatLbl);

	// Bottom quick switch to Multi-Wallets
	auto *hubBtn = new QPushButton(u"Открыть Gram · CryptoBot · xRocket"_q, body);
	hubBtn->setObjectName(u"tkPrimary"_q);
	hubBtn->setCursor(Qt::PointingHandCursor);
	QObject::connect(hubBtn, &QPushButton::clicked, dlg, [=] {
		dlg->close();
		if (const auto c = weakCtrl.get()) {
			ShowCryptoWalletsHubBox(c, c->session().data().peerLoaded(targetPeerId));
		}
	});
	lay->addSpacing(4);
	lay->addWidget(hubBtn);
	lay->addStretch(1);

	QObject::connect(addrPill, &QPushButton::clicked, dlg, [=] {
		if (auto *cb = QGuiApplication::clipboard()) {
			cb->setText(st->address);
		}
		if (const auto c = weakCtrl.get()) {
			c->showToast(u"Адрес скопирован: %1"_q.arg(ShortTonAddress(st->address)));
		}
	});
	QObject::connect(heroBtn, &QPushButton::clicked, dlg, [=] {
		st->showRub = !st->showRub;
		refreshUi();
	});
	QObject::connect(settingsBtn, &QPushButton::clicked, dlg, [=, dlgGuard = QPointer<QDialog>(dlg)] {
		if (const auto c = weakCtrl.get()) {
			c->show(Box([=](not_null<Ui::GenericBox*> sbox) {
				sbox->setTitle(rpl::single(u"Настройки Tonkeeper"_q));
				const auto addrF = sbox->addRow(object_ptr<Ui::InputField>(
					sbox, st::defaultInputField, rpl::single(u"TON-адрес (UQ.../EQ...)"_q), st->address));
				const auto realChk = sbox->addRow(object_ptr<Ui::Checkbox>(
					sbox, u"Подгружать реальный баланс из TonAPI v2"_q, st->useRealTonApi, st::defaultBoxCheckbox));
				const auto tonF = sbox->addRow(object_ptr<Ui::InputField>(
					sbox, st::defaultInputField, rpl::single(u"Визуал TON"_q), QString::number(st->ton, 'f', 2)));
				const auto usdtF = sbox->addRow(object_ptr<Ui::InputField>(
					sbox, st::defaultInputField, rpl::single(u"Визуал USD₮"_q), QString::number(st->usdt, 'f', 2)));
				const auto gramF = sbox->addRow(object_ptr<Ui::InputField>(
					sbox, st::defaultInputField, rpl::single(u"Визуал GRAM"_q), QString::number(st->gram, 'f', 0)));
				const auto notF = sbox->addRow(object_ptr<Ui::InputField>(
					sbox, st::defaultInputField, rpl::single(u"Визуал NOT"_q), QString::number(st->notcoin, 'f', 0)));
				sbox->addButton(tr::lng_settings_save(), [=] {
					st->address = addrF->getLastText().trimmed();
					st->useRealTonApi = realChk->checked();
					const auto parseSafeBal = [](const QString &raw) -> double {
						bool ok = false;
						const double v = raw.trimmed().replace(',', '.').toDouble(&ok);
						return (ok && std::isfinite(v)) ? std::clamp(v, 0.0, 1e12) : 0.0;
					};
					st->ton = parseSafeBal(tonF->getLastText());
					st->usdt = parseSafeBal(usdtF->getLastText());
					st->gram = parseSafeBal(gramF->getLastText());
					st->notcoin = parseSafeBal(notF->getLastText());
					st->liveStatus = st->useRealTonApi ? u"TonAPI v2"_q : u"Визуальный режим"_q;
					saveTkState();
					if (dlgGuard) {
						refreshUi();
						if (st->useRealTonApi) fetchTonApi();
					}
					sbox->closeBox();
				});
				sbox->addLeftButton(rpl::single(u"Отмена"_q), [=] { sbox->closeBox(); });
			}));
		}
	});

	refreshUi();
	RefreshCoinGeckoRatesAsync([dlgGuard = QPointer<QDialog>(dlg), refreshUi](const WalletPriceTable &) {
		if (dlgGuard) refreshUi();
	});
	if (st->useRealTonApi) {
		fetchTonApi();
	}
	dlg->show();
}

// MARK: - Outgoing Chat Commands (.tonkeeper, .gram, .send, .cryptobot, .xrocket, .wallets)

bool HandleCryptoWalletOutgoingCommand(
		not_null<Window::SessionController*> controller,
		Api::MessageToSend &message,
		const QString &cmd,
		const QString &rest) {
	const auto peer = message.action.history->peer;

	if (cmd == u".tonkeeper"_q || cmd == u".tk"_q) {
		ShowTonkeeperWalletBox(controller, peer);
		return true;
	}
	if (cmd == u".wallets"_q || cmd == u".wallet"_q) {
		ShowCryptoWalletsHubBox(controller, peer);
		return true;
	}

	std::optional<CryptoWalletProvider> provider;
	if (cmd == u".gram"_q) {
		provider = CryptoWalletProvider::Gram;
	} else if (cmd == u".send"_q || cmd == u".cryptobot"_q) {
		provider = CryptoWalletProvider::CryptoBot;
	} else if (cmd == u".xrocket"_q) {
		provider = CryptoWalletProvider::XRocket;
	}
	if (!provider.has_value()) {
		return false;
	}

	const auto trimmedRest = rest.trimmed();
	if (trimmedRest.isEmpty()) {
		ShowCryptoWalletSuiteBox(controller, peer, *provider);
		return true;
	}

	// Parse `<amount> [ASSET] [comment...]` (optional leading `in ` for incoming check!)
	auto tokens = trimmedRest.split(QRegularExpression(u"\\s+"_q), Qt::SkipEmptyParts);
	bool isOutgoing = true;
	if (!tokens.isEmpty() && (tokens.first().compare(u"in"_q, Qt::CaseInsensitive) == 0
			|| tokens.first().compare(u"вх"_q, Qt::CaseInsensitive) == 0)) {
		isOutgoing = false;
		tokens.removeFirst();
	}
	if (tokens.isEmpty()) {
		ShowCryptoWalletSuiteBox(controller, peer, *provider);
		return true;
	}

	bool okAmt = false;
	const double amount = tokens[0].replace(',', '.').toDouble(&okAmt);
	if (!okAmt || !std::isfinite(amount) || amount <= 0.0 || amount > 1e9) {
		ShowCryptoWalletSuiteBox(controller, peer, *provider);
		return true;
	}

	QString asset = DefaultAssetForProvider(*provider);
	int commentStartIdx = 1;
	if (tokens.size() >= 2) {
		const auto cand = tokens[1].toUpper();
		const auto supported = ProviderAssets(*provider);
		if (std::find(supported.begin(), supported.end(), cand) != supported.end()
			|| cand == u"TON"_q || cand == u"USDT"_q || cand == u"GRAM"_q
			|| cand == u"BTC"_q || cand == u"ETH"_q || cand == u"NOT"_q
			|| cand == u"XROCK"_q || cand == u"TRX"_q) {
			asset = cand;
			commentStartIdx = 2;
		}
	}

	QString comment;
	if (tokens.size() > commentStartIdx) {
		comment = tokens.mid(commentStartIdx).join(' ');
	}

	VisualCheckParams p;
	p.provider = *provider;
	p.asset = asset;
	p.amount = amount;
	p.activations = 1;
	p.comment = comment;
	p.isOutgoing = isOutgoing;
	InsertVisualCheckWithBotResolve(controller, peer, p);
	return true;
}

} // namespace MediaTok
